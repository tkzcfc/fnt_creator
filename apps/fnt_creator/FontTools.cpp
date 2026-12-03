#include "FontTools.h"
#include "FontResolver.h"

#include <include/core/SkString.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <limits>
#include <set>
#include <utility>

namespace font_tools
{
namespace
{
    constexpr int kMaxDimension = 4096;
    constexpr size_t kMaxRuns = 8192;
    constexpr float kMargin = 8.0f;

    bool validScalar(uint32_t value)
    {
        return value <= 0x10FFFF && !(value >= 0xD800 && value <= 0xDFFF);
    }

    float fontSize(const Options& options)
    {
        return std::isfinite(options.fontSize) ? std::clamp(options.fontSize, 6.0f, 256.0f) : 36.0f;
    }

    SkFont makeFont(sk_sp<SkTypeface> face, const Options& options)
    {
        SkFont font(face, fontSize(options));
        font.setEdging(SkFont::Edging::kAntiAlias);
        if (face)
        {
            font.setEmbolden(options.bold && !face->isBold());
            if (options.italic && !face->isItalic())
                font.setSkewX(-0.25f);
        }
        return font;
    }

    std::string faceName(const sk_sp<SkTypeface>& face)
    {
        if (!face) return {};
        SkString value;
        if (face->getPostScriptName(&value) && !value.isEmpty()) return value.c_str();
        face->getFamilyName(&value);
        std::string result = value.c_str();
        const auto style = face->fontStyle();
        if (style.weight() >= SkFontStyle::kSemiBold_Weight) result += " Bold";
        if (style.slant() != SkFontStyle::kUpright_Slant) result += " Italic";
        return result;
    }

    std::string familyName(const sk_sp<SkTypeface>& face)
    {
        if (!face) return {};
        SkString value;
        face->getFamilyName(&value);
        return value.c_str();
    }

    std::string faceKey(const sk_sp<SkTypeface>& face)
    {
        if (!face) return {};
        const auto style = face->fontStyle();
        return faceName(face) + ':' + std::to_string(style.weight()) + ':' +
            std::to_string(style.width()) + ':' + std::to_string((int)style.slant());
    }

    struct DrawRun
    {
        char32_t codepoint = 0;
        SkFont font;
        float x = 0;
        float baseline = 0;
        float advance = 0;
        bool missing = false;
    };

    // Preview has its own small layout, while font selection and mapping are
    // shared with export. Keep ink overhangs and decorations inside its bitmap.
    class PreviewLayout
    {
    public:
        explicit PreviewLayout(const Options& options) : m_options(options), m_size(fontSize(options)) {}

        void newline()
        {
            m_x = 0;
            m_baseline += m_size * 1.5f;
            m_bounds.join(SkRect::MakeLTRB(0, m_baseline - m_size, 1, m_baseline + m_size * 0.35f));
        }

        bool add(char32_t codepoint, SkFont font, bool missing, bool allowWrap = false)
        {
            if (m_runs.size() >= kMaxRuns)
            {
                m_clipped = true;
                return false;
            }
            SkRect ink;
            float advance = missing ? m_size * 0.6f :
                font.measureText(&codepoint, sizeof(codepoint), SkTextEncoding::kUTF32, &ink);
            if (allowWrap && m_x + std::max(advance, ink.right()) > kMaxDimension - 2 * kMargin && m_x > 0)
                newline();
            if (m_baseline > kMaxDimension - 2 * kMargin - m_size * 0.5f)
            {
                m_clipped = true;
                return false;
            }
            if (missing) ink = SkRect::MakeLTRB(1, -m_size * 0.78f, advance - 1, 0);
            ink.offset(m_x, m_baseline);
            m_bounds.join(ink);
            m_bounds.join(SkRect::MakeLTRB(m_x, m_baseline - m_size,
                m_x + std::max(advance, 1.0f), m_baseline + m_size * 0.35f));
            m_runs.push_back({ codepoint, font, m_x, m_baseline, advance, missing });
            m_x += advance;
            if (m_x > kMaxDimension - 2 * kMargin) m_clipped = true;
            return true;
        }

        void render(RenderedPreview& result)
        {
            if (m_runs.empty())
            {
                if (m_clipped) result.error = "Preview limited to 4096 pixels per dimension and 8192 rendered characters";
                return;
            }
            const auto bounds = m_bounds.makeOutset(kMargin, kMargin).roundOut();
            const int width = std::clamp(bounds.width(), 1, kMaxDimension);
            const int height = std::clamp(bounds.height(), 1, kMaxDimension);
            SkBitmap premul;
            if (!premul.tryAllocPixels(SkImageInfo::Make(width, height,
                kRGBA_8888_SkColorType, kPremul_SkAlphaType)))
            {
                result.error = "Cannot allocate font preview bitmap";
                return;
            }
            premul.eraseColor(SK_ColorTRANSPARENT);
            SkCanvas canvas(premul);
            canvas.translate(-(float)bounds.left(), -(float)bounds.top());
            SkPaint paint;
            paint.setAntiAlias(true);
            paint.setColor(SK_ColorWHITE);
            SkPaint missingPaint = paint;
            missingPaint.setColor(SkColorSetRGB(255, 120, 120));
            missingPaint.setStyle(SkPaint::kStroke_Style);
            missingPaint.setStrokeWidth(1.0f);
            const float thickness = std::max(1.0f, m_size / 18.0f);
            for (const auto& run : m_runs)
            {
                if (run.missing)
                {
                    canvas.drawRect(SkRect::MakeLTRB(run.x + 1, run.baseline - m_size * 0.78f,
                        run.x + run.advance - 1, run.baseline), missingPaint);
                }
                else
                {
                    canvas.drawSimpleText(&run.codepoint, sizeof(run.codepoint), SkTextEncoding::kUTF32,
                        run.x, run.baseline, run.font, paint);
                }
                if (m_options.underline)
                    canvas.drawRect(SkRect::MakeXYWH(run.x, run.baseline + m_size * 0.12f,
                        run.advance, thickness), paint);
                if (m_options.strikeThrough)
                    canvas.drawRect(SkRect::MakeXYWH(run.x, run.baseline - m_size * 0.30f,
                        run.advance, thickness), paint);
            }
            if (!result.bitmap.tryAllocPixels(SkImageInfo::Make(width, height,
                kRGBA_8888_SkColorType, kUnpremul_SkAlphaType)) ||
                !premul.readPixels(result.bitmap.info(), result.bitmap.getPixels(), result.bitmap.rowBytes(), 0, 0))
            {
                result.bitmap.reset();
                result.error = "Cannot convert font preview pixels";
                return;
            }
            if (m_clipped)
            {
                if (!result.error.empty()) result.error += '\n';
                result.error += "Preview limited to 4096 pixels per dimension and 8192 rendered characters";
            }
        }

    private:
        const Options& m_options;
        float m_size;
        float m_x = 0;
        float m_baseline = 0;
        SkRect m_bounds = SkRect::MakeEmpty();
        std::vector<DrawRun> m_runs;
        bool m_clipped = false;
    };
}

bool parseUnicode(const std::string& value, uint32_t& codepoint)
{
    size_t first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return false;
    const size_t end = value.find_last_not_of(" \t\r\n") + 1;
    if (end - first >= 2 && ((value[first] == 'U' || value[first] == 'u') && value[first + 1] == '+')) first += 2;
    else if (end - first >= 2 && value[first] == '0' && (value[first + 1] == 'x' || value[first + 1] == 'X')) first += 2;
    if (first == end || end - first > 6) return false;
    uint32_t parsed = 0;
    for (size_t i = first; i < end; ++i)
    {
        const char c = value[i];
        const unsigned digit = c >= '0' && c <= '9' ? (unsigned)(c - '0') :
            c >= 'a' && c <= 'f' ? (unsigned)(c - 'a' + 10) :
            c >= 'A' && c <= 'F' ? (unsigned)(c - 'A' + 10) : 16;
        if (digit >= 16) return false;
        parsed = parsed * 16 + digit;
    }
    if (!validScalar(parsed)) return false;
    codepoint = parsed;
    return true;
}

bool singleCodepoint(const std::string& value, uint32_t& codepoint)
{
    try
    {
        const auto decoded = font_resolver::decodeUtf8(value);
        if (decoded.size() != 1) return false;
        codepoint = (uint32_t)decoded.front();
        return validScalar(codepoint);
    }
    catch (const std::exception&) { return false; }
}

std::string unicodeLabel(uint32_t codepoint)
{
    if (!validScalar(codepoint)) return {};
    char label[16];
    std::snprintf(label, sizeof(label), "U+%04X", (unsigned)codepoint);
    return label;
}

std::string encodeUtf8(uint32_t codepoint)
{
    return validScalar(codepoint) ? font_resolver::encodeUtf8((char32_t)codepoint) : std::string{};
}

std::vector<FontMatch> findFonts(const GenerateConfig& config, int pageIndex,
    const std::filesystem::path& baseDir, uint32_t codepoint, const Options& options,
    std::vector<std::string>* errors)
{
    std::vector<FontMatch> result;
    if (errors) errors->clear();
    if (!validScalar(codepoint))
    {
        if (errors) errors->push_back("Invalid Unicode scalar");
        return result;
    }
    if (pageIndex < 0 || pageIndex >= (int)config.pages.size())
    {
        if (errors) errors->push_back("No page selected");
        return result;
    }
    font_resolver::Resolver resolver(baseDir, options.bold, options.italic);
    const auto& page = config.pages[(size_t)pageIndex];
    std::vector<std::string> sources;
    if (const auto* mapping = font_resolver::mappingFor(page, (char32_t)codepoint)) sources = mapping->fonts;
    sources.insert(sources.end(), page.fonts.begin(), page.fonts.end());
    std::set<std::string> seen;
    auto add = [&](const sk_sp<SkTypeface>& face, std::string name, std::string source, bool configured)
    {
        if (!face || face->unicharToGlyph((SkUnichar)codepoint) == 0) return;
        if (!seen.insert(faceKey(face)).second) return;
        if (name.empty()) name = faceName(face);
        result.push_back({ std::move(name), std::move(source), configured, face, familyName(face) });
    };
    for (const auto& face : resolver.configuredFonts(sources)) add(face.typeface, face.name, face.source, true);
    if (errors) *errors = resolver.errors();
    const size_t configuredCount = result.size();
    // Each section is complete on its own: a configured system face must also
    // appear below the divider when installed in the system font manager.
    seen.clear();
    const auto manager = SkFontMgr::RefDefault();
    if (!manager)
    {
        if (errors) errors->push_back("System font manager unavailable");
        return result;
    }
    // Enumerate every style face, not only the nearest family match. A regular
    // and bold face may have different coverage, especially in custom fonts.
    for (int family = 0; family < manager->countFamilies(); ++family)
    {
        const auto styles = manager->createStyleSet(family);
        if (!styles) continue;
        for (int style = 0; style < styles->count(); ++style)
        {
            const auto face = styles->createTypeface(style);
            add(face, faceName(face), "system", false);
        }
    }
    const auto style = options.bold ? (options.italic ? SkFontStyle::BoldItalic() : SkFontStyle::Bold()) :
        (options.italic ? SkFontStyle::Italic() : SkFontStyle::Normal());
    // Some managers also expose auto-activated fallback faces outside families.
    const auto fallback = manager->matchFamilyStyleCharacter(nullptr, style, nullptr, 0, (SkUnichar)codepoint);
    add(fallback, faceName(fallback), "system", false);
    std::stable_sort(result.begin() + (std::ptrdiff_t)configuredCount, result.end(),
        [](const FontMatch& left, const FontMatch& right) { return left.name < right.name; });
    return result;
}

RenderedPreview renderFont(const FontMatch& match, const std::string& text, const Options& options)
{
    RenderedPreview result;
    if (!match.typeface)
    {
        result.error = "No font selected";
        return result;
    }
    try
    {
        const auto input = font_resolver::decodeUtf8(text);
        PreviewLayout layout(options);
        const auto font = makeFont(match.typeface, options);
        for (char32_t cp : input)
        {
            if (cp == U'\r') continue;
            if (cp == U'\n') { layout.newline(); continue; }
            const bool missing = match.typeface->unicharToGlyph((SkUnichar)cp) == 0;
            if (!layout.add(cp, font, missing, true)) break;
            result.glyphs.push_back({ (uint32_t)cp, encodeUtf8((uint32_t)cp), match.name, match.source, missing, false, familyName(match.typeface) });
        }
        layout.render(result);
    }
    catch (const std::exception& error) { result.error = error.what(); }
    return result;
}

RenderedPreview analyzeText(const GenerateConfig& config, int pageIndex,
    const std::filesystem::path& baseDir, const std::string& text, const Options& options)
{
    RenderedPreview result;
    if (pageIndex < 0 || pageIndex >= (int)config.pages.size())
    {
        result.error = "No page selected";
        return result;
    }
    std::string validation;
    if (!font_resolver::validateMappings(config, validation))
    {
        result.error = validation;
        return result;
    }
    try
    {
        font_resolver::Resolver resolver(baseDir, options.bold, options.italic);
        PreviewLayout layout(options);
        const auto& page = config.pages[(size_t)pageIndex];
        const auto input = font_resolver::decodeUtf8(text);
        bool full = false;
        for (char32_t cp : input)
        {
            if (cp == U'\r') continue;
            if (cp == U'\n') { layout.newline(); continue; }
            GlyphInfo glyph;
            resolver.resolveGlyph(page, cp, fontSize(options), glyph);
            const bool mapped = font_resolver::mappingFor(page, cp) != nullptr;
            for (const auto& run : glyph.runs)
            {
                const bool missing = run.font.getTypeface() == nullptr;
                if (!layout.add(run.codepoint, run.font, missing, true)) { full = true; break; }
                result.glyphs.push_back({ (uint32_t)cp, encodeUtf8((uint32_t)run.codepoint),
                    run.name, run.source, missing, mapped, familyName(sk_ref_sp(run.font.getTypeface())) });
            }
            if (full) break;
        }
        for (const auto& error : resolver.errors())
        {
            if (!result.error.empty()) result.error += '\n';
            result.error += error;
        }
        layout.render(result);
    }
    catch (const std::exception& error) { result.error = error.what(); }
    return result;
}
}

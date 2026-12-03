#include "EditorExtraTools.h"

#include "Common.h"
#include "FontResolver.h"
#include "FontTools.h"
#include "Texture.h"
#include "async++.h"

#include <imgui.h>
#include <imgui_stdlib.h>
#include <include/core/SkString.h>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <exception>
#include <set>
#include <unordered_set>
#include <utility>

namespace editor_extra_tools
{
namespace
{
    constexpr uint32_t kBrowserPageSize = 96;
    constexpr size_t kMaxComparisonFonts = 8;
    constexpr size_t kMaxComparisonCharacters = 512;

    const char* tr(const Context& context, const char* zh, const char* en)
    {
        return context.tr ? context.tr(zh, en) : en;
    }

    void ensure(const Context& context, const std::string& value)
    {
        if (context.ensureGlyphs) context.ensureGlyphs(value);
    }

    struct UnicodeRange
    {
        const char* zh;
        const char* en;
        uint32_t first;
        uint32_t last;
    };

    const UnicodeRange kRanges[] = {
        { "基本拉丁文（可打印 ASCII）", "Basic Latin (printable ASCII)", 0x20, 0x7E },
        { "拉丁文补充", "Latin-1 Supplement", 0xA0, 0xFF },
        { "拉丁文扩展 A", "Latin Extended-A", 0x100, 0x17F },
        { "希腊文与科普特文", "Greek and Coptic", 0x370, 0x3FF },
        { "西里尔文", "Cyrillic", 0x400, 0x4FF },
        { "希伯来文", "Hebrew", 0x590, 0x5FF },
        { "阿拉伯文", "Arabic", 0x600, 0x6FF },
        { "通用标点", "General Punctuation", 0x2000, 0x206F },
        { "货币符号", "Currency Symbols", 0x20A0, 0x20CF },
        { "箭头", "Arrows", 0x2190, 0x21FF },
        { "数学运算符", "Mathematical Operators", 0x2200, 0x22FF },
        { "制表符号", "Box Drawing", 0x2500, 0x257F },
        { "几何图形", "Geometric Shapes", 0x25A0, 0x25FF },
        { "杂项符号", "Miscellaneous Symbols", 0x2600, 0x26FF },
        { "装饰符号", "Dingbats", 0x2700, 0x27BF },
        { "中日韩符号和标点", "CJK Symbols and Punctuation", 0x3000, 0x303F },
        { "平假名", "Hiragana", 0x3040, 0x309F },
        { "片假名", "Katakana", 0x30A0, 0x30FF },
        { "中日韩统一表意文字", "CJK Unified Ideographs", 0x4E00, 0x9FFF },
        { "韩文音节", "Hangul Syllables", 0xAC00, 0xD7AF },
        { "私用区", "Private Use Area", 0xE000, 0xF8FF },
        { "杂项符号与象形文字", "Miscellaneous Symbols and Pictographs", 0x1F300, 0x1F5FF },
        { "表情符号", "Emoticons", 0x1F600, 0x1F64F },
        { "交通与地图符号", "Transport and Map Symbols", 0x1F680, 0x1F6FF },
        { "补充符号与象形文字", "Supplemental Symbols and Pictographs", 0x1F900, 0x1F9FF },
        { "符号与象形文字扩展 A", "Symbols and Pictographs Extended-A", 0x1FA70, 0x1FAFF },
        { "中日韩统一表意文字扩展 B", "CJK Unified Ideographs Extension B", 0x20000, 0x2A6DF },
        { "自定义范围", "Custom range", 0, 0x10FFFF },
    };
    constexpr int kRangeCount = (int)(sizeof(kRanges) / sizeof(kRanges[0]));

    bool controlCharacter(uint32_t value)
    {
        return value < 0x20 || (value >= 0x7F && value <= 0x9F);
    }

    std::string familyName(const sk_sp<SkTypeface>& face)
    {
        if (!face) return {};
        SkString name;
        face->getFamilyName(&name);
        return name.c_str();
    }

    std::string faceName(const sk_sp<SkTypeface>& face)
    {
        if (!face) return {};
        SkString name;
        if (face->getPostScriptName(&name) && !name.isEmpty()) return name.c_str();
        return familyName(face);
    }

    std::string faceKey(const font_tools::FontMatch& face)
    {
        if (!face.typeface) return {};
        const auto style = face.typeface->fontStyle();
        // Different configured files may share a PostScript name and style
        // while carrying different versions or glyph subsets.
        const std::string source = face.configured ? std::to_string(face.source.size()) + ':' + face.source : std::string();
        return source + ':' + face.name + ':' + std::to_string(style.weight()) + ':' +
            std::to_string(style.width()) + ':' + std::to_string((int)style.slant());
    }

    int browserPageIndex(int displayedPage, int pageCount)
    {
        // Clamp before converting the one-based value: INT_MIN - 1 is UB.
        return std::clamp(displayedPage, 1, std::max(1, pageCount)) - 1;
    }

    struct ComparisonInput
    {
        bool valid = false;
        size_t characterCount = 0;
        std::string uiText;
    };

    ComparisonInput inspectComparisonInput(const std::string& text)
    {
        ComparisonInput input;
        try
        {
            const auto codepoints = font_resolver::decodeUtf8(text);
            input.valid = true;
            input.characterCount = codepoints.size();
            const auto count = std::min(codepoints.size(), kMaxComparisonCharacters);
            for (size_t i = 0; i < count; ++i)
                input.uiText += font_tools::encodeUtf8((uint32_t)codepoints[i]);
        }
        catch (const std::exception&)
        {
            // Never send malformed bytes or a partial malformed sample to the
            // ImGui glyph collector, even if the bad sequence occurs at the end.
            input.uiText = "Invalid UTF-8";
        }
        return input;
    }

    font_tools::FontMatch makeMatch(const sk_sp<SkTypeface>& face,
        const std::string& source, bool configured, const std::string& name = {})
    {
        font_tools::FontMatch match;
        match.name = name.empty() ? faceName(face) : name;
        match.familyName = familyName(face);
        match.source = source;
        match.configured = configured;
        match.typeface = face;
        return match;
    }

    std::string sourceKey(const Context& context, int page, bool includeMappingFonts)
    {
        auto bytes = context.baseDir.u8string();
        std::string key(bytes.begin(), bytes.end());
        key += ':' + std::to_string(page) + ':';
        if (page < 0 || page >= (int)context.config.pages.size()) return key;
        const auto& config = context.config.pages[(size_t)page];
        const auto add = [&](const std::string& value) { key += std::to_string(value.size()) + ':' + value; };
        for (const auto& font : config.fonts) add(font);
        if (includeMappingFonts)
        {
            key += '|';
            for (const auto& mapping : config.character_mappings)
                for (const auto& font : mapping.fonts) add(font);
        }
        return key;
    }

    std::unique_ptr<Texture> upload(const SkBitmap& bitmap)
    {
        if (bitmap.empty() || !bitmap.getPixels()) return {};
        auto texture = std::make_unique<Texture>();
        if (!texture->initWithData(bitmap.width(), bitmap.height(),
                static_cast<unsigned char*>(bitmap.getPixels()), true)) return {};
        return texture;
    }

    void image(Texture* texture, bool fit, float maxHeight = FLT_MAX)
    {
        if (!texture || !texture->texture_id()) return;
        float scale = fit ? std::min(1.0f, std::max(1.0f, ImGui::GetContentRegionAvail().x) / texture->width()) : 1.0f;
        scale = std::min(scale, maxHeight / texture->height());
        ImGui::Image((ImTextureID)(intptr_t)texture->texture_id(), ImVec2(texture->width() * scale, texture->height() * scale));
    }

    bool beginWindow(const Context& context, const char* zh, const char* en, bool* open, float width)
    {
        const auto* viewport = ImGui::GetMainViewport();
        const float unit = ImGui::GetFontSize();
        ImGui::SetNextWindowSize(ImVec2(std::min(viewport->WorkSize.x * .94f, unit * width),
            std::min(viewport->WorkSize.y * .94f, unit * 47)), ImGuiCond_FirstUseEver);
        return ImGui::Begin(tr(context, zh, en), open);
    }

    bool pageSelector(const Context& context, int& page)
    {
        if (context.config.pages.empty())
        {
            page = -1;
            ImGui::TextDisabled("%s", tr(context, "配置中没有页面。", "The configuration has no pages."));
            return false;
        }
        const int previous = page;
        page = std::clamp(page, 0, (int)context.config.pages.size() - 1);
        bool changed = previous != page;
        const std::string label = std::to_string(page + 1);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
        if (ImGui::BeginCombo(tr(context, "配置页面", "Configuration page"), label.c_str()))
        {
            for (size_t i = 0; i < context.config.pages.size(); ++i)
                if (ImGui::Selectable(std::to_string(i + 1).c_str(), page == (int)i))
                {
                    page = (int)i;
                    changed = true;
                }
            ImGui::EndCombo();
        }
        return changed;
    }

    struct BrowserCell
    {
        uint32_t codepoint = 0;
        bool missing = false;
        bool configured = false;
        bool control = false;
        std::string fontName;
        std::string source;
        font_tools::RenderedPreview preview;
    };

    struct BrowserResult
    {
        std::string key;
        std::vector<BrowserCell> cells;
        std::vector<std::string> errors;
    };

    BrowserResult renderBrowser(const GenerateConfig& config, int page,
        const std::filesystem::path& base, uint32_t first, uint32_t last,
        bool systemFallback, const std::string& key)
    {
        BrowserResult result;
        result.key = key;
        try
        {
            font_resolver::Resolver resolver(base);
            const auto fonts = page >= 0 && page < (int)config.pages.size() ?
                resolver.configuredFonts(config.pages[(size_t)page].fonts) : std::vector<font_resolver::Face>{};
            font_tools::Options options;
            options.fontSize = 32;
            for (uint32_t cp = first; cp <= last; ++cp)
            {
                if (!isUnicodeScalar(cp)) continue;
                BrowserCell cell;
                cell.codepoint = cp;
                cell.control = controlCharacter(cp);
                if (!cell.control)
                {
                    font_resolver::Face face;
                    if (systemFallback) face = resolver.resolve((char32_t)cp, fonts);
                    else
                        for (const auto& candidate : fonts)
                            if (candidate.typeface && candidate.typeface->unicharToGlyph((SkUnichar)cp))
                            {
                                face = candidate;
                                break;
                            }
                    cell.missing = !face.typeface;
                    cell.configured = face.configured;
                    cell.fontName = face.name;
                    cell.source = face.source;
                    if (face.typeface)
                        cell.preview = font_tools::renderFont(makeMatch(face.typeface, face.source, face.configured, face.name),
                            font_tools::encodeUtf8(cp), options);
                }
                result.cells.push_back(std::move(cell));
            }
            result.errors = resolver.errors();
        }
        catch (const std::exception& error) { result.errors.push_back(error.what()); }
        catch (...) { result.errors.push_back("Unicode preview failed"); }
        return result;
    }

    struct CatalogResult
    {
        std::string key;
        std::vector<font_tools::FontMatch> fonts;
        std::vector<std::string> errors;
    };

    CatalogResult loadCatalog(const GenerateConfig& config, int page,
        const std::filesystem::path& base, bool bold, bool italic, const std::string& key)
    {
        CatalogResult result;
        result.key = key;
        try
        {
            font_resolver::Resolver resolver(base, bold, italic);
            std::vector<std::string> sources;
            if (page >= 0 && page < (int)config.pages.size())
            {
                const auto& value = config.pages[(size_t)page];
                sources = value.fonts;
                for (const auto& mapping : value.character_mappings)
                    sources.insert(sources.end(), mapping.fonts.begin(), mapping.fonts.end());
            }
            std::unordered_set<std::string> seen;
            const auto add = [&](font_tools::FontMatch match) {
                if (match.typeface && seen.insert(faceKey(match)).second) result.fonts.push_back(std::move(match));
            };
            for (const auto& face : resolver.configuredFonts(sources))
                add(makeMatch(face.typeface, face.source, true, face.name));
            result.errors = resolver.errors();
            const auto configuredCount = result.fonts.size();
            seen.clear();
            const auto manager = SkFontMgr::RefDefault();
            if (manager)
            {
                for (int family = 0; family < manager->countFamilies(); ++family)
                {
                    const auto styles = manager->createStyleSet(family);
                    if (!styles) continue;
                    for (int style = 0; style < styles->count(); ++style)
                        add(makeMatch(styles->createTypeface(style), "system", false));
                }
            }
            else result.errors.push_back("System font manager unavailable");
            std::stable_sort(result.fonts.begin() + (std::ptrdiff_t)configuredCount, result.fonts.end(),
                [](const auto& left, const auto& right) { return left.name < right.name; });
        }
        catch (const std::exception& error) { result.errors.push_back(error.what()); }
        catch (...) { result.errors.push_back("Font catalog could not be loaded"); }
        return result;
    }

    struct ComparisonRow
    {
        font_tools::FontMatch font;
        font_tools::RenderedPreview preview;
        std::vector<uint32_t> missing;
    };

    struct ComparisonResult
    {
        std::string text;
        font_tools::Options options;
        std::vector<ComparisonRow> rows;
        std::string error;
    };

    ComparisonResult renderComparison(const std::vector<font_tools::FontMatch>& fonts,
        const std::string& text, const font_tools::Options& options)
    {
        ComparisonResult result;
        result.text = text;
        result.options = options;
        try
        {
            const auto codepoints = font_resolver::decodeUtf8(text);
            for (const auto& font : fonts)
            {
                ComparisonRow row;
                row.font = font;
                row.preview = font_tools::renderFont(font, text, options);
                std::unordered_set<uint32_t> seen;
                // The bitmap and its glyph log may stop at the preview bounds.
                // Coverage must inspect the entire sample using this exact face.
                for (const auto cp : codepoints)
                    if (cp != U'\r' && cp != U'\n' &&
                        (!font.typeface || font.typeface->unicharToGlyph((SkUnichar)cp) == 0) &&
                        seen.insert((uint32_t)cp).second)
                        row.missing.push_back((uint32_t)cp);
                result.rows.push_back(std::move(row));
            }
        }
        catch (const std::exception& error) { result.error = error.what(); }
        catch (...) { result.error = "Font comparison failed"; }
        return result;
    }

    bool matchesFilter(const font_tools::FontMatch& face, const std::string& query)
    {
        if (query.empty()) return true;
        auto lowercase = [](std::string text) {
            for (char& c : text)
                if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
            return text;
        };
        return lowercase(face.name + '\n' + face.familyName + '\n' + face.source).find(lowercase(query)) != std::string::npos;
    }
}

struct Windows::State
{
    int browserConfigPage = -1;
    int rangeIndex = 0;
    uint32_t rangeFirst = 0x20;
    uint32_t rangeLast = 0x7E;
    int rangePage = 0;
    std::string customFirst = "U+0020";
    std::string customLast = "U+007E";
    std::string jump = "U+0041";
    std::string rangeError;
    uint32_t selectedCodepoint = 0x41;
    bool systemFallback = true;
    uint64_t browserRevision = 0;
    bool browserBusy = false;
    async::task<BrowserResult> browserTask;
    BrowserResult browser;
    std::vector<std::unique_ptr<Texture>> browserTextures;

    int comparisonConfigPage = -1;
    bool comparisonInitialized = false;
    std::string comparisonText = "Hello, FNT Creator!\nABC 0123456789 中文 😊";
    font_tools::Options options;
    bool catalogBusy = false;
    bool catalogRefresh = true;
    async::task<CatalogResult> catalogTask;
    CatalogResult catalog;
    std::set<size_t> selectedFonts;
    std::string filter;
    bool comparisonBusy = false;
    bool comparisonDirty = true;
    async::task<ComparisonResult> comparisonTask;
    ComparisonResult comparison;
    std::vector<std::unique_ptr<Texture>> comparisonTextures;
};

Windows::Windows() : m_state(std::make_unique<State>()) {}

Windows::~Windows()
{
    clear();
}

void Windows::clear()
{
    if (!m_state) return;
    if (m_state->browserBusy && m_state->browserTask.valid()) m_state->browserTask.wait();
    if (m_state->catalogBusy && m_state->catalogTask.valid()) m_state->catalogTask.wait();
    if (m_state->comparisonBusy && m_state->comparisonTask.valid()) m_state->comparisonTask.wait();
    m_state.reset();
}

void Windows::draw(const Context& context, bool& unicodeOpen, bool& comparisonOpen,
    std::vector<Action>& actions)
{
    if (!m_state)
    {
        if (!unicodeOpen && !comparisonOpen) return;
        m_state = std::make_unique<State>();
    }
    auto& state = *m_state;
    // Texture mutations happen before any Image commands are queued this frame.
    if (!unicodeOpen) state.browserTextures.clear();
    if (!comparisonOpen) state.comparisonTextures.clear();
    if (state.browserBusy && state.browserTask.ready())
    {
        state.browser = state.browserTask.get();
        state.browserBusy = false;
        state.browserTextures.clear();
        state.browserTextures.resize(state.browser.cells.size());
    }
    if (state.catalogBusy && state.catalogTask.ready())
    {
        std::unordered_set<std::string> selected;
        for (const auto index : state.selectedFonts)
            if (index < state.catalog.fonts.size())
            {
                const auto& face = state.catalog.fonts[index];
                selected.insert((face.configured ? "configured:" : "system:") + faceKey(face));
            }
        state.catalog = state.catalogTask.get();
        state.catalogBusy = false;
        state.selectedFonts.clear();
        for (size_t i = 0; i < state.catalog.fonts.size(); ++i)
        {
            const auto& face = state.catalog.fonts[i];
            if (selected.count((face.configured ? "configured:" : "system:") + faceKey(face)))
                state.selectedFonts.insert(i);
        }
        state.comparisonDirty = true;
    }
    if (state.comparisonBusy && state.comparisonTask.ready())
    {
        state.comparison = state.comparisonTask.get();
        state.comparisonBusy = false;
        state.comparisonTextures.clear();
        state.comparisonTextures.resize(state.comparison.rows.size());
    }
    const float unit = ImGui::GetFontSize();
    if (unicodeOpen)
    {
        const bool visible = beginWindow(context, "Unicode 字符浏览器###unicode_browser",
            "Unicode character browser###unicode_browser", &unicodeOpen, 64);
        if (visible)
        {
            if (state.browserConfigPage < 0) state.browserConfigPage = context.currentPage;
            pageSelector(context, state.browserConfigPage);
            ImGui::SameLine();
            ImGui::Checkbox(tr(context, "使用系统字体回退", "Use system fallback"), &state.systemFallback);
            ImGui::TextWrapped("%s", tr(context,
                "预览原字符，使用所选页字体；不应用字符映射。每格提示显示实际字体。关闭系统回退可检查配置字体的真实覆盖。",
                "Preview original characters with the selected page's fonts, without character mappings. Hover a cell for its actual font. Disable system fallback to inspect configured coverage."));
            ImGui::SetNextItemWidth(unit * 27);
            const auto& currentRange = kRanges[state.rangeIndex];
            if (ImGui::BeginCombo(tr(context, "Unicode 范围", "Unicode range"), tr(context, currentRange.zh, currentRange.en)))
            {
                for (int i = 0; i < kRangeCount; ++i)
                    if (ImGui::Selectable(tr(context, kRanges[i].zh, kRanges[i].en), state.rangeIndex == i))
                    {
                        state.rangeIndex = i;
                        state.rangePage = 0;
                        state.rangeError.clear();
                        if (i != kRangeCount - 1)
                        {
                            state.rangeFirst = kRanges[i].first;
                            state.rangeLast = kRanges[i].last;
                            state.customFirst = font_tools::unicodeLabel(state.rangeFirst);
                            state.customLast = font_tools::unicodeLabel(state.rangeLast);
                        }
                    }
                ImGui::EndCombo();
            }
            if (state.rangeIndex == kRangeCount - 1)
            {
                ImGui::SetNextItemWidth(unit * 11);
                ImGui::InputText(tr(context, "起点", "First"), &state.customFirst);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(unit * 11);
                ImGui::InputText(tr(context, "终点", "Last"), &state.customLast);
                ImGui::SameLine();
                if (ImGui::Button(tr(context, "应用范围", "Apply range")))
                {
                    uint32_t first = 0;
                    uint32_t last = 0;
                    if (font_tools::parseUnicode(state.customFirst, first) &&
                        font_tools::parseUnicode(state.customLast, last) && first <= last)
                    {
                        state.rangeFirst = first;
                        state.rangeLast = last;
                        state.rangePage = 0;
                        state.rangeError.clear();
                    }
                    else state.rangeError = tr(context, "范围两端须为有效码点，起点不能大于终点。",
                        "Both endpoints must be valid scalars, with first no greater than last.");
                }
            }
            ImGui::SetNextItemWidth(unit * 13);
            const bool jumpEnter = ImGui::InputText(tr(context, "跳转编码", "Go to code point"), &state.jump, ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::SameLine();
            if (ImGui::Button(tr(context, "跳转", "Go")) || jumpEnter)
            {
                uint32_t cp = 0;
                if (font_tools::parseUnicode(state.jump, cp))
                {
                    state.selectedCodepoint = cp;
                    state.rangeError.clear();
                    if (cp < state.rangeFirst || cp > state.rangeLast)
                    {
                        int range = kRangeCount - 1;
                        for (int i = 0; i < kRangeCount - 1; ++i)
                            if (cp >= kRanges[i].first && cp <= kRanges[i].last) { range = i; break; }
                        state.rangeIndex = range;
                        if (range == kRangeCount - 1)
                        {
                            state.rangeFirst = cp / kBrowserPageSize * kBrowserPageSize;
                            state.rangeLast = std::min(0x10FFFFu, state.rangeFirst + kBrowserPageSize - 1);
                        }
                        else
                        {
                            state.rangeFirst = kRanges[range].first;
                            state.rangeLast = kRanges[range].last;
                        }
                        state.customFirst = font_tools::unicodeLabel(state.rangeFirst);
                        state.customLast = font_tools::unicodeLabel(state.rangeLast);
                    }
                    state.rangePage = (int)((cp - state.rangeFirst) / kBrowserPageSize);
                }
                else state.rangeError = tr(context, "请输入有效编码，例如 U+1F60A；代理项不是独立字符。",
                    "Enter a valid scalar such as U+1F60A; surrogate code units are not characters.");
            }
            const int pageCount = (int)((state.rangeLast - state.rangeFirst) / kBrowserPageSize + 1);
            state.rangePage = std::clamp(state.rangePage, 0, pageCount - 1);
            ImGui::BeginDisabled(state.rangePage == 0);
            if (ImGui::Button(tr(context, "上一页", "Previous"))) --state.rangePage;
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(state.rangePage + 1 >= pageCount);
            if (ImGui::Button(tr(context, "下一页", "Next"))) ++state.rangePage;
            ImGui::EndDisabled();
            ImGui::SameLine();
            int displayedPage = state.rangePage + 1;
            ImGui::SetNextItemWidth(unit * 6);
            if (ImGui::InputInt(tr(context, "页", "Page"), &displayedPage, 0, 0))
                state.rangePage = browserPageIndex(displayedPage, pageCount);
            ImGui::SameLine();
            ImGui::Text("/ %d", pageCount);
            ImGui::SameLine();
            if (ImGui::Button(tr(context, "刷新", "Refresh"))) ++state.browserRevision;
            if (!state.rangeError.empty())
                ImGui::TextColored(ImVec4(1, .5f, .4f, 1), "%s", state.rangeError.c_str());
            const uint32_t first = state.rangeFirst + (uint32_t)state.rangePage * kBrowserPageSize;
            const uint32_t last = std::min(state.rangeLast, first + kBrowserPageSize - 1);
            const std::string key = sourceKey(context, state.browserConfigPage, false) +
                ':' + std::to_string(first) + ':' + std::to_string(last) + ':' +
                std::to_string(state.systemFallback) + ':' + std::to_string(state.browserRevision);
            if (!state.browserBusy && state.browser.key != key)
            {
                const auto config = context.config;
                const auto base = context.baseDir;
                const int page = state.browserConfigPage;
                const bool fallback = state.systemFallback;
                state.browserBusy = true;
                state.browserTask = async::spawn([config, page, base, first, last, fallback, key] {
                    return renderBrowser(config, page, base, first, last, fallback, key);
                });
            }
            ImGui::Text("%s - %s", font_tools::unicodeLabel(first).c_str(), font_tools::unicodeLabel(last).c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("%s", tr(context, "代理项已跳过；空白和控制符不等于缺字。",
                "Surrogates are skipped; blank/control characters are not missing glyphs."));
            const float gridHeight = std::max(unit * 8, ImGui::GetContentRegionAvail().y - unit * 9);
            ImGui::BeginChild("##unicode_grid", ImVec2(0, gridHeight), true);
            if (state.browserBusy || state.browser.key != key)
                ImGui::TextUnformatted(tr(context, "正在渲染当前页…", "Rendering this page..."));
            else
            {
                if (!state.browser.errors.empty() && ImGui::CollapsingHeader(tr(context, "字体加载提示", "Font loading diagnostics")))
                    for (const auto& error : state.browser.errors)
                    {
                        ensure(context, error);
                        ImGui::TextWrapped("%s", error.c_str());
                    }
                if (state.browser.cells.empty())
                    ImGui::TextWrapped("%s", tr(context, "此页没有有效 Unicode 标量。", "There are no Unicode scalars on this page."));
                if (state.browserTextures.size() != state.browser.cells.size())
                    state.browserTextures.resize(state.browser.cells.size());
                const int columns = std::clamp((int)(ImGui::GetContentRegionAvail().x / (unit * 7.2f)), 3, 12);
                const float cellHeight = unit * 5.2f;
                if (ImGui::BeginTable("##unicode_cells", columns, ImGuiTableFlags_SizingStretchSame))
                {
                    ImGuiListClipper clipper;
                    clipper.Begin((int)((state.browser.cells.size() + (size_t)columns - 1) / (size_t)columns),
                        cellHeight + ImGui::GetStyle().CellPadding.y * 2);
                    while (clipper.Step())
                    {
                        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
                        {
                            ImGui::TableNextRow();
                            for (int column = 0; column < columns; ++column)
                            {
                                const size_t index = (size_t)(row * columns + column);
                                if (index >= state.browser.cells.size()) break;
                                ImGui::TableNextColumn();
                                auto& cell = state.browser.cells[index];
                                ImGui::PushID((int)cell.codepoint);
                                const float cellWidth = ImGui::GetContentRegionAvail().x;
                                const auto position = ImGui::GetCursorScreenPos();
                                if (ImGui::InvisibleButton("##character", ImVec2(cellWidth, cellHeight)))
                                    state.selectedCodepoint = cell.codepoint;
                                const bool hovered = ImGui::IsItemHovered();
                                auto* drawList = ImGui::GetWindowDrawList();
                                drawList->AddRectFilled(position, ImVec2(position.x + cellWidth, position.y + cellHeight),
                                    ImGui::GetColorU32(state.selectedCodepoint == cell.codepoint ? ImGuiCol_Header :
                                        hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg), 3);
                                if (!state.browserTextures[index] && !cell.preview.bitmap.empty())
                                    state.browserTextures[index] = upload(cell.preview.bitmap);
                                auto* texture = state.browserTextures[index].get();
                                if (texture)
                                {
                                    const float scale = std::min(1.0f, std::min((cellWidth - unit * .5f) / texture->width(),
                                        (cellHeight - unit * 2) / texture->height()));
                                    const ImVec2 origin(position.x + (cellWidth - texture->width() * scale) * .5f,
                                        position.y + unit * .2f);
                                    drawList->AddImage((ImTextureID)(intptr_t)texture->texture_id(), origin,
                                        ImVec2(origin.x + texture->width() * scale, origin.y + texture->height() * scale));
                                }
                                else
                                {
                                    const char* label = cell.control ? tr(context, "控制符", "Control") :
                                        cell.missing ? tr(context, "缺字", "Missing") : tr(context, "空白", "Blank");
                                    drawList->AddText(ImVec2(position.x + unit * .35f, position.y + unit),
                                        ImGui::GetColorU32(cell.missing ? ImGuiCol_PlotHistogram : ImGuiCol_TextDisabled), label);
                                }
                                const auto code = font_tools::unicodeLabel(cell.codepoint);
                                drawList->AddText(ImVec2(position.x + unit * .3f, position.y + cellHeight - unit * 1.5f),
                                    ImGui::GetColorU32(ImGuiCol_Text), code.c_str());
                                if (hovered)
                                {
                                    ImGui::BeginTooltip();
                                    ImGui::Text("%s  %s", code.c_str(), jsonEscape(cell.codepoint).c_str());
                                    if (cell.control) ImGui::TextUnformatted(tr(context, "控制字符，无可见字形。", "Control character; no visible glyph."));
                                    else if (cell.missing) ImGui::TextUnformatted(tr(context, "当前预览模式找不到字形。", "No glyph in the current preview mode."));
                                    else
                                    {
                                        ensure(context, cell.fontName);
                                        ensure(context, cell.source);
                                        ImGui::TextUnformatted(cell.fontName.c_str());
                                        ImGui::Text("%s: %s", tr(context, cell.configured ? "配置字体" : "系统回退",
                                            cell.configured ? "Configured font" : "System fallback"), cell.source.c_str());
                                    }
                                    ImGui::EndTooltip();
                                }
                                ImGui::PopID();
                            }
                        }
                    }
                    ImGui::EndTable();
                }
            }
            ImGui::EndChild();
            const uint32_t selected = state.selectedCodepoint;
            ImGui::Text("%s: %s  %s", tr(context, "已选字符", "Selected"),
                font_tools::unicodeLabel(selected).c_str(), jsonEscape(selected).c_str());
            ImGui::BeginDisabled(selected == 0);
            if (ImGui::Button(tr(context, "复制字符", "Copy character")))
                ImGui::SetClipboardText(font_tools::encodeUtf8(selected).c_str());
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button(tr(context, "复制 Unicode", "Copy Unicode")))
                ImGui::SetClipboardText(font_tools::unicodeLabel(selected).c_str());
            ImGui::SameLine();
            if (ImGui::Button(tr(context, "复制 JSON 转义", "Copy JSON escape")))
                ImGui::SetClipboardText(jsonEscape(selected).c_str());
            const bool canAdd = state.browserConfigPage >= 0 && selected != 0 && selected != '\r' && selected != '\n';
            ImGui::BeginDisabled(!canAdd);
            if (ImGui::Button(tr(context, "添加到所选配置页", "Add to selected page")))
                actions.push_back({ Action::Kind::AddCharacter, state.browserConfigPage, selected });
            ImGui::SameLine();
            if (ImGui::Button(tr(context, "添加 / 编辑字符映射", "Add / edit mapping")))
                actions.push_back({ Action::Kind::EditMapping, state.browserConfigPage, selected });
            ImGui::EndDisabled();
            if (!canAdd)
                ImGui::TextDisabled("%s", tr(context, "选择有效配置页；NUL 和换行不能作为图集字符。",
                    "Choose a page; NUL and line breaks cannot be atlas characters."));
        }
        ImGui::End();
    }
    if (comparisonOpen)
    {
        const bool visible = beginWindow(context, "多字体对比###font_comparison",
            "Compare fonts###font_comparison", &comparisonOpen, 74);
        if (visible)
        {
            if (!state.comparisonInitialized)
            {
                state.comparisonConfigPage = context.currentPage;
                state.options.fontSize = (float)std::clamp(context.config.text_style.font_size, 8, 96);
                state.options.bold = context.config.text_style.is_bold;
                state.options.italic = context.config.text_style.is_italic;
                state.comparisonInitialized = true;
            }
            state.comparisonDirty |= pageSelector(context, state.comparisonConfigPage);
            ImGui::TextUnformatted(tr(context, "对比文字", "Comparison text"));
            state.comparisonDirty |= ImGui::InputTextMultiline("##comparison_text", &state.comparisonText, ImVec2(-FLT_MIN, unit * 4));
            const auto input = inspectComparisonInput(state.comparisonText);
            // Input collection happens after editing and is bounded even for a
            // huge paste that will subsequently fail the sample length check.
            ensure(context, input.uiText);
            state.comparisonDirty |= ImGui::SliderFloat(tr(context, "字号", "Font size"), &state.options.fontSize, 8, 96, "%.0f px");
            state.comparisonDirty |= ImGui::Checkbox(tr(context, "粗体", "Bold"), &state.options.bold);
            ImGui::SameLine();
            state.comparisonDirty |= ImGui::Checkbox(tr(context, "斜体", "Italic"), &state.options.italic);
            ImGui::SameLine();
            state.comparisonDirty |= ImGui::Checkbox(tr(context, "下划线", "Underline"), &state.options.underline);
            ImGui::SameLine();
            state.comparisonDirty |= ImGui::Checkbox(tr(context, "删除线", "Strikethrough"), &state.options.strikeThrough);
            ImGui::TextWrapped("%s", tr(context,
                "每个样本只使用勾选的字体面，不应用映射或字体回退。缺字显示红框并列出编码；粗斜选项在字体面需要时合成，不替换所选字体面。",
                "Each sample uses only its selected face, without mappings or fallback. Missing glyphs appear as red boxes and listed code points. Bold/italic are synthesized when needed; the face stays fixed."));
            // The selected faces stay fixed while preview styling changes.
            // In particular, toggling bold must not replace a configured family
            // face and silently drop its selection from the comparison.
            const std::string catalogKey = sourceKey(context, state.comparisonConfigPage, true);
            if (!state.catalogBusy && (state.catalogRefresh || state.catalog.key != catalogKey))
            {
                const auto config = context.config;
                const auto base = context.baseDir;
                const int page = state.comparisonConfigPage;
                state.catalogRefresh = false;
                state.catalogBusy = true;
                state.comparisonDirty = true;
                state.catalogTask = async::spawn([config, page, base, catalogKey] {
                    return loadCatalog(config, page, base, false, false, catalogKey);
                });
            }
            ImGui::SetNextItemWidth(unit * 23);
            ImGui::InputText(tr(context, "筛选字体", "Filter fonts"), &state.filter);
            ensure(context, inspectComparisonInput(state.filter).uiText);
            ImGui::SameLine();
            ImGui::BeginDisabled(state.catalogBusy);
            if (ImGui::Button(tr(context, "刷新字体列表", "Refresh font list"))) state.catalogRefresh = true;
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::Text("%s: %zu / %zu", tr(context, "已选", "Selected"), state.selectedFonts.size(), kMaxComparisonFonts);
            if (state.catalogBusy) ImGui::TextUnformatted(tr(context, "正在读取字体列表…", "Loading font catalog..."));
            else if (ImGui::CollapsingHeader(tr(context, "选择要对比的字体", "Select fonts to compare"), ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::BeginChild("##comparison_catalog", ImVec2(0, unit * 10), true);
                for (int group = 0; group < 2; ++group)
                {
                    if (group) ImGui::Separator();
                    ImGui::TextUnformatted(tr(context, group ? "系统字体" : "配置字体（含映射专用字体）",
                        group ? "System fonts" : "Configured fonts (including mapping overrides)"));
                    std::vector<size_t> matches;
                    for (size_t i = 0; i < state.catalog.fonts.size(); ++i)
                    {
                        const auto& face = state.catalog.fonts[i];
                        if (face.configured == (group == 0) && matchesFilter(face, state.filter)) matches.push_back(i);
                    }
                    if (matches.empty()) ImGui::TextDisabled("%s", tr(context, "没有匹配项。", "No matching fonts."));
                    ImGuiListClipper clipper;
                    clipper.Begin((int)matches.size(), ImGui::GetFrameHeightWithSpacing());
                    while (clipper.Step())
                        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
                        {
                            const size_t index = matches[(size_t)row];
                            const auto& face = state.catalog.fonts[index];
                            ImGui::PushID((int)index);
                            bool selected = state.selectedFonts.count(index) != 0;
                            ImGui::BeginDisabled(!selected && state.selectedFonts.size() >= kMaxComparisonFonts);
                            if (ImGui::Checkbox("##select_font", &selected))
                            {
                                if (selected) state.selectedFonts.insert(index);
                                else state.selectedFonts.erase(index);
                                state.comparisonDirty = true;
                            }
                            ImGui::EndDisabled();
                            ImGui::SameLine();
                            ensure(context, face.name);
                            ImGui::TextUnformatted(face.name.c_str());
                            if (ImGui::IsItemHovered())
                            {
                                ensure(context, face.source);
                                ImGui::SetTooltip("%s", face.source.c_str());
                            }
                            ImGui::SameLine();
                            if (ImGui::SmallButton(tr(context, "复制名称", "Copy name")))
                                ImGui::SetClipboardText((face.familyName.empty() ? face.name : face.familyName).c_str());
                            ImGui::PopID();
                        }
                }
                ImGui::EndChild();
            }
            if (!state.catalog.errors.empty() && ImGui::CollapsingHeader(tr(context, "字体加载提示", "Font loading diagnostics")))
                for (const auto& error : state.catalog.errors)
                {
                    ensure(context, error);
                    ImGui::TextWrapped("%s", error.c_str());
                }
            std::string textError;
            if (!input.valid) textError = tr(context, "文字包含无效 UTF-8。", "The text contains invalid UTF-8.");
            else if (input.characterCount == 0) textError = tr(context, "请输入对比文字。", "Enter sample text.");
            else if (input.characterCount > kMaxComparisonCharacters)
                textError = tr(context, "对比样本最多 512 个字符，请缩短文本。", "Comparison samples are limited to 512 characters; shorten the text.");
            if (!textError.empty()) ImGui::TextColored(ImVec4(1, .5f, .4f, 1), "%s", textError.c_str());
            ImGui::BeginDisabled(state.selectedFonts.empty() || state.comparisonBusy || state.catalogBusy || !textError.empty());
            const bool render = ImGui::Button(tr(context, "渲染对比 / 刷新", "Render comparison / refresh"));
            ImGui::EndDisabled();
            if (render)
            {
                std::vector<font_tools::FontMatch> fonts;
                for (const auto index : state.selectedFonts)
                    if (index < state.catalog.fonts.size()) fonts.push_back(state.catalog.fonts[index]);
                const auto text = state.comparisonText;
                const auto options = state.options;
                state.comparisonBusy = true;
                state.comparisonDirty = false;
                state.comparisonTask = async::spawn([fonts, text, options] { return renderComparison(fonts, text, options); });
            }
            ImGui::SameLine();
            if (state.comparisonBusy) ImGui::TextUnformatted(tr(context, "正在渲染…", "Rendering..."));
            else if (state.comparisonDirty) ImGui::TextDisabled("%s", tr(context, "参数已变更，请刷新结果。", "Settings changed; refresh the results."));
            if (!state.comparison.error.empty())
            {
                ensure(context, state.comparison.error);
                ImGui::TextWrapped("%s", state.comparison.error.c_str());
            }
            if (!state.comparison.rows.empty())
            {
                ImGui::Separator();
                ImGui::Text("%s: %.0f px%s%s%s%s", tr(context, "结果样式", "Result style"), state.comparison.options.fontSize,
                    state.comparison.options.bold ? tr(context, " / 粗体", " / bold") : "",
                    state.comparison.options.italic ? tr(context, " / 斜体", " / italic") : "",
                    state.comparison.options.underline ? tr(context, " / 下划线", " / underline") : "",
                    state.comparison.options.strikeThrough ? tr(context, " / 删除线", " / strikethrough") : "");
                if (ImGui::CollapsingHeader(tr(context, "结果中的输入文本", "Input text for these results")))
                {
                    ensure(context, inspectComparisonInput(state.comparison.text).uiText);
                    ImGui::InputTextMultiline("##compared_text", &state.comparison.text, ImVec2(-FLT_MIN, unit * 3), ImGuiInputTextFlags_ReadOnly);
                }
            }
            ImGui::BeginChild("##comparison_results", ImVec2(0, 0), false);
            const int columns = ImGui::GetContentRegionAvail().x > unit * 52 ? 2 : 1;
            if (ImGui::BeginTable("##comparison_cards", columns, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInnerV))
            {
                if (state.comparisonTextures.size() != state.comparison.rows.size())
                    state.comparisonTextures.resize(state.comparison.rows.size());
                for (size_t i = 0; i < state.comparison.rows.size(); ++i)
                {
                    auto& row = state.comparison.rows[i];
                    ImGui::TableNextColumn();
                    ImGui::PushID((int)i);
                    ensure(context, row.font.name);
                    ensure(context, row.font.source);
                    ImGui::TextUnformatted(row.font.name.c_str());
                    ImGui::SameLine();
                    if (ImGui::SmallButton(tr(context, "复制名称", "Copy name")))
                        ImGui::SetClipboardText((row.font.familyName.empty() ? row.font.name : row.font.familyName).c_str());
                    ImGui::TextDisabled("%s", row.font.source.c_str());
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", row.font.source.c_str());
                    if (row.missing.empty()) ImGui::TextDisabled("%s", tr(context, "样本内没有缺字", "No missing glyphs in this sample"));
                    else
                    {
                        std::string missing;
                        for (const auto cp : row.missing)
                        {
                            if (!missing.empty()) missing += ' ';
                            missing += font_tools::unicodeLabel(cp);
                        }
                        ImGui::TextColored(ImVec4(1, .5f, .4f, 1), "%s: %zu", tr(context, "缺少字形", "Missing glyphs"), row.missing.size());
                        ImGui::TextWrapped("%s", missing.c_str());
                    }
                    if (!row.preview.error.empty())
                    {
                        ensure(context, row.preview.error);
                        ImGui::TextWrapped("%s", row.preview.error.c_str());
                    }
                    if (!state.comparisonTextures[i] && !row.preview.bitmap.empty())
                        state.comparisonTextures[i] = upload(row.preview.bitmap);
                    const float height = row.preview.bitmap.empty() ? unit * 3 :
                        std::clamp((float)row.preview.bitmap.height() + unit, unit * 4, unit * 12);
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(.075f, .09f, .12f, 1));
                    ImGui::BeginChild("##comparison_image", ImVec2(0, height), true, ImGuiWindowFlags_HorizontalScrollbar);
                    image(state.comparisonTextures[i].get(), false);
                    ImGui::EndChild();
                    ImGui::PopStyleColor();
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::EndChild();
        }
        ImGui::End();
    }
}
}

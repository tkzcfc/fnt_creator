#include "FontResolver.h"
#include "Utils.h"

#include <include/core/SkData.h>
#include <include/core/SkString.h>
#include <cctype>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>

namespace font_resolver
{
    namespace
    {
        namespace fs = std::filesystem;
        fs::path pathFromUtf8(const std::string& text)
        {
            return fs::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size()));
        }
        std::string pathToUtf8(const fs::path& path)
        {
            const auto text = path.u8string();
            return { reinterpret_cast<const char*>(text.data()), text.size() };
        }
        std::string lower(std::string text)
        {
            std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return text;
        }
        bool isFontFile(const fs::path& path)
        {
            const auto extension = lower(pathToUtf8(path.extension()));
            return extension == ".ttf" || extension == ".otf" || extension == ".ttc" || extension == ".otc";
        }
        bool pathLike(const std::string& source)
        {
            return source.find_first_of("/\\*?") != std::string::npos || isFontFile(pathFromUtf8(source));
        }
        bool wildcardMatch(const std::string& pattern, const std::string& text)
        {
            size_t p = 0, t = 0, star = std::string::npos, retry = 0;
            while (t < text.size())
            {
                if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == text[t])) { ++p; ++t; }
                else if (p < pattern.size() && pattern[p] == '*') { star = p++; retry = t; }
                else if (star != std::string::npos) { p = star + 1; t = ++retry; }
                else return false;
            }
            while (p < pattern.size() && pattern[p] == '*') ++p;
            return p == pattern.size();
        }
        fs::path resolvePath(const fs::path& path, const fs::path& baseDir)
        {
            if (path.is_absolute()) return path.lexically_normal();
            std::error_code ec;
            const auto primary = baseDir / path;
            if (fs::exists(primary, ec)) return fs::absolute(primary).lexically_normal();
            ec.clear();
            if (fs::exists(path, ec)) return fs::absolute(path).lexically_normal();
            return fs::absolute(primary).lexically_normal();
        }
        void addError(std::vector<std::string>& errors, const std::string& text)
        {
            if (std::find(errors.begin(), errors.end(), text) == errors.end()) errors.push_back(text);
        }
        Face faceInfo(sk_sp<SkTypeface> face, const std::string& source, bool configured)
        {
            if (!face) return {};
            SkString family;
            face->getFamilyName(&family);
            return { std::move(face), family.c_str(), source, configured };
        }
    }

    std::vector<char32_t> decodeUtf8(const std::string& text)
    {
        std::vector<char32_t> result;
        for (size_t pos = 0; pos < text.size();)
        {
            const auto first = static_cast<unsigned char>(text[pos]);
            size_t size;
            char32_t cp, minimum;
            if (first < 0x80) { size = 1; cp = first; minimum = 0; }
            else if (first >= 0xC2 && first <= 0xDF) { size = 2; cp = first & 0x1F; minimum = 0x80; }
            else if (first >= 0xE0 && first <= 0xEF) { size = 3; cp = first & 0x0F; minimum = 0x800; }
            else if (first >= 0xF0 && first <= 0xF4) { size = 4; cp = first & 0x07; minimum = 0x10000; }
            else throw std::invalid_argument("Invalid UTF-8 at byte " + std::to_string(pos + 1));
            if (size > text.size() - pos) throw std::invalid_argument("Incomplete UTF-8 at byte " + std::to_string(pos + 1));
            for (size_t i = 1; i < size; ++i)
            {
                const auto next = static_cast<unsigned char>(text[pos + i]);
                if ((next & 0xC0) != 0x80) throw std::invalid_argument("Invalid UTF-8 at byte " + std::to_string(pos + i + 1));
                cp = (cp << 6) | (next & 0x3F);
            }
            if (cp < minimum || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
                throw std::invalid_argument("Invalid Unicode scalar at byte " + std::to_string(pos + 1));
            result.push_back(cp);
            pos += size;
        }
        return result;
    }

    std::string encodeUtf8(char32_t cp)
    {
        if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) throw std::invalid_argument("Invalid Unicode scalar");
        std::string result;
        if (cp <= 0x7F) result += static_cast<char>(cp);
        else if (cp <= 0x7FF)
        {
            result += static_cast<char>(0xC0 | (cp >> 6)); result += static_cast<char>(0x80 | (cp & 0x3F));
        }
        else if (cp <= 0xFFFF)
        {
            result += static_cast<char>(0xE0 | (cp >> 12)); result += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); result += static_cast<char>(0x80 | (cp & 0x3F));
        }
        else
        {
            result += static_cast<char>(0xF0 | (cp >> 18)); result += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            result += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); result += static_cast<char>(0x80 | (cp & 0x3F));
        }
        return result;
    }

    const CharacterMapping* mappingFor(const PageConfig& page, char32_t codepoint)
    {
        const auto source = encodeUtf8(codepoint);
        for (const auto& mapping : page.character_mappings)
            if (mapping.character == source) return &mapping;
        return nullptr;
    }

    std::string renderTextFor(const PageConfig& page, char32_t codepoint)
    {
        const auto* mapping = mappingFor(page, codepoint);
        return mapping && !mapping->text.empty() ? mapping->text : encodeUtf8(codepoint);
    }

    bool validateMappings(const GenerateConfig& config, std::string& error)
    {
        for (size_t p = 0; p < config.pages.size(); ++p)
        {
            std::set<char32_t> seen;
            for (size_t i = 0; i < config.pages[p].character_mappings.size(); ++i)
            {
                const auto& mapping = config.pages[p].character_mappings[i];
                const auto prefix = "Page " + std::to_string(p + 1) + " character_mappings[" + std::to_string(i) + "]: ";
                try
                {
                    const auto source = decodeUtf8(mapping.character);
                    if (source.size() != 1 || source[0] == 0 || source[0] == U'\r' || source[0] == U'\n')
                    { error = prefix + "character must contain exactly one non-NUL, non-newline Unicode scalar"; return false; }
                    if (!seen.insert(source[0]).second) { error = prefix + "duplicate source character"; return false; }
                    for (auto cp : decodeUtf8(mapping.text))
                        if (cp == 0 || cp == U'\r' || cp == U'\n')
                        { error = prefix + "replacement text must be a single line without NUL"; return false; }
                    for (const auto& font : mapping.fonts)
                        if (font.find('\0') != std::string::npos) { error = prefix + "font source contains NUL"; return false; }
                }
                catch (const std::invalid_argument& e) { error = prefix + e.what(); return false; }
            }
        }
        error.clear();
        return true;
    }

    std::vector<std::string> expandFontSources(const std::vector<std::string>& sources, const fs::path& baseDir,
        std::vector<std::string>* errors)
    {
        std::vector<std::string> output;
        std::set<std::string> added;
        auto append = [&](const std::string& source) { if (added.insert(source).second) output.push_back(source); };
        auto fail = [&](const std::string& source, const std::string& message) { if (errors) addError(*errors, source + ": " + message); };
        for (const auto& source : sources)
        {
            if (source.empty()) continue;
            if (source.find('\0') != std::string::npos) { fail(source, "font source contains NUL"); continue; }
            try
            {
                const auto input = pathFromUtf8(source);
                const bool glob = source.find_first_of("*?") != std::string::npos;
                if (source.find("**") != std::string::npos) { fail(source, "** is not supported; use a directory path for recursive fonts"); continue; }
                const auto path = resolvePath(glob ? input.parent_path() : input, baseDir);
                std::error_code ec;
                if (glob || fs::is_directory(path, ec))
                {
                    if (glob && pathToUtf8(input.parent_path()).find_first_of("*?") != std::string::npos)
                    { fail(source, "wildcards are only supported in filenames"); continue; }
                    if (!fs::is_directory(path, ec)) { fail(source, "font directory does not exist"); continue; }
                    std::vector<std::string> matches;
                    auto consider = [&](const fs::directory_entry& entry)
                    {
                        std::error_code entryError;
                        if (entry.is_regular_file(entryError) && isFontFile(entry.path()) &&
                            (!glob || wildcardMatch(pathToUtf8(input.filename()), pathToUtf8(entry.path().filename()))))
                            matches.push_back(pathToUtf8(entry.path().lexically_normal()));
                    };
                    if (glob)
                    {
                        for (fs::directory_iterator it(path, fs::directory_options::skip_permission_denied, ec), end;
                            it != end && !ec; it.increment(ec)) consider(*it);
                    }
                    else
                    {
                        for (fs::recursive_directory_iterator it(path, fs::directory_options::skip_permission_denied, ec), end;
                            it != end && !ec; it.increment(ec)) consider(*it);
                    }
                    if (ec) fail(source, "cannot enumerate fonts: " + ec.message());
                    std::sort(matches.begin(), matches.end());
                    if (matches.empty()) fail(source, "no supported font files found");
                    for (const auto& match : matches) append(match);
                }
                else if (fs::is_regular_file(path, ec)) append(pathToUtf8(path));
                else if (pathLike(source)) fail(source, "font path does not exist");
                else append(source); // A system font family name, validated by configuredFonts.
            }
            catch (const std::exception& e) { fail(source, e.what()); }
        }
        return output;
    }

    Resolver::Resolver(const fs::path& baseDir, bool bold, bool italic)
        : m_baseDir(baseDir), m_bold(bold), m_italic(italic), m_manager(SkFontMgr::RefDefault()) {}

    std::vector<Face> Resolver::configuredFonts(const std::vector<std::string>& sources)
    {
        std::string listKey;
        for (const auto& source : sources) listKey += std::to_string(source.size()) + ":" + source;
        if (const auto cached = m_lists.find(listKey); cached != m_lists.end()) return cached->second;
        std::vector<Face> output;
        std::set<SkTypefaceID> added;
        const auto style = getFontStyle(m_bold, m_italic);
        for (const auto& source : expandFontSources(sources, m_baseDir, &m_errors))
        {
            auto cached = m_loaded.find(source);
            if (cached == m_loaded.end())
            {
                std::vector<Face> faces;
                std::error_code ec;
                const auto path = pathFromUtf8(source);
                if (fs::is_regular_file(path, ec))
                {
                    // std::ifstream takes a native filesystem path, including Unicode Windows names.
                    std::ifstream input(path, std::ios::binary);
                    std::vector<char> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
                    if (!input.bad() && !bytes.empty())
                    {
                        const auto data = SkData::MakeWithCopy(bytes.data(), bytes.size());
                        unsigned count = 1;
                        if (bytes.size() >= 12 && std::string(bytes.data(), 4) == "ttcf")
                        {
                            count = 0;
                            for (size_t b = 8; b < 12; ++b) count = (count << 8) | static_cast<unsigned char>(bytes[b]);
                            count = std::min(count, 4096u);
                        }
                        for (unsigned index = 0; index < count; ++index)
                        {
                            auto face = m_manager ? m_manager->makeFromData(data, static_cast<int>(index)) : nullptr;
                            if (face) faces.push_back(faceInfo(std::move(face), source + (count > 1 ? "#index=" + std::to_string(index) : ""), true));
                        }
                        // Select requested style first inside a collection; preserve source ordering.
                        const auto distance = [&](const Face& face)
                        {
                            const auto s = face.typeface->fontStyle();
                            return std::abs(s.weight() - style.weight()) + 1000 * (s.slant() != style.slant()) + 100 * std::abs(s.width() - style.width());
                        };
                        std::stable_sort(faces.begin(), faces.end(), [&](const Face& a, const Face& b) { return distance(a) < distance(b); });
                    }
                }
                else if (!pathLike(source) && m_manager)
                {
                    // matchFamilyStyle can silently pick a default face for unknown names on some platforms.
                    for (int family = 0; family < m_manager->countFamilies(); ++family)
                    {
                        SkString familyName;
                        m_manager->getFamilyName(family, &familyName);
                        if (lower(familyName.c_str()) == lower(source))
                        {
                            auto face = m_manager->matchFamilyStyle(familyName.c_str(), style);
                            if (face) faces.push_back(faceInfo(std::move(face), source, true));
                            break;
                        }
                    }
                }
                if (faces.empty()) addError(m_errors, source + ": failed to load font");
                cached = m_loaded.emplace(source, std::move(faces)).first;
            }
            for (const auto& face : cached->second)
                if (added.insert(face.typeface->uniqueID()).second) output.push_back(face);
        }
        m_lists.emplace(std::move(listKey), output);
        return output;
    }

    Face Resolver::resolve(char32_t codepoint, const std::vector<Face>& fonts)
    {
        for (const auto& face : fonts)
            if (face.typeface && face.typeface->unicharToGlyph(static_cast<SkUnichar>(codepoint))) return face;
        const auto cached = m_system.find(codepoint);
        if (cached != m_system.end()) return cached->second;
        auto face = m_manager ? m_manager->matchFamilyStyleCharacter(nullptr, getFontStyle(m_bold, m_italic), nullptr, 0, codepoint) : nullptr;
        if (face && !face->unicharToGlyph(static_cast<SkUnichar>(codepoint))) face.reset();
        auto result = faceInfo(std::move(face), "system", false);
        m_system.emplace(codepoint, result);
        return result;
    }

    bool Resolver::resolveGlyph(const PageConfig& page, char32_t sourceCodepoint, float fontSize, GlyphInfo& output,
        int mappingCharacterSpacing)
    {
        output = {};
        output.codepoint = sourceCodepoint;
        std::vector<std::string> sources;
        if (const auto* mapping = mappingFor(page, sourceCodepoint)) sources = mapping->fonts;
        sources.insert(sources.end(), page.fonts.begin(), page.fonts.end());
        const auto fonts = configuredFonts(sources);
        const auto* mapping = mappingFor(page, sourceCodepoint);
        const bool addMappingSpacing = mapping && !mapping->text.empty();
        const auto rendered = decodeUtf8(renderTextFor(page, sourceCodepoint));
        bool complete = true;
        for (size_t index = 0; index < rendered.size(); ++index)
        {
            const auto cp = rendered[index];
            const auto face = resolve(cp, fonts);
            GlyphRun run;
            run.codepoint = cp;
            run.x = output.advance;
            run.name = face.name;
            run.source = face.source;
            run.configured = face.configured;
            run.font.setTypeface(face.typeface);
            run.font.setSize(fontSize);
            if (face.typeface)
            {
                // Named/file fonts without the requested face still honor requested transforms.
                run.font.setEmbolden(m_bold && !face.typeface->isBold());
                run.font.setSkewX(m_italic && !face.typeface->isItalic() ? -0.25f : 0.0f);
                SkRect bounds;
                run.advance = run.font.measureText(&cp, sizeof(cp), SkTextEncoding::kUTF32, &bounds);
                if (!bounds.isEmpty()) output.metricsBounds.join(bounds.makeOffset(run.x, 0));
                if (!output.font.getTypeface()) output.font = run.font;
            }
            else
            {
                complete = false;
                run.advance = fontSize * 0.6f;
                // Null typeface is an explicit missing marker, never a default face.
            }
            output.advance += run.advance;
            if (addMappingSpacing && index + 1 < rendered.size())
                output.advance += mappingCharacterSpacing;
            output.runs.push_back(std::move(run));
        }
        return complete;
    }
}

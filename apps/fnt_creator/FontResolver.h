#pragma once

#include "Common.h"
#include <filesystem>
#include <unordered_map>

// Shared by atlas generation and the font inspection tools. No UI or GL dependency.
namespace font_resolver
{
    struct Face
    {
        sk_sp<SkTypeface> typeface;
        std::string name;
        std::string source;
        bool configured = false;
    };

    // Throws std::invalid_argument on malformed UTF-8 / non-scalar values.
    std::vector<char32_t> decodeUtf8(const std::string& text);
    std::string encodeUtf8(char32_t codepoint);
    const CharacterMapping* mappingFor(const PageConfig& page, char32_t codepoint);
    std::string renderTextFor(const PageConfig& page, char32_t codepoint);
    bool validateMappings(const GenerateConfig& config, std::string& error);

    // Directory entries recurse; filename globs (*, ?) enumerate a single directory.
    // Relative paths resolve against baseDir first, then CWD for older projects.
    std::vector<std::string> expandFontSources(const std::vector<std::string>& sources,
        const std::filesystem::path& baseDir = {}, std::vector<std::string>* errors = nullptr);

    class Resolver
    {
    public:
        Resolver(const std::filesystem::path& baseDir = {}, bool bold = false, bool italic = false);
        std::vector<Face> configuredFonts(const std::vector<std::string>& sources);
        Face resolve(char32_t codepoint, const std::vector<Face>& fonts);
        // Always fills all runs. False means at least one run has no typeface.
        bool resolveGlyph(const PageConfig& page, char32_t sourceCodepoint, float fontSize, GlyphInfo& output,
            int mappingCharacterSpacing = 0);
        const std::vector<std::string>& errors() const { return m_errors; }
    private:
        std::filesystem::path m_baseDir;
        bool m_bold;
        bool m_italic;
        sk_sp<SkFontMgr> m_manager;
        std::unordered_map<std::string, std::vector<Face>> m_loaded;
        std::unordered_map<std::string, std::vector<Face>> m_lists;
        std::unordered_map<char32_t, Face> m_system;
        std::vector<std::string> m_errors;
    };
}

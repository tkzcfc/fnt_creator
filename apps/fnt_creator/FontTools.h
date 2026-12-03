#pragma once

#include "Common.h"
#include <filesystem>
#include <string>
#include <vector>

// Headless font tools. Rendering uses the same resolver as FntGen. All bitmaps
// are tightly packed RGBA8888, unpremultiplied, ready for Texture::initWithData.
namespace font_tools
{
    struct Options
    {
        float fontSize = 36.0f;
        bool bold = false;
        bool italic = false;
        bool underline = false;
        bool strikeThrough = false;
    };

    struct FontMatch
    {
        std::string name;
        std::string source;
        bool configured = false;
        sk_sp<SkTypeface> typeface;
        // Family name suitable for pasting into a configured fonts array.
        std::string familyName;
    };

    struct GlyphUse
    {
        // Original input code point. text is one actual rendered character;
        // a mapping to multiple characters produces multiple rows with this id.
        uint32_t codepoint = 0;
        std::string text;
        std::string fontName;
        std::string source;
        bool missing = false;
        bool mapped = false;
        std::string familyName;
    };

    struct RenderedPreview
    {
        SkBitmap bitmap;
        std::vector<GlyphUse> glyphs;
        // Validation error or a warning that the bounded preview was clipped.
        std::string error;
    };

    // Hexadecimal Unicode scalar, with optional U+ or 0x prefix. Surrogates,
    // overflow and trailing junk are rejected. encodeUtf8 returns empty for
    // invalid scalars. singleCodepoint rejects malformed UTF-8 and multiple cp.
    bool parseUnicode(const std::string& value, uint32_t& codepoint);
    bool singleCodepoint(const std::string& value, uint32_t& codepoint);
    std::string unicodeLabel(uint32_t codepoint);
    std::string encodeUtf8(uint32_t codepoint);

    // Configured mapping fonts, then configured page fonts, followed by all
    // supporting system font faces. Deduplicate within each section, keeping
    // configured priority; system faces remain listed even if configured above.
    std::vector<FontMatch> findFonts(const GenerateConfig& config, int pageIndex,
        const std::filesystem::path& baseDir, uint32_t codepoint, const Options& options,
        std::vector<std::string>* errors = nullptr);
    RenderedPreview renderFont(const FontMatch& match, const std::string& text,
        const Options& options);
    RenderedPreview analyzeText(const GenerateConfig& config, int pageIndex,
        const std::filesystem::path& baseDir, const std::string& text, const Options& options);
}

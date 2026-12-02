#include "LabelPreview.h"

#include <algorithm>

namespace label_preview
{
namespace
{
std::vector<uint32_t> decode(std::string_view text)
{
    std::vector<uint32_t> result;
    for (size_t i = 0; i < text.size();)
    {
        const auto first = static_cast<unsigned char>(text[i]);
        uint32_t cp = 0;
        size_t extra = 0;
        if (first < 0x80) cp = first;
        else if (first >= 0xc2 && first <= 0xdf) { cp = first & 0x1f; extra = 1; }
        else if (first >= 0xe0 && first <= 0xef) { cp = first & 0x0f; extra = 2; }
        else if (first >= 0xf0 && first <= 0xf4) { cp = first & 0x07; extra = 3; }
        else { ++i; continue; }
        if (i + extra >= text.size()) break;
        bool valid = true;
        for (size_t k = 1; k <= extra; ++k)
        {
            const auto next = static_cast<unsigned char>(text[i + k]);
            if ((next & 0xc0) != 0x80) { valid = false; break; }
            cp = (cp << 6) | (next & 0x3f);
        }
        if (!valid) { ++i; continue; }
        i += extra + 1;
        if ((extra == 1 && cp < 0x80) || (extra == 2 && cp < 0x800) ||
            (extra == 3 && cp < 0x10000) || (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff)
            continue;
        result.push_back(cp);
    }
    return result;
}

bool isSpace(uint32_t cp)
{
    // StringUtils::isUnicodeSpace. CR/LF are handled before glyph lookup.
    return (cp >= 9 && cp <= 13) || cp == 0x20 || cp == 0x85 || cp == 0xa0 ||
        cp == 0x1680 || (cp >= 0x2000 && cp <= 0x200a) || cp == 0x2028 ||
        cp == 0x2029 || cp == 0x202f || cp == 0x205f || cp == 0x3000;
}
}

Layout layout(std::string_view text, const std::unordered_map<uint32_t, Glyph>& glyphs,
              float lineHeight, float spacingX, Alignment alignment)
{
    Layout result;
    const auto codepoints = decode(text);
    if (codepoints.empty()) return result; // Label::alignText returns Size::ZERO.
    float pen = 0;
    float whitespaceWidth = 0;
    bool changeSize = true;
    int line = 0;
    for (size_t index = 0; index < codepoints.size(); ++index)
    {
        const uint32_t cp = codepoints[index];
        if (cp == '\n')
        {
            result.lineWidths.push_back(pen);
            pen = 0;
            ++line;
            continue;
        }
        if (cp == '\r') continue;
        if (cp == '\b') { changeSize = false; continue; }
        const uint32_t glyphId = cp == 0xa0 ? 0x20 : cp;
        const auto it = glyphs.find(glyphId);
        if (it == glyphs.end())
        {
            if (std::find(result.missing.begin(), result.missing.end(), cp) == result.missing.end())
                result.missing.push_back(cp);
            continue; // Missing glyphs neither draw nor advance in Cocos Label.
        }
        const auto& g = it->second;
        result.placed.push_back({ cp, glyphId, index, line, pen,
            pen + g.xoffset, line * lineHeight + g.yoffset });
        if (changeSize)
        {
            const float advance = g.xadvance + spacingX;
            pen += advance;
            if (isSpace(cp)) whitespaceWidth += advance;
            else whitespaceWidth = 0;
        }
        changeSize = true;
    }
    // Cocos 3.17.2 / 4.0 includes terminal additionalKerning. It also trims
    // trailing whitespace from the last line only in a multiline label.
    if (result.lineWidths.empty())
    {
        result.lineWidths.push_back(pen);
        result.width = pen;
    }
    else
    {
        result.lineWidths.push_back(pen - whitespaceWidth);
        result.width = std::max(0.0f, *std::max_element(result.lineWidths.begin(), result.lineWidths.end()));
    }
    result.lines = line + 1;
    result.height = result.lines * lineHeight;
    for (auto& placed : result.placed)
    {
        float offset = 0;
        if (alignment == Alignment::Center) offset = (result.width - result.lineWidths[placed.line]) / 2;
        else if (alignment == Alignment::Right) offset = result.width - result.lineWidths[placed.line];
        placed.x += offset;
        placed.cursorX += offset;
    }
    return result;
}

Point toParent(const Layout& layout, float xFromLeft, float yFromTop, float anchorX, float anchorY)
{
    return { xFromLeft - anchorX * layout.width, (1 - anchorY) * layout.height - yFromTop };
}

std::string toUtf8(uint32_t cp)
{
    std::string result;
    if (cp < 0x80) result += static_cast<char>(cp);
    else if (cp < 0x800)
    {
        result += static_cast<char>(0xc0 | (cp >> 6));
        result += static_cast<char>(0x80 | (cp & 0x3f));
    }
    else if (cp < 0x10000)
    {
        result += static_cast<char>(0xe0 | (cp >> 12));
        result += static_cast<char>(0x80 | ((cp >> 6) & 0x3f));
        result += static_cast<char>(0x80 | (cp & 0x3f));
    }
    else
    {
        result += static_cast<char>(0xf0 | (cp >> 18));
        result += static_cast<char>(0x80 | ((cp >> 12) & 0x3f));
        result += static_cast<char>(0x80 | ((cp >> 6) & 0x3f));
        result += static_cast<char>(0x80 | (cp & 0x3f));
    }
    return result;
}
}

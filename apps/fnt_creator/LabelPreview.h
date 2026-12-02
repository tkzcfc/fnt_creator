#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Cocos2d-x 3.17.2 / 4.0 Label::multilineTextWrap, with automatic dimensions,
// no automatic wrapping, font size == FNT size, contentScaleFactor == 1 and no
// kerning pairs (the generator does not export any). Node scale is applied by
// the view, after layout. Ink/effect extents never change contentSize or anchor.
namespace label_preview
{
struct Glyph
{
    uint32_t id = 0;
    int x = 0, y = 0, width = 0, height = 0;
    int xoffset = 0, yoffset = 0, xadvance = 0, page = 0;
};

enum class Alignment { Left, Center, Right };

struct PlacedGlyph
{
    uint32_t codepoint = 0; // original character; NBSP uses the regular space glyph
    uint32_t glyphId = 0;
    size_t sourceIndex = 0; // Unicode code point index, not UTF-8 byte index
    int line = 0;
    float cursorX = 0;
    float x = 0, top = 0; // from content top-left; y points down, before anchor
};

struct Layout
{
    float width = 0, height = 0;
    int lines = 0;
    std::vector<float> lineWidths;
    std::vector<PlacedGlyph> placed;
    std::vector<uint32_t> missing; // first occurrence order, unique
};

struct Point { float x = 0, y = 0; };

// View settings only: do not serialize them into the exported font project.
struct ViewState
{
    float anchorX = 0.5f, anchorY = 0.5f;
    Alignment alignment = Alignment::Left;
    bool showAxes = true;
    bool showContentBounds = true;
    float panX = 0, panY = 0;
    bool requestFit = false;
    bool draggingAnchor = false;
    float dragMouseX = 0, dragMouseY = 0;
    float dragAnchorX = 0.5f, dragAnchorY = 0.5f;
};

Layout layout(std::string_view text, const std::unordered_map<uint32_t, Glyph>& glyphs,
              float lineHeight, float spacingX = 0, Alignment alignment = Alignment::Left);

// Position relative to Label::getPosition(), in Cocos coordinates (X right, Y up).
// The local bottom-left origin is (-anchorX*width, -anchorY*height).
Point toParent(const Layout& layout, float xFromLeft, float yFromTop, float anchorX, float anchorY);
std::string toUtf8(uint32_t codepoint);
}

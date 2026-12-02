#include "LabelPreview.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

using namespace label_preview;
namespace
{
void check(bool value, const char* message)
{
    if (!value) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
void equal(float actual, float expected, const char* message)
{
    if (std::fabs(actual - expected) > 0.0001f)
    {
        std::cerr << "FAIL: " << message << " (" << actual << " vs " << expected << ")\n";
        std::exit(1);
    }
}
}

int main()
{
    const std::unordered_map<uint32_t, Glyph> glyphs = {
        { 'A', { 'A', 0, 0, 18, 30, -3, -4, 10, 0 } }, // ink overhangs every side
        { 'B', { 'B', 20, 0, 4, 12, 2, 4, 8, 0 } },
        { ' ', { ' ', 25, 0, 0, 0, 0, 0, 5, 0 } },
        { 0x1f600, { 0x1f600, 30, 0, 19, 22, -1, 0, 16, 0 } },
    };
    {
        const auto l = layout("A", glyphs, 20);
        equal(l.width, 10, "content width uses advance, not ink rectangle or negative bearing");
        equal(l.height, 20, "effects outside the row do not expand content height");
        equal(l.placed[0].x, -3, "negative xoffset retained");
        equal(l.placed[0].top, -4, "negative yoffset retained");
    }
    {
        const auto l = layout("AB", glyphs, 20, 3);
        equal(l.width, 24, "additionalKerning includes last glyph, matching Label formatter");
        equal(l.placed[1].cursorX, 13, "advance plus additionalKerning");
        equal(l.placed[1].x, 15, "second glyph offset");
        equal(layout("  ", glyphs, 20).width, 10, "single-line trailing spaces remain in content size");
        equal(layout("A ", glyphs, 20).width, 15, "space has advance despite no visible rectangle");
    }
    {
        const auto l = layout("A\r\n\nB\n", glyphs, 20);
        check(l.lines == 4 && l.lineWidths.size() == 4, "empty lines and final newline counted");
        equal(l.height, 80, "multiline height uses line count times lineHeight");
        equal(l.placed[1].top, 44, "CR ignored and blank row preserved");
        equal(l.width, 10, "longest explicit line determines width");
        equal(layout("A\nB ", glyphs, 20).lineWidths[1], 8, "Cocos trims final multiline whitespace");
        equal(layout("A \nB", glyphs, 20).lineWidths[0], 15, "explicit newline retains preceding whitespace");
    }
    {
        const auto l = layout("A?B?", glyphs, 20);
        equal(l.width, 18, "missing glyphs do not advance");
        check(l.missing.size() == 1 && l.missing[0] == '?', "missing list is unique");
        check(l.placed.size() == 2, "missing glyph skipped");
        equal(l.placed[1].cursorX, 10, "missing glyph does not affect next pen position");
        const auto nbsp = layout("A\xc2\xa0" "B", glyphs, 20);
        equal(nbsp.width, 23, "NBSP maps to regular space as in Cocos Label");
        check(nbsp.placed[1].codepoint == 0xa0 && nbsp.placed[1].glyphId == ' ', "NBSP source preserved");
        const auto emoji = layout("A\xf0\x9f\x98\x80" "B", glyphs, 20);
        equal(emoji.width, 34, "supplementary-plane character uses one glyph");
        check(emoji.placed.size() == 3 && emoji.placed[1].glyphId == 0x1f600 && emoji.placed[2].sourceIndex == 2,
              "UTF-8 supplementary code point decoded without truncation");
    }
    {
        const auto l = layout("AB", glyphs, 20, -3);
        equal(l.width, 12, "negative additionalKerning remains supported");
        equal(l.placed[1].cursorX, 7, "negative spacing changes pen without changing offsets");
        const auto overlap = layout("A\bB", glyphs, 20);
        equal(overlap.width, 10, "Cocos backspace suppresses next glyph advance");
        equal(overlap.placed[1].cursorX, 10, "Cocos backspace is not a deletion");
    }
    {
        const auto left = layout("AA\nB", glyphs, 20, 0, Alignment::Left);
        const auto centered = layout("AA\nB", glyphs, 20, 0, Alignment::Center);
        const auto right = layout("AA\nB", glyphs, 20, 0, Alignment::Right);
        equal(left.placed[2].x, 2, "left alignment");
        equal(centered.placed[2].x, 8, "center line alignment is separate from node anchor");
        equal(right.placed[2].x, 14, "right line alignment");
        equal(centered.width, left.width, "alignment does not change dimensions");
    }
    {
        const auto l = layout("AB", glyphs, 20);
        const auto center = toParent(l, 0, 0, 0.5f, 0.5f);
        equal(center.x, -9, "center anchor offsets content by half its width");
        equal(center.y, 10, "Cocos content top is above center");
        const auto bottom = toParent(l, 0, l.height, 0, 0);
        equal(bottom.x, 0, "bottom-left anchor x"); equal(bottom.y, 0, "bottom-left anchor y");
        const auto top = toParent(l, l.width, 0, 1, 1);
        equal(top.x, 0, "top-right anchor x"); equal(top.y, 0, "top-right anchor y");
        for (const auto& a : { Point{ 0, 0 }, Point{ .5f, .5f }, Point{ 1, 1 }, Point{ -.25f, 1.25f } })
        {
            const auto p = toParent(l, a.x * l.width, (1 - a.y) * l.height, a.x, a.y);
            equal(p.x, 0, "anchor always maps to Label position x");
            equal(p.y, 0, "anchor always maps to Label position y");
        }
        const auto glyphBottom = toParent(l, l.placed[0].x, l.placed[0].top + glyphs.at('A').height, .5f, .5f);
        equal(glyphBottom.y, -16, "glyph overhang is allowed outside Label content box");
    }
    {
        const auto empty = layout("", glyphs, 20);
        check(empty.lines == 0 && empty.placed.empty(), "empty Label has no rows");
        equal(empty.width, 0, "empty width"); equal(empty.height, 0, "empty height");
        const auto missingOnly = layout("??", glyphs, 20);
        equal(missingOnly.width, 0, "missing-only width is zero");
        equal(missingOnly.height, 20, "nonempty missing-only Label retains a row");
    }
    std::cout << "Cocos Label preview: dimensions, offsets, spacing, Unicode, lines, alignment and anchors passed\n";
}

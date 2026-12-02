#include "UiFont.h"

#include <include/core/SkBitmap.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMgr.h>
#include <include/core/SkPaint.h>
#include <vector>

static_assert(sizeof(ImWchar) == 4, "Build all ImGui sources with IMGUI_USE_WCHAR32 for Emoji input");

bool addUiFallbackGlyphs(ImFontAtlas& atlas, ImFont& font, const std::set<unsigned int>& codepoints)
{
    struct FallbackGlyph
    {
        unsigned int codepoint;
        int rectIndex;
        SkBitmap bitmap;
    };
    std::vector<FallbackGlyph> glyphs;
    sk_sp<SkFontMgr> fontMgr;
    for (unsigned int c : codepoints)
    {
        if (c == 0 || c > IM_UNICODE_CODEPOINT_MAX || (c >= 0xD800 && c <= 0xDFFF) ||
            font.FindGlyphNoFallback((ImWchar)c) != nullptr)
            continue;
        if (!fontMgr)
            fontMgr = SkFontMgr::RefDefault();
        if (!fontMgr)
            break;
        auto typeface = fontMgr->matchFamilyStyleCharacter(nullptr, SkFontStyle(), nullptr, 0, c);
        if (!typeface || typeface->unicharToGlyph(c) == 0)
            continue;

        SkFont fallback(typeface, font.FontSize);
        fallback.setEdging(SkFont::Edging::kAntiAlias);
        SkRect bounds;
        const float advance = fallback.measureText(&c, sizeof(c), SkTextEncoding::kUTF32, &bounds);
        if (bounds.isEmpty())
            continue;
        SkIRect box = bounds.roundOut();
        box.outset(1, 1); // 给抗锯齿边缘留出透明像素。
        if (box.width() > 0xFFFF || box.height() > 0xFFFF)
            continue;
        SkBitmap bitmap;
        if (!bitmap.tryAllocPixels(SkImageInfo::Make(box.width(), box.height(),
            kRGBA_8888_SkColorType, kPremul_SkAlphaType)))
            return false;
        bitmap.eraseColor(SK_ColorTRANSPARENT);
        SkCanvas canvas(bitmap);
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setColor(SK_ColorWHITE);
        canvas.drawSimpleText(&c, sizeof(c), SkTextEncoding::kUTF32,
            (SkScalar)-box.left(), (SkScalar)-box.top(), fallback, paint);

        const int rectIndex = atlas.AddCustomRectFontGlyph(&font, (ImWchar)c,
            box.width(), box.height(), advance, ImVec2((float)box.left(), font.Ascent + box.top()));
        glyphs.push_back({ c, rectIndex, bitmap });
    }
    if (glyphs.empty())
        return true;
    if (!atlas.Build())
        return false;

    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    atlas.GetTexDataAsRGBA32(&pixels, &width, &height);
    for (const auto& glyph : glyphs)
    {
        const auto* rect = atlas.GetCustomRectByIndex(glyph.rectIndex);
        if (!rect->IsPacked())
            return false;
        auto* dst = pixels + ((size_t)rect->Y * width + rect->X) * 4;
        // ImGui 使用非预乘 RGBA；直接拷贝 Skia 的预乘像素会让边缘变黑。
        if (!glyph.bitmap.readPixels(glyph.bitmap.info().makeAlphaType(kUnpremul_SkAlphaType),
            dst, (size_t)width * 4, 0, 0))
            return false;
        bool colored = false;
        for (int y = 0; y < rect->Height && !colored; ++y)
        {
            const auto* row = dst + (size_t)y * width * 4;
            for (int x = 0; x < rect->Width; ++x)
                if (row[x * 4 + 3] != 0 &&
                    (row[x * 4] != row[x * 4 + 1] || row[x * 4 + 1] != row[x * 4 + 2]))
                {
                    colored = true;
                    break;
                }
        }
        auto* added = const_cast<ImFontGlyph*>(font.FindGlyphNoFallback((ImWchar)glyph.codepoint));
        added->Colored = colored; // 保留彩色字形；单色回退字仍使用界面文字颜色。
        atlas.TexPixelsUseColors |= colored;
    }
    return true;
}

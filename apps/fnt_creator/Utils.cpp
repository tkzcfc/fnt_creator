#include "Utils.h"
#include <sstream>
#include <iomanip>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include "include/core/SkPath.h"
#include "include/core/SkPathUtils.h"
#include "include/core/SkStrokeRec.h"
#include "include/pathops/SkPathOps.h"
#include "include/effects/SkGradientShader.h"
#include "include/effects/SkImageFilters.h"
#include "tinyutf8.h"

std::string stringFormat(const char* format, ...)
{
    va_list args;
    va_start(args, format);

    va_list argsCopy;
    va_copy(argsCopy, args);
    int n = std::vsnprintf(nullptr, 0, format, argsCopy);
    va_end(argsCopy);

    std::string ret;
    if (n > 0)
    {
        ret.resize((size_t)n + 1);
        std::vsnprintf(&ret[0], ret.size(), format, args);
        ret.resize((size_t)n);
    }

    va_end(args);

    return ret;
}

bool endsWithIgnoreCase(const std::string& str, const std::string& suffix)
{
    if (str.size() < suffix.size())
        return false;
    return std::equal(suffix.rbegin(), suffix.rend(), str.rbegin(), [](char a, char b) {
        return std::tolower((unsigned char)a) == std::tolower((unsigned char)b);
    });
}

int nextPOT(int x)
{
    --x;
    x |= (x >> 1);
    x |= (x >> 2);
    x |= (x >> 4);
    x |= (x >> 8);
    x |= (x >> 16);
    return ++x;
}

std::string getBasename(const std::string& path)
{
    size_t pos = path.find_last_of("/\\");
    return (pos != std::string::npos) ? path.substr(pos + 1) : path;
}

void normalizeTextStyle(TextStyle& style)
{
    // 描边宽度
    style.outline_thickness = std::max(style.outline_thickness, 0);
    if (style.background_color.empty())
        style.background_color = "#FFFFFF00";

    if (style.outline_thickness_render_scale < 0.001f)
        style.outline_thickness_render_scale = 2.0f;
}

void normalizeConfig(GenerateConfig& config)
{
    if (config.max_width <= 0)
        config.max_width = 2048;
    if (config.max_height <= 0)
        config.max_height = GenerateConfig{}.max_height;
    if (config.max_memory_mb <= 0)
        config.max_memory_mb = GenerateConfig{}.max_memory_mb;

    config.spacing_glyph_x = std::max(config.spacing_glyph_x, 0);
    config.spacing_glyph_y = std::max(config.spacing_glyph_y, 0);
    config.mapping_text_spacing = std::clamp(config.mapping_text_spacing, -1000, 1000);
    if (config.mapping_effect_scope != "legacy" && config.mapping_effect_scope != "per_character" &&
        config.mapping_effect_scope != "whole_phrase")
        config.mapping_effect_scope = "legacy";

    config.padding_left = std::max(config.padding_left, 0);
    config.padding_right = std::max(config.padding_right, 0);
    config.padding_up = std::max(config.padding_up, 0);
    config.padding_down = std::max(config.padding_down, 0);

    normalizeTextStyle(config.text_style);
}

void applyRecommendedSettings(GenerateConfig& config, RecommendedGroup group, int pageIndex)
{
    const GenerateConfig defaults;
    switch (group)
    {
    case RecommendedGroup::Content:
        if (pageIndex >= 0 && pageIndex < (int)config.pages.size())
            config.pages[pageIndex].fixed_width_alignment = false;
        break;
    case RecommendedGroup::Style:
        config.text_style = TextStyle{};
        config.text_style.font_size = 40;
        config.text_style.color = "#FFFFFFFF";
        config.text_style.background_color = "#00000000";
        break;
    case RecommendedGroup::Spacing:
        config.auto_spacing = true;
        config.auto_line_height = true;
        config.glyph_padding_xadvance = 0;
        config.glyph_padding_yadvance = 0;
        config.line_spacing = 0;
        break;
    case RecommendedGroup::Atlas:
        config.spacing_glyph_x = defaults.spacing_glyph_x;
        config.spacing_glyph_y = defaults.spacing_glyph_y;
        config.glyph_padding_up = config.glyph_padding_down = 0;
        config.glyph_padding_left = config.glyph_padding_right = 0;
        config.padding_up = config.padding_down = 0;
        config.padding_left = config.padding_right = 0;
        config.power_of_two = true;
        config.max_width = 2048;
        config.max_height = defaults.max_height;
        config.max_memory_mb = defaults.max_memory_mb;
        break;
    case RecommendedGroup::Advanced:
        config.text_style.outline_thickness_render_scale = 2.0f;
        config.text_style.blend_mode.clear();
        config.text_style.outline_blend_mode.clear();
        for (auto& shadow : config.text_style.shadows)
            shadow.blend_mode.clear();
        for (auto& shadow : config.text_style.outline_shadows)
            shadow.blend_mode.clear();
        config.is_draw_debug = false;
        config.is_debug_draw_glyph_all_area = defaults.is_debug_draw_glyph_all_area;
        config.is_debug_draw_glyph_outline_thickness_area = defaults.is_debug_draw_glyph_outline_thickness_area;
        config.is_debug_draw_glyph_raw_area = defaults.is_debug_draw_glyph_raw_area;
        config.is_debug_draw_glyph_real_area = defaults.is_debug_draw_glyph_real_area;
        config.color_debug_draw_glyph_all_area = defaults.color_debug_draw_glyph_all_area;
        config.color_debug_draw_glyph_outline_thickness_area = defaults.color_debug_draw_glyph_outline_thickness_area;
        config.color_debug_draw_glyph_raw_area = defaults.color_debug_draw_glyph_raw_area;
        config.color_debug_draw_glyph_real_area = defaults.color_debug_draw_glyph_real_area;
        break;
    }
}

GenerateConfig makeRecommendedConfig()
{
    GenerateConfig config;
    config.output_file = "out.fnt";
    config.pages.emplace_back();
    config.pages.front().text = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_=.,!? ";
    for (auto group : { RecommendedGroup::Content, RecommendedGroup::Style,
                       RecommendedGroup::Spacing, RecommendedGroup::Atlas, RecommendedGroup::Advanced })
        applyRecommendedSettings(config, group);
    return config;
}

int getMinWidth(const FntPage& page, const GenerateConfig& config)
{
    int width = 0;
    for (auto&& glyphInfo : page.glyphs)
        width = std::max(width, glyphInfo.width);
    return width + config.padding_left + config.padding_right;
}

int layoutGlyphs(FntPage& page, const GenerateConfig& config, int atlasWidth)
{
    int x = config.padding_left;
    int y = config.padding_up;
    int rowHeight = 0;

    for (auto&& glyphInfo : page.glyphs)
    {
        // 放不下时换行（行首的字即使超宽也不换行，避免产生空行）
        if (x > config.padding_left && x + glyphInfo.width + config.padding_right > atlasWidth)
        {
            y += rowHeight + config.spacing_glyph_y;
            x = config.padding_left;
            rowHeight = 0;
        }
        glyphInfo.x = x;
        glyphInfo.y = y;

        rowHeight = std::max(rowHeight, glyphInfo.height);
        x += glyphInfo.width + config.spacing_glyph_x;
    }

    y += rowHeight;

    if (config.power_of_two)
    {
        // 2的n次方之后底部留白小于配置的留白距离
        if (nextPOT(y) - y < config.padding_down)
        {
            // 增加高度
            y = y + config.padding_down;
        }
        // 对齐
        return nextPOT(y);
    }
    else
    {
        return y + config.padding_down;
    }
}

std::vector<char32_t> collectCodepoints(const PageConfig& config)
{
    std::set<char32_t> charSet;
    std::vector<char32_t> codepoints;
    tiny_utf8::string utf8_text = config.text;

    codepoints.reserve(utf8_text.size() + config.chars.size());

    // set 只用于判断重复，输出始终按输入顺序追加，不能按字形大小或字体分组重排。
    // 固定规则：先 chars 数组，再 text 中首次出现的码点（包括补充平面字符）。
    auto append = [&](char32_t codepoint)
    {
        if (charSet.insert(codepoint).second)
            codepoints.push_back(codepoint);
    };
    for (auto c : config.chars)
        append((char32_t)c);
    for (char32_t codepoint : utf8_text)
        append(codepoint);

    return codepoints;
}

// 获取字符的原始度量信息（度量包围盒和步进），图层包围盒由 computeGlyphLayerBounds 计算，其余字段在 FntGen::initPageData 中计算
GlyphInfo getGlyphInfo(const SkFont& font, char32_t codepoint)
{
    GlyphInfo glyphInfo;
    glyphInfo.codepoint = codepoint;
    glyphInfo.font = font;
    glyphInfo.advance = font.measureText(&codepoint, sizeof(codepoint), SkTextEncoding::kUTF32, &glyphInfo.metricsBounds);
    return glyphInfo;
}

GlyphPaints createGlyphPaints(const TextStyle& style)
{
    GlyphPaints paints;

    paints.hasOutline = style.outline_thickness > 0;
    paints.outline = createPaint(style.outline_color, style.outline_blend_mode);
    paints.outline.setStyle(SkPaint::kStroke_Style);
    paints.outline.setStrokeWidth(style.outline_thickness <= 0 ? 1 : style.outline_thickness * style.outline_thickness_render_scale);

    // 描边阴影使用描边的几何形状（样式、宽度、连接方式、斜接限制），颜色和滤镜来自阴影配置
    paints.outlineShadows = createShadowPaints(style.outline_shadows);
    for (auto& paint : paints.outlineShadows)
    {
        paint.setStyle(paints.outline.getStyle());
        paint.setStrokeWidth(paints.outline.getStrokeWidth());
        paint.setStrokeJoin(paints.outline.getStrokeJoin());
        paint.setStrokeMiter(paints.outline.getStrokeMiter());
        paint.setStrokeCap(paints.outline.getStrokeCap());
    }

    paints.text = createPaint(style.color, style.blend_mode);
    paints.textShadows = createShadowPaints(style.shadows);
    return paints;
}

// 阴影画笔绘制 src 区域后实际影响的范围（image filter 的模糊和偏移）
static SkRect shadowBounds(const SkPaint& paint, const SkRect& src)
{
    const SkImageFilter* filter = paint.getImageFilter();
    if (!filter)
        return src;
    if (!filter->canComputeFastBounds())
    {
        std::cerr << "warning: shadow filter bounds can not be computed, the shadow may be clipped" << std::endl;
        return src;
    }
    return filter->computeFastBounds(src);
}

void computeGlyphLayerBounds(GlyphInfo& glyphInfo, const GlyphPaints& paints, bool groupRuns)
{
    glyphInfo.glyphBounds = SkRect::MakeEmpty();
    glyphInfo.outlineBounds = SkRect::MakeEmpty();
    glyphInfo.effectBounds = SkRect::MakeEmpty();
    glyphInfo.contentBox = SkIRect::MakeEmpty();
    glyphInfo.phrasePath.reset();
    glyphInfo.phrasePathValid = false;

    // 空白字符（如空格）不绘制任何内容。阴影的 computeFastBounds 会把空矩形外扩成非空，所以必须提前返回
    if (glyphInfo.metricsBounds.isEmpty())
        return;

    // Mapped strings remain one exported glyph, but each rendered scalar has its own font.
    if (!glyphInfo.runs.empty())
    {
        if (groupRuns)
        {
            SkOpBuilder unionBuilder;
            bool hasInk = false;
            bool canGroup = true;
            for (const auto& run : glyphInfo.runs)
            {
                if (!run.font.getTypeface()) { canGroup = false; break; }
                const SkGlyphID id = run.font.unicharToGlyph((SkUnichar)run.codepoint);
                SkPath path;
                if (!run.font.getPath(id, &path) || path.isEmpty())
                {
                    SkRect metrics;
                    run.font.measureText(&run.codepoint, sizeof(run.codepoint), SkTextEncoding::kUTF32, &metrics);
                    if (!metrics.isEmpty()) canGroup = false; // bitmap/color glyph: retain scalar rendering
                    continue; // whitespace has no contour to add
                }
                SkPath positioned;
                path.offset(run.x, 0, &positioned);
                unionBuilder.add(positioned, kUnion_SkPathOp);
                hasInk = true;
            }
            if (canGroup && hasInk && unionBuilder.resolve(&glyphInfo.phrasePath))
            {
                glyphInfo.phrasePathValid = true;
                glyphInfo.glyphBounds = glyphInfo.phrasePath.getBounds();
                SkRect effect = glyphInfo.glyphBounds;

                // Include hinted raster bounds in the cell extents, as in scalar mode.
                for (const auto& run : glyphInfo.runs)
                {
                    if (!run.font.getTypeface()) continue;
                    const auto scalar = getGlyphInfo(run.font, run.codepoint);
                    SkRect scalarGlyph = scalar.metricsBounds;
                    SkPath scalarPath;
                    const SkGlyphID id = run.font.unicharToGlyph((SkUnichar)run.codepoint);
                    if (run.font.getPath(id, &scalarPath) && !scalarPath.isEmpty()) scalarGlyph.join(scalarPath.getBounds());
                    if (!scalarGlyph.isEmpty()) glyphInfo.glyphBounds.join(scalarGlyph.makeOffset(run.x, 0));
                }
                effect = glyphInfo.glyphBounds;

                if (paints.hasOutline)
                {
                    SkPath strokePath;
                    if (skpathutils::FillPathWithPaint(glyphInfo.phrasePath, paints.outline, &strokePath))
                        glyphInfo.outlineBounds = strokePath.getBounds();
                    else
                    {
                        const SkScalar radius = SkStrokeRec::GetInflationRadius(paints.outline, paints.outline.getStyle());
                        glyphInfo.outlineBounds = glyphInfo.glyphBounds.makeOutset(radius, radius);
                    }
                    // Raster bounds account for hinting differences at the outside edge.
                    for (const auto& run : glyphInfo.runs)
                    {
                        if (!run.font.getTypeface()) continue;
                        const SkGlyphID id = run.font.unicharToGlyph((SkUnichar)run.codepoint);
                        SkRect raster;
                        run.font.getBounds(&id, 1, &raster, &paints.outline);
                        if (!raster.isEmpty()) glyphInfo.outlineBounds.join(raster.makeOffset(run.x, 0));
                    }
                    effect.join(glyphInfo.outlineBounds);
                    for (auto& paint : paints.outlineShadows)
                        effect.join(shadowBounds(paint, glyphInfo.outlineBounds));
                }
                for (auto& paint : paints.textShadows)
                    effect.join(shadowBounds(paint, glyphInfo.glyphBounds));

                glyphInfo.effectBounds = effect;
                if (!effect.isEmpty()) glyphInfo.contentBox = effect.makeOutset(1, 1).roundOut();
                return;
            }
        }
        for (const auto& run : glyphInfo.runs)
        {
            if (!run.font.getTypeface()) continue;
            auto scalar = getGlyphInfo(run.font, run.codepoint);
            computeGlyphLayerBounds(scalar, paints);
            if (!scalar.glyphBounds.isEmpty()) glyphInfo.glyphBounds.join(scalar.glyphBounds.makeOffset(run.x, 0));
            if (!scalar.outlineBounds.isEmpty()) glyphInfo.outlineBounds.join(scalar.outlineBounds.makeOffset(run.x, 0));
            if (!scalar.effectBounds.isEmpty()) glyphInfo.effectBounds.join(scalar.effectBounds.makeOffset(run.x, 0));
        }
        if (!glyphInfo.effectBounds.isEmpty())
            glyphInfo.contentBox = glyphInfo.effectBounds.makeOutset(1, 1).roundOut();
        return;
    }

    // 每个图层的范围取两者的并集：
    //   1. 由字形轮廓（SkFont::getPath）算出的范围
    //   2. skia 实际光栅化出的字形 mask 的范围（SkFont::getBounds，传入画笔时包含描边）。
    //      drawSimpleText 绘制的是经过 hinting 的 mask，形状会和未 hinting 的轮廓差 1~2px
    // 字形
    SkPath glyphPath;
    const SkGlyphID glyphID = glyphInfo.font.unicharToGlyph((SkUnichar)glyphInfo.codepoint);
    const bool hasPath = glyphInfo.font.getPath(glyphID, &glyphPath) && !glyphPath.isEmpty();
    glyphInfo.glyphBounds = glyphInfo.metricsBounds;
    if (hasPath)
        glyphInfo.glyphBounds.join(glyphPath.getBounds());

    SkRect effect = glyphInfo.glyphBounds;

    // 描边：按描边画笔生成描边后的路径（尖角连接在锐角处会伸出超过宽度的一半）
    if (paints.hasOutline)
    {
        SkPath strokePath;
        if (hasPath && skpathutils::FillPathWithPaint(glyphPath, paints.outline, &strokePath))
        {
            glyphInfo.outlineBounds = strokePath.getBounds();
        }
        else
        {
            // 没有字形轮廓（如位图字形）时按描边可能伸出的最大距离外扩
            const SkScalar radius = SkStrokeRec::GetInflationRadius(paints.outline, paints.outline.getStyle());
            glyphInfo.outlineBounds = glyphInfo.glyphBounds.makeOutset(radius, radius);
        }
        SkRect rasterBounds;
        glyphInfo.font.getBounds(&glyphID, 1, &rasterBounds, &paints.outline);
        glyphInfo.outlineBounds.join(rasterBounds);
        effect.join(glyphInfo.outlineBounds);

        for (auto& paint : paints.outlineShadows)
            effect.join(shadowBounds(paint, glyphInfo.outlineBounds));
    }

    for (auto& paint : paints.textShadows)
        effect.join(shadowBounds(paint, glyphInfo.glyphBounds));

    glyphInfo.effectBounds = effect;

    // 抗锯齿会让边缘所在的像素带上部分透明度，外扩 1px 后再取整，保证格子最外一圈完全透明
    constexpr SkScalar kAntiAliasMargin = 1;
    glyphInfo.contentBox = effect.makeOutset(kAntiAliasMargin, kAntiAliasMargin).roundOut();
}

SkFontStyle getFontStyle(bool isBold, bool isItalic)
{
    if (isBold && isItalic)
        return SkFontStyle::BoldItalic();
    if (isBold)
        return SkFontStyle::Bold();
    if (isItalic)
        return SkFontStyle::Italic();
    return SkFontStyle::Normal();
}

// 解析十六进制字符串为整数
int hexToInt(const std::string& hex, bool* ok)
{
    int value;
    std::istringstream iss(hex);
    iss >> std::hex >> value;
    if (iss.fail()) 
    {
        if (ok)
            *ok = false;
        return 0;
    }
    return value;
}

static std::unordered_map<std::string, SkColor> colorMap;

SkColor stringToSkColor(const std::string hex)
{
    //auto it = colorMap.find(hex);
    //if (it != colorMap.end())
    //    return it->second;

    if (hex.empty() || hex[0] != '#')
    {
        std::cerr << "invalid color: " << hex << std::endl;
        //colorMap.insert(std::make_pair(hex, SK_ColorBLACK));
        return SK_ColorBLACK;
    }
    std::string hex_color = hex;
    while (hex_color.size() < 9)
    {
        hex_color.append("F");
    }

    bool ok = true;
    int r = hexToInt(hex_color.substr(1, 2), &ok);  // Red
    int g = hexToInt(hex_color.substr(3, 2), &ok);  // Green
    int b = hexToInt(hex_color.substr(5, 2), &ok);  // Blue
    int a = hexToInt(hex_color.substr(7, 2), &ok);  // Alpha

    if (!ok)
    {
        std::cerr << "invalid color: " << hex << std::endl;
    }

    auto color = SkColorSetARGB((U8CPU)a, (U8CPU)r, (U8CPU)g, (U8CPU)b);
    //colorMap.insert(std::make_pair(hex, color));
    return color;
}

// 将 RGBA 转换为 #RRGGBBAA 格式的字符串
std::string rgbaToHex(int r, int g, int b, int a) {
    std::stringstream ss;

    // 设置输出为16进制，且宽度为2位，不足补0
    ss << "#"
        << std::hex << std::setw(2) << std::setfill('0') << (r & 0xFF)
        << std::setw(2) << std::setfill('0') << (g & 0xFF)
        << std::setw(2) << std::setfill('0') << (b & 0xFF)
        << std::setw(2) << std::setfill('0') << (a & 0xFF);

    return ss.str();
}


struct NameModePair
{
    const char* name;
    SkBlendMode mode;
};
// 混合模式映射
static NameModePair ModeMap[] = {
    { "Clear", SkBlendMode::kClear },
    { "Src", SkBlendMode::kSrc },
    { "Dst", SkBlendMode::kDst },
    { "SrcOver", SkBlendMode::kSrcOver },
    { "DstOver", SkBlendMode::kDstOver },
    { "SrcIn", SkBlendMode::kSrcIn },
    { "DstIn", SkBlendMode::kDstIn },
    { "SrcOut", SkBlendMode::kSrcOut },
    { "DstOut", SkBlendMode::kDstOut },
    { "SrcATop", SkBlendMode::kSrcATop },
    { "DstATop", SkBlendMode::kDstATop },
    { "Xor", SkBlendMode::kXor },
    { "Plus", SkBlendMode::kPlus },
    { "Modulate", SkBlendMode::kModulate },
    { "Screen", SkBlendMode::kScreen },
    { "Overlay", SkBlendMode::kOverlay },
    { "Darken", SkBlendMode::kDarken },
    { "Lighten", SkBlendMode::kLighten },
    { "ColorDodge", SkBlendMode::kColorDodge },
    { "ColorBurn", SkBlendMode::kColorBurn },
    { "HardLight", SkBlendMode::kHardLight },
    { "SoftLight", SkBlendMode::kSoftLight },
    { "Difference", SkBlendMode::kDifference },
    { "Exclusion", SkBlendMode::kExclusion },
    { "Multiply", SkBlendMode::kMultiply },
    { "Hue", SkBlendMode::kHue },
    { "Saturation", SkBlendMode::kSaturation },
    { "Color", SkBlendMode::kColor },
    { "Luminosity", SkBlendMode::kLuminosity },
    { "LastCoeffMode", SkBlendMode::kLastCoeffMode },
    { "LastSeparableMode", SkBlendMode::kLastSeparableMode },
    { "LastMode", SkBlendMode::kLastMode },
};

SkPaint createPaint(const std::string& color, const std::string& blend_mode)
{
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor(stringToSkColor(color));

    // 混合模式设置
    if (!blend_mode.empty())
    {
        for (auto i = 0; i < sizeof(ModeMap) / sizeof(ModeMap[0]); ++i)
        {
            if (blend_mode == ModeMap[i].name)
            {
                paint.setBlendMode(ModeMap[i].mode);
                break;
            }
        }
    }


    return paint;
}

// rect 为渐变的参考矩形（该图层在画布上的实际范围），begin/end 是相对 rect 的比例坐标
void setPaintShader(SkPaint& paint, const TextEffect& effect, const SkRect& rect)
{
    if (effect.effect_type == "linear_gradient")
    {
        auto& params = effect.linear_gradient;
        const SkScalar x = rect.left();
        const SkScalar y = rect.top();
        const SkScalar w = rect.width();
        const SkScalar h = rect.height();

        SkPoint pts[2]{ SkPoint::Make(x + w * params.begin.x, y + h * params.begin.y), SkPoint::Make(x + w * params.end.x, y + h * params.end.y) };

        std::vector<SkColor> colors;
        colors.reserve(params.colors.capacity());

        for (auto& color : params.colors)
            colors.push_back(stringToSkColor(color));

        // 至少两种颜色
        while (colors.size() < 2)
        {
            colors.push_back(SK_ColorBLACK);
        }

        if (params.pos.size() < 2)
        {
            auto shader = SkGradientShader::MakeLinear(pts, &colors[0], nullptr, (int)colors.size(), SkTileMode::kClamp);
            paint.setShader(shader);
        }
        else
        {
            auto shader = SkGradientShader::MakeLinear(pts, &colors[0], &params.pos[0], (int)std::min(colors.size(), params.pos.size()), SkTileMode::kClamp);
            paint.setShader(shader);
        }
    }
}

SkPaint createShadowPaint(const TextShadow& config)
{
    SkPaint paint = createPaint(config.color, config.blend_mode);
    // 创建外发光效果的滤镜
    auto filter = SkImageFilters::DropShadow(
        config.offsetx, config.offsety,         // X和Y方向的位移为0（居中发光）
        config.blur_radius, config.blur_radius, // 模糊半径（水平和垂直）
        stringToSkColor(config.color),          // 发光颜色
        nullptr                                 // 父滤镜为空
    );
    paint.setImageFilter(filter);
    return paint;
}

std::vector<SkPaint> createShadowPaints(const std::vector<TextShadow>& configs)
{
    if (configs.empty())
        return {};

    std::vector<SkPaint> paints;

    for (auto& config : configs)
    {
        paints.push_back(createShadowPaint(config));
    }
    return paints;
}

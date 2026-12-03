#pragma once

#include <include/core/SkCanvas.h>
#include <include/core/SkBitmap.h>
#include <include/core/SkPaint.h>
#include <include/core/SkTypeface.h>
#include <include/core/SkFont.h>
#include <include/core/SkPath.h>
#include <include/codec/SkCodec.h>
#include <include/core/SkStream.h>
#include <include/core/SkFontMetrics.h>
#include <include/encode/SkPngEncoder.h>
#include <include/core/SkFontMgr.h>

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>
#include <set>
#include "ajson.hpp"

constexpr int CURRENT_CONFIG_SCHEMA_VERSION = 1;

// A single source Unicode scalar can render a different string or use its own fonts.
struct CharacterMapping
{
    std::string character;
    // Empty means keep the source character (a fonts-only override).
    std::string text;
    std::vector<std::string> fonts;
};
AJSON(CharacterMapping, character, text, fonts);

struct PageConfig
{
    PageConfig()
    {
        fixed_width_alignment = false;
        text = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ!№;%:?*()_+-=.,/|\"'@#$^&{}[] ";
    }
	// 是否固定宽度对齐(按最大字符宽度)
    bool fixed_width_alignment;
    std::string text;
    // 非空时从该 UTF-8 文件读取文字，替代 text；相对路径基于项目配置文件目录。
    std::string text_file;
    std::vector<uint32_t> chars;
    std::vector<std::string> fonts;
    std::vector<CharacterMapping> character_mappings;
};
AJSON(PageConfig, fixed_width_alignment, text, text_file, chars, fonts, character_mappings);

struct Position
{
    Position()
    {
        x = y = 0.0f;
    }
    Position(float _x, float _y)
    {
        x = _x;
        y = _y;
    }
    float x;
    float y;
};
AJSON(Position, x, y);

// 线性渐变参数
struct LinearGradient
{
    LinearGradient()
    {
        begin = Position(0.5f, 1.0f);
        end = Position(0.5f, 0.0f);
    }
    // 起始位置
    Position begin;
    // 结束位置
    Position end;
    // 颜色（至少两个）
    std::vector<std::string> colors;
    // 颜色分布比例（默认线性分布）
    std::vector<float> pos;
};
AJSON(LinearGradient, begin, end, colors, pos);

struct TextEffect
{
    TextEffect()
    {
        effect_type = "none";
    }
    // 特效类型
    // linear_gradient 线性渐变
    std::string effect_type;

    // 线性渐变参数
    LinearGradient linear_gradient;
};
AJSON(TextEffect, effect_type, linear_gradient);

struct TextShadow
{
    TextShadow()
    {
        offsetx = 0;
        offsety = 0;
        blur_radius = 0.0f;
        color = "#ffffffff";
    }
    int offsetx;
    int offsety;
    float blur_radius;
    std::string color;
    std::string blend_mode;
    //TextEffect effect;  // 阴影暂时不支持effect
};
AJSON(TextShadow, offsetx, offsety, blur_radius, color, blend_mode);

struct TextStyle
{
    TextStyle()
    {
        font_size = 30;
        color = "#000000ff";
        is_bold = false;
        is_italic = false;
        outline_thickness = 0;
        outline_thickness_render_scale = 2.0f;
        outline_color = "#ffffffff";
    }

    // 文字大小
    int font_size;
    // 文字颜色
    std::string color;
    // 文字混合模式
    std::string blend_mode;

    // 文字阴影
    std::vector<TextShadow> shadows;
    // 文字特效
    TextEffect effect;
    // 背景颜色
    std::string background_color;
    // 是否加粗
    bool is_bold;
    // 是否倾斜
    bool is_italic;
    // 描边宽度
    int outline_thickness;
    // 描边绘制时缩放
    float outline_thickness_render_scale;
    // 描边颜色
    std::string outline_color;
    // 描边混合模式
    std::string outline_blend_mode;
    // 描边特效
    TextEffect outline_effect;
    // 描边阴影
    std::vector<TextShadow> outline_shadows;
};
AJSON(TextStyle, 
    font_size,
    color,
    blend_mode,
    shadows,
    effect,
    background_color,
    is_bold,
    is_italic,
    outline_thickness,
    outline_thickness_render_scale,
    outline_color,
    outline_blend_mode,
    outline_effect,
    outline_shadows
);

struct GenerateConfig
{
    GenerateConfig()
    {
        schema_version = CURRENT_CONFIG_SCHEMA_VERSION;
        use_gpu = true;
        spacing_glyph_x = 1;
        spacing_glyph_y = 1;
        auto_spacing = false;
        auto_line_height = false;
        // Keep the pre-feature rendering behavior for older projects.
        mapping_effect_scope = "legacy";
        mapping_text_spacing = 0;
        line_spacing = 0;
        glyph_padding_xadvance = 0;
        glyph_padding_yadvance = 0;
        glyph_padding_up = 0;
        glyph_padding_down = 0;
        glyph_padding_left = 0;
        glyph_padding_right = 0;
        padding_up = 0;
        padding_down = 0;
        padding_left = 0;
        padding_right = 0;
        power_of_two = true;
        max_width = 4096;
        max_height = 4096;
        max_memory_mb = 64;

        is_draw_debug = false;
        is_debug_draw_glyph_all_area = true;
        is_debug_draw_glyph_outline_thickness_area = false;
        is_debug_draw_glyph_raw_area = false;
        is_debug_draw_glyph_real_area = true;
        color_debug_draw_glyph_all_area = "#00FF00FF";
        color_debug_draw_glyph_outline_thickness_area = "#00FFFFFF";
        color_debug_draw_glyph_raw_area = "#FF0000FF";
        color_debug_draw_glyph_real_area = "#0000FFFF";
    }
    // Version of the serialized project schema.
    int schema_version;
    // 使用gpu渲染
    bool use_gpu;
    // 输出文件
    std::string output_file;
    // 字距请用 Cocos Label 的 spacingX（Cocos 不读 fnt info 里的 spacing）

    // 图集中相邻两个字的格子之间的横向间隔（像素）
    int spacing_glyph_x;
    // 图集中相邻两行格子之间的纵向间隔（像素）
    int spacing_glyph_y;

    // 自动留距：把描边、阴影的外扩范围计入步进和全局行高度。旧配置缺省关闭。
    bool auto_spacing;
    bool auto_line_height;

    // How effects are composed across the replacement text of one character mapping.
    // legacy preserves the prior per-scalar silhouette with phrase-wide gradients.
    std::string mapping_effect_scope;
    // Pixels inserted between rendered scalars in non-empty mapping replacement text.
    int mapping_text_spacing;

    // 行距：加到 lineHeight 上的像素数，可为负
    int line_spacing;

    // 每个字的 xadvance 额外增加的像素数（固定字距，也可以用 Label.spacingX）
    int glyph_padding_xadvance;
    // 每个字整体下移的像素数（加到 yoffset 上），可为负
    int glyph_padding_yadvance;

    // 每个字格子四周的额外留白（像素）。描边、阴影的范围已经自动计算，不需要再用它防止截断
    int glyph_padding_up;
    int glyph_padding_down;
    int glyph_padding_left;
    int glyph_padding_right;

    // 生成的图片距离顶部间距
    int padding_up;
    // 生成的图片距离底部间距
    int padding_down;
    // 生成的图片距离左边间距
    int padding_left;
    // 生成的图片距离右边间距
    int padding_right;
    // 为 true 时图集宽高取 2 的 n 次方
    bool power_of_two;
    // 输出图片最大宽度
    int max_width;
    // 输出图片最大高度（取 2 的幂之后也不能超过）
    int max_height;
    // 单页 RGBA8 原始像素内存上限（MiB），不含渲染临时内存
    int max_memory_mb;


    // 字体样式
    TextStyle text_style;

    std::vector<PageConfig> pages;


    // 是否绘制debug信息
    bool is_draw_debug;
    bool is_debug_draw_glyph_all_area;
    bool is_debug_draw_glyph_outline_thickness_area;
    bool is_debug_draw_glyph_raw_area;
    bool is_debug_draw_glyph_real_area;
    std::string color_debug_draw_glyph_all_area;
    std::string color_debug_draw_glyph_outline_thickness_area;
    std::string color_debug_draw_glyph_raw_area;
    std::string color_debug_draw_glyph_real_area;

};
AJSON(GenerateConfig,
    schema_version,
    use_gpu,
    output_file,
    spacing_glyph_x,
    spacing_glyph_y,
    auto_spacing,
    auto_line_height,
    mapping_effect_scope,
    mapping_text_spacing,
    line_spacing,
    glyph_padding_xadvance,
    glyph_padding_yadvance,
    glyph_padding_up,
    glyph_padding_down,
    glyph_padding_left,
    glyph_padding_right,
    padding_up,
    padding_right,
    padding_down,
    padding_left,
    power_of_two,
    max_width,
    max_height,
    max_memory_mb,
    is_draw_debug,
    is_debug_draw_glyph_all_area,
    is_debug_draw_glyph_outline_thickness_area,
    is_debug_draw_glyph_raw_area,
    is_debug_draw_glyph_real_area,
    color_debug_draw_glyph_all_area,
    color_debug_draw_glyph_outline_thickness_area,
    color_debug_draw_glyph_raw_area,
    color_debug_draw_glyph_real_area,
    text_style,
    pages
)

// A rendered scalar within one exported glyph; x is relative to its baseline origin.
struct GlyphRun
{
    char32_t codepoint = 0;
    SkFont font;
    SkScalar x = 0;
    SkScalar advance = 0;
    std::string name;
    std::string source;
    bool configured = false;
};

struct GlyphInfo
{
    char32_t codepoint = 0;
    SkFont font;
    std::vector<GlyphRun> runs;
    // In phrase mode, the union of the mapped run contours; remains one source glyph.
    SkPath phrasePath;
    bool phrasePathValid = false;

    // 以下坐标都以「基线上的笔起点」为原点，x 向右、y 向下（基线以上 y < 0）

    // 字形度量包围盒（SkFont::measureText），取不到字形轮廓时（如彩色 emoji）代替 glyphBounds
    SkRect metricsBounds = SkRect::MakeEmpty();
    // 字体步进（未取整）
    SkScalar advance = 0;

    // 各图层的包围盒，由 computeGlyphLayerBounds 计算；空白字符（如空格）全部为空
    // 字形：字形轮廓（SkFont::getPath）的包围盒 ∪ 实际绘制的字形 mask 的包围盒，也是文字渐变的参考矩形
    SkRect glyphBounds = SkRect::MakeEmpty();
    // 描边：按描边画笔（宽度、连接方式）生成的描边路径的包围盒 ∪ 实际绘制的描边 mask 的包围盒，
    // 也是描边渐变的参考矩形；没有描边时为空
    SkRect outlineBounds = SkRect::MakeEmpty();
    // 字形 ∪ 描边 ∪ 所有文字阴影和描边阴影
    SkRect effectBounds = SkRect::MakeEmpty();

    // effectBounds 外扩抗锯齿余量后取整（left/top 向下取整，right/bottom 向上取整），保证最外一圈像素是透明的
    SkIRect contentBox = SkIRect::MakeEmpty();
    // 最终包围盒：contentBox 再加上 glyph_padding_* 和固定宽度对齐的左右补齐，对应图集中的一格
    SkIRect box = SkIRect::MakeEmpty();

    // 以下为写入 fnt 的数据
    // 在图集中的位置
    int x = 0;
    int y = 0;
    // 在图集中占用的宽高（box 的宽高）
    int width = 0;
    int height = 0;
    // 绘制位置 = 光标 + xoffset；yoffset 从行顶算起
    int xoffset = 0;
    int yoffset = 0;
    // 光标在绘制完该字符后需要移动的距离
    int xadvance = 0;
    // 字符所在的纹理页面编号（用于多页面支持）
    int page = 0;
    // 指定颜色通道（比如 RGBA 格式中的 15 代表所有通道）
    int chnl = 15;
};

struct FntPage
{
    // 是否固定宽度对齐(按最大字符宽度)
    bool fixed_width_alignment;
    int width;
    int height;
    std::vector<GlyphInfo> glyphs;
    std::string fileName;
    // 对应 GenerateConfig::pages 中的下标（没有字的页不会生成，所以不一定等于本页在 FntInfo::pages 中的下标）
    int configIndex = 0;
};

struct FntInfo
{
    int fontSize;
    bool isBold;
    bool isItalic;
    bool useUnicode;
    int scaleH;
    bool useSmoothing;
    int aa;
    int paddingUp;
    int paddingRight;
    int paddingDown;
    int paddingLeft;
    int outlineThickness;

    int commonLineHeight;
    int base;

    std::vector<FntPage> pages;
};


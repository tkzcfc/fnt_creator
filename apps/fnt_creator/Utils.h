#pragma once

#include "Common.h"

std::string stringFormat(const char* format, ...);

// 不区分大小写判断 str 是否以 suffix 结尾
bool endsWithIgnoreCase(const std::string& str, const std::string& suffix);

enum class RecommendedGroup { Content, Style, Spacing, Atlas, Advanced };

// 新项目与各分组按钮共用同一套推荐参数。文字、字体及文件路径不受分组推荐影响。
GenerateConfig makeRecommendedConfig();
void applyRecommendedSettings(GenerateConfig& config, RecommendedGroup group, int pageIndex = 0);

int nextPOT(int x);

std::string getBasename(const std::string& path);

// 读取配置后修正不合法的值（命令行和编辑器共用）
void normalizeConfig(GenerateConfig& config);
void normalizeTextStyle(TextStyle& style);

// 本页所有字中最宽的一格，加上图集左右留白
int getMinWidth(const FntPage& page, const GenerateConfig& config);

// 排布的唯一实现：按给定图集宽度依次摆放本页所有字（要求 width/height 已算好），
// 写入每个字的 x/y，返回图集高度。计算图集尺寸和最终绘制都使用这里的结果
int layoutGlyphs(FntPage& page, const GenerateConfig& config, int atlasWidth);

// 稳定去重：先按 chars 数组顺序，再按 text 首次出现顺序；不按码点或字形尺寸排序。
std::vector<char32_t> collectCodepoints(const PageConfig& config);

// 获取字符的原始度量信息（度量包围盒和步进）
GlyphInfo getGlyphInfo(const SkFont& font, char32_t codepoint);

// 绘制一个字用到的所有画笔。计算包围盒和绘制共用同一份，保证两者一致
struct GlyphPaints
{
    // 是否绘制描边（outline_thickness > 0）
    bool hasOutline = false;
    // 描边画笔（kStroke_Style）
    SkPaint outline;
    // 描边阴影画笔：与描边画笔的样式、宽度、连接方式相同，阴影从描边外缘发出
    std::vector<SkPaint> outlineShadows;
    // 文字画笔
    SkPaint text;
    // 文字阴影画笔
    std::vector<SkPaint> textShadows;
};

GlyphPaints createGlyphPaints(const TextStyle& style);

// 计算字的各图层包围盒：glyphBounds、outlineBounds、effectBounds、contentBox
void computeGlyphLayerBounds(GlyphInfo& glyphInfo, const GlyphPaints& paints, bool groupRuns = false);

SkFontStyle getFontStyle(bool isBold, bool isItalic);

SkColor stringToSkColor(const std::string hex);

std::string rgbaToHex(int r, int g, int b, int a);

SkPaint createPaint(const std::string& color, const std::string& blend_mode);

void setPaintShader(SkPaint& paint, const TextEffect& config, const SkRect& rect);

std::vector<SkPaint> createShadowPaints(const std::vector<TextShadow>& configs);

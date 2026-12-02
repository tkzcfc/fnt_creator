#pragma once

#include <imgui.h>
#include <set>

// 主字体已构建后，使用系统字体补齐用户文字中的缺字（包括彩色 Emoji）。
// 仅在帧开始前调用；函数可能重新构建图集，之后需要重新上传字体纹理。
bool addUiFallbackGlyphs(ImFontAtlas& atlas, ImFont& font, const std::set<unsigned int>& codepoints);

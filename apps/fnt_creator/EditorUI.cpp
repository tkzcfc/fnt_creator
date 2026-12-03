// 编辑器界面。字段名和含义以 readme.md 的「配置说明」为准

#include "Editor.h"

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <cfloat>
#include <cctype>
#include <cmath>
#include "FontResolver.h"
#include "FontTools.h"
#include "Utils.h"

namespace fs = std::filesystem;
using namespace editor_io;

namespace
{
    // 混合模式：配置里的值和中文说明。空字符串表示默认（SrcOver）
    struct BlendModeName
    {
        const char* value;
        const char* zh;
    };
    const BlendModeName kBlendModes[] = {
        { "Clear", "清除" }, { "Src", "只保留源" }, { "Dst", "只保留目标" }, { "SrcOver", "正常" },
        { "DstOver", "画在下面" }, { "SrcIn", "源在目标内" }, { "DstIn", "目标在源内" }, { "SrcOut", "源在目标外" },
        { "DstOut", "目标在源外" }, { "SrcATop", "源在目标上" }, { "DstATop", "目标在源上" }, { "Xor", "异或" },
        { "Plus", "相加" }, { "Modulate", "调制" }, { "Screen", "滤色" }, { "Overlay", "叠加" },
        { "Darken", "变暗" }, { "Lighten", "变亮" }, { "ColorDodge", "颜色减淡" }, { "ColorBurn", "颜色加深" },
        { "HardLight", "强光" }, { "SoftLight", "柔光" }, { "Difference", "差值" }, { "Exclusion", "排除" },
        { "Multiply", "正片叠底" }, { "Hue", "色相" }, { "Saturation", "饱和度" }, { "Color", "颜色" },
        { "Luminosity", "明度" },
    };

    // 用 ImGui 绘制图集纹理前设置混合方式和纹理过滤。
    // GPU 渲染的纹理是预乘 alpha 的，ImGui 默认的混合方式按非预乘处理，需要改成 (ONE, ONE_MINUS_SRC_ALPHA)
    struct TextureDrawState
    {
        GLuint texture = 0;
        bool premultiplied = false;
        bool nearest = false;
    };
    TextureDrawState s_atlasDrawState;

    void textureDrawCallback(const ImDrawList*, const ImDrawCmd* cmd)
    {
        auto* state = static_cast<const TextureDrawState*>(cmd->UserCallbackData);
        glBlendFuncSeparate(state->premultiplied ? GL_ONE : GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glBindTexture(GL_TEXTURE_2D, state->texture);
        // 放大到 2 倍以上时按像素显示，方便查看每个像素
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, state->nearest ? GL_NEAREST : GL_LINEAR);
    }

    ImTextureID toImTexture(GLuint texture)
    {
        return (ImTextureID)(intptr_t)texture;
    }

    ImVec2 operator+(const ImVec2& a, const ImVec2& b) { return ImVec2(a.x + b.x, a.y + b.y); }
    ImVec2 operator-(const ImVec2& a, const ImVec2& b) { return ImVec2(a.x - b.x, a.y - b.y); }
    ImVec2 operator*(const ImVec2& a, float s) { return ImVec2(a.x * s, a.y * s); }

    bool parseCharsInput(const std::string& input, std::vector<uint32_t>& codepoints, std::string& error)
    {
        codepoints.clear();
        error.clear();
        if (input.empty())
        {
            error = "Enter characters or Unicode values such as U+1F60A.";
            return false;
        }

        std::vector<std::string> tokens;
        for (size_t begin = 0; begin < input.size();)
        {
            while (begin < input.size() && (std::isspace((unsigned char)input[begin]) || input[begin] == ',' || input[begin] == ';')) ++begin;
            if (begin == input.size()) break;
            size_t end = begin;
            while (end < input.size() && !std::isspace((unsigned char)input[end]) && input[end] != ',' && input[end] != ';') ++end;
            tokens.emplace_back(input.substr(begin, end - begin));
            begin = end;
        }
        const bool hasPrefix = std::any_of(tokens.begin(), tokens.end(), [](const std::string& token) {
            return (token.size() >= 2 && (token[0] == 'U' || token[0] == 'u') && token[1] == '+') ||
                (token.size() >= 2 && token[0] == '0' && (token[1] == 'x' || token[1] == 'X'));
        });
        if (hasPrefix)
        {
            for (const auto& token : tokens)
            {
                uint32_t cp = 0;
                if (!font_tools::parseUnicode(token, cp) || cp == 0 || cp == '\r' || cp == '\n')
                {
                    error = "Use valid Unicode scalar values, separated by spaces or commas.";
                    return false;
                }
                codepoints.push_back(cp);
            }
            return true;
        }

        try
        {
            for (char32_t cp : font_resolver::decodeUtf8(input))
            {
                if (cp == 0)
                {
                    error = "NUL cannot be added as a glyph.";
                    return false;
                }
                if (cp != U'\r' && cp != U'\n') codepoints.push_back((uint32_t)cp);
            }
        }
        catch (const std::exception& e)
        {
            error = e.what();
            return false;
        }
        if (codepoints.empty())
        {
            error = "The input does not contain a glyph.";
            return false;
        }
        return true;
    }
}

// ---------------------------------------------------------------------------
// 通用控件
// ---------------------------------------------------------------------------

void Editor::helpMarker(const char* zh, const char* en)
{
    // 每帧都取文字，罕见字在第一次显示时就能补进字体，不会等到鼠标悬停才缺字
    const char* text = tr(zh, en);
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

bool Editor::imguiColor(const char* label, std::string* color)
{
    SkColor skColor = stringToSkColor(*color);

    float vcolor[] = { SkColorGetR(skColor) / 255.0f, SkColorGetG(skColor) / 255.0f, SkColorGetB(skColor) / 255.0f, SkColorGetA(skColor) / 255.0f };
    if (ImGui::ColorEdit4(label, vcolor, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_DisplayHex))
    {
        *color = rgbaToHex((int)std::lround(vcolor[0] * 255), (int)std::lround(vcolor[1] * 255), (int)std::lround(vcolor[2] * 255), (int)std::lround(vcolor[3] * 255));
        return true;
    }
    return false;
}

bool Editor::imguiBlendMode(const char* label, std::string* mode)
{
    const char* defaultName = tr("默认（SrcOver 正常）", "Default (SrcOver)");

    int index = -1;
    for (int i = 0; i < IM_ARRAYSIZE(kBlendModes); ++i)
    {
        if (*mode == kBlendModes[i].value)
            index = i;
    }

    std::string preview;
    if (index >= 0)
    {
        const char* translated = tr(kBlendModes[index].zh, kBlendModes[index].value);
        preview = (m_language == "zh" && m_chinese)
            ? stringFormat("%s %s", kBlendModes[index].value, translated) : translated;
    }
    else if (mode->empty() || *mode == "Default")
        preview = defaultName;
    else
        preview = *mode; // 其他 skia 认识的别名（如 LastMode），原样显示

    bool changed = false;
    if (ImGui::BeginCombo(label, preview.c_str()))
    {
        if (ImGui::Selectable(defaultName, index < 0 && (mode->empty() || *mode == "Default")))
        {
            mode->clear();
            changed = true;
        }
        for (int i = 0; i < IM_ARRAYSIZE(kBlendModes); ++i)
        {
            const char* translated = tr(kBlendModes[i].zh, kBlendModes[i].value);
            std::string name = (m_language == "zh" && m_chinese)
                ? stringFormat("%s %s", kBlendModes[i].value, translated) : translated;
            if (ImGui::Selectable(name.c_str(), i == index))
            {
                *mode = kBlendModes[i].value;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}
bool Editor::imguiTextEffect(const char* id, TextEffect& effect)
{
    bool refresh = false;
    ImGui::PushID(id);

    bool enabled = effect.effect_type == "linear_gradient";
    if (ImGui::Checkbox(tr("渐变", "Gradient"), &enabled))
    {
        effect.effect_type = enabled ? "linear_gradient" : "none";
        refresh = true;
    }
    helpMarker("线性渐变。颜色从起点渐变到终点，起点和终点是相对每个字的范围的比例坐标。",
               "Linear gradient from the begin point to the end point, in coordinates relative to each glyph.");

    if (enabled)
    {
        auto& gradient = effect.linear_gradient;
        if (gradient.colors.size() < 2)
        {
            // 至少两个颜色。
            if (gradient.colors.empty())
                gradient.colors.push_back("#ffffffff");
            while (gradient.colors.size() < 2)
                gradient.colors.push_back("#000000ff");
            gradient.pos.clear();
            refresh = true;
        }

        bool customPos = gradient.pos.size() >= 2;
        if (customPos && gradient.pos.size() != gradient.colors.size())
        {
            gradient.pos.resize(gradient.colors.size(), 1.0f);
            refresh = true;
        }
        ImGui::Spacing();
        if (ImGui::Checkbox(tr("自定义颜色位置", "Custom color positions"), &customPos))
        {
            gradient.pos.clear();
            if (customPos)
            {
                const size_t n = gradient.colors.size();
                for (size_t i = 0; i < n; ++i)
                    gradient.pos.push_back(n > 1 ? (float)i / (float)(n - 1) : 0.0f);
            }
            refresh = true;
        }
        helpMarker("每个颜色在渐变中的位置（0~1）。不勾选时颜色均匀分布。",
                   "Position of each color in the gradient (0-1). Colors are evenly spaced when unchecked.");

        int removeIndex = -1;
        const auto tableFlags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp;
        if (ImGui::BeginTable("##gradient_stops", 4, tableFlags))
        {
            ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 1.2f);
            ImGui::TableSetupColumn(tr("颜色", "Color"), ImGuiTableColumnFlags_WidthStretch, 1.6f);
            ImGui::TableSetupColumn(tr("位置", "Position"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("##remove", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
            ImGui::TableHeadersRow();
            for (size_t i = 0; i < gradient.colors.size(); ++i)
            {
                ImGui::PushID((int)i);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::Text("%zu", i + 1);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-FLT_MIN);
                refresh |= imguiColor("##stop_color", &gradient.colors[i]);
                ImGui::TableNextColumn();
                if (customPos)
                {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    refresh |= ImGui::SliderFloat("##stop_position", &gradient.pos[i], 0.0f, 1.0f, "%.2f");
                }
                else
                {
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextDisabled("%.2f", (float)i / (float)(gradient.colors.size() - 1));
                }
                ImGui::TableNextColumn();
                ImGui::BeginDisabled(gradient.colors.size() <= 2);
                if (ImGui::Button("X", ImVec2(-FLT_MIN, 0)))
                    removeIndex = (int)i;
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                    ImGui::SetTooltip("%s", tr("删除色标（至少保留两个）", "Remove color stop (keep at least two)"));
                ImGui::EndDisabled();
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if (removeIndex >= 0)
        {
            gradient.colors.erase(gradient.colors.begin() + removeIndex);
            if (customPos)
                gradient.pos.erase(gradient.pos.begin() + removeIndex);
            refresh = true;
        }
        if (ImGui::Button(tr("添加颜色", "Add color")))
        {
            gradient.colors.push_back(gradient.colors.back());
            if (customPos)
                gradient.pos.push_back(1.0f);
            refresh = true;
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextUnformatted(tr("渐变方向", "Gradient direction"));
        helpMarker("起点和终点相对每个字的文字（或描边）范围：(0, 0) 为左上角，(1, 1) 为右下角。默认从底部中间 (0.5, 1) 渐变到顶部中间 (0.5, 0)。",
                   "Begin and end points are relative to the glyph (or outline) bounds: (0, 0) is top-left, (1, 1) is bottom-right. The default runs from bottom-center (0.5, 1) to top-center (0.5, 0).");
        if (ImGui::BeginTable("##gradient_points", 3, tableFlags))
        {
            ImGui::TableSetupColumn(tr("端点", "Point"), ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 3.5f);
            ImGui::TableSetupColumn("X", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Y", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();
            auto pointRow = [&](const char* label, const char* pointId, Position& point) {
                ImGui::PushID(pointId);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(label);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-FLT_MIN);
                refresh |= ImGui::SliderFloat("##x", &point.x, 0.0f, 1.0f, "%.2f");
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-FLT_MIN);
                refresh |= ImGui::SliderFloat("##y", &point.y, 0.0f, 1.0f, "%.2f");
                ImGui::PopID();
            };
            pointRow(tr("起点", "Begin"), "begin", gradient.begin);
            pointRow(tr("终点", "End"), "end", gradient.end);
            ImGui::EndTable();
        }
        if (ImGui::BeginTable("##gradient_directions", 3, ImGuiTableFlags_SizingStretchSame))
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (ImGui::Button(tr("向下", "Down"), ImVec2(-FLT_MIN, 0)))
            {
                gradient.begin = Position(0.5f, 0.0f);
                gradient.end = Position(0.5f, 1.0f);
                refresh = true;
            }
            ImGui::TableNextColumn();
            if (ImGui::Button(tr("向上", "Up"), ImVec2(-FLT_MIN, 0)))
            {
                gradient.begin = Position(0.5f, 1.0f);
                gradient.end = Position(0.5f, 0.0f);
                refresh = true;
            }
            ImGui::TableNextColumn();
            if (ImGui::Button(tr("向右", "Right"), ImVec2(-FLT_MIN, 0)))
            {
                gradient.begin = Position(0.0f, 0.5f);
                gradient.end = Position(1.0f, 0.5f);
                refresh = true;
            }
            ImGui::EndTable();
        }
    }

    ImGui::PopID();
    return refresh;
}

bool Editor::imguiTextShadows(const char* id, std::vector<TextShadow>& shadows)
{
    bool refresh = false;
    ImGui::PushID(id);

    if (ImGui::Button(tr("添加阴影", "Add shadow")))
    {
        TextShadow shadow;
        shadow.offsetx = 2;
        shadow.offsety = 2;
        shadow.blur_radius = 2.0f;
        shadow.color = "#000000ff";
        shadows.push_back(shadow);
        refresh = true;
    }

    if (shadows.empty())
    {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", tr("（无）", "(none)"));
    }
    else if (ImGui::BeginTabBar("##shadows", ImGuiTabBarFlags_FittingPolicyScroll))
    {
        int removeIndex = -1;
        int duplicateIndex = -1;
        for (size_t i = 0; i < shadows.size(); ++i)
        {
            auto& shadow = shadows[i];
            const std::string name = stringFormat("%d###shadow%d", (int)i + 1, (int)i);
            if (ImGui::BeginTabItem(name.c_str()))
            {
                ImGui::PushID((int)i);
                const auto flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp;
                if (ImGui::BeginTable("##shadow_properties", 2, flags))
                {
                    ImGui::TableSetupColumn("##property", ImGuiTableColumnFlags_WidthFixed,
                        ImGui::CalcTextSize(tr("偏移 X", "Offset X")).x + ImGui::GetFontSize() * 2.5f);
                    ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch);
                    auto propertyRow = [&](const char* label, const char* zhHelp, const char* enHelp) {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::AlignTextToFramePadding();
                        ImGui::TextUnformatted(label);
                        helpMarker(zhHelp, enHelp);
                        ImGui::TableNextColumn();
                        ImGui::SetNextItemWidth(-FLT_MIN);
                    };
                    propertyRow(tr("偏移 X", "Offset X"), "阴影横向偏移（像素），向右为正。", "Horizontal offset in pixels, positive to the right.");
                    refresh |= ImGui::DragInt("##offset_x", &shadow.offsetx, 0.2f, -200, 200);
                    propertyRow(tr("偏移 Y", "Offset Y"), "阴影纵向偏移（像素），向下为正。", "Vertical offset in pixels, positive downwards.");
                    refresh |= ImGui::DragInt("##offset_y", &shadow.offsety, 0.2f, -200, 200);
                    propertyRow(tr("模糊", "Blur"),
                        "模糊程度（skia 模糊的 sigma，像素），0 为不模糊。多个偏移为 0、颜色相同的阴影叠加可以做外发光。",
                        "Blur sigma in pixels, 0 means no blur. Stack several shadows with offset 0 and the same color for a glow.");
                    if (ImGui::DragFloat("##blur", &shadow.blur_radius, 0.1f, 0.0f, 100.0f, "%.1f"))
                    {
                        shadow.blur_radius = std::max(shadow.blur_radius, 0.0f);
                        refresh = true;
                    }
                    propertyRow(tr("颜色", "Color"), "阴影颜色，#RRGGBBAA。", "Shadow color, #RRGGBBAA.");
                    refresh |= imguiColor("##shadow_color", &shadow.color);
                    ImGui::EndTable();
                }

                ImGui::Spacing();
                ImGui::Separator();
                if (ImGui::BeginTable("##shadow_actions", 2, ImGuiTableFlags_SizingStretchSame))
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    if (ImGui::Button(tr("复制图层", "Duplicate layer"), ImVec2(-FLT_MIN, 0)))
                        duplicateIndex = (int)i;
                    ImGui::TableNextColumn();
                    if (ImGui::Button(tr("删除图层", "Remove layer"), ImVec2(-FLT_MIN, 0)))
                        removeIndex = (int)i;
                    ImGui::EndTable();
                }
                ImGui::PopID();
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();

        // 在遍历和绘制完成后只修改一次图层列表，删除末层也不会再次访问旧索引。
        if (duplicateIndex >= 0 && duplicateIndex < (int)shadows.size())
        {
            const TextShadow copy = shadows[duplicateIndex];
            shadows.insert(shadows.begin() + duplicateIndex + 1, copy);
            refresh = true;
        }
        else if (removeIndex >= 0 && removeIndex < (int)shadows.size())
        {
            shadows.erase(shadows.begin() + removeIndex);
            refresh = true;
        }
    }

    ImGui::PopID();
    return refresh;
}

// ---------------------------------------------------------------------------
// 设置窗口
// ---------------------------------------------------------------------------

void Editor::drawSettingsWindow()
{
    const char* zh[] = { "文字与字体", "效果配置", "效果预设", "字距与行距", "图集设置", "导出设置", "高级设置" };
    const char* en[] = { "Content & fonts", "Text effects", "Effect presets", "Character spacing", "Atlas settings", "Export settings", "Advanced settings" };
    const char* zhDesc[] = { "编辑字符内容与字体回退顺序。", "一键套用、快捷组合，或在专家模式精修文字效果。", "复用风格，或保存当前文字效果。", "控制字形步进与全局行高度。", "调整图集尺寸、间隔和留白。", "设置输出位置，生成 FNT 与 PNG。", "配置混合模式与字形调试选项。" };
    const char* enDesc[] = { "Characters and font fallback order.", "Choose a preset, combine simple effects, or refine every parameter in Expert mode.", "Apply a style or save your own preset.", "Glyph advance and global line height.", "Texture size, cell spacing and padding.", "Output location for FNT and PNG files.", "Blend modes and glyph diagnostics." };
    const int section = (int)m_section;
    ImGui::TextUnformatted(tr(zh[section], en[section]));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", tr(zhDesc[section], enDesc[section]));
    ImGui::PopStyleColor();
    bool refresh = false;
    bool styleRefresh = false;
    if (m_section != Section::Export)
    {
        ImGui::Spacing();
        if (ImGui::Button(tr("推荐设置", "Recommended settings")))
        {
            RecommendedGroup group = RecommendedGroup::Content;
            switch (m_section)
            {
            case Section::Content: group = RecommendedGroup::Content; break;
            case Section::Style:
            case Section::Presets: group = RecommendedGroup::Style; styleRefresh = true; break;
            case Section::Spacing: group = RecommendedGroup::Spacing; m_previewSpacingX = 0; break;
            case Section::Atlas: group = RecommendedGroup::Atlas; break;
            case Section::Advanced: group = RecommendedGroup::Advanced; styleRefresh = true; break;
            case Section::Export: break;
            }
            applyRecommendedSettings(m_config, group, m_showPage);
            refresh = true;
            setMessage(tr("已应用当前分组的推荐设置", "Applied recommended settings to this group"), false);
        }
        if (ImGui::IsItemHovered())
        {
            switch (m_section)
            {
            case Section::Content:
                ImGui::SetTooltip("%s", tr("保留文字、字体和页面，恢复自然比例宽度。", "Keep characters, fonts and pages; use proportional widths.")); break;
            case Section::Style:
            case Section::Presets:
                ImGui::SetTooltip("%s", tr("40px 白色文字、透明底色，无描边和阴影。覆盖本组外观参数。", "40px white text on a transparent background, without outlines or shadows. Replaces appearance settings.")); break;
            case Section::Spacing:
                ImGui::SetTooltip("%s", tr("自动容纳描边和阴影，额外字距、行距、下移与预览字距归零。", "Fit outlines and shadows automatically; reset extra spacing, line spacing, vertical shift and preview spacing.")); break;
            case Section::Atlas:
                ImGui::SetTooltip("%s", tr("2048px 最大宽度、2 的幂尺寸、1px 格子间隔、零额外留白。", "2048px max width, power-of-two dimensions, 1px cell gaps and no extra padding.")); break;
            case Section::Advanced:
                ImGui::SetTooltip("%s", tr("恢复正常混合模式和描边倍数，关闭调试绘制。", "Restore normal blending and outline scale; turn off debug drawing.")); break;
            case Section::Export: break;
            }
        }
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    // 每个功能保存自己的滚动位置，长面板不会挤走导航与预览。
    ImGui::PushID(section);
    ImGui::BeginChild("##section_content", ImVec2(0, 0));
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.51f);
    switch (m_section)
    {
    case Section::Content:
        drawTextSection(refresh);
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        drawFontSection(refresh);
        break;
    case Section::Style: drawStyleSection(styleRefresh); break;
    case Section::Presets: drawPresetSection(); break;
    case Section::Spacing: drawLayoutSection(refresh); break;
    case Section::Atlas: drawAtlasSettingsSection(refresh); break;
    case Section::Export: drawFileSection(); break;
    case Section::Advanced: drawAdvancedSection(refresh, styleRefresh); break;
    }
    if (styleRefresh)
    {
        m_currentPreset = -1;
        m_styleBeforePreset.reset();
        refresh = true;
    }
    if (refresh) markChanged();
    ImGui::PopItemWidth();
    ImGui::EndChild();
    ImGui::PopID();
}
void Editor::drawFileSection()
{
    const std::string project = m_configPath.empty() ? tr("尚未保存项目", "Project has not been saved") : pathToUtf8(m_configPath);
    ensureGlyphs(project);
    ImGui::TextDisabled("%s", tr("项目文件", "PROJECT FILE"));
    ImGui::TextWrapped("%s", project.c_str());
    ImGui::Spacing();
    // 输出文件
    if (ImGui::InputText(tr("输出文件", "Output file"), &m_config.output_file))
        markChanged(false);
    helpMarker("输出的 fnt 路径，同名生成 png，例如 out.fnt 生成 out.fnt 和 out.png（多页时为 out0.png、out1.png…）。"
               "编辑器里相对路径相对于配置文件所在目录（命令行里相对于当前工作目录）。",
               "Output fnt path; png files use the same name. In the editor a relative path is relative to the config file's directory.");
    if (!m_config.output_file.empty())
    {
        const std::string resolved = pathToUtf8(resolveOutputPath());
        ensureGlyphs(resolved);
        ImGui::TextWrapped(tr("将导出到：%s", "Exports to: %s"), resolved.c_str());
    }
    if (m_config.pages.size() > 1)
    {
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.2f, 1.0f), tr("共 %d 页：Cocos 只支持单页的 fnt", "%d pages: Cocos only supports single-page fnt files"), (int)m_config.pages.size());
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextDisabled("%s", tr("导出内容", "OUTPUT"));
    ImGui::BulletText("%s", tr("FNT 字形数据与 PNG 图集", "FNT glyph data and PNG textures"));
    ImGui::BulletText("%s", tr("包含项目中的所有页面", "Includes all project pages"));
    ImGui::BulletText("%s", tr("稳定字符顺序", "Stable character order"));
    helpMarker("按页面顺序生成；每页先按 chars 数组顺序，再按文字来源中首次出现的顺序。填写 text_file 时使用文件内容，否则使用内嵌 text。"
               "重复字符只保留第一次成功匹配的字形。图集从左到右、从上到下排列，FNT 记录使用相同顺序。"
               "本机相同配置和来源内容保持字符顺序；每次导出都会重新读取文字文件，文件内容变化时会更新结果。",
               "Pages follow project order; each page uses chars first, then first occurrences in its text source. "
               "A non-empty text_file replaces inline text. Duplicates keep the first successfully matched glyph. "
               "Atlas cells and FNT records share this order. The same local configuration and source content keep "
               "the same character order; every export rereads text files and reflects content changes.");
    ImGui::TextWrapped("%s", tr("导出使用「设置 → 渲染设备」选择的设备。预览仅显示当前页，导出会生成所有页面。", "Export uses the renderer selected in Settings and generates every project page."));
    ImGui::Spacing();
    ImGui::BeginDisabled(m_exporting);
    if (ImGui::Button(m_exporting ? tr("导出中…", "Exporting...") : tr("导出 FNT + PNG", "Export FNT + PNG"), ImVec2(-FLT_MIN, 0)))
        startExport();
    ImGui::EndDisabled();

}

void Editor::drawSaveAsPopup()
{
    const char* popupId = tr("另存为###save_as", "Save as###save_as");
    if (m_openSaveAs)
    {
        m_openSaveAs = false;
        m_saveAsPath = m_configPath.empty() ? std::string("config.json") : pathToUtf8(m_configPath);
        ImGui::OpenPopup(popupId);
    }

    if (!ImGui::BeginPopupModal(popupId, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;

    const std::string baseDir = pathToUtf8(configDir());
    ensureGlyphs(baseDir);
    ImGui::Text(tr("配置文件路径（相对路径相对于 %s）", "Config file path (relative to %s)"), baseDir.c_str());
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 32.0f);
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    const bool enter = ImGui::InputText("##save_as_path", &m_saveAsPath, ImGuiInputTextFlags_EnterReturnsTrue);
    ensureGlyphs(m_saveAsPath);

    fs::path target = pathFromUtf8(m_saveAsPath);
    if (!m_saveAsPath.empty())
    {
        if (target.is_relative())
            target = configDir() / target;
        if (!target.has_extension())
            target += ".json";
        target = target.lexically_normal();
    }

    std::error_code ec;
    const bool exists = !m_saveAsPath.empty() && fs::exists(target, ec);
    const bool dirExists = !m_saveAsPath.empty() && fs::is_directory(target.parent_path(), ec);
    if (!m_saveAsPath.empty())
        ImGui::TextDisabled(tr("将保存到：%s", "Will save to: %s"), pathToUtf8(target).c_str());
    if (exists)
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.2f, 1.0f), "%s", tr("文件已存在，保存会覆盖它", "The file exists and will be overwritten"));
    if (!m_saveAsPath.empty() && !dirExists)
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "%s", tr("目录不存在", "The directory does not exist"));
    if (!m_config.output_file.empty() && pathFromUtf8(m_config.output_file).is_relative())
        ImGui::TextDisabled("%s", tr("提示：输出文件是相对路径，换目录后导出位置也会跟着变。", "Note: the output file is relative, so the export location follows the config file."));

    ImGui::BeginDisabled(m_saveAsPath.empty() || !dirExists);
    if (ImGui::Button(exists ? tr("覆盖保存", "Overwrite") : tr("保存", "Save")) || (enter && dirExists && !exists))
    {
        if (saveConfigTo(target))
            ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(tr("取消", "Cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        ImGui::CloseCurrentPopup();

    ImGui::EndPopup();
}

void Editor::drawPresetSection()
{
    const char* preview = m_currentPreset >= 0 && m_currentPreset < (int)m_presets.size()
        ? m_presets[m_currentPreset].name.c_str()
        : tr("（选择预设）", "(choose a preset)");
    ensureGlyphs(preview);

    if (ImGui::BeginCombo(tr("预设", "Preset"), preview, ImGuiComboFlags_HeightLarge))
    {
        if (m_presets.empty())
            ImGui::TextDisabled("%s", tr("没有找到预设", "No presets found"));
        for (size_t i = 0; i < m_presets.size(); ++i)
        {
            ensureGlyphs(m_presets[i].name);
            ImGui::PushID((int)i);
            if (ImGui::Selectable(m_presets[i].name.c_str(), (int)i == m_currentPreset))
                applyPreset(i);
            if (ImGui::IsItemHovered())
            {
                const std::string source = m_presets[i].builtin
                    ? tr("内置预设（编译到程序中）", "Built-in preset (compiled into the editor)")
                    : pathToUtf8(m_presets[i].path);
                ImGui::SetTooltip("%s", source.c_str());
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(tr("刷新", "Refresh")))
        refreshPresets();
    helpMarker("选择预设只替换文字效果（text_style：字号、颜色、渐变、描边、阴影等），不改变页面、字体、字距和输出设置。"
               "内置风格编译在程序中；自定义风格从可执行文件旁 resources/presets/ 或配置文件旁 presets/ 动态读取。",
               "Applying a preset only replaces text_style (size, colors, gradient, outline, shadows...). Pages, fonts, spacing and output are kept. "
               "Built-in styles are compiled into the editor; custom JSON presets are loaded from resources/presets/ beside the executable or presets/ beside the config file.");

    if (m_styleBeforePreset)
    {
        if (ImGui::Button(tr("恢复应用预设前的效果", "Restore the effect before applying presets")))
        {
            m_config.text_style = *m_styleBeforePreset;
            m_styleBeforePreset.reset();
            m_currentPreset = -1;
            markChanged();
            setMessage(tr("已恢复应用预设前的效果", "Restored the effect"), false);
        }
    }

    if (ImGui::InputTextWithHint("##preset_name", tr("预设名称", "Preset name"), &m_newPresetName))
        m_presetOverwritePending = false;
    ensureGlyphs(m_newPresetName);
    if (ImGui::Button(tr("把当前效果保存为预设", "Save current effect as preset")))
        saveCurrentAsPreset(false);
    const std::string saveDir = pathToUtf8(presetSaveDir());
    ensureGlyphs(saveDir);
    helpMarker("把当前的文字效果（text_style）保存到可执行文件旁的 resources/presets/，刷新后即可使用。",
               "Save the current text_style into resources/presets/ beside the executable; refresh the list to use it.");
    ImGui::TextWrapped(tr("保存到：%s", "Saves to: %s"), saveDir.c_str());

    if (m_presetOverwritePending)
    {
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.2f, 1.0f), "%s", tr("已有同名预设。", "A preset with this name exists."));
        ImGui::SameLine();
        if (ImGui::SmallButton(tr("覆盖", "Overwrite")))
            saveCurrentAsPreset(true);
        ImGui::SameLine();
        if (ImGui::SmallButton(tr("取消", "Cancel")))
            m_presetOverwritePending = false;
    }
    ImGui::Spacing();
}
void Editor::drawTextSection(bool& refresh)
{
    const float fontSize = ImGui::GetFontSize();
    auto& pages = m_config.pages;

    if (pages.empty())
    {
        ImGui::TextDisabled("%s", tr("没有页面", "No pages"));
        if (ImGui::Button(tr("添加页", "Add page")))
        {
            pages.push_back(PageConfig());
            m_showPage = 0;
            refresh = true;
        }
        return;
    }
    m_showPage = std::clamp(m_showPage, 0, (int)pages.size() - 1);

    // 页面
    const std::string pageName = stringFormat(tr("第 %d 页（共 %d 页）", "Page %d of %d"), m_showPage + 1, (int)pages.size());
    ImGui::SetNextItemWidth(fontSize * 9.0f);
    if (ImGui::BeginCombo("##page", pageName.c_str()))
    {
        for (int i = 0; i < (int)pages.size(); ++i)
        {
            const std::string name = stringFormat(tr("第 %d 页###page%d", "Page %d###page%d"), i + 1, i);
            if (ImGui::Selectable(name.c_str(), i == m_showPage) && i != m_showPage)
            {
                m_showPage = i;
                m_previewSelected = -1;
                requestRender();
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button(tr("添加页", "Add page")))
    {
        pages.push_back(PageConfig());
        m_showPage = (int)pages.size() - 1;
        refresh = true;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(pages.size() <= 1);
    if (ImGui::Button(tr("删除本页", "Delete page")))
        ImGui::OpenPopup("##confirm_delete_page");
    ImGui::EndDisabled();
    helpMarker("每页生成一张 png，编辑器里只生成和显示当前页。Cocos 只支持单页的 fnt，多语言的字请放在同一页，在这一页的字体列表里按顺序列出各语言的字体。多个页包含同一个字时只保留第一个。",
               "Each page becomes one png; the editor only renders the current page. Cocos only supports single-page fnt files.");

    if (ImGui::BeginPopup("##confirm_delete_page"))
    {
        ImGui::Text(tr("删除第 %d 页？页面里的字和字体列表都会删除。", "Delete page %d with its text and fonts?"), m_showPage + 1);
        if (ImGui::Button(tr("删除", "Delete")))
        {
            pages.erase(pages.begin() + m_showPage);
            m_showPage = std::clamp(m_showPage, 0, (int)pages.size() - 1);
            m_previewSelected = -1;
            refresh = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("取消", "Cancel")))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (pages.empty())
        return;

    auto& page = pages[m_showPage];

    // 文字来源。文件读取在生成任务中进行，界面只展示主线程保存的结果快照。
    ImGui::Spacing();
    ImGui::TextUnformatted(tr("文字文件（可选）", "Text file (optional)"));
    helpMarker("填写 UTF-8 文字文件路径，可含 UTF-8 BOM；也可将 txt / text 文件拖到窗口。相对路径以配置文件所在目录为准；"
               "尚未保存的项目以当前工作目录为准。填写后，文件内容替代本页的内嵌 text，chars 仍可补充码点。"
               "按文件中首次出现的顺序去重，换行符不生成。可在编辑器中修改文字，并通过「保存到源文件」明确写回；"
               "也可在外部修改后点击「重新读取」。每次导出都会读取最新内容。清空路径即可恢复内嵌文字。",
               "Enter a UTF-8 text file path (an optional UTF-8 BOM is supported), or drop a txt / text file onto the window. "
               "Relative paths use the config directory, or the working directory for an unsaved project. "
               "File content replaces this page's inline text; chars can still add code points. First occurrences are kept "
               "and line breaks are skipped. Edit the text here and use Save to source file to write it back, or reload "
               "after editing externally. Every export reads the latest content. Clear the path to restore inline text.");
    ensureGlyphs(page.text_file);
    ImGui::SetNextItemWidth(-FLT_MIN);
    refresh |= ImGui::InputTextWithHint("##text_file", tr("留空使用内嵌文字", "Leave empty for inline text"), &page.text_file);

    if (!page.text_file.empty())
    {
        if (ImGui::Button(tr("重新读取", "Reload file")))
            requestRender();
        ImGui::SameLine();
        if (ImGui::Button(tr("使用内嵌文字", "Use inline text")))
        {
            page.text_file.clear();
            refresh = true;
        }
    }

    if (!page.text_file.empty())
    {
        fs::path textPath = pathFromUtf8(page.text_file);
        if (textPath.is_relative()) textPath = configDir() / textPath;
        std::error_code pathError;
        textPath = fs::absolute(textPath, pathError).lexically_normal();
        const std::string draftKey = pathError ? page.text_file : pathToUtf8(textPath);
        auto& draft = m_textFileDrafts[draftKey];

        auto loadDraft = [&]() {
            draft = TextFileEditDraft{};
            draft.open = true;
            std::error_code ec;
            draft.existed = fs::exists(textPath, ec);
            if (ec)
            {
                draft.error = stringFormat(tr("无法检查文件：%s", "Cannot inspect file: %s"), ec.message().c_str());
                return;
            }
            if (draft.existed)
            {
                if (!fs::is_regular_file(textPath, ec) || ec)
                {
                    draft.error = tr("文字来源不是普通文件。", "The text source is not a regular file.");
                    return;
                }
                if (!readFile(textPath, draft.originalBytes))
                {
                    draft.error = tr("无法读取文字来源。", "Cannot read the text source.");
                    return;
                }
                draft.hadBom = draft.originalBytes.compare(0, 3, "\xEF\xBB\xBF") == 0;
                draft.text = draft.hadBom ? draft.originalBytes.substr(3) : draft.originalBytes;
            }
            if (draft.text.find('\0') != std::string::npos)
            {
                draft.error = tr("文字文件包含 NUL，不能在编辑器中修改。", "The text file contains NUL and cannot be edited here.");
                return;
            }
            try
            {
                font_resolver::decodeUtf8(draft.text);
            }
            catch (const std::exception& e)
            {
                draft.error = stringFormat(tr("文字文件不是有效 UTF-8：%s", "The text file is not valid UTF-8: %s"), e.what());
                return;
            }
            draft.loaded = true;
            ensureGlyphs(draft.text);
        };

        if (!draft.open)
        {
            ImGui::BeginDisabled((bool)pathError);
            if (ImGui::Button(tr("在编辑器中修改源文件", "Edit source file here")))
            {
                if (draft.loaded) draft.open = true;
                else loadDraft();
            }
            ImGui::EndDisabled();
            if (pathError)
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "%s", pathError.message().c_str());
        }
        else
        {
            ImGui::Separator();
            ImGui::TextUnformatted(tr("编辑文字来源", "Edit text source"));
            if (draft.loaded)
            {
                if (draft.existed)
                    ImGui::TextWrapped(tr("文件：%s", "File: %s"), draftKey.c_str());
                else
                    ImGui::TextWrapped("%s", tr("文件尚不存在；保存时会创建它。", "The file does not exist yet; saving will create it."));
                const std::string originalText = draft.hadBom ? draft.originalBytes.substr(3) : draft.originalBytes;
                if (ImGui::InputTextMultiline("##text_file_editor", &draft.text,
                    ImVec2(-FLT_MIN, fontSize * 8.0f)))
                {
                    draft.dirty = draft.text != originalText;
                    draft.error.clear();
                    ensureGlyphs(draft.text);
                }
                ImGui::BeginDisabled(!draft.dirty || pathError);
                if (ImGui::Button(tr("保存到源文件", "Save to source file")))
                {
                    if (draft.text.find('\0') != std::string::npos)
                        draft.error = tr("文字不能包含 NUL 字符。", "Text cannot contain NUL characters.");
                    else
                    {
                        try
                        {
                            font_resolver::decodeUtf8(draft.text);
                            std::string currentBytes;
                            std::error_code ec;
                            const bool existsNow = fs::exists(textPath, ec);
                            if (ec)
                                draft.error = stringFormat(tr("无法检查文件：%s", "Cannot inspect file: %s"), ec.message().c_str());
                            else if (existsNow != draft.existed || (draft.existed &&
                                (!readFile(textPath, currentBytes) || currentBytes != draft.originalBytes)))
                                draft.error = tr("源文件在载入后已被外部修改；请重新载入后再保存。", "The source file changed after it was loaded; reload it before saving.");
                            else
                            {
                                std::string bytes = draft.hadBom ? std::string("\xEF\xBB\xBF") + draft.text : draft.text;
                                std::string writeError;
                                if (!writeFileAtomic(textPath, bytes, &writeError))
                                    draft.error = stringFormat(tr("保存失败：%s", "Save failed: %s"), writeError.c_str());
                                else
                                {
                                    draft.originalBytes = std::move(bytes);
                                    draft.existed = true;
                                    draft.dirty = false;
                                    draft.error.clear();
                                    requestRender();
                                    setMessage(tr("文字来源已保存", "Text source saved"), false);
                                }
                            }
                        }
                        catch (const std::exception& e)
                        {
                            draft.error = stringFormat(tr("文字不是有效 UTF-8：%s", "Text is not valid UTF-8: %s"), e.what());
                        }
                    }
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                if (ImGui::Button(tr("重新载入", "Reload")))
                    loadDraft();
                ImGui::SameLine();
                if (ImGui::Button(tr("关闭编辑器", "Close editor")))
                    draft.open = false;
                if (draft.dirty)
                    ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.2f, 1.0f), "%s",
                        tr("有未保存的文件修改。", "There are unsaved file edits."));
            }
            else
            {
                if (ImGui::Button(tr("重新载入", "Reload")))
                    loadDraft();
                ImGui::SameLine();
                if (ImGui::Button(tr("关闭编辑器", "Close editor")))
                    draft.open = false;
            }
            if (!draft.error.empty())
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "%s", draft.error.c_str());
        }
    }

    ImGui::Spacing();
    ImGui::TextUnformatted(page.text_file.empty() ? tr("要生成的字", "Characters") : tr("文件文字（去重预览）", "File characters (unique)"));
    helpMarker("要生成的字（UTF-8），重复的字只生成一次，换行符不生成。额外码点可在下方列表添加、删除和排序。"
               "文件预览只显示该文件内去重后的文字；最终生成时还会与 chars 及其他页面一起去重，并匹配可用字体。",
               "Characters to generate (UTF-8). Duplicates are generated once and line breaks are skipped. "
               "Add, remove or reorder extra code points in the list below. The file preview deduplicates this "
               "file only; generation also deduplicates against chars and other pages and matches available fonts.");
    if (m_result.valid && m_result.page == m_showPage)
        ImGui::TextDisabled(tr("已生成 %d 个字", "%d glyphs"), (int)m_result.glyphs.size());
    if (!page.chars.empty())
        ImGui::TextDisabled(tr("另有 %d 个码点（chars）", "+%d code points (chars)"), (int)page.chars.size());

    if (page.text_file.empty())
    {
        const bool textChanged = ImGui::InputTextMultiline("##text", &page.text, ImVec2(-FLT_MIN, fontSize * 6.0f));
        refresh |= textChanged;
        // Scanning the entire buffer every frame makes large text sources slow to edit.
        // Newly entered glyphs can be added after the widget has reported a change.
        if (textChanged)
            ensureGlyphs(page.text);
    }
    else
    {
        const TextFileInfo* source = nullptr;
        for (const auto& file : m_result.textFiles)
        {
            if (file.configIndex == m_showPage && file.file == page.text_file)
            {
                source = &file;
                break;
            }
        }
        if (!source)
        {
            ImGui::TextWrapped("%s", tr("等待读取文件…", "Waiting to read the file..."));
        }
        else
        {
            if (!source->resolvedPath.empty())
            {
                ensureGlyphs(source->resolvedPath);
                ImGui::TextWrapped(tr("读取位置：%s", "Reading from: %s"), source->resolvedPath.c_str());
            }
            if (!source->error.empty())
            {
                ensureGlyphs(source->error);
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.45f, 0.45f, 1.0f));
                ImGui::TextWrapped("%s", tr("文件读取失败，导出将停止。", "File could not be read; export will stop."));
                ImGui::TextWrapped("%s", source->error.c_str());
                ImGui::PopStyleColor();
            }
            else
            {
                ImGui::TextWrapped(tr("读取 %zu 个字符，去重后 %zu 个", "Read %zu characters; %zu unique"), source->characterCount, source->uniqueCount);
                ensureGlyphs(source->text);
                std::string preview = source->text;
                ImGui::InputTextMultiline("##file_characters", &preview, ImVec2(-FLT_MIN, fontSize * 6.0f), ImGuiInputTextFlags_ReadOnly);
            }
        }
    }

    const std::string charsHeader = stringFormat(tr("额外 Unicode 码点（%zu）###page_chars", "Extra Unicode code points (%zu)###page_chars"), page.chars.size());
    if (ImGui::CollapsingHeader(charsHeader.c_str()))
    {
        ImGui::TextWrapped("%s", tr("这些码点会补充到文字来源。可粘贴字符，或输入 U+1F60A、0x1F60A 等编码；支持逗号分隔。",
            "These code points are added to the text source. Paste characters or enter values such as U+1F60A or 0x1F60A; comma-separated values are supported."));
        ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 4.5f);
        const bool addOnEnter = ImGui::InputTextWithHint("##new_codepoints",
            tr("字符或 U+XXXX", "Characters or U+XXXX"), &m_newCharsInput, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (ImGui::SmallButton(tr("添加码点", "Add code points")) || addOnEnter)
        {
            std::vector<uint32_t> additions;
            if (parseCharsInput(m_newCharsInput, additions, m_newCharsError))
            {
                size_t added = 0;
                for (const uint32_t cp : additions)
                {
                    if (std::find(page.chars.begin(), page.chars.end(), cp) == page.chars.end())
                    {
                        page.chars.push_back(cp);
                        ++added;
                    }
                }
                if (added > 0)
                {
                    refresh = true;
                    m_newCharsInput.clear();
                    m_newCharsError.clear();
                }
                else
                    m_newCharsError = tr("输入的码点已全部存在。", "All entered code points are already present.");
            }
        }
        if (!m_newCharsError.empty())
            ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.4f, 1.0f), "%s", m_newCharsError.c_str());

        if (page.chars.empty())
            ImGui::TextDisabled("%s", tr("没有额外码点。", "No extra code points."));
        else
        {
            int moveFrom = -1;
            int moveTo = -1;
            int removeIndex = -1;
            ImGui::BeginChild("##codepoint_list", ImVec2(0, fontSize * 8.0f), true);
            if (ImGui::BeginTable("##codepoint_table", 4,
                ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp))
            {
                ImGui::TableSetupColumn(tr("码点", "Code point"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn(tr("字符", "Character"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn("##order", ImGuiTableColumnFlags_WidthFixed, fontSize * 4.5f);
                ImGui::TableSetupColumn("##remove", ImGuiTableColumnFlags_WidthFixed, fontSize * 4.0f);
                ImGui::TableHeadersRow();
                for (size_t i = 0; i < page.chars.size(); ++i)
                {
                    ImGui::PushID((int)i);
                    const uint32_t cp = page.chars[i];
                    const std::string label = font_tools::unicodeLabel(cp).empty()
                        ? stringFormat("U+%08X (%s)", cp, tr("无效", "invalid"))
                        : font_tools::unicodeLabel(cp);
                    const std::string character = cp < 0x20 || cp == 0x7F
                        ? tr("（控制字符）", "(control character)") : font_tools::encodeUtf8(cp);
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(label.c_str());
                    ImGui::TableNextColumn();
                    ensureGlyphs(character);
                    ImGui::TextUnformatted(character.c_str());
                    ImGui::TableNextColumn();
                    ImGui::BeginDisabled(i == 0);
                    if (ImGui::ArrowButton("##up", ImGuiDir_Up)) { moveFrom = (int)i; moveTo = (int)i - 1; }
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    ImGui::BeginDisabled(i + 1 == page.chars.size());
                    if (ImGui::ArrowButton("##down", ImGuiDir_Down)) { moveFrom = (int)i; moveTo = (int)i + 1; }
                    ImGui::EndDisabled();
                    ImGui::TableNextColumn();
                    if (ImGui::SmallButton(tr("删除", "Remove"))) removeIndex = (int)i;
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::EndChild();
            if (moveFrom >= 0)
            {
                std::swap(page.chars[(size_t)moveFrom], page.chars[(size_t)moveTo]);
                refresh = true;
            }
            if (removeIndex >= 0)
            {
                page.chars.erase(page.chars.begin() + removeIndex);
                refresh = true;
            }
        }
    }

    refresh |= ImGui::Checkbox(tr("等宽", "Fixed width"), &page.fixed_width_alignment);
    helpMarker("本页所有字的格子按最宽的字居中补齐，xadvance 取最大值。适合数字。",
               "All glyph cells of this page are padded to the widest glyph and use the largest xadvance. Useful for digits.");
}

void Editor::drawFontSection(bool& refresh)
{
    if (m_config.pages.empty())
        return;
    auto& fonts = m_config.pages[m_showPage].fonts;
    const float fontSize = ImGui::GetFontSize();

    ImGui::TextUnformatted(tr("字体", "Fonts"));
    helpMarker("字体文件路径、已安装的字体名、目录（如 fonts/，递归读取字体），或文件通配符（如 fonts/*.ttf，单层匹配）。相对路径基于配置目录。每个字依次尝试所列字体，最后回退到系统字体。也可以拖入字体文件。",
               "Font file paths, installed families, directories (fonts/, recursive), or file globs (fonts/*.ttf, one directory). "
               "Relative paths use the configuration directory. Fonts are tried in order, then system fallback. You can also drop font files here.");

    if (fonts.empty())
        ImGui::TextDisabled("%s", tr("（没有字体，全部使用系统字体）", "(no fonts, system fonts are used)"));

    int moveFrom = -1;
    int moveTo = -1;
    int removeIndex = -1;
    for (int i = 0; i < (int)fonts.size(); ++i)
    {
        ImGui::PushID(i);
        ImGui::BeginDisabled(i == 0);
        if (ImGui::ArrowButton("##up", ImGuiDir_Up))
        {
            moveFrom = i;
            moveTo = i - 1;
        }
        ImGui::EndDisabled();
        ImGui::SameLine(0.0f, 2.0f);
        ImGui::BeginDisabled(i + 1 == (int)fonts.size());
        if (ImGui::ArrowButton("##down", ImGuiDir_Down))
        {
            moveFrom = i;
            moveTo = i + 1;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ensureGlyphs(fonts[i]);
        ImGui::SetNextItemWidth(-(ImGui::CalcTextSize(tr("删除", "Remove")).x + ImGui::GetStyle().FramePadding.x * 2 + ImGui::GetStyle().ItemSpacing.x));
        refresh |= ImGui::InputText("##font", &fonts[i]);
        ImGui::SameLine();
        if (ImGui::SmallButton(tr("删除", "Remove")))
            removeIndex = i;

        if (m_result.page == m_showPage && std::find(m_result.failedFonts.begin(), m_result.failedFonts.end(), fonts[i]) != m_result.failedFonts.end())
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "%s", tr("加载失败：找不到这个文件，也没有这个名字的字体", "Failed to load: no such file or installed font"));
        ImGui::PopID();
    }
    if (moveFrom >= 0)
    {
        std::swap(fonts[moveFrom], fonts[moveTo]);
        refresh = true;
    }
    if (removeIndex >= 0)
    {
        fonts.erase(fonts.begin() + removeIndex);
        refresh = true;
    }

    ImGui::SetNextItemWidth(-fontSize * 3.5f);
    const bool enter = ImGui::InputTextWithHint("##new_font", tr("字体文件路径或字体名", "Font file path or font name"), &m_newFontPath, ImGuiInputTextFlags_EnterReturnsTrue);
    ensureGlyphs(m_newFontPath);
    ImGui::SameLine();
    if ((ImGui::SmallButton(tr("添加", "Add")) || enter) && !m_newFontPath.empty())
    {
        fonts.push_back(m_newFontPath);
        m_newFontPath.clear();
        refresh = true;
    }
    ImGui::Spacing();
    ImGui::Separator();
    drawCharacterMappings(refresh);
}

void Editor::drawLayoutSection(bool& refresh)
{
    const char* effectScope = m_config.mapping_effect_scope == "per_character"
        ? tr("每个替换字符", "Each replacement character")
        : (m_config.mapping_effect_scope == "whole_phrase"
            ? tr("整段映射文本", "Whole mapped phrase")
            : tr("兼容旧效果", "Legacy compatible"));
    if (ImGui::BeginCombo(tr("字符映射效果范围", "Character mapping effect scope"), effectScope))
    {
        const char* scopes[] = { "legacy", "per_character", "whole_phrase" };
        const char* zh[] = { "兼容旧效果", "每个替换字符", "整段映射文本" };
        const char* en[] = { "Legacy compatible", "Each replacement character", "Whole mapped phrase" };
        for (int i = 0; i < 3; ++i)
        {
            const bool selected = m_config.mapping_effect_scope == scopes[i];
            if (ImGui::Selectable(tr(zh[i], en[i]), selected))
            {
                m_config.mapping_effect_scope = scopes[i];
                refresh = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    helpMarker("兼容旧效果保留原来的描边轮廓和整段渐变。按每个替换字符会分别应用轮廓、渐变和阴影；整段映射文本会先合并字形轮廓，再统一应用效果，仍作为一个源字符写入 FNT。没有可用矢量轮廓的字形（如彩色位图字形）会退回兼容旧效果。",
        "Legacy mode preserves the former per-character silhouettes and phrase-wide gradients. Per-character mode applies outlines, gradients and shadows separately. Whole phrase unions the mapped glyph silhouettes before applying effects, while keeping one source glyph in the FNT. Glyphs without usable vector outlines, such as color bitmap glyphs, fall back to legacy rendering.");
    refresh |= ImGui::InputInt(tr("映射字符间距", "Mapped character spacing"), &m_config.mapping_text_spacing, 1, 5);
    if (m_config.mapping_text_spacing < -1000) m_config.mapping_text_spacing = -1000;
    if (m_config.mapping_text_spacing > 1000) m_config.mapping_text_spacing = 1000;
    helpMarker("仅作用于非空字符映射替换文本中相邻字符之间的间隔，单位为像素；负值会使字符重叠。",
        "Pixels inserted between adjacent characters in non-empty mapping replacement text. Negative values make characters overlap.");
    refresh |= ImGui::Checkbox(tr("自动字距（包含特效）", "Auto spacing (include effects)"), &m_config.auto_spacing);
    helpMarker("在字体原始步进上为描边和阴影的完整范围留距，结果写入 FNT。强发光需要更大的留距。关闭后使用字体原始步进。",
               "Add room for the full outline and shadow bounds to the original advance, also in the FNT. Strong glows need more room. Disable for the original font advance.");
    refresh |= ImGui::InputInt(tr("额外字距", "Extra advance"), &m_config.glyph_padding_xadvance);
    helpMarker("在原始或自动步进上额外增加的像素数。0 表示没有额外字距，Cocos Label.spacingX 建议保持 0。",
               "Pixels added to the original or automatic advance. 0 means no extra spacing. Keep Cocos Label.spacingX at 0 to match.");
    ImGui::Spacing();
    refresh |= ImGui::Checkbox(tr("自动行高（包含特效）", "Auto line height (include effects)"), &m_config.auto_line_height);
    helpMarker("按所有页面的字体、描边和阴影计算统一的基线与行高，避免上下行特效相互覆盖。关闭后只使用字体的 ascent/descent。",
               "Compute a shared baseline and line height from all fonts, outlines and shadows to keep effects on adjacent lines apart. Disable for font ascent/descent only.");
    refresh |= ImGui::InputInt(tr("额外行距", "Extra line spacing"), &m_config.line_spacing);
    helpMarker("加到自动或字体行高上的像素数，可为负。Cocos 中手动设置 lineHeight 会覆盖导出的行高。",
               "Pixels added to the automatic or font line height, may be negative. Setting lineHeight in Cocos overrides the exported value.");
    refresh |= ImGui::InputInt(tr("整体下移", "Move down"), &m_config.glyph_padding_yadvance);
    helpMarker("每个字整体下移的像素数（加到 yoffset 上），可为负。",
               "Pixels added to the yoffset of every glyph, may be negative.");
    if (m_result.valid)
        ImGui::TextDisabled("lineHeight = %d, base = %d", m_result.lineHeight, m_result.base);
}

void Editor::drawAtlasSettingsSection(bool& refresh)
{
    auto nonNegative = [&](const char* label, int* value)
    {
        if (ImGui::InputInt(label, value))
        {
            *value = std::max(*value, 0);
            refresh = true;
        }
    };

    ImGui::TextUnformatted(tr("格子留白", "Cell padding"));
    helpMarker("每个字的格子四周的额外留白（像素）。只扩大图集里的格子，同时从 xoffset / yoffset 中扣除，字在屏幕上的位置不变。"
               "描边、阴影的范围会自动计算，不需要用它防止截断。",
               "Extra padding around each glyph cell in pixels. Only the cell grows; the glyph stays at the same place on screen.");
    refresh |= ImGui::InputInt(tr("上##glyph", "Top##glyph"), &m_config.glyph_padding_up);
    refresh |= ImGui::InputInt(tr("下##glyph", "Bottom##glyph"), &m_config.glyph_padding_down);
    refresh |= ImGui::InputInt(tr("左##glyph", "Left##glyph"), &m_config.glyph_padding_left);
    refresh |= ImGui::InputInt(tr("右##glyph", "Right##glyph"), &m_config.glyph_padding_right);

    ImGui::TextUnformatted(tr("格子间隔", "Cell spacing"));
    helpMarker("图集里相邻格子之间的横向 / 纵向间隔（像素），不能小于 0。", "Horizontal / vertical gap between cells in pixels, at least 0.");
    nonNegative(tr("横向##spacing", "Horizontal##spacing"), &m_config.spacing_glyph_x);
    nonNegative(tr("纵向##spacing", "Vertical##spacing"), &m_config.spacing_glyph_y);

    ImGui::TextUnformatted(tr("图集留白", "Atlas padding"));
    helpMarker("图集四周的留白（像素），不能小于 0。", "Padding around the atlas in pixels, at least 0.");
    nonNegative(tr("上##atlas", "Top##atlas"), &m_config.padding_up);
    nonNegative(tr("下##atlas", "Bottom##atlas"), &m_config.padding_down);
    nonNegative(tr("左##atlas", "Left##atlas"), &m_config.padding_left);
    nonNegative(tr("右##atlas", "Right##atlas"), &m_config.padding_right);

    refresh |= ImGui::Checkbox(tr("宽高取 2 的 n 次方", "Power-of-two size"), &m_config.power_of_two);
    helpMarker("勾选时图集宽高取 2 的 n 次方。对应配置字段 power_of_two。",
               "Use power-of-two atlas sizes. This is the power_of_two field.");
    refresh |= ImGui::InputInt(tr("最大宽度", "Max width"), &m_config.max_width, 256, 1024);
    helpMarker("图集最大宽度（像素）。小于等于 0 时按 2048 处理。", "Maximum atlas width in pixels; 2048 when <= 0.");
    refresh |= ImGui::InputInt(tr("最大高度", "Max height"), &m_config.max_height, 256, 1024);
    helpMarker("图集最大高度（像素），默认 4096。取 2 的幂后超限也会停止生成，不回退到 CPU。小于等于 0 时使用默认值。",
               "Maximum atlas height in pixels, 4096 by default. Oversized atlases are rejected after power-of-two rounding, without CPU fallback. Values <= 0 use the default.");
    refresh |= ImGui::InputInt(tr("单页内存上限 (MiB)", "Memory limit per page (MiB)"), &m_config.max_memory_mb, 16, 64);
    helpMarker("单页 RGBA8 原始像素内存上限，默认 64 MiB，不含渲染临时内存。预览和导出都会在分配图集前检查；小于等于 0 时使用默认值。",
               "Maximum raw RGBA8 pixel memory per page, 64 MiB by default, excluding rendering overhead. Checked before atlas allocation for preview and export; values <= 0 use the default.");
}

void Editor::drawAdvancedSection(bool& refresh, bool& styleRefresh)
{
    auto& style = m_config.text_style;

    if (ImGui::SliderFloat(tr("描边画笔倍数", "Outline scale"), &style.outline_thickness_render_scale, 0.5f, 4.0f, "%.2f"))
    {
        style.outline_thickness_render_scale = std::max(style.outline_thickness_render_scale, 0.01f);
        styleRefresh = true;
    }
    helpMarker("outline_thickness_render_scale。实际画笔宽度 = 描边宽度 × 该值。画笔沿轮廓居中，向外伸出画笔宽度的一半，所以默认值 2 时描边向外伸出「描边宽度」像素。",
               "outline_thickness_render_scale. Stroke width = outline thickness x this value. The stroke is centered on the contour, so with 2 the outline extends by the thickness.");

    ImGui::Separator();
    ImGui::TextUnformatted(tr("混合模式", "Blend modes"));
    helpMarker("图层和下面已经画好的内容怎样混合。默认是 SrcOver（正常覆盖）。例如文字用 Clear 可以做镂空字。",
               "How a layer is blended with what is already drawn. SrcOver by default. For example Clear on the text makes hollow text.");
    styleRefresh |= imguiBlendMode(tr("文字", "Text"), &style.blend_mode);
    styleRefresh |= imguiBlendMode(tr("描边", "Outline"), &style.outline_blend_mode);
    for (size_t i = 0; i < style.shadows.size(); ++i)
    {
        ImGui::PushID((int)i);
        styleRefresh |= imguiBlendMode(stringFormat(tr("文字阴影 %d", "Text shadow %d"), (int)i + 1).c_str(), &style.shadows[i].blend_mode);
        ImGui::PopID();
    }
    for (size_t i = 0; i < style.outline_shadows.size(); ++i)
    {
        ImGui::PushID((int)(1000 + i));
        styleRefresh |= imguiBlendMode(stringFormat(tr("描边阴影 %d", "Outline shadow %d"), (int)i + 1).c_str(), &style.outline_shadows[i].blend_mode);
        ImGui::PopID();
    }

    ImGui::Separator();
    ImGui::TextUnformatted(tr("调试", "Debug"));
    refresh |= ImGui::Checkbox(tr("在图集上画调试框", "Draw debug boxes"), &m_config.is_draw_debug);
    helpMarker("在图集上画出每个字的格子和各图层范围。会画进导出的 png，导出前请关闭。下面的选项和颜色只在编辑器里有效，不保存到配置文件。",
               "Draw each glyph's cell and layer bounds on the atlas. They are also drawn into the exported png. The options below are editor-only.");
    if (m_config.is_draw_debug)
    {
        ImGui::Indent();
        refresh |= ImGui::Checkbox(tr("整格（含留白）", "Cell with padding"), &m_config.is_debug_draw_glyph_all_area);
        helpMarker("只在设置了格子留白时画。", "Only drawn when cell padding is set.");
        refresh |= imguiColor(tr("颜色##all", "Color##all"), &m_config.color_debug_draw_glyph_all_area);
        refresh |= ImGui::Checkbox(tr("内容范围", "Content bounds"), &m_config.is_debug_draw_glyph_real_area);
        refresh |= imguiColor(tr("颜色##real", "Color##real"), &m_config.color_debug_draw_glyph_real_area);
        refresh |= ImGui::Checkbox(tr("描边范围", "Outline bounds"), &m_config.is_debug_draw_glyph_outline_thickness_area);
        refresh |= imguiColor(tr("颜色##outline", "Color##outline"), &m_config.color_debug_draw_glyph_outline_thickness_area);
        refresh |= ImGui::Checkbox(tr("字形范围", "Glyph bounds"), &m_config.is_debug_draw_glyph_raw_area);
        refresh |= imguiColor(tr("颜色##raw", "Color##raw"), &m_config.color_debug_draw_glyph_raw_area);
        ImGui::Unindent();
    }
}
// ---------------------------------------------------------------------------
// 图集视图
// ---------------------------------------------------------------------------

void Editor::atlasViewRect(ImVec2& min, ImVec2& max) const
{
    min = m_atlasViewMin;
    max = m_atlasViewMax;
}

void Editor::fitAtlasToView(bool allowEnlarge)
{
    if (!m_result.valid || m_result.width <= 0 || m_result.height <= 0)
        return;

    ImVec2 min, max;
    atlasViewRect(min, max);
    const float margin = 20.0f;
    const float fbScale = std::max(ImGui::GetIO().DisplayFramebufferScale.x, 1.0f);
    const float availW = std::max(max.x - min.x - margin * 2.0f, 16.0f);
    const float availH = std::max(max.y - min.y - margin * 2.0f, 16.0f);
    // 缩放 1 表示图集的 1 个像素对应屏幕上 1 个物理像素
    float zoom = std::min(availW * fbScale / m_result.width, availH * fbScale / m_result.height);
    if (!allowEnlarge)
        zoom = std::min(zoom, 1.0f);
    m_atlasZoom = std::clamp(zoom, 0.02f, 32.0f);
    m_atlasPan = ImVec2(0.0f, 0.0f);
}

void Editor::setAtlasZoom(float zoom, const ImVec2& anchor)
{
    zoom = std::clamp(zoom, 0.02f, 32.0f);
    ImVec2 min, max;
    atlasViewRect(min, max);
    const ImVec2 viewCenter = (min + max) * 0.5f;
    // 保持鼠标下面的那个点不动
    const ImVec2 atlasCenter = viewCenter + m_atlasPan;
    const float ratio = zoom / m_atlasZoom;
    const ImVec2 newCenter = anchor - (anchor - atlasCenter) * ratio;
    m_atlasPan = newCenter - viewCenter;
    m_atlasZoom = zoom;
}

void Editor::drawAtlasView()
{
    ImGuiIO& io = ImGui::GetIO();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.06f, 0.075f, 0.10f, 1));
    ImGui::BeginChild("##atlas_canvas", ImVec2(0, 0), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 min = ImGui::GetWindowPos();
    const ImVec2 max = min + ImGui::GetWindowSize();
    if (max.x - min.x != m_atlasViewMax.x - m_atlasViewMin.x || max.y - min.y != m_atlasViewMax.y - m_atlasViewMin.y)
        m_atlasNeedFit = true;
    m_atlasViewMin = min;
    m_atlasViewMax = max;
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 viewCenter = (min + max) * 0.5f;
    // 透明图集使用低对比度棋盘，便于查看浅色、深色和半透明字形。
    const float cell = ImGui::GetFontSize();
    for (float y = min.y; y < max.y; y += cell)
        for (float x = min.x; x < max.x; x += cell)
        {
            const int index = (int)((x - min.x) / cell) + (int)((y - min.y) / cell);
            drawList->AddRectFilled(ImVec2(x, y), ImVec2(std::min(x + cell, max.x), std::min(y + cell, max.y)),
                index % 2 ? IM_COL32(24, 29, 37, 255) : IM_COL32(29, 35, 44, 255));
        }
    ImGui::InvisibleButton("##atlas_interaction", max - min, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const bool canvasHovered = ImGui::IsItemHovered();
    if (!m_result.valid || !m_texture || m_texture->texture_id() == 0)
    {
        const char* text = (m_fntRenderBusy || m_needReRender)
            ? tr("正在生成图集…", "Rendering atlas...")
            : (m_config.pages.empty() ? tr("添加页面以开始设计", "Add a page to get started") : tr("请在文字与字体中添加可生成的字符", "Add characters in Content to create an atlas"));
        drawList->AddText(viewCenter - ImGui::CalcTextSize(text) * 0.5f, ImGui::GetColorU32(ImGuiCol_TextDisabled), text);
    }
    else
    {
        if (m_atlasNeedFit)
        {
            m_atlasNeedFit = false;
            fitAtlasToView(false);
        }
        if (canvasHovered)
        {
            if (io.MouseWheel != 0) setAtlasZoom(m_atlasZoom * std::pow(1.15f, io.MouseWheel), io.MousePos);
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) fitAtlasToView(true);
        }
        if (ImGui::IsItemActive() && (ImGui::IsMouseDragging(ImGuiMouseButton_Left) || ImGui::IsMouseDragging(ImGuiMouseButton_Right) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle)))
        {
            m_atlasPan = m_atlasPan + io.MouseDelta;
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        }
        const float fbScale = std::max(io.DisplayFramebufferScale.x, 1.0f);
        const ImVec2 size = ImVec2((float)m_texture->width(), (float)m_texture->height()) * (m_atlasZoom / fbScale);
        const ImVec2 topLeft = viewCenter + m_atlasPan - size * 0.5f;
        const ImVec2 bottomRight = topLeft + size;
        s_atlasDrawState.texture = m_texture->texture_id();
        s_atlasDrawState.premultiplied = m_texture->hasPremultipliedAlpha();
        s_atlasDrawState.nearest = m_atlasZoom >= 2;
        drawList->AddCallback(textureDrawCallback, &s_atlasDrawState);
        drawList->AddImage(toImTexture(m_texture->texture_id()), topLeft, bottomRight);
        drawList->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
        drawList->AddRect(topLeft - ImVec2(1, 1), bottomRight + ImVec2(1, 1), IM_COL32(117, 150, 167, 140));
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void Editor::drawAtlasToolbar()
{
    const float unit = ImGui::GetFontSize();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(tr("图集预览", "ATLAS"));
    ImGui::SameLine();
    ImGui::TextDisabled("%.0f%%", m_atlasZoom * 100);
    ImGui::SameLine(std::max(unit * 10, ImGui::GetContentRegionAvail().x - unit * 4));
    ImGui::BeginDisabled(!m_result.valid);
    if (ImGui::Button(tr("适应", "Fit"))) m_atlasNeedFit = true;
    ImGui::SameLine();
    if (ImGui::Button("1:1"))
    {
        ImVec2 min, max;
        atlasViewRect(min, max);
        setAtlasZoom(1, (min + max) * 0.5f);
        m_atlasNeedFit = false;
    }
    ImGui::EndDisabled();
    helpMarker("在图集中滚动缩放，拖动平移，双击适应画布。1:1 对应物理像素。",
        "Scroll to zoom, drag to pan, double-click to fit. 1:1 uses physical pixels.");
    ImGui::Separator();
}

// ---------------------------------------------------------------------------
// 排版预览：按 Cocos 的规则用生成的 fnt 数据排版
// ---------------------------------------------------------------------------

// 图集底色会被烘焙进每个字形，预览和导出必须保持一致。
bool Editor::drawGlyphBackgroundControls()
{
    bool changed = imguiColor(tr("字形底色", "Glyph background"), &m_config.text_style.background_color);
    const SkColor color = stringToSkColor(m_config.text_style.background_color);
    float opacity = SkColorGetA(color) * 100.0f / 255.0f;
    if (ImGui::SliderFloat(tr("底色不透明度", "Background opacity"), &opacity, 0.0f, 100.0f, "%.0f%%"))
    {
        m_config.text_style.background_color = rgbaToHex(SkColorGetR(color), SkColorGetG(color), SkColorGetB(color), (int)std::lround(opacity * 255.0f / 100.0f));
        changed = true;
    }
    ImGui::BeginDisabled(opacity == 0);
    if (ImGui::Button(tr("一键透明（去掉矩形）", "Clear background rectangles")))
    {
        m_config.text_style.background_color = rgbaToHex(SkColorGetR(color), SkColorGetG(color), SkColorGetB(color), 0);
        changed = true;
    }
    ImGui::EndDisabled();
    return changed;
}

void Editor::drawPreviewBackgroundControls()
{
    ImGui::PushItemWidth(ImGui::GetFontSize() * 12);
    ImGui::TextDisabled("%s", tr("字形底色 · 影响图集和导出", "Glyph background - also exported"));
    if (drawGlyphBackgroundControls())
    {
        m_currentPreset = -1;
        m_styleBeforePreset.reset();
        markChanged();
    }
    ImGui::Separator();
    ImGui::TextDisabled("%s", tr("画布背景 · 仅预览", "Canvas background - preview only"));
    ImGui::ColorEdit3(tr("画布颜色", "Canvas color"), m_previewBgColor, ImGuiColorEditFlags_DisplayHex);
    ImGui::PopItemWidth();
}

// 编辑器界面。字段名和含义以 readme.md 的「配置说明」为准

#include "Editor.h"

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <cfloat>
#include <cmath>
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
    TextureDrawState s_previewDrawState;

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

    std::string codepointToUtf8(uint32_t c)
    {
        std::string s;
        if (c < 0x80)
        {
            s += (char)c;
        }
        else if (c < 0x800)
        {
            s += (char)(0xC0 | (c >> 6));
            s += (char)(0x80 | (c & 0x3F));
        }
        else if (c < 0x10000)
        {
            s += (char)(0xE0 | (c >> 12));
            s += (char)(0x80 | ((c >> 6) & 0x3F));
            s += (char)(0x80 | (c & 0x3F));
        }
        else
        {
            s += (char)(0xF0 | (c >> 18));
            s += (char)(0x80 | ((c >> 12) & 0x3F));
            s += (char)(0x80 | ((c >> 6) & 0x3F));
            s += (char)(0x80 | (c & 0x3F));
        }
        return s;
    }

    std::vector<uint32_t> decodeUtf8(const std::string& text)
    {
        std::vector<uint32_t> result;
        size_t i = 0;
        while (i < text.size())
        {
            const unsigned char c = (unsigned char)text[i];
            uint32_t cp = 0;
            int extra = 0;
            if (c < 0x80) { cp = c; extra = 0; }
            else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
            else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
            else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
            else { ++i; continue; }

            // 末尾不完整的字节序列直接丢弃
            if (i + extra >= text.size())
                break;
            bool ok = true;
            for (int k = 1; k <= extra; ++k)
            {
                const unsigned char cc = (unsigned char)text[i + k];
                if ((cc & 0xC0) != 0x80)
                {
                    ok = false;
                    break;
                }
                cp = (cp << 6) | (cc & 0x3F);
            }
            i += ok ? extra + 1 : 1;
            if (ok)
                result.push_back(cp);
        }
        return result;
    }

    ImVec2 operator+(const ImVec2& a, const ImVec2& b) { return ImVec2(a.x + b.x, a.y + b.y); }
    ImVec2 operator-(const ImVec2& a, const ImVec2& b) { return ImVec2(a.x - b.x, a.y - b.y); }
    ImVec2 operator*(const ImVec2& a, float s) { return ImVec2(a.x * s, a.y * s); }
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
        preview = m_useChinese ? stringFormat("%s %s", kBlendModes[index].value, tr(kBlendModes[index].zh, "")) : kBlendModes[index].value;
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
            std::string name = m_useChinese ? stringFormat("%s %s", kBlendModes[i].value, tr(kBlendModes[i].zh, "")) : kBlendModes[i].value;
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
        ImGui::Indent();

        if (gradient.colors.size() < 2)
        {
            // 至少两个颜色
            if (gradient.colors.empty())
                gradient.colors.push_back("#ffffffff");
            while (gradient.colors.size() < 2)
                gradient.colors.push_back("#000000ff");
            gradient.pos.clear();
            refresh = true;
        }

        // 自定义颜色位置时 pos 和 colors 一一对应，否则清空 pos（均匀分布）
        bool customPos = gradient.pos.size() >= 2;
        if (customPos && gradient.pos.size() != gradient.colors.size())
        {
            gradient.pos.resize(gradient.colors.size(), 1.0f);
            refresh = true;
        }

        int removeIndex = -1;
        for (size_t i = 0; i < gradient.colors.size(); ++i)
        {
            ImGui::PushID((int)i);
            refresh |= imguiColor(stringFormat(tr("颜色 %d", "Color %d"), (int)i + 1).c_str(), &gradient.colors[i]);
            if (gradient.colors.size() > 2)
            {
                ImGui::SameLine();
                if (ImGui::SmallButton(tr("删除", "Remove")))
                    removeIndex = (int)i;
            }
            if (customPos)
            {
                ImGui::Indent();
                refresh |= ImGui::SliderFloat(tr("位置", "Position"), &gradient.pos[i], 0.0f, 1.0f, "%.2f");
                ImGui::Unindent();
            }
            ImGui::PopID();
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

        float begin[2] = { gradient.begin.x, gradient.begin.y };
        if (ImGui::SliderFloat2(tr("起点", "Begin"), begin, 0.0f, 1.0f, "%.2f"))
        {
            gradient.begin = Position(begin[0], begin[1]);
            refresh = true;
        }
        helpMarker("渐变起点，相对每个字的文字（或描边）范围的比例坐标：(0, 0) 为左上角，(1, 1) 为右下角。默认 (0.5, 1)，即底部中间。",
                   "Gradient begin point relative to the glyph (or outline) bounds: (0, 0) is top-left, (1, 1) is bottom-right. Default (0.5, 1).");
        float end[2] = { gradient.end.x, gradient.end.y };
        if (ImGui::SliderFloat2(tr("终点", "End"), end, 0.0f, 1.0f, "%.2f"))
        {
            gradient.end = Position(end[0], end[1]);
            refresh = true;
        }
        helpMarker("渐变终点，坐标含义同起点。默认 (0.5, 0)，即顶部中间。",
                   "Gradient end point, same coordinates as the begin point. Default (0.5, 0).");

        // 常用方向
        if (ImGui::SmallButton(tr("上→下", "Top to bottom")))
        {
            gradient.begin = Position(0.5f, 0.0f);
            gradient.end = Position(0.5f, 1.0f);
            refresh = true;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(tr("下→上", "Bottom to top")))
        {
            gradient.begin = Position(0.5f, 1.0f);
            gradient.end = Position(0.5f, 0.0f);
            refresh = true;
        }
        if (ImGui::SmallButton(tr("左→右", "Left to right")))
        {
            gradient.begin = Position(0.0f, 0.5f);
            gradient.end = Position(1.0f, 0.5f);
            refresh = true;
        }

        ImGui::Unindent();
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

                refresh |= ImGui::DragInt(tr("偏移 X", "Offset X"), &shadow.offsetx, 0.2f, -200, 200);
                helpMarker("阴影横向偏移（像素），向右为正。", "Horizontal offset in pixels, positive to the right.");
                refresh |= ImGui::DragInt(tr("偏移 Y", "Offset Y"), &shadow.offsety, 0.2f, -200, 200);
                helpMarker("阴影纵向偏移（像素），向下为正。", "Vertical offset in pixels, positive downwards.");
                if (ImGui::DragFloat(tr("模糊", "Blur"), &shadow.blur_radius, 0.1f, 0.0f, 100.0f, "%.1f"))
                {
                    shadow.blur_radius = std::max(shadow.blur_radius, 0.0f);
                    refresh = true;
                }
                helpMarker("模糊程度（skia 模糊的 sigma，像素），0 为不模糊。多个偏移为 0、颜色相同的阴影叠加可以做外发光。",
                           "Blur sigma in pixels, 0 means no blur. Stack several shadows with offset 0 and the same color for a glow.");
                refresh |= imguiColor(tr("颜色", "Color"), &shadow.color);
                helpMarker("阴影颜色，#RRGGBBAA。", "Shadow color, #RRGGBBAA.");

                if (ImGui::SmallButton(tr("复制这个阴影", "Duplicate")))
                    duplicateIndex = (int)i;
                ImGui::SameLine();
                if (ImGui::SmallButton(tr("删除这个阴影", "Remove")))
                    removeIndex = (int)i;

                ImGui::PopID();
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();

        if (duplicateIndex >= 0)
        {
            shadows.insert(shadows.begin() + duplicateIndex + 1, shadows[duplicateIndex]);
            refresh = true;
        }
        else if (removeIndex >= 0)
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
    const char* zh[] = { "文字与字体", "外观效果", "效果预设", "字距与行距", "图集设置", "导出设置", "高级设置" };
    const char* en[] = { "Content & fonts", "Appearance", "Effect presets", "Character spacing", "Atlas settings", "Export settings", "Advanced settings" };
    const char* zhDesc[] = { "编辑字符内容与字体回退顺序。", "调整填充、描边、渐变和阴影。", "复用风格，或保存当前文字效果。", "控制字形步进与全局行高度。", "调整图集尺寸、间隔和留白。", "设置输出位置，生成 FNT 与 PNG。", "配置混合模式与字形调试选项。" };
    const char* enDesc[] = { "Characters and font fallback order.", "Fill, outlines, gradients and shadows.", "Apply a style or save your own preset.", "Glyph advance and global line height.", "Texture size, cell spacing and padding.", "Output location for FNT and PNG files.", "Blend modes and glyph diagnostics." };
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
                ImGui::SetTooltip("%s", pathToUtf8(m_presets[i].path).c_str());
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(tr("刷新", "Refresh")))
        refreshPresets();
    helpMarker("选择预设只替换文字效果（text_style：字号、颜色、渐变、描边、阴影等），不改变页面、字体、字距和输出设置。"
               "预设是程序目录和配置文件目录下 presets/ 里的 json 文件。",
               "Applying a preset only replaces text_style (size, colors, gradient, outline, shadows...). Pages, fonts, spacing and output are kept. "
               "Presets are the json files in presets/ next to the program and the config file.");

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
    helpMarker("把当前的文字效果（text_style）保存到 presets/ 目录。打开了配置文件时保存到配置文件所在目录，否则保存到程序目录。",
               "Save the current text_style into presets/ next to the config file (or next to the program when no file is open).");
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

    // 文字
    ImGui::TextUnformatted(tr("要生成的字", "Characters"));
    helpMarker("要生成的字（UTF-8），重复的字只生成一次，换行符不生成。需要用码点补充的字（chars 字段）请在配置文件里填写。",
               "Characters to generate (UTF-8). Duplicates are generated once. Code points (the chars field) can be added in the config file.");
    if (m_result.valid && m_result.page == m_showPage)
    {
        ImGui::SameLine();
        ImGui::TextDisabled(tr("已生成 %d 个字", "%d glyphs"), (int)m_result.glyphs.size());
    }
    if (!page.chars.empty())
    {
        ImGui::SameLine();
        ImGui::TextDisabled(tr("另有 %d 个码点（chars）", "+%d code points (chars)"), (int)page.chars.size());
    }
    ensureGlyphs(page.text);
    refresh |= ImGui::InputTextMultiline("##text", &page.text, ImVec2(-FLT_MIN, fontSize * 6.0f));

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
    helpMarker("字体文件路径或已安装的字体名。每个字按顺序使用第一个包含它的字体，都没有时使用系统字体。也可以把 ttf / otf / ttc 文件拖进窗口，加到当前页。",
               "Font file paths or installed font names. Each character uses the first font that contains it, then a system font. "
               "You can also drop ttf / otf / ttc files onto the window.");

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
}

void Editor::drawStyleSection(bool& refresh)
{
    auto& style = m_config.text_style;

    if (ImGui::SliderInt(tr("字号", "Font size"), &style.font_size, 8, 200))
    {
        style.font_size = std::max(style.font_size, 1);
        refresh = true;
    }
    helpMarker("字号（像素）。在 Cocos 里 Label 的字号等于它时为 1:1。按住 Ctrl 点击滑条可以直接输入数值。",
               "Font size in pixels. 1:1 in Cocos when the Label font size equals it. Ctrl+click to type a value.");

    refresh |= ImGui::Checkbox(tr("粗体", "Bold"), &style.is_bold);
    ImGui::SameLine();
    refresh |= ImGui::Checkbox(tr("斜体", "Italic"), &style.is_italic);
    helpMarker("按字体名加载字体和选择系统回退字体时使用粗体 / 斜体。使用字体文件时不会额外加粗或倾斜。",
               "Select bold / italic styles when loading fonts by name or falling back to system fonts. Font files are not made bold or italic.");

    refresh |= drawGlyphBackgroundControls();
    ImGui::Separator();
    refresh |= imguiColor(tr("文字颜色", "Text color"), &style.color);
    helpMarker("文字颜色，#RRGGBBAA。开启渐变时使用渐变颜色。", "Text color, #RRGGBBAA. The gradient colors are used when the gradient is on.");
    refresh |= imguiTextEffect("text_effect", style.effect);

    ImGui::Separator();
    if (ImGui::SliderInt(tr("描边宽度", "Outline"), &style.outline_thickness, 0, 30))
    {
        style.outline_thickness = std::max(style.outline_thickness, 0);
        refresh = true;
    }
    helpMarker("描边宽度（像素），0 表示不描边。「高级」里的描边画笔倍数为默认值 2 时，描边向外伸出这么多像素。",
               "Outline thickness in pixels, 0 means no outline. With the default render scale 2 the outline extends this many pixels.");
    if (style.outline_thickness > 0)
    {
        refresh |= imguiColor(tr("描边颜色", "Outline color"), &style.outline_color);
        helpMarker("描边颜色，#RRGGBBAA。", "Outline color, #RRGGBBAA.");
        refresh |= imguiTextEffect("outline_effect", style.outline_effect);
    }

    ImGui::Separator();
    ImGui::TextUnformatted(tr("文字阴影", "Text shadows"));
    helpMarker("文字的阴影，可以添加多个。绘制顺序：描边阴影 → 描边 → 文字阴影 → 文字。",
               "Shadows of the text; several can be added. Draw order: outline shadows, outline, text shadows, text.");
    refresh |= imguiTextShadows("text_shadows", style.shadows);

    if (style.outline_thickness > 0 || !style.outline_shadows.empty())
    {
        ImGui::TextUnformatted(tr("描边阴影", "Outline shadows"));
        helpMarker("描边的阴影，从描边外缘发出。没有描边时不绘制。",
                   "Shadows of the outline, cast from its outer edge. Not drawn without an outline.");
        refresh |= imguiTextShadows("outline_shadows", style.outline_shadows);
    }
}

void Editor::drawLayoutSection(bool& refresh)
{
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

void Editor::drawPreviewWindow()
{
    const float fontSize = ImGui::GetFontSize();
    ImGui::TextUnformatted(tr("排版预览", "TYPESET PREVIEW"));
    ImGui::SameLine();
    ImGui::TextDisabled("%s", tr("按 Cocos 字形度量排版", "Cocos glyph metrics"));
    ImGui::SameLine();
    if (ImGui::SmallButton(tr("推荐设置##preview", "Recommended##preview")))
    {
        m_previewSpacingX = 0;
        m_previewScale = 1.0f;
        m_previewShowBaseline = true;
        m_previewShowLineHeight = true;
        m_previewShowBoxes = false;
        m_previewBgColor[0] = 0.075f;
        m_previewBgColor[1] = 0.09f;
        m_previewBgColor[2] = 0.12f;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("恢复预览字距 0、缩放 1:1、画布背景和辅助线。导出排版请使用左侧「字距与行距」的推荐设置。",
            "Reset preview spacing, 1:1 scale, canvas and guides. Use the spacing group's recommendation to change exported layout."));
    ImGui::Separator();
    ensureGlyphs(m_previewText);
    ImGui::InputTextMultiline("##preview_text", &m_previewText, ImVec2(-FLT_MIN, fontSize * 2.8f));

    ImGui::SetNextItemWidth(fontSize * 5);
    ImGui::DragInt(tr("字距", "Spacing"), &m_previewSpacingX, 0.2f, -100, 200);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(fontSize * 5);
    ImGui::SliderFloat(tr("缩放", "Scale"), &m_previewScale, 0.25f, 4.0f, "%.2fx");
    const float backgroundWidth = ImGui::CalcTextSize(tr("背景…", "Background...")).x + ImGui::GetStyle().FramePadding.x * 2;
    const float contentRight = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + backgroundWidth <= contentRight)
        ImGui::SameLine();
    if (ImGui::Button(tr("背景…", "Background..."))) ImGui::OpenPopup("##preview_background");
    if (ImGui::BeginPopup("##preview_background"))
    {
        drawPreviewBackgroundControls();
        ImGui::EndPopup();
    }
    if (!m_result.valid || !m_texture || m_texture->texture_id() == 0)
    {
        ImGui::TextDisabled("%s", tr("等待生成结果以预览排版", "Waiting for generated glyphs"));
        return;
    }

    // 排版
    struct Placed
    {
        const PreviewGlyph* glyph;
        int cursorX;
        int lineTop;
    };
    std::vector<Placed> placed;
    std::vector<uint32_t> missing;
    int cursorX = 0;
    int lineTop = 0;
    int lines = 1;
    float contentMinX = 0.0f;
    float contentMinY = std::min(0.0f, (float)m_result.lineHeight);
    float contentW = 0.0f;
    float contentH = std::max(0.0f, (float)m_result.lineHeight);
    for (uint32_t c : decodeUtf8(m_previewText))
    {
        if (c == '\n')
        {
            cursorX = 0;
            lineTop += m_result.lineHeight;
            ++lines;
            continue;
        }
        if (c == '\r')
            continue;

        auto it = m_result.glyphs.find(c);
        if (it == m_result.glyphs.end())
        {
            // Cocos 会跳过 fnt 里没有的字
            if (std::find(missing.begin(), missing.end(), c) == missing.end())
                missing.push_back(c);
            continue;
        }
        const PreviewGlyph& g = it->second;
        placed.push_back(Placed{ &g, cursorX, lineTop });
        contentMinX = std::min(contentMinX, (float)std::min(cursorX, cursorX + g.xoffset));
        contentMinY = std::min(contentMinY, (float)std::min(lineTop, lineTop + g.yoffset));
        contentW = std::max(contentW, (float)std::max(cursorX + g.xoffset + g.width, cursorX + g.xadvance));
        contentH = std::max(contentH, (float)(lineTop + std::max(m_result.lineHeight, g.yoffset + g.height)));
        cursorX += g.xadvance + m_previewSpacingX;
    }
    contentMinY = std::min(contentMinY, (float)(lines * m_result.lineHeight));
    contentW -= contentMinX;
    contentH = std::max(contentH, (float)(lines * m_result.lineHeight)) - contentMinY;

    const float infoHeight = ImGui::GetTextLineHeightWithSpacing() * (missing.empty() ? 1.5f : 3.0f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(m_previewBgColor[0], m_previewBgColor[1], m_previewBgColor[2], 1.0f));
    ImGui::BeginChild("##preview_canvas", ImVec2(0.0f, std::max(fontSize * 3, ImGui::GetContentRegionAvail().y - infoHeight)), true, ImGuiWindowFlags_HorizontalScrollbar);
    {
        const float fbScale = std::max(ImGui::GetIO().DisplayFramebufferScale.x, 1.0f);
        const float scale = m_previewScale / fbScale;
        const ImVec2 pad(8.0f, 8.0f);
        const ImVec2 origin = ImGui::GetCursorScreenPos() + pad - ImVec2(contentMinX, contentMinY) * scale;
        const float lineWidth = std::max(contentW * scale, ImGui::GetContentRegionAvail().x - pad.x * 2.0f) + contentMinX * scale;
        ImGui::Dummy(ImVec2(contentW * scale + pad.x * 2.0f, contentH * scale + pad.y * 2.0f));

        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float texW = (float)m_texture->width();
        const float texH = (float)m_texture->height();

        s_previewDrawState.texture = m_texture->texture_id();
        s_previewDrawState.premultiplied = m_texture->hasPremultipliedAlpha();
        s_previewDrawState.nearest = m_previewScale >= 2.0f;
        dl->AddCallback(textureDrawCallback, &s_previewDrawState);
        for (auto& p : placed)
        {
            const PreviewGlyph& g = *p.glyph;
            if (g.width <= 0 || g.height <= 0)
                continue;
            const ImVec2 p0 = origin + ImVec2((float)(p.cursorX + g.xoffset), (float)(p.lineTop + g.yoffset)) * scale;
            const ImVec2 p1 = p0 + ImVec2((float)g.width, (float)g.height) * scale;
            const ImVec2 uv0(g.x / texW, g.y / texH);
            const ImVec2 uv1((g.x + g.width) / texW, (g.y + g.height) / texH);
            dl->AddImage(toImTexture(m_texture->texture_id()), p0, p1, uv0, uv1);
        }
        dl->AddCallback(ImDrawCallback_ResetRenderState, nullptr);

        for (int i = 0; i < lines; ++i)
        {
            const float top = origin.y + (float)(i * m_result.lineHeight) * scale;
            if (m_previewShowLineHeight)
            {
                dl->AddLine(ImVec2(origin.x, top), ImVec2(origin.x + lineWidth, top), IM_COL32(80, 220, 120, 160));
                const float bottom = top + (float)m_result.lineHeight * scale;
                dl->AddLine(ImVec2(origin.x, bottom), ImVec2(origin.x + lineWidth, bottom), IM_COL32(80, 220, 120, 160));
            }
            if (m_previewShowBaseline)
            {
                const float baseline = top + (float)m_result.base * scale;
                dl->AddLine(ImVec2(origin.x, baseline), ImVec2(origin.x + lineWidth, baseline), IM_COL32(255, 80, 80, 200));
            }
        }

        // 点选
        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            m_previewSelected = -1;
            // 后面的字画在上面，从后往前找
            for (int i = (int)placed.size() - 1; i >= 0; --i)
            {
                const PreviewGlyph& g = *placed[i].glyph;
                const ImVec2 p0 = origin + ImVec2((float)(placed[i].cursorX + g.xoffset), (float)(placed[i].lineTop + g.yoffset)) * scale;
                const ImVec2 p1 = p0 + ImVec2((float)std::max(g.width, 1), (float)std::max(g.height, 1)) * scale;
                if (mouse.x >= p0.x && mouse.x < p1.x && mouse.y >= p0.y && mouse.y < p1.y)
                {
                    m_previewSelected = i;
                    m_previewSelectedId = g.id;
                    break;
                }
            }
        }
        if (m_previewSelected >= (int)placed.size() || (m_previewSelected >= 0 && placed[m_previewSelected].glyph->id != m_previewSelectedId))
            m_previewSelected = -1;

        for (int i = 0; i < (int)placed.size(); ++i)
        {
            const bool selected = i == m_previewSelected;
            if (!m_previewShowBoxes && !selected)
                continue;
            const PreviewGlyph& g = *placed[i].glyph;
            const ImVec2 p0 = origin + ImVec2((float)(placed[i].cursorX + g.xoffset), (float)(placed[i].lineTop + g.yoffset)) * scale;
            const ImVec2 p1 = p0 + ImVec2((float)g.width, (float)g.height) * scale;
            dl->AddRect(p0, p1, selected ? IM_COL32(255, 230, 0, 255) : IM_COL32(80, 160, 255, 180), 0.0f, 0, selected ? 2.0f : 1.0f);
            if (selected)
            {
                // 光标位置和前进距离
                const float cx = origin.x + (float)placed[i].cursorX * scale;
                const float baseline = origin.y + (float)(placed[i].lineTop + m_result.base) * scale;
                dl->AddLine(ImVec2(cx, baseline - 4.0f), ImVec2(cx, baseline + 4.0f), IM_COL32(255, 230, 0, 255), 2.0f);
                dl->AddLine(ImVec2(cx, baseline + 3.0f), ImVec2(cx + (float)g.xadvance * scale, baseline + 3.0f), IM_COL32(255, 230, 0, 255), 1.0f);
            }
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    // 将字形技术数据放到悬停提示，保留足够的排版画布。
    if (m_previewSelected >= 0)
    {
        const PreviewGlyph& g = *placed[m_previewSelected].glyph;
        const std::string ch = codepointToUtf8(g.id);
        ensureGlyphs(ch);
        ImGui::Text(tr("字形「%s」  U+%04X  ·  前进 %d px", "Glyph '%s'  U+%04X  |  advance %d px"), ch.c_str(), g.id, g.xadvance);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("x=%d y=%d width=%d height=%d\nxoffset=%d yoffset=%d xadvance=%d page=%d", g.x, g.y, g.width, g.height, g.xoffset, g.yoffset, g.xadvance, g.page);
    }
    else
        ImGui::TextDisabled("%s", tr("点击字形查看度量数据", "Click a glyph to inspect its metrics"));
    if (!missing.empty())
    {
        std::string list;
        for (size_t i = 0; i < missing.size() && i < 30; ++i) list += codepointToUtf8(missing[i]);
        if (missing.size() > 30) list += "...";
        ensureGlyphs(list);
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.2f, 1), tr("当前页缺少：%s", "Missing from this page: %s"), list.c_str());
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", list.c_str());
    }
}

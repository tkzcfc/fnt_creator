#include "Editor.h"
#include "EffectComposer.h"
#include "Utils.h"

#include <imgui_stdlib.h>
#include <cfloat>

void Editor::drawStyleSection(bool& refresh)
{
    auto& style = m_config.text_style;

    auto& editor = m_effectComposer;
    const char* modes[] = {tr("一键风格", "One-click styles"), tr("快捷组合", "Quick composer"), tr("专家模式", "Expert mode")};
    ImGui::TextUnformatted(tr("编辑模式", "Editing mode"));
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::Combo("##effect_edit_mode", &editor.mode, modes, IM_ARRAYSIZE(modes));
    ImGui::TextWrapped("%s", tr("切换模式不会修改当前效果。可先选风格或组合效果，再到专家模式精修。",
        "Switching modes keeps the current effect. Start with a style or a quick combination, then refine it in Expert mode."));
    ImGui::Spacing();

    if (ImGui::CollapsingHeader(tr("基础字形###effect_basics", "Basic glyph settings###effect_basics"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Indent();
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

        if (ImGui::TreeNode(tr("字形底色###effect_background", "Glyph background###effect_background")))
        {
            refresh |= drawGlyphBackgroundControls();
            ImGui::TreePop();
        }
        ImGui::Unindent();
    }
    ImGui::Spacing();

    if (editor.mode == 0)
    {
        ImGui::Checkbox(tr("应用预设时保留当前字号", "Keep current font size"), &editor.keepPresetFontSize);
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##style_filter", tr("搜索预设名称", "Filter preset names"), &editor.presetFilter);
        ensureGlyphs(editor.presetFilter);
        ImGui::TextDisabled("%s", tr("点击风格名称即可应用到右侧预览", "Click a style to apply it to the preview"));
        ImGui::BeginChild("##quick_style_list", ImVec2(0, ImGui::GetFontSize() * 11.0f), true);
        int shown = 0;
        for (size_t i = 0; i < m_presets.size(); ++i)
        {
            const auto& entry = m_presets[i];
            if (!editor.presetFilter.empty() && entry.name.find(editor.presetFilter) == std::string::npos)
                continue;
            ++shown;
            ensureGlyphs(entry.name);
            ImGui::PushID((int)i);
            if (ImGui::Selectable(entry.name.c_str(), m_currentPreset == (int)i))
            {
                const int size = style.font_size;
                applyPreset(i);
                if (m_currentPreset == (int)i)
                {
                    if (editor.keepPresetFontSize)
                        style.font_size = size;
                    editor.beforeApply.reset();
                }
            }
            if (ImGui::IsItemHovered())
            {
                const std::string source = entry.builtin
                    ? tr("内置预设（编译到程序中）", "Built-in preset (compiled into the editor)")
                    : editor_io::pathToUtf8(entry.path);
                ImGui::SetTooltip("%s", source.c_str());
            }
            ImGui::PopID();
        }
        if (shown == 0)
            ImGui::TextWrapped("%s", tr("没有匹配的预设。可清空搜索或刷新列表。", "No matching presets. Clear the filter or refresh the list."));
        ImGui::EndChild();
        if (ImGui::Button(tr("刷新风格列表", "Refresh styles")))
            refreshPresets();
        if (m_styleBeforePreset)
        {
            if (ImGui::Button(tr("恢复试用预设前的效果与间距", "Restore effects and spacing before presets")))
            {
                m_styleBeforePreset->applyTo(m_config);
                m_styleBeforePreset.reset();
                m_currentPreset = -1;
                markChanged();
            }
        }
        ImGui::TextWrapped("%s", tr("风格替换文字填充、描边、阴影和混合模式，并应用预设包含的字距行距。可在「效果预设」保存当前效果与间距。",
            "A style replaces fill, outlines, shadows and blending, and applies any spacing included in the preset. Save the current effects and spacing in Effect presets."));
        return;
    }

    if (editor.mode == 1)
    {
        auto& draft = editor.draft;
        ImGui::TextWrapped("%s", tr("下面是独立草稿，点击「应用快捷组合」才会替换当前效果。字号、粗斜体和字形底色会保留。",
            "These controls edit a separate draft. Apply quick combination replaces the current effects and keeps font size, bold, italic and glyph background."));
        if (ImGui::Button(tr("从当前效果提取常用属性", "Read common properties from current effect")))
            draft = effectComposerFromStyle(style);
        helpMarker("只提取常用颜色、两色渐变和常用阴影属性。复杂渐变、混合模式、多层阴影会简化；提取本身不会改变当前效果。",
            "Reads common colors, two-color gradients and simple shadows. Complex gradients, blending and layer stacks are simplified; reading never changes the current effect.");
        ImGui::Spacing();
        ImGui::TextUnformatted(tr("组合起点", "Starting recipes"));
        if (ImGui::Button(tr("简洁描边", "Clean outline")))
        {
            draft = QuickEffectOptions();
            draft.outline = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("柔和发光", "Soft glow")))
        {
            draft = QuickEffectOptions();
            draft.glow = true;
        }
        if (ImGui::Button(tr("渐变立体", "Gradient 3D")))
        {
            draft = QuickEffectOptions();
            draft.gradient = draft.outline = draft.extrusion = true;
            draft.fillColor = "#FFF7B0FF";
            draft.gradientEndColor = "#F59B23FF";
            draft.outlineColor = "#6B3516FF";
            draft.extrusionColor = "#763A19FF";
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("清空草稿效果", "Clear draft effects")))
            draft = QuickEffectOptions();
        ImGui::Separator();
        imguiColor(tr("主颜色", "Main color"), &draft.fillColor);
        ImGui::Checkbox(tr("两色渐变", "Two-color gradient"), &draft.gradient);
        if (draft.gradient)
        {
            ImGui::Indent();
            imguiColor(tr("结束颜色", "End color"), &draft.gradientEndColor);
            const char* directions[] = {tr("从上到下", "Top to bottom"), tr("从左到右", "Left to right"), tr("左上到右下", "Diagonal")};
            ImGui::Combo(tr("渐变方向", "Gradient direction"), &draft.gradientDirection, directions, IM_ARRAYSIZE(directions));
            ImGui::Unindent();
        }
        ImGui::Checkbox(tr("描边##quick", "Outline##quick"), &draft.outline);
        if (draft.outline)
        {
            ImGui::Indent();
            ImGui::SliderInt(tr("描边粗细", "Outline width"), &draft.outlineWidth, 1, 20);
            imguiColor(tr("描边颜色##quick", "Outline color##quick"), &draft.outlineColor);
            ImGui::Unindent();
        }
        const char* offsets[] = {tr("右下", "Down-right"), tr("正下", "Down"), tr("左下", "Down-left"), tr("向右", "Right"),
            tr("向左", "Left"), tr("右上", "Up-right"), tr("正上", "Up"), tr("左上", "Up-left")};
        ImGui::Checkbox(tr("投影", "Drop shadow"), &draft.shadow);
        if (draft.shadow)
        {
            ImGui::Indent();
            ImGui::Combo(tr("投影方向", "Shadow direction"), &draft.shadowDirection, offsets, IM_ARRAYSIZE(offsets));
            ImGui::SliderInt(tr("投影距离", "Shadow distance"), &draft.shadowDistance, 0, 30);
            ImGui::SliderFloat(tr("投影柔和度", "Shadow softness"), &draft.shadowBlur, 0, 15, "%.1f");
            imguiColor(tr("投影颜色", "Shadow color"), &draft.shadowColor);
            ImGui::Unindent();
        }
        ImGui::Checkbox(tr("外发光##quick", "Outer glow##quick"), &draft.glow);
        if (draft.glow)
        {
            ImGui::Indent();
            ImGui::SliderFloat(tr("发光范围", "Glow spread"), &draft.glowRadius, 0, 20, "%.1f");
            ImGui::SliderInt(tr("发光强度", "Glow strength"), &draft.glowLayers, 1, 3);
            imguiColor(tr("发光颜色", "Glow color"), &draft.glowColor);
            ImGui::Unindent();
        }
        ImGui::Checkbox(tr("立体厚度", "3D extrusion"), &draft.extrusion);
        if (draft.extrusion)
        {
            ImGui::Indent();
            ImGui::Combo(tr("立体方向", "Extrusion direction"), &draft.extrusionDirection, offsets, IM_ARRAYSIZE(offsets));
            ImGui::SliderInt(tr("厚度", "Depth"), &draft.extrusionDepth, 1, 20);
            imguiColor(tr("侧面颜色", "Side color"), &draft.extrusionColor);
            ImGui::Unindent();
        }
        ImGui::Spacing();
        if (ImGui::Button(tr("应用快捷组合", "Apply quick combination"), ImVec2(-FLT_MIN, 0)))
        {
            editor.beforeApply = style;
            style = composeTextEffects(style, draft);
            refresh = true;
            setMessage(tr("已应用快捷组合，可切换专家模式继续调整", "Applied combination; switch to Expert mode to refine it"), false);
        }
        if (editor.beforeApply)
        {
            if (ImGui::Button(tr("恢复上次组合应用前的效果", "Restore effect before last combination")))
            {
                style = *editor.beforeApply;
                editor.beforeApply.reset();
                refresh = true;
            }
        }
        ImGui::TextWrapped("%s", tr("组合会替换已有渐变、描边和全部阴影，并使用正常混合模式。强发光或立体效果可在「字距行距」启用自动留距。",
            "Applying replaces the existing gradient, outline and all shadows with normal blending. Enable automatic spacing for large glows or extrusions in Spacing."));
        return;
    }

    if (ImGui::CollapsingHeader(tr("文字填充###expert_fill", "Text fill###expert_fill"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Indent();
        refresh |= imguiColor(tr("文字颜色", "Text color"), &style.color);
        helpMarker("文字颜色，#RRGGBBAA。开启渐变时使用渐变颜色。", "Text color, #RRGGBBAA. The gradient colors are used when the gradient is on.");
        refresh |= imguiTextEffect("text_effect", style.effect);
        ImGui::Unindent();
    }
    ImGui::Spacing();

    if (ImGui::CollapsingHeader(tr("描边###expert_outline", "Outline###expert_outline"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Indent();
        if (ImGui::SliderInt(tr("描边宽度", "Outline width"), &style.outline_thickness, 0, 30))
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
        else
            ImGui::TextDisabled("%s", tr("增加宽度后可设置颜色与渐变。", "Increase the width to edit its color and gradient."));
        ImGui::Unindent();
    }
    ImGui::Spacing();

    const std::string textShadowsLabel = stringFormat(tr("文字阴影 (%zu)###expert_shadows", "Text shadows (%zu)###expert_shadows"), style.shadows.size());
    if (ImGui::CollapsingHeader(textShadowsLabel.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Indent();
        ImGui::TextWrapped("%s", tr("每个标签对应一层阴影，可分别调整、复制或删除。", "Each tab is one shadow layer. Adjust, duplicate or remove layers independently."));
        helpMarker("文字的阴影，可以添加多个。绘制顺序：描边阴影 → 描边 → 文字阴影 → 文字。",
                   "Shadows of the text; several can be added. Draw order: outline shadows, outline, text shadows, text.");
        refresh |= imguiTextShadows("text_shadows", style.shadows);
        ImGui::Unindent();
    }
    ImGui::Spacing();

    if (style.outline_thickness > 0 || !style.outline_shadows.empty())
    {
        const std::string outlineShadowsLabel = stringFormat(tr("描边阴影 (%zu)###expert_outline_shadows", "Outline shadows (%zu)###expert_outline_shadows"), style.outline_shadows.size());
        if (ImGui::CollapsingHeader(outlineShadowsLabel.c_str()))
        {
            ImGui::Indent();
            ImGui::TextWrapped("%s", tr("从描边外缘投射的独立阴影图层。", "Separate shadow layers cast from the outer edge of the outline."));
            helpMarker("描边的阴影，从描边外缘发出。没有描边时不绘制。",
                       "Shadows of the outline, cast from its outer edge. Not drawn without an outline.");
            if (style.outline_thickness == 0)
                ImGui::TextDisabled("%s", tr("图层已保留；启用描边后显示。", "Layers are preserved and become visible when an outline is enabled."));
            refresh |= imguiTextShadows("outline_shadows", style.outline_shadows);
            ImGui::Unindent();
        }
    }
}

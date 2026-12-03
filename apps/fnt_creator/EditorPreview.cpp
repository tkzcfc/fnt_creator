#include "Editor.h"
#include "Utils.h"

#include <glad/glad.h>
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

namespace
{
ImVec2 operator+(const ImVec2& a, const ImVec2& b) { return ImVec2(a.x + b.x, a.y + b.y); }
ImVec2 operator-(const ImVec2& a, const ImVec2& b) { return ImVec2(a.x - b.x, a.y - b.y); }
ImVec2 operator*(const ImVec2& a, float b) { return ImVec2(a.x * b, a.y * b); }

struct PreviewTextureState
{
    GLuint texture = 0;
    bool premultiplied = false;
    bool nearest = false;
};
PreviewTextureState s_textureState;

void setPreviewTextureState(const ImDrawList*, const ImDrawCmd* cmd)
{
    const auto* state = static_cast<const PreviewTextureState*>(cmd->UserCallbackData);
    glBlendFuncSeparate(state->premultiplied ? GL_ONE : GL_SRC_ALPHA,
        GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBindTexture(GL_TEXTURE_2D, state->texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, state->nearest ? GL_NEAREST : GL_LINEAR);
}

float gridStep(float logicalPixels)
{
    const float power = std::pow(10.0f, std::floor(std::log10(std::max(logicalPixels, 0.001f))));
    const float fraction = logicalPixels / power;
    return power * (fraction <= 1 ? 1 : fraction <= 2 ? 2 : fraction <= 5 ? 5 : 10);
}

void drawCoordinates(ImDrawList* dl, ImVec2 min, ImVec2 max, ImVec2 origin, float scale)
{
    const float step = gridStep(72 / scale);
    const ImU32 grid = IM_COL32(124, 152, 171, 29);
    const ImU32 xColor = IM_COL32(244, 119, 124, 180);
    const ImU32 yColor = IM_COL32(115, 216, 154, 180);
    const ImU32 tickColor = IM_COL32(176, 192, 207, 175);
    const float tickY = std::clamp(origin.y, min.y + 2, std::max(min.y + 2, max.y - 18));
    const float tickX = std::clamp(origin.x, min.x + 2, std::max(min.x + 2, max.x - 45));
    for (float x = std::ceil((min.x - origin.x) / scale / step) * step;
         origin.x + x * scale < max.x; x += step)
    {
        const float sx = origin.x + x * scale;
        dl->AddLine(ImVec2(sx, min.y), ImVec2(sx, max.y), grid);
        if (std::fabs(x) < step * 0.001f) continue;
        dl->AddLine(ImVec2(sx, tickY - 3), ImVec2(sx, tickY + 3), tickColor);
        char text[32]; std::snprintf(text, sizeof(text), "%.0f", x);
        dl->AddText(ImVec2(sx + 3, tickY + 4), tickColor, text);
    }
    for (float y = std::ceil((origin.y - max.y) / scale / step) * step;
         origin.y - y * scale > min.y; y += step)
    {
        const float sy = origin.y - y * scale;
        dl->AddLine(ImVec2(min.x, sy), ImVec2(max.x, sy), grid);
        if (std::fabs(y) < step * 0.001f) continue;
        dl->AddLine(ImVec2(tickX - 3, sy), ImVec2(tickX + 3, sy), tickColor);
        char text[32]; std::snprintf(text, sizeof(text), "%.0f", y);
        dl->AddText(ImVec2(tickX + 5, sy + 2), tickColor, text);
    }
    dl->AddLine(ImVec2(min.x, origin.y), ImVec2(max.x - 4, origin.y), xColor);
    dl->AddTriangleFilled(ImVec2(max.x - 4, origin.y), ImVec2(max.x - 11, origin.y - 4), ImVec2(max.x - 11, origin.y + 4), xColor);
    dl->AddText(ImVec2(max.x - 27, std::clamp(origin.y - 20, min.y, std::max(min.y, max.y - 18))), xColor, "+X");
    dl->AddLine(ImVec2(origin.x, max.y), ImVec2(origin.x, min.y + 4), yColor);
    dl->AddTriangleFilled(ImVec2(origin.x, min.y + 4), ImVec2(origin.x - 4, min.y + 11), ImVec2(origin.x + 4, min.y + 11), yColor);
    dl->AddText(ImVec2(std::clamp(origin.x + 8, min.x, std::max(min.x, max.x - 27)), min.y + 4), yColor, "+Y");
}
}

void Editor::drawPreviewWindow()
{
    const float fontSize = ImGui::GetFontSize();
    auto& view = m_labelPreview;
    ImGui::TextUnformatted(tr("排版预览", "TYPESET PREVIEW"));
    ImGui::SameLine();
    ImGui::TextDisabled("Cocos2d-x Label");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("Cocos2d-x 3.17.2 / 4.0 BMFont Label：自动内容尺寸、显式换行，字号等于 FNT 字号。\n不模拟自动折行、固定尺寸裁剪、富文本或引擎额外添加的特效。",
            "Cocos2d-x 3.17.2 / 4.0 BMFont Label: automatic dimensions, explicit line breaks, FNT font size.\nAutomatic wrapping, fixed-size clipping, rich text and runtime effects are not simulated."));
    ImGui::SameLine();
    if (ImGui::SmallButton(tr("推荐##preview", "Reset##preview")))
    {
        m_previewSpacingX = 0;
        m_previewScale = 1;
        m_previewShowBaseline = true;
        m_previewShowLineHeight = true;
        m_previewShowBoxes = false;
        m_previewBgColor[0] = 0.075f; m_previewBgColor[1] = 0.09f; m_previewBgColor[2] = 0.12f;
        view = label_preview::ViewState{};
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("恢复中心锚点、左对齐、字距 0、缩放 1:1、画布背景和辅助线。仅影响预览。",
            "Restore center anchor, left alignment, spacing 0, 1:1 scale, canvas and guides. Preview only."));
    ensureGlyphs(m_previewText);
    ImGui::InputTextMultiline("##preview_text", &m_previewText, ImVec2(-FLT_MIN, fontSize * 2.4f));

    // Keep frequently used controls on one compact row, so the canvas remains
    // usable when the atlas and label share a short workspace.
    ImGui::SetNextItemWidth(fontSize * 3.0f);
    ImGui::DragInt(tr("字距", "Spacing"), &m_previewSpacingX, 0.2f, -100, 200);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("对应 Label::setAdditionalKerning，额外加到每个字的 xadvance，包括最后一个字。仅预览。",
            "Label::setAdditionalKerning, added to every xadvance including the final glyph. Preview only."));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(fontSize * 3.2f);
    ImGui::SliderFloat(tr("缩放", "Scale"), &m_previewScale, 0.1f, 4.0f, "%.2fx");
    const auto sameLineIfFits = [](const char* label)
    {
        const auto& style = ImGui::GetStyle();
        if (ImGui::GetItemRectMax().x + style.ItemSpacing.x + ImGui::CalcTextSize(label).x + style.FramePadding.x * 2
            <= ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x)
            ImGui::SameLine();
    };
    const std::string anchorLabel = stringFormat(tr("锚点 %.2f,%.2f", "Anchor %.2f,%.2f"), view.anchorX, view.anchorY);
    sameLineIfFits(anchorLabel.c_str());
    if (ImGui::Button(anchorLabel.c_str())) ImGui::OpenPopup("##label_anchor");
    if (ImGui::BeginPopup("##label_anchor"))
    {
        ImGui::TextDisabled("%s", tr("Label 锚点 · 左下 (0,0)，右上 (1,1)", "Label anchor: bottom-left (0,0), top-right (1,1)"));
        ImGui::PushItemWidth(fontSize * 9);
        ImGui::DragFloat("Anchor X", &view.anchorX, 0.01f, -2, 2, "%.2f");
        ImGui::DragFloat("Anchor Y", &view.anchorY, 0.01f, -2, 2, "%.2f");
        ImGui::PopItemWidth();
        for (int row = 2; row >= 0; --row)
        {
            for (int column = 0; column < 3; ++column)
            {
                if (column) ImGui::SameLine();
                const float ax = column * 0.5f, ay = row * 0.5f;
                const bool selected = std::fabs(view.anchorX - ax) < 0.001f && std::fabs(view.anchorY - ay) < 0.001f;
                if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
                const std::string label = stringFormat("%.1f, %.1f", ax, ay);
                if (ImGui::Button(label.c_str(), ImVec2(ImGui::CalcTextSize("1.0, 1.0").x + ImGui::GetStyle().FramePadding.x * 2, 0))) { view.anchorX = ax; view.anchorY = ay; }
                if (selected) ImGui::PopStyleColor();
            }
        }
        // An auto-sized popup has no usable content width on its first frame.
        // Measure the help text at a fixed width so its initial height does not
        // push the popup to the top of the viewport before it shrinks again.
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + fontSize * 24);
        ImGui::TextUnformatted(tr("锚点改变时 Label 位置保持 (0,0)。也可拖动画布中的黄色十字，或按住 Alt 拖动文字来调整锚点。\n数值可用 Ctrl+点击输入，包括 0～1 之外的值。",
            "Label position stays at (0,0) when its anchor changes. Drag the yellow cross, or Alt-drag the text.\nCtrl-click a value to enter anchors outside 0-1."));
        ImGui::PopTextWrapPos();
        ImGui::EndPopup();
    }
    sameLineIfFits(tr("选项…", "Options..."));
    if (ImGui::Button(tr("选项…", "Options..."))) ImGui::OpenPopup("##label_options");
    if (ImGui::BeginPopup("##label_options"))
    {
        const char* alignmentNames[] = { tr("左对齐", "Left"), tr("居中对齐", "Center"), tr("右对齐", "Right") };
        int alignment = static_cast<int>(view.alignment);
        ImGui::SetNextItemWidth(fontSize * 8);
        if (ImGui::Combo(tr("行对齐", "Line alignment"), &alignment, alignmentNames, 3))
            view.alignment = static_cast<label_preview::Alignment>(alignment);
        ImGui::Checkbox(tr("坐标系与刻度", "Axes and ticks"), &view.showAxes);
        ImGui::Checkbox(tr("Label 内容边界", "Label content bounds"), &view.showContentBounds);
        ImGui::Checkbox(tr("基线", "Baselines"), &m_previewShowBaseline);
        ImGui::Checkbox(tr("行高线", "Line height"), &m_previewShowLineHeight);
        ImGui::Checkbox(tr("字形边框", "Glyph cells"), &m_previewShowBoxes);
        if (ImGui::Button(tr("适应画布", "Fit canvas"))) view.requestFit = true;
        ImGui::SameLine();
        if (ImGui::Button(tr("视图归中", "Center view"))) { view.panX = 0; view.panY = 0; }
        ImGui::Separator();
        drawPreviewBackgroundControls();
        ImGui::EndPopup();
    }
    // Ctrl-click text entry can bypass widget ranges. Keep transforms and grid
    // division finite, while allowing anchors outside the normal 0-1 range.
    if (!std::isfinite(m_previewScale)) m_previewScale = 1;
    m_previewScale = std::clamp(m_previewScale, 0.1f, 4.0f);
    if (!std::isfinite(view.anchorX)) view.anchorX = 0.5f;
    if (!std::isfinite(view.anchorY)) view.anchorY = 0.5f;
    if (!m_result.valid || !m_texture || m_texture->texture_id() == 0)
    {
        ImGui::TextDisabled("%s", tr("等待生成结果以预览排版", "Waiting for generated glyphs"));
        return;
    }

    const auto layout = label_preview::layout(m_previewText, m_result.glyphs,
        static_cast<float>(m_result.lineHeight), static_cast<float>(m_previewSpacingX), view.alignment);
    const float infoHeight = ImGui::GetTextLineHeightWithSpacing() * (layout.missing.empty() ? 1.2f : 2.2f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(m_previewBgColor[0], m_previewBgColor[1], m_previewBgColor[2], 1));
    ImGui::BeginChild("##preview_canvas", ImVec2(0, std::max(fontSize * 3, ImGui::GetContentRegionAvail().y - infoHeight)), true,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    {
        const ImVec2 min = ImGui::GetCursorScreenPos();
        const ImVec2 available = ImGui::GetContentRegionAvail();
        const ImVec2 max = min + ImVec2(std::max(available.x, 1.0f), std::max(available.y, 1.0f));
        const float fbScale = std::max(ImGui::GetIO().DisplayFramebufferScale.x, 1.0f);
        if (view.requestFit)
        {
            float halfX = std::max(std::fabs(view.anchorX * layout.width), std::fabs((1 - view.anchorX) * layout.width));
            float halfY = std::max(std::fabs(view.anchorY * layout.height), std::fabs((1 - view.anchorY) * layout.height));
            for (const auto& placed : layout.placed)
            {
                const auto& g = m_result.glyphs.at(placed.glyphId);
                const auto top = label_preview::toParent(layout, placed.x, placed.top, view.anchorX, view.anchorY);
                halfX = std::max({ halfX, std::fabs(top.x), std::fabs(top.x + g.width) });
                halfY = std::max({ halfY, std::fabs(top.y), std::fabs(top.y - g.height) });
            }
            const float fit = std::min(std::max(available.x - 50, 1.0f) / std::max(2 * halfX, 1.0f),
                std::max(available.y - 50, 1.0f) / std::max(2 * halfY, 1.0f));
            m_previewScale = std::clamp(fit * fbScale, 0.1f, 4.0f);
            view.panX = 0; view.panY = 0; view.requestFit = false;
        }
        ImGui::InvisibleButton("##label_canvas_input", max - min,
            ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonRight);
        const bool hovered = ImGui::IsItemHovered();
        auto& io = ImGui::GetIO();
        if (hovered && io.MouseWheel != 0)
            m_previewScale = std::clamp(m_previewScale * std::pow(1.15f, io.MouseWheel), 0.1f, 4.0f);
        if ((hovered || ImGui::IsItemActive()) &&
            (ImGui::IsMouseDragging(ImGuiMouseButton_Middle) || ImGui::IsMouseDragging(ImGuiMouseButton_Right)))
        {
            view.panX += io.MouseDelta.x; view.panY += io.MouseDelta.y;
        }
        if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { view.panX = 0; view.panY = 0; }
        const float scale = m_previewScale / fbScale;
        const ImVec2 origin = (min + max) * 0.5f + ImVec2(view.panX, view.panY);
        const ImVec2 delta = io.MousePos - origin;
        const bool overAnchor = delta.x * delta.x + delta.y * delta.y <= 100;
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && (overAnchor || io.KeyAlt))
        {
            view.draggingAnchor = true;
            view.dragMouseX = io.MousePos.x; view.dragMouseY = io.MousePos.y;
            view.dragAnchorX = view.anchorX; view.dragAnchorY = view.anchorY;
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) view.draggingAnchor = false;
        if (view.draggingAnchor)
        {
            if (std::fabs(layout.width) > 0.001f) view.anchorX = view.dragAnchorX - (io.MousePos.x - view.dragMouseX) / (layout.width * scale);
            if (std::fabs(layout.height) > 0.001f) view.anchorY = view.dragAnchorY + (io.MousePos.y - view.dragMouseY) / (layout.height * scale);
        }
        const auto point = [&](float x, float top)
        {
            const auto p = label_preview::toParent(layout, x, top, view.anchorX, view.anchorY);
            return origin + ImVec2(p.x, -p.y) * scale;
        };
        const ImVec2 contentTop = point(0, 0), contentBottom = point(layout.width, layout.height);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(min, max, true);
        if (view.showAxes) drawCoordinates(dl, min, max, origin, scale);
        s_textureState.texture = m_texture->texture_id();
        s_textureState.premultiplied = m_texture->hasPremultipliedAlpha();
        s_textureState.nearest = m_previewScale >= 2;
        dl->AddCallback(setPreviewTextureState, &s_textureState);
        const float texW = static_cast<float>(m_texture->width()), texH = static_cast<float>(m_texture->height());
        for (const auto& placed : layout.placed)
        {
            const auto& g = m_result.glyphs.at(placed.glyphId);
            if (g.width <= 0 || g.height <= 0) continue;
            const ImVec2 p0 = point(placed.x, placed.top), p1 = p0 + ImVec2(static_cast<float>(g.width), static_cast<float>(g.height)) * scale;
            dl->AddImage((ImTextureID)(intptr_t)s_textureState.texture, p0, p1,
                ImVec2(g.x / texW, g.y / texH), ImVec2((g.x + g.width) / texW, (g.y + g.height) / texH));
        }
        dl->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
        const float lineRight = contentTop.x + std::max(std::fabs(layout.width) * scale, 40.0f);
        for (int line = 0; line < layout.lines; ++line)
        {
            const float top = contentTop.y + line * m_result.lineHeight * scale;
            if (m_previewShowLineHeight)
            {
                dl->AddLine(ImVec2(contentTop.x, top), ImVec2(lineRight, top), IM_COL32(80, 220, 120, 130));
                if (line == layout.lines - 1)
                    dl->AddLine(ImVec2(contentTop.x, top + m_result.lineHeight * scale), ImVec2(lineRight, top + m_result.lineHeight * scale), IM_COL32(80, 220, 120, 130));
            }
            if (m_previewShowBaseline)
            {
                const float baseline = top + m_result.base * scale;
                dl->AddLine(ImVec2(contentTop.x, baseline), ImVec2(lineRight, baseline), IM_COL32(255, 108, 108, 170));
            }
        }
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !view.draggingAnchor)
        {
            m_previewSelected = -1;
            for (int i = static_cast<int>(layout.placed.size()) - 1; i >= 0; --i)
            {
                const auto& placed = layout.placed[i];
                const auto& g = m_result.glyphs.at(placed.glyphId);
                const ImVec2 p0 = point(placed.x, placed.top), p1 = p0 + ImVec2(static_cast<float>(std::max(g.width, 1)), static_cast<float>(std::max(g.height, 1))) * scale;
                if (io.MousePos.x >= p0.x && io.MousePos.x < p1.x && io.MousePos.y >= p0.y && io.MousePos.y < p1.y)
                {
                    m_previewSelected = i; m_previewSelectedId = placed.codepoint; break;
                }
            }
        }
        if (m_previewSelected >= static_cast<int>(layout.placed.size()) ||
            (m_previewSelected >= 0 && layout.placed[m_previewSelected].codepoint != m_previewSelectedId)) m_previewSelected = -1;
        for (int i = 0; i < static_cast<int>(layout.placed.size()); ++i)
        {
            const bool selected = i == m_previewSelected;
            if (!m_previewShowBoxes && !selected) continue;
            const auto& placed = layout.placed[i];
            const auto& g = m_result.glyphs.at(placed.glyphId);
            const ImVec2 p0 = point(placed.x, placed.top), p1 = p0 + ImVec2(static_cast<float>(g.width), static_cast<float>(g.height)) * scale;
            dl->AddRect(p0, p1, selected ? IM_COL32(255, 230, 0, 255) : IM_COL32(80, 160, 255, 180), 0, 0, selected ? 2 : 1);
            if (selected)
            {
                const ImVec2 pen = point(placed.cursorX, placed.line * static_cast<float>(m_result.lineHeight) + m_result.base);
                dl->AddLine(pen - ImVec2(0, 4), pen + ImVec2(0, 4), IM_COL32(255, 230, 0, 255), 2);
                dl->AddLine(pen + ImVec2(0, 3), pen + ImVec2(g.xadvance * scale, 3), IM_COL32(255, 230, 0, 255));
            }
        }
        if (view.showContentBounds)
        {
            dl->AddRect(ImVec2(std::min(contentTop.x, contentBottom.x), std::min(contentTop.y, contentBottom.y)),
                ImVec2(std::max(contentTop.x, contentBottom.x), std::max(contentTop.y, contentBottom.y)), IM_COL32(101, 183, 255, 230));
            const ImVec2 local = point(0, layout.height);
            dl->AddCircleFilled(local, 3, IM_COL32(101, 183, 255, 255));
            dl->AddText(local + ImVec2(6, 4), IM_COL32(140, 200, 255, 230), "local (0,0)");
        }
        dl->AddCircle(origin, 6, IM_COL32(255, 217, 81, 255), 16, 2);
        dl->AddLine(origin - ImVec2(10, 0), origin + ImVec2(10, 0), IM_COL32(255, 217, 81, 255), 2);
        dl->AddLine(origin - ImVec2(0, 10), origin + ImVec2(0, 10), IM_COL32(255, 217, 81, 255), 2);
        if (view.showAxes) dl->AddText(min + ImVec2(6, 2), IM_COL32(255, 217, 81, 230), "Label position (0,0)");
        dl->PopClipRect();
        if (hovered)
        {
            if (overAnchor)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
                ImGui::SetTooltip("%s", tr("Label 位置 (0,0) / 锚点\n拖动调整锚点；滚轮缩放，右键或中键平移，双击归中。",
                    "Label position (0,0) / anchor\nDrag to edit anchor; scroll to zoom, right/middle-drag to pan, double-click to center."));
            }
            else if (!ImGui::IsAnyMouseDown())
            {
                ImGui::BeginTooltip();
                ImGui::Text(tr("父坐标 (%.1f, %.1f)", "Parent coordinates (%.1f, %.1f)"), delta.x / scale, -delta.y / scale);
                ImGui::TextDisabled("%s", tr("滚轮缩放 · 右键平移 · Alt+拖动锚点", "Scroll: zoom | right-drag: pan | Alt-drag: anchor"));
                ImGui::EndTooltip();
            }
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::TextDisabled("contentSize %.0f x %.0f | anchor (%.2f, %.2f)", layout.width, layout.height, view.anchorX, view.anchorY);
    if (m_previewSelected >= 0)
    {
        const auto& placed = layout.placed[m_previewSelected];
        const auto& g = m_result.glyphs.at(placed.glyphId);
        const auto ch = label_preview::toUtf8(placed.codepoint);
        ensureGlyphs(ch);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(tr("字形「%s」 U+%04X\nx=%d y=%d width=%d height=%d\nxoffset=%d yoffset=%d xadvance=%d page=%d",
                "Glyph '%s' U+%04X\nx=%d y=%d width=%d height=%d\nxoffset=%d yoffset=%d xadvance=%d page=%d"),
                ch.c_str(), placed.codepoint, g.x, g.y, g.width, g.height, g.xoffset, g.yoffset, g.xadvance, g.page);
    }
    else if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("内容框以步进和行高计算，特效允许外扩。点击字形后在这里悬停可查看度量。锚点与缩放仅影响预览。",
            "Content bounds use advances and lineHeight; effects may extend outside. Select a glyph, then hover here for metrics. Anchor and scale are preview only."));
    if (!layout.missing.empty())
    {
        std::string list;
        for (size_t i = 0; i < layout.missing.size() && i < 30; ++i) list += label_preview::toUtf8(layout.missing[i]);
        if (layout.missing.size() > 30) list += "...";
        ensureGlyphs(list);
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.2f, 1), tr("当前页缺少：%s", "Missing from this page: %s"), list.c_str());
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", list.c_str());
    }
}

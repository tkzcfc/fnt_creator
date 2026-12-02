// 应用外壳、功能导航和工作区。项目参数控件在 EditorUI.cpp。
#include "Editor.h"
#include "Utils.h"

#include <glad/glad.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>

namespace fs = std::filesystem;
using namespace editor_io;

namespace
{
    constexpr ImVec4 accent(0.25f, 0.76f, 0.79f, 1.0f);

    fs::path preferencesPath()
    {
#ifdef _WIN32
        if (const char* dir = std::getenv("APPDATA"); dir && *dir)
            return fs::path(dir) / "FntCreator" / "editor.json";
#elif defined(__APPLE__)
        if (const char* dir = std::getenv("HOME"); dir && *dir)
            return fs::path(dir) / "Library/Application Support/FntCreator/editor.json";
#else
        if (const char* dir = std::getenv("XDG_CONFIG_HOME"); dir && *dir)
            return fs::path(dir) / "fnt_creator/editor.json";
        if (const char* dir = std::getenv("HOME"); dir && *dir)
            return fs::path(dir) / ".config/fnt_creator/editor.json";
#endif
        return {};
    }

    // 分隔条使用稳定 ID，不依赖语言或面板标题。
    float splitter(const char* id, bool vertical, float length)
    {
        const float thickness = ImGui::GetFontSize() * 0.45f;
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton(id, vertical ? ImVec2(thickness, length) : ImVec2(length, thickness));
        if (ImGui::IsItemHovered() || ImGui::IsItemActive())
        {
            ImGui::SetMouseCursor(vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
            ImGui::GetWindowDrawList()->AddRectFilled(pos,
                ImVec2(pos.x + (vertical ? thickness : length), pos.y + (vertical ? length : thickness)),
                ImGui::GetColorU32(ImGuiCol_SeparatorActive), thickness * 0.5f);
        }
        if (!ImGui::IsItemActive())
            return 0.0f;
        return vertical ? ImGui::GetIO().MouseDelta.x : ImGui::GetIO().MouseDelta.y;
    }
}

void Editor::setupTheme()
{
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(16, 14);
    style.FramePadding = ImVec2(9, 6);
    style.ItemSpacing = ImVec2(8, 9);
    style.ItemInnerSpacing = ImVec2(6, 6);
    style.WindowRounding = 8;
    style.ChildRounding = 6;
    style.FrameRounding = 4;
    style.PopupRounding = 6;
    style.GrabRounding = 3;
    style.ScrollbarRounding = 6;
    style.ScrollbarSize = 12;
    style.WindowBorderSize = 1;
    style.ChildBorderSize = 1;
    style.FrameBorderSize = 0;
    style.TabRounding = 4;
    auto* c = style.Colors;
    c[ImGuiCol_Text] = ImVec4(0.88f, 0.91f, 0.95f, 1);
    c[ImGuiCol_TextDisabled] = ImVec4(0.47f, 0.53f, 0.62f, 1);
    c[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.067f, 0.09f, 1);
    c[ImGuiCol_ChildBg] = ImVec4(0.085f, 0.10f, 0.13f, 1);
    c[ImGuiCol_MenuBarBg] = ImVec4(0.085f, 0.10f, 0.13f, 1);
    c[ImGuiCol_PopupBg] = ImVec4(0.10f, 0.12f, 0.16f, 1);
    c[ImGuiCol_Border] = ImVec4(0.17f, 0.20f, 0.25f, 1);
    c[ImGuiCol_FrameBg] = ImVec4(0.13f, 0.16f, 0.20f, 1);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.18f, 0.23f, 0.28f, 1);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.19f, 0.29f, 0.33f, 1);
    c[ImGuiCol_TitleBg] = c[ImGuiCol_ChildBg];
    c[ImGuiCol_TitleBgActive] = c[ImGuiCol_FrameBg];
    c[ImGuiCol_CheckMark] = accent;
    c[ImGuiCol_SliderGrab] = accent;
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.43f, 0.88f, 0.88f, 1);
    c[ImGuiCol_Button] = ImVec4(0.15f, 0.19f, 0.24f, 1);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.20f, 0.30f, 0.35f, 1);
    c[ImGuiCol_ButtonActive] = ImVec4(0.16f, 0.38f, 0.41f, 1);
    c[ImGuiCol_Header] = ImVec4(0.12f, 0.28f, 0.31f, 1);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.16f, 0.32f, 0.36f, 1);
    c[ImGuiCol_HeaderActive] = ImVec4(0.15f, 0.38f, 0.41f, 1);
    c[ImGuiCol_Separator] = c[ImGuiCol_Border];
    c[ImGuiCol_SeparatorHovered] = accent;
    c[ImGuiCol_SeparatorActive] = accent;
    c[ImGuiCol_ResizeGrip] = ImVec4(0.25f, 0.76f, 0.79f, 0.15f);
    c[ImGuiCol_ResizeGripHovered] = accent;
    c[ImGuiCol_ResizeGripActive] = accent;
    c[ImGuiCol_Tab] = c[ImGuiCol_Button];
    c[ImGuiCol_TabHovered] = c[ImGuiCol_HeaderHovered];
    c[ImGuiCol_TabActive] = c[ImGuiCol_Header];
    c[ImGuiCol_TextSelectedBg] = ImVec4(0.25f, 0.76f, 0.79f, 0.3f);
    c[ImGuiCol_NavHighlight] = accent;
}

void Editor::loadPreferences()
{
    m_preferencesPath = preferencesPath();
    EditorPreferences saved;
    if (!m_preferencesPath.empty() && loadJson(m_preferencesPath, saved, nullptr))
        m_preferences = saved;
    if (!std::isfinite(m_preferences.inspectorWidth)) m_preferences.inspectorWidth = 420;
    if (!std::isfinite(m_preferences.atlasRatio)) m_preferences.atlasRatio = 0.48f;
    m_preferences.inspectorWidth = std::clamp(m_preferences.inspectorWidth, 340.0f, 640.0f);
    m_preferences.atlasRatio = std::clamp(m_preferences.atlasRatio, 0.25f, 0.75f);
    m_preferences.workspaceView = std::clamp(m_preferences.workspaceView, 0, 2);
    m_useChinese = m_chinese && m_preferences.language != "en";
}

void Editor::savePreferences()
{
    if (m_preferencesPath.empty()) return;
    m_preferences.language = m_useChinese ? "zh" : "en";
    std::error_code ec;
    fs::create_directories(m_preferencesPath.parent_path(), ec);
    std::string error;
    if (ec || !saveJson(m_preferencesPath, m_preferences, &error))
        std::cerr << "Unable to save editor preferences: " << (ec ? ec.message() : error) << std::endl;
    m_preferencesChanged = false;
}

void Editor::setLanguage(bool chinese)
{
    m_useChinese = chinese && m_chinese;
    // 瞬时消息使用生成时的语言，切换时清空，下一条消息会使用新语言。
    m_message.clear();
    m_preferencesChanged = true;
}

void Editor::imguiDraw()
{
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float unit = ImGui::GetFontSize();
    const float scale = unit / 16.0f;
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove
        | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_MenuBar;
    ImGui::Begin("##application", nullptr, flags);
    drawApplicationHeader();
    ImGui::Spacing();
    const float bodyHeight = std::max(unit * 10, ImGui::GetContentRegionAvail().y - unit * 2.5f);
    const float navWidth = unit * 7.8f;
    const float maxWidth = std::max(340.0f * scale, ImGui::GetContentRegionAvail().x * 0.40f);
    const float inspectorWidth = std::clamp(m_preferences.inspectorWidth * scale, 340.0f * scale, maxWidth);
    const float gap = ImGui::GetStyle().ItemSpacing.x;

    ImGui::BeginChild("##navigation", ImVec2(navWidth, bodyHeight));
    drawNavigation();
    ImGui::EndChild();
    ImGui::SameLine(0, gap);
    ImGui::BeginChild("##inspector", ImVec2(inspectorWidth, bodyHeight), true);
    drawSettingsWindow();
    ImGui::EndChild();
    ImGui::SameLine(0, 0);
    const float delta = splitter("##inspector_splitter", true, bodyHeight);
    if (delta != 0)
    {
        m_preferences.inspectorWidth = std::clamp((inspectorWidth + delta) / scale, 340.0f, maxWidth / scale);
        m_preferencesChanged = true;
    }
    ImGui::SameLine(0, 0);
    ImGui::BeginChild("##workspace", ImVec2(0, bodyHeight));
    drawWorkspace();
    ImGui::EndChild();
    drawStatusBar();
    drawSaveAsPopup();
    ImGui::End();
    if (m_preferencesChanged && !ImGui::IsAnyItemActive())
        savePreferences();
}

void Editor::drawApplicationHeader()
{
    const auto& io = ImGui::GetIO();
    const bool saveShortcut = (io.KeyCtrl || io.KeySuper) && ImGui::IsKeyPressed(ImGuiKey_S, false);
    bool saveAs = saveShortcut && io.KeyShift;
    bool save = saveShortcut && !io.KeyShift;
    if (ImGui::BeginMenuBar())
    {
        ImGui::TextColored(accent, "FNT Creator");
        if (ImGui::BeginMenu(tr("文件###file_menu", "File###file_menu")))
        {
            save |= ImGui::MenuItem(tr("保存", "Save"), "Ctrl+S");
            saveAs |= ImGui::MenuItem(tr("另存为…", "Save as..."), "Ctrl+Shift+S");
            ImGui::Separator();
            if (ImGui::MenuItem(m_exporting ? tr("导出中…", "Exporting...") : tr("导出 FNT + PNG", "Export FNT + PNG"), nullptr, false, !m_exporting))
            {
                m_section = Section::Export;
                startExport();
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(tr("视图###view_menu", "View###view_menu")))
        {
            const char* zh[] = { "双预览", "仅图集", "仅排版" };
            const char* en[] = { "Split preview", "Atlas only", "Typeset only" };
            for (int i = 0; i < 3; ++i)
            {
                if (ImGui::MenuItem(tr(zh[i], en[i]), nullptr, m_preferences.workspaceView == i))
                {
                    m_preferences.workspaceView = i;
                    m_atlasNeedFit = true;
                    m_preferencesChanged = true;
                }
            }
            ImGui::Separator();
            if (ImGui::BeginMenu(tr("排版辅助线", "Typeset guides")))
            {
                ImGui::MenuItem(tr("基线", "Baseline"), nullptr, &m_previewShowBaseline);
                ImGui::MenuItem(tr("行高线", "Line height"), nullptr, &m_previewShowLineHeight);
                ImGui::MenuItem(tr("字形边框", "Glyph cells"), nullptr, &m_previewShowBoxes);
                ImGui::EndMenu();
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(tr("设置###settings_menu", "Settings###settings_menu")))
        {
            if (ImGui::BeginMenu(tr("渲染设备", "Renderer")))
            {
                drawRenderSelector();
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu(tr("语言 / Language###language_menu", "Language###language_menu")))
            {
                if (ImGui::MenuItem("English", nullptr, !m_useChinese)) setLanguage(false);
                if (ImGui::MenuItem(m_chinese ? "简体中文" : "Chinese (font required)", nullptr, m_useChinese, m_chinese))
                    setLanguage(true);
                if (!m_chinese)
                    ImGui::TextUnformatted("Set FNT_CREATOR_UI_FONT to a CJK font to enable Chinese.");
                ImGui::EndMenu();
            }
            ImGui::EndMenu();
        }
        const std::string title = m_configPath.empty() ? tr("未命名项目", "Untitled project") : pathToUtf8(m_configPath.filename());
        ensureGlyphs(title);
        ImGui::Dummy(ImVec2(ImGui::GetFontSize(), 0));
        ImGui::TextDisabled("%s%s", title.c_str(), m_dirty ? " *" : "");
        if (ImGui::IsItemHovered() && !m_configPath.empty())
            ImGui::SetTooltip("%s", pathToUtf8(m_configPath).c_str());
        ImGui::EndMenuBar();
    }
    if (saveAs || (save && m_configPath.empty())) m_openSaveAs = true;
    else if (save) saveConfigTo(m_configPath);
}

void Editor::drawRenderSelector()
{
    const bool gpuAvailable = m_gen && m_gen->supportGPU();
    if (ImGui::MenuItem("CPU", nullptr, !m_config.use_gpu) && m_config.use_gpu)
    {
        m_config.use_gpu = false;
        markChanged();
    }
    if (ImGui::MenuItem("GPU / OpenGL", nullptr, m_config.use_gpu, gpuAvailable) && !m_config.use_gpu)
    {
        m_config.use_gpu = true;
        markChanged();
    }
    ImGui::Separator();
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24);
    ImGui::TextDisabled("%s", tr("同时用于预览和导出", "Applies to preview and export"));
    if (!gpuAvailable)
        ImGui::TextDisabled("%s", tr("GPU 不可用，自动使用 CPU", "GPU unavailable; using CPU"));
    ImGui::PopTextWrapPos();
}

void Editor::drawNavigation()
{
    const float unit = ImGui::GetFontSize();
    ImGui::TextDisabled("%s", tr("编辑", "EDIT"));
    ImGui::Spacing();
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));
    const char* zh[] = { "文字与字体", "外观效果", "效果预设", "字距行距", "图集设置", "导出", "高级" };
    const char* en[] = { "Content", "Appearance", "Presets", "Spacing", "Atlas", "Export", "Advanced" };
    for (int i = 0; i < 7; ++i)
    {
        ImGui::PushID(i);
        const bool active = (int)m_section == i;
        if (active) ImGui::PushStyleColor(ImGuiCol_Text, accent);
        if (ImGui::Selectable(tr(zh[i], en[i]), active, 0, ImVec2(0, unit * 2.4f)))
            m_section = (Section)i;
        if (active) ImGui::PopStyleColor();
        ImGui::PopID();
        if (i == 4)
        {
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::TextDisabled("%s", tr("输出与工具", "OUTPUT / TOOLS"));
            ImGui::Spacing();
        }
    }
    ImGui::PopStyleVar();
    if (ImGui::GetContentRegionAvail().y > unit * 6)
    {
        ImGui::SetCursorPosY(ImGui::GetWindowHeight() - unit * 5);
        ImGui::Separator();
        ImGui::TextDisabled("FNT / PNG");
        ImGui::TextDisabled("%s", tr("实时预览", "Live preview"));
    }
}

void Editor::drawWorkspace()
{
    const float unit = ImGui::GetFontSize();
    const char* zh[] = { "双预览", "图集预览", "排版预览" };
    const char* en[] = { "Split preview", "Atlas preview", "Typeset preview" };
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(tr(zh[m_preferences.workspaceView], en[m_preferences.workspaceView]));
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("在顶部「视图」菜单中切换布局", "Change the layout in the View menu"));
    // 在任何视图下都能切页，不必切回文字模块。
    if (!m_config.pages.empty())
    {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(unit * 7);
        const std::string name = stringFormat(tr("第 %d 页", "Page %d"), m_showPage + 1);
        if (ImGui::BeginCombo("##workspace_page", name.c_str()))
        {
            for (int i = 0; i < (int)m_config.pages.size(); ++i)
            {
                const std::string label = stringFormat(tr("第 %d 页", "Page %d"), i + 1);
                if (ImGui::Selectable(label.c_str(), i == m_showPage) && i != m_showPage)
                {
                    m_showPage = i;
                    m_previewSelected = -1;
                    m_atlasNeedFit = true;
                    requestRender();
                }
            }
            ImGui::EndCombo();
        }
    }
    ImGui::Spacing();
    const bool split = m_preferences.workspaceView == 0;
    const float available = ImGui::GetContentRegionAvail().y;
    const float minAtlas = unit * 7;
    const float minPreview = unit * 18;
    const float atlasHeight = std::clamp(available * m_preferences.atlasRatio, minAtlas,
        std::max(minAtlas, available - minPreview - unit * 0.45f));
    if (m_preferences.workspaceView != 2)
    {
        ImGui::BeginChild("##atlas_panel", ImVec2(0, split ? atlasHeight : 0), true, ImGuiWindowFlags_NoScrollbar);
        drawAtlasToolbar();
        drawAtlasView();
        ImGui::EndChild();
    }
    if (split)
    {
        const float delta = splitter("##preview_splitter", false, ImGui::GetContentRegionAvail().x);
        if (delta != 0 && available > 0)
        {
            m_preferences.atlasRatio = std::clamp((atlasHeight + delta) / available, 0.25f, 0.75f);
            m_preferencesChanged = true;
        }
    }
    if (m_preferences.workspaceView != 1)
    {
        ImGui::BeginChild("##typeset_panel", ImVec2(0, 0), true);
        drawPreviewWindow();
        ImGui::EndChild();
    }
}

void Editor::drawStatusBar()
{
    ImGui::Separator();
    const bool busy = m_fntRenderBusy || m_needReRender || m_exporting;
    ImGui::TextColored(busy ? ImVec4(0.95f, 0.72f, 0.34f, 1) : accent, "%s",
        busy ? tr("处理中", "Working") : tr("就绪", "Ready"));
    ImGui::SameLine();
    if (m_result.valid)
    {
        ImGui::TextDisabled(tr("%s  ·  %d × %d  ·  %d 个字形  ·  %.0f ms", "%s  |  %d x %d  |  %d glyphs  |  %.0f ms"),
            m_result.usedGPU ? "GPU" : "CPU", m_result.width, m_result.height, (int)m_result.glyphs.size(), m_lastRenderSeconds * 1000);
        if (m_config.use_gpu && !m_result.usedGPU && !busy)
        {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.34f, 1), "%s", tr("已回退到 CPU", "CPU fallback"));
        }
    }
    if (!m_message.empty())
    {
        ImGui::SameLine(0, ImGui::GetFontSize());
        ensureGlyphs(m_message);
        ImGui::TextColored(m_messageError ? ImVec4(1, 0.48f, 0.42f, 1) : ImVec4(0.66f, 0.80f, 0.89f, 1), "%s", m_message.c_str());
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", m_message.c_str());
    }
}

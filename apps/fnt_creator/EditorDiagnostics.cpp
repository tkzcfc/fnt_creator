#include "Editor.h"
#include "EditorExtraTools.h"
#include "FontTools.h"
#include "ProjectDiagnostics.h"

#include <imgui_stdlib.h>
#include <algorithm>
#include <exception>
#include <sstream>

namespace
{
    using namespace project_diagnostics;

    std::string characterLabel(uint32_t cp)
    {
        if (!cp) return "-";
        return font_tools::unicodeLabel(cp) + " " + font_tools::encodeUtf8(cp);
    }

    std::string issueReport(const std::vector<Issue>& issues)
    {
        std::ostringstream out;
        for (const auto& issue : issues)
        {
            out << (issue.severity == Severity::Error ? "ERROR" :
                issue.severity == Severity::Warning ? "WARNING" : "INFO")
                << " [" << issue.code << "]";
            if (issue.page >= 0) out << " page=" << issue.page;
            if (issue.sourceCodepoint) out << " source=" << font_tools::unicodeLabel(issue.sourceCodepoint);
            if (issue.renderedCodepoint) out << " rendered=" << font_tools::unicodeLabel(issue.renderedCodepoint);
            out << " " << issue.message;
            if (!issue.file.empty()) out << " (" << issue.file << ")";
            out << '\n';
        }
        return out.str();
    }

    template<class Report>
    Report failedReport(const char* message)
    {
        Report result;
        result.ok = false;
        Issue issue;
        issue.severity = Severity::Error;
        issue.code = "inspection-failed";
        issue.message = message;
        result.issues.push_back(std::move(issue));
        return result;
    }
}

struct EditorDiagnosticsState
{
    bool scanningProject = false;
    bool scanningExport = false;
    bool hasProject = false;
    bool hasExport = false;
    async::task<project_diagnostics::ProjectReport> projectTask;
    async::task<project_diagnostics::ExportReport> exportTask;
    project_diagnostics::ProjectReport project;
    project_diagnostics::ExportReport exported;
    std::string exportPath;
    std::string checkedPath;
    bool pathInitialized = false;
    bool inspectPixels = true;
    bool showInfo = false;
    bool showWarnings = true;
    bool showErrors = true;
    bool missingOnly = false;
    bool systemOnly = false;
    std::string glyphFilter;
};

void Editor::clearAdditionalTools()
{
    if (m_diagnostics)
    {
        if (m_diagnostics->scanningProject && m_diagnostics->projectTask.valid())
            m_diagnostics->projectTask.wait();
        if (m_diagnostics->scanningExport && m_diagnostics->exportTask.valid())
            m_diagnostics->exportTask.wait();
        m_diagnostics.reset();
    }
    if (m_extraTools)
    {
        m_extraTools->clear();
        m_extraTools.reset();
    }
}

void Editor::drawAdditionalTools()
{
    if (m_extraTools || m_showUnicodeBrowser || m_showFontComparison)
    {
        if (!m_extraTools) m_extraTools = std::make_shared<editor_extra_tools::Windows>();
        const editor_extra_tools::Context context{m_config, m_showPage, configDir(),
            [this](const char* zh, const char* en) { return tr(zh, en); },
            [this](const std::string& text) { ensureGlyphs(text); }};
        std::vector<editor_extra_tools::Action> actions;
        m_extraTools->draw(context, m_showUnicodeBrowser, m_showFontComparison, actions);
        for (const auto& action : actions)
        {
            if (action.pageIndex < 0 || action.pageIndex >= (int)m_config.pages.size() ||
                !editor_extra_tools::isUnicodeScalar(action.codepoint) || action.codepoint == 0 ||
                action.codepoint == '\n' || action.codepoint == '\r') continue;
            if (action.kind == editor_extra_tools::Action::Kind::EditMapping)
            {
                editCharacterMapping(action.pageIndex, action.codepoint);
                setMessage(tr("已打开映射草稿，请编辑后应用映射。", "Mapping draft opened. Edit it and apply mappings."), false);
            }
            else
            {
                auto& chars = m_config.pages[action.pageIndex].chars;
                if (std::find(chars.begin(), chars.end(), action.codepoint) == chars.end())
                {
                    chars.push_back(action.codepoint);
                    markChanged();
                    setMessage(tr("已添加到所选页面的 chars 列表。", "Added to the selected page's chars list."), false);
                }
                else setMessage(tr("该字符已在本页的 chars 列表中。", "This character is already in this page's chars list."), false);
            }
        }
    }
    if (!m_diagnostics && !m_showProjectDiagnostics && !m_showExportDiagnostics) return;
    if (!m_diagnostics) m_diagnostics = std::make_shared<EditorDiagnosticsState>();
    auto& state = *m_diagnostics;
    if (state.scanningProject && state.projectTask.ready())
    {
        state.project = state.projectTask.get();
        state.scanningProject = false;
        state.hasProject = true;
    }
    if (state.scanningExport && state.exportTask.ready())
    {
        state.exported = state.exportTask.get();
        state.scanningExport = false;
        state.hasExport = true;
    }
    const float unit = ImGui::GetFontSize();
    const auto cell = [&](const std::string& text) {
        ensureGlyphs(text);
        ImGui::TextUnformatted(text.c_str());
        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::PushTextWrapPos(unit * 48);
            ImGui::TextUnformatted(text.c_str());
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
    };
    const auto beginWindow = [&](const char* title, bool* open) {
        const auto* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowSize(ImVec2(std::min(viewport->WorkSize.x * .92f, unit * 72),
            std::min(viewport->WorkSize.y * .92f, unit * 45)), ImGuiCond_FirstUseEver);
        return ImGui::Begin(title, open);
    };
    const auto summary = [&](const std::vector<project_diagnostics::Issue>& issues) {
        size_t errors = 0, warnings = 0, info = 0;
        for (const auto& issue : issues)
            if (issue.severity == project_diagnostics::Severity::Error) ++errors;
            else if (issue.severity == project_diagnostics::Severity::Warning) ++warnings;
            else ++info;
        ImGui::Text(tr("错误 %zu    警告 %zu    提示 %zu", "Errors %zu    Warnings %zu    Notes %zu"), errors, warnings, info);
    };
    const auto drawIssues = [&](const std::vector<project_diagnostics::Issue>& issues) {
        ImGui::Checkbox(tr("错误", "Errors"), &state.showErrors);
        ImGui::SameLine();
        ImGui::Checkbox(tr("警告", "Warnings"), &state.showWarnings);
        ImGui::SameLine();
        ImGui::Checkbox(tr("提示", "Notes"), &state.showInfo);
        std::vector<size_t> rows;
        for (size_t i = 0; i < issues.size(); ++i)
        {
            const auto severity = issues[i].severity;
            if ((severity == project_diagnostics::Severity::Error && state.showErrors) ||
                (severity == project_diagnostics::Severity::Warning && state.showWarnings) ||
                (severity == project_diagnostics::Severity::Info && state.showInfo)) rows.push_back(i);
        }
        if (rows.empty()) ImGui::TextDisabled("%s", tr("当前筛选下没有问题。", "No issues match these filters."));
        if (ImGui::BeginTable("##issues", 7, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
            ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY,
            ImVec2(0, unit * 17)))
        {
            ImGui::TableSetupColumn(tr("级别", "Level"), ImGuiTableColumnFlags_WidthFixed, unit * 6);
            ImGui::TableSetupColumn(tr("页索引", "Page index"), ImGuiTableColumnFlags_WidthFixed, unit * 6);
            ImGui::TableSetupColumn(tr("源字符", "Source"), ImGuiTableColumnFlags_WidthFixed, unit * 9);
            ImGui::TableSetupColumn(tr("渲染字符", "Rendered"), ImGuiTableColumnFlags_WidthFixed, unit * 9);
            ImGui::TableSetupColumn(tr("类型", "Code"), ImGuiTableColumnFlags_WidthFixed, unit * 14);
            ImGui::TableSetupColumn(tr("说明", "Message"), ImGuiTableColumnFlags_WidthFixed, unit * 38);
            ImGui::TableSetupColumn(tr("来源文件", "Source file"), ImGuiTableColumnFlags_WidthFixed, unit * 32);
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableHeadersRow();
            ImGuiListClipper clipper;
            clipper.Begin((int)rows.size());
            while (clipper.Step()) for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
            {
                const auto& issue = issues[rows[row]];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (issue.severity == project_diagnostics::Severity::Error)
                    ImGui::TextColored(ImVec4(1, .4f, .35f, 1), "%s", tr("错误", "Error"));
                else if (issue.severity == project_diagnostics::Severity::Warning)
                    ImGui::TextColored(ImVec4(1, .77f, .35f, 1), "%s", tr("警告", "Warning"));
                else ImGui::TextDisabled("%s", tr("提示", "Note"));
                ImGui::TableNextColumn(); cell(issue.page < 0 ? "-" : std::to_string(issue.page));
                ImGui::TableNextColumn(); cell(characterLabel(issue.sourceCodepoint));
                ImGui::TableNextColumn(); cell(characterLabel(issue.renderedCodepoint));
                ImGui::TableNextColumn(); cell(issue.code);
                ImGui::TableNextColumn(); cell(issue.message);
                ImGui::TableNextColumn(); cell(issue.file);
            }
            ImGui::EndTable();
        }
    };
    if (m_showProjectDiagnostics)
    {
        const bool visible = beginWindow(tr("项目缺字检查###project_diagnostics", "Project glyph coverage###project_diagnostics"), &m_showProjectDiagnostics);
        if (visible)
        {
            ImGui::PushID("project_diagnostics");
            ImGui::TextWrapped("%s", tr("检查所有页面、文字文件和映射替换；字体优先级与实际生成一致。页索引从 0 开始。",
                "Inspect all pages, text files and mapping replacements using the generator's font priority. Page indices start at 0."));
            ImGui::BeginDisabled(state.scanningProject);
            if (ImGui::Button(tr("扫描当前项目", "Scan current project")))
            {
                state.scanningProject = true;
                state.hasProject = false;
                state.projectTask = async::spawn([config = m_config, base = configDir()] {
                    try { return project_diagnostics::inspectProject(config, base); }
                    catch (const std::exception& error) { return failedReport<project_diagnostics::ProjectReport>(error.what()); }
                    catch (...) { return failedReport<project_diagnostics::ProjectReport>("Unknown project inspection error"); }
                });
            }
            ImGui::EndDisabled();
            if (state.scanningProject) { ImGui::SameLine(); ImGui::TextUnformatted(tr("扫描中…", "Scanning...")); }
            if (state.hasProject)
            {
                const auto& report = state.project;
                const auto& stats = report.stats;
                ImGui::SameLine();
                if (ImGui::Button(tr("复制报告", "Copy report")))
                {
                    std::ostringstream out;
                    out << "Project glyph coverage snapshot\nPages: " << stats.pages << "\nInput characters: " << stats.inputCharacters
                        << "\nUnique source characters: " << stats.uniqueCharacters << "\nRepeated source characters: " << stats.duplicateCharacters
                        << "\nRendered characters: " << stats.renderedGlyphs << "\nConfigured font hits: " << stats.configuredGlyphs
                        << "\nSystem fallback characters: " << stats.systemGlyphs << "\nMissing characters: " << stats.missingGlyphs << "\n\n"
                        << issueReport(report.issues) << "\nFont usage (zero-based page index)\n";
                    for (const auto& glyph : report.glyphs)
                        out << glyph.page << '\t' << font_tools::unicodeLabel(glyph.sourceCodepoint) << '\t'
                            << font_tools::unicodeLabel(glyph.renderedCodepoint) << '\t' << glyph.fontName << '\t'
                            << glyph.fontSource << '\t' << (glyph.missing ? "missing" : glyph.configured ? "configured" : "system") << '\n';
                    ImGui::SetClipboardText(out.str().c_str());
                }
                ImGui::TextDisabled("%s", tr("结果为扫描时的快照；修改配置、字体或文字文件后请重新扫描。", "Results are a snapshot. Rescan after changing the configuration, fonts or text files."));
                ImGui::Text(tr("页面 %zu  输入字符 %zu  唯一源字符 %zu  重复源字符 %zu", "Pages %zu  Input %zu  Unique source characters %zu  Repeated %zu"),
                    stats.pages, stats.inputCharacters, stats.uniqueCharacters, stats.duplicateCharacters);
                ImGui::Text(tr("渲染字符 %zu  配置字体命中 %zu  系统回退 %zu  缺字 %zu", "Rendered characters %zu  Configured hits %zu  System fallback %zu  Missing %zu"),
                    stats.renderedGlyphs, stats.configuredGlyphs, stats.systemGlyphs, stats.missingGlyphs);
                summary(report.issues);
                if (ImGui::BeginTabBar("##project_tabs"))
                {
                    if (ImGui::BeginTabItem(tr("问题", "Issues")))
                    {
                        drawIssues(report.issues);
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem(tr("字体使用", "Font usage")))
                    {
                        ImGui::Checkbox(tr("只看缺字", "Missing only"), &state.missingOnly);
                        ImGui::SameLine();
                        ImGui::Checkbox(tr("只看系统回退", "System fallback only"), &state.systemOnly);
                        ImGui::InputText(tr("筛选字体或字符编码", "Filter font or code point"), &state.glyphFilter);
                        std::vector<size_t> rows;
                        for (size_t i = 0; i < report.glyphs.size(); ++i)
                        {
                            const auto& glyph = report.glyphs[i];
                            if (state.missingOnly && !glyph.missing) continue;
                            if (state.systemOnly && (glyph.missing || glyph.configured)) continue;
                            if (!state.glyphFilter.empty() && glyph.fontName.find(state.glyphFilter) == std::string::npos &&
                                glyph.fontSource.find(state.glyphFilter) == std::string::npos &&
                                font_tools::unicodeLabel(glyph.sourceCodepoint).find(state.glyphFilter) == std::string::npos &&
                                font_tools::unicodeLabel(glyph.renderedCodepoint).find(state.glyphFilter) == std::string::npos) continue;
                            rows.push_back(i);
                        }
                        if (ImGui::BeginTable("##font_usage", 7, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                            ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY, ImVec2(0, unit * 20)))
                        {
                            const char* columns[] = {tr("页索引", "Page index"), tr("源字符", "Source"), tr("渲染字符", "Rendered"),
                                tr("状态", "Status"), tr("映射", "Mapped"), tr("字体", "Font"), tr("字体来源", "Font source")};
                            for (const auto* column : columns) ImGui::TableSetupColumn(column, ImGuiTableColumnFlags_WidthFixed, unit * 11);
                            ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
                            ImGuiListClipper clipper; clipper.Begin((int)rows.size());
                            while (clipper.Step()) for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
                            {
                                const auto& glyph = report.glyphs[rows[row]];
                                ImGui::TableNextRow();
                                ImGui::TableNextColumn(); cell(std::to_string(glyph.page));
                                ImGui::TableNextColumn(); cell(characterLabel(glyph.sourceCodepoint));
                                ImGui::TableNextColumn(); cell(characterLabel(glyph.renderedCodepoint));
                                ImGui::TableNextColumn(); cell(glyph.missing ? tr("缺字", "Missing") : glyph.configured ? tr("配置", "Configured") : tr("系统回退", "System fallback"));
                                ImGui::TableNextColumn(); cell(glyph.mapped ? tr("是", "Yes") : "-");
                                ImGui::TableNextColumn(); cell(glyph.fontName);
                                ImGui::TableNextColumn(); cell(glyph.fontSource);
                            }
                            ImGui::EndTable();
                        }
                        ImGui::EndTabItem();
                    }
                    if (ImGui::BeginTabItem(tr("文字文件", "Text files")))
                    {
                        if (report.textFiles.empty()) ImGui::TextDisabled("%s", tr("没有文字文件。", "No text files."));
                        for (const auto& file : report.textFiles)
                        {
                            cell(file.resolvedPath.empty() ? file.file : file.resolvedPath);
                            ImGui::Text(tr("页索引 %d  字符 %zu  唯一字符 %zu", "Page index %d  Characters %zu  Unique %zu"), file.configIndex, file.characterCount, file.uniqueCount);
                            if (!file.error.empty()) cell(file.error);
                            ImGui::Separator();
                        }
                        ImGui::EndTabItem();
                    }
                    ImGui::EndTabBar();
                }
            }
            ImGui::PopID();
        }
        ImGui::End();
    }
    if (m_showExportDiagnostics)
    {
        const bool visible = beginWindow(tr("导出检查###export_diagnostics", "Export inspection###export_diagnostics"), &m_showExportDiagnostics);
        if (visible)
        {
            ImGui::PushID("export_diagnostics");
            if (!state.pathInitialized)
            {
                state.exportPath = editor_io::pathToUtf8(resolveOutputPath());
                state.pathInitialized = true;
            }
            ImGui::TextWrapped("%s", tr("只读检查已有 BMFont 文本文件和引用的 PNG，不会触发导出。相对路径以配置目录为基准。", "Inspect an existing BMFont text file and its PNG pages without exporting. Relative paths use the configuration directory."));
            ensureGlyphs(state.exportPath);
            ImGui::InputText(tr("FNT 路径", "FNT path"), &state.exportPath);
            if (ImGui::Button(tr("使用项目导出路径", "Use project output path")))
                state.exportPath = editor_io::pathToUtf8(resolveOutputPath());
            ImGui::Checkbox(tr("检查像素与边缘留白", "Inspect pixels and edge padding"), &state.inspectPixels);
            ImGui::BeginDisabled(state.scanningExport || m_exporting || state.exportPath.empty());
            if (ImGui::Button(tr("检查文件", "Inspect files")))
            {
                auto path = editor_io::pathFromUtf8(state.exportPath);
                if (!path.is_absolute()) path = configDir() / path;
                state.checkedPath = editor_io::pathToUtf8(path.lexically_normal());
                state.scanningExport = true;
                state.hasExport = false;
                state.exportTask = async::spawn([path, pixels = state.inspectPixels] {
                    try { return project_diagnostics::inspectExport(path, pixels); }
                    catch (const std::exception& error) { return failedReport<project_diagnostics::ExportReport>(error.what()); }
                    catch (...) { return failedReport<project_diagnostics::ExportReport>("Unknown export inspection error"); }
                });
            }
            ImGui::EndDisabled();
            if (m_exporting) ImGui::TextDisabled("%s", tr("导出完成后即可检查文件。", "Wait for the export to finish before inspecting its files."));
            if (state.scanningExport) { ImGui::SameLine(); ImGui::TextUnformatted(tr("检查中…", "Inspecting...")); }
            if (state.hasExport)
            {
                const auto& report = state.exported;
                ImGui::SameLine();
                if (ImGui::Button(tr("复制报告", "Copy report")))
                {
                    std::ostringstream out;
                    out << "Export inspection snapshot\n" << state.checkedPath << "\nPages: " << report.pages.size()
                        << "\nCharacters: " << report.glyphs.size() << "\nAtlas: " << report.width << 'x' << report.height
                        << "\nLine height: " << report.lineHeight << "\nBase: " << report.base << "\n\n" << issueReport(report.issues);
                    for (const auto& page : report.pages) out << "Page " << page.id << ": " << page.resolvedFile << ' ' << page.width << 'x' << page.height << '\n';
                    ImGui::SetClipboardText(out.str().c_str());
                }
                cell(state.checkedPath);
                ImGui::TextDisabled("%s", tr("结果为检查时的快照；重新导出后请再次检查。页索引为 FNT 中的 page ID。", "Results are a snapshot. Recheck after exporting. Page indices are the FNT page IDs."));
                ImGui::Text(tr("页面 %zu  字符 %zu  图集 %d × %d  行高 %d  基线 %d", "Pages %zu  Characters %zu  Atlas %d x %d  Line height %d  Base %d"),
                    report.pages.size(), report.glyphs.size(), report.width, report.height, report.lineHeight, report.base);
                summary(report.issues);
                drawIssues(report.issues);
                if (ImGui::CollapsingHeader(tr("图集页面", "Atlas pages")))
                    for (const auto& page : report.pages)
                    {
                        ImGui::Text("%d: %d x %d", page.id, page.width, page.height);
                        ImGui::SameLine(); cell(page.resolvedFile);
                    }
                ImGui::TextWrapped("%s", tr("边缘有墨色仅为提示，背景和调试框也可能触边，不能据此断言裁切。每张 PNG 解码及该页累计字格扫描各限 16×1024×1024 像素，超限跳过相应像素检查。", "Ink touching a cell edge is advisory: backgrounds and debug frames may touch edges intentionally. PNG decoding and cumulative glyph scans each have a 16 x 1024 x 1024 pixel limit per page; checks over that limit are skipped."));
            }
            ImGui::PopID();
        }
        ImGui::End();
    }
}

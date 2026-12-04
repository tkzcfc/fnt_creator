// Font investigation tools use the same resolver as atlas generation.
#include "Editor.h"
#include "FontTools.h"
#include "Utils.h"

#include <imgui_stdlib.h>
#include <algorithm>
#include <cfloat>
#include <exception>
#include <unordered_set>

namespace
{
    struct FontSearchResult
    {
        std::vector<font_tools::FontMatch> fonts;
        std::vector<std::string> errors;
    };

    struct MappingDraft
    {
        std::vector<CharacterMapping> rows;
        std::string original;
        bool edited = false;
        ImGuiTextFilter filter;
        int selectedRow = -1;
    };

    std::string fontSettingsKey(const PageConfig& page)
    {
        std::string key;
        const auto add = [&](const std::string& text) {
            key += std::to_string(text.size()) + ':' + text;
        };
        for (const auto& font : page.fonts) add(font);
        key += '|';
        for (const auto& mapping : page.character_mappings)
        {
            add(mapping.character);
            add(mapping.text);
            for (const auto& font : mapping.fonts) add(font);
            key += ';';
        }
        return key;
    }

    std::unique_ptr<Texture> uploadPreview(const SkBitmap& bitmap)
    {
        if (bitmap.empty() || !bitmap.getPixels()) return {};
        auto texture = std::make_unique<Texture>();
        // FontTools provides tightly packed, unpremultiplied RGBA8888 pixels.
        if (!texture->initWithData(bitmap.width(), bitmap.height(),
                static_cast<unsigned char*>(bitmap.getPixels()), true))
            return {};
        return texture;
    }

    void showPreview(Texture* texture, float maxHeight = FLT_MAX, bool fitWidth = true)
    {
        if (!texture || !texture->texture_id()) return;
        float scale = fitWidth ? std::min(1.0f, ImGui::GetContentRegionAvail().x / (float)texture->width()) : 1.0f;
        scale = std::min(scale, maxHeight / (float)texture->height());
        const ImVec2 size(texture->width() * scale, texture->height() * scale);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y),
            IM_COL32(28, 34, 42, 255));
        ImGui::Image((ImTextureID)(intptr_t)texture->texture_id(), size);
    }
}

struct EditorFontToolsState
{
    std::unordered_map<int, MappingDraft> mappingDrafts;
    std::string character = "A";
    std::string unicode = "U+0041";
    std::string inputError;
    font_tools::Options finderOptions;
    int finderPage = 0;
    bool finderFirst = true;
    bool finderDirty = true;
    bool finding = false;
    async::task<FontSearchResult> finderTask;
    std::vector<font_tools::FontMatch> matches;
    std::vector<std::string> finderErrors;
    std::unordered_map<int, std::unique_ptr<Texture>> matchTextures;
    std::unordered_map<int, std::string> matchPreviewErrors;
    std::string foundText;
    std::string foundKey;
    font_tools::Options foundOptions;
    size_t configuredCount = 0;

    std::string text = "Hello, world!";
    font_tools::Options analysisOptions;
    int analysisPage = 0;
    bool analysisFirst = true;
    bool analysisDirty = true;
    bool analyzing = false;
    async::task<font_tools::RenderedPreview> analysisTask;
    font_tools::RenderedPreview analysis;
    std::unique_ptr<Texture> analysisTexture;
    std::string analyzedKey;
    std::string analyzedText;
    std::string pendingAnalysisText;
    font_tools::Options analyzedOptions;
    font_tools::Options pendingAnalysisOptions;
};

void Editor::clearFontTools()
{
    if (m_fontTools)
    {
        if (m_fontTools->finding && m_fontTools->finderTask.valid())
            m_fontTools->finderTask.wait();
        if (m_fontTools->analyzing && m_fontTools->analysisTask.valid())
            m_fontTools->analysisTask.wait();
        m_fontTools.reset();
    }
}

void Editor::drawCharacterMappings(bool& refresh)
{
    if (m_config.pages.empty()) return;
    if (!m_fontTools) m_fontTools = std::make_shared<EditorFontToolsState>();
    auto& page = m_config.pages[m_showPage];
    auto& draft = m_fontTools->mappingDrafts[m_showPage];
    const std::string key = fontSettingsKey(page);
    if (draft.original != key && !draft.edited)
    {
        draft.rows = page.character_mappings;
        draft.original = key;
        draft.selectedRow = -1;
    }
    const bool focusMapping = m_focusMapping != 0;
    if (focusMapping) ImGui::SetNextItemOpen(true);
    if (!ImGui::CollapsingHeader(tr("单字渲染映射", "Character rendering mappings"))) return;
    if (focusMapping) ImGui::SetScrollHereY(0.3f);
    ImGui::TextDisabled("%s", tr("点击行编辑替换文本和后备字体", "Click a row to edit text and fonts"));
    helpMarker("单个源字符可渲染为多个字符，例如 A → Hello。点击列表中的映射编辑替换文本和后备字体。字体按“映射字体 → 本页字体 → 系统”顺序查找；替换文本留空时保留原字符。所有编辑均为草稿，点击“应用映射”后生效。",
        "Render one source character as one or more characters, e.g. A to Hello. Click a row to edit replacement text and override fonts. Fonts are tried in mapping, page, then system order. Empty replacements keep the source character. Changes remain drafts until Apply mappings.");

    bool openEditor = false;
    if (focusMapping)
    {
        for (size_t i = 0; i < draft.rows.size(); ++i)
        {
            uint32_t cp = 0;
            if (font_tools::singleCodepoint(draft.rows[i].character, cp) && cp == m_focusMapping)
            {
                draft.selectedRow = (int)i;
                draft.filter.Clear();
                openEditor = true;
                break;
            }
        }
        m_focusMapping = 0;
    }

    if (ImGui::Button(tr("添加映射", "Add mapping")))
    {
        draft.rows.emplace_back();
        draft.selectedRow = (int)draft.rows.size() - 1;
        draft.filter.Clear();
        draft.edited = true;
        openEditor = true;
    }
    ImGui::SameLine();
    ImGui::TextDisabled(tr("共 %zu 条%s", "%zu mappings%s"), draft.rows.size(),
        draft.edited ? tr(" · 未应用", " - unapplied") : "");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##mapping_filter", tr("搜索字符、替换文本、字体或 U+ 编码", "Search character, text, font or U+ code"),
        draft.filter.InputBuf, IM_ARRAYSIZE(draft.filter.InputBuf)))
        draft.filter.Build();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("也可搜索 U+0041 等 Unicode 编码。清空搜索可显示全部映射。",
            "Unicode labels such as U+0041 are searchable. Clear the search to show all mappings."));

    std::unordered_map<uint32_t, size_t> sourceCounts;
    for (const auto& mapping : draft.rows)
    {
        uint32_t cp = 0;
        if (font_tools::singleCodepoint(mapping.character, cp)) ++sourceCounts[cp];
    }
    const auto rowValid = [&](const CharacterMapping& mapping) {
        uint32_t cp = 0;
        return font_tools::singleCodepoint(mapping.character, cp) && cp != 0 && cp != '\n' && cp != '\r' &&
            sourceCounts[cp] == 1 && mapping.text.find_first_of("\r\n") == std::string::npos &&
            mapping.text.find('\0') == std::string::npos;
    };
    std::vector<int> visibleRows;
    for (size_t i = 0; i < draft.rows.size(); ++i)
    {
        if (!draft.filter.IsActive())
        {
            visibleRows.push_back((int)i);
            continue;
        }
        const auto& mapping = draft.rows[i];
        std::string search = mapping.character + '\n' + mapping.text;
        uint32_t cp = 0;
        if (font_tools::singleCodepoint(mapping.character, cp)) search += '\n' + font_tools::unicodeLabel(cp);
        for (const auto& font : mapping.fonts) search += '\n' + font;
        if (draft.filter.PassFilter(search.c_str())) visibleRows.push_back((int)i);
    }
    const float unit = ImGui::GetFontSize();
    const float rowHeight = ImGui::GetTextLineHeight() + ImGui::GetStyle().CellPadding.y * 2;
    const float listHeight = rowHeight * 8 + ImGui::GetStyle().WindowPadding.y;
    const auto tableFlags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
        ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY | ImGuiTableFlags_NoSavedSettings;
    if (ImGui::BeginTable("##mapping_list", 3, tableFlags, ImVec2(0, listHeight)))
    {
        ImGui::TableSetupColumn(tr("源字符", "Source"), ImGuiTableColumnFlags_WidthFixed, unit * 4.2f);
        ImGui::TableSetupColumn(tr("替换文本", "Replacement"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn(tr("字体", "Fonts"), ImGuiTableColumnFlags_WidthFixed, unit * 4.2f);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        if (visibleRows.empty())
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", draft.rows.empty() ? tr("还没有映射", "No mappings") : tr("没有匹配项", "No matches"));
        }
        ImGuiListClipper clipper;
        clipper.Begin((int)visibleRows.size(), rowHeight);
        if (openEditor)
        {
            const auto selected = std::find(visibleRows.begin(), visibleRows.end(), draft.selectedRow);
            if (selected != visibleRows.end())
            {
                const int index = (int)std::distance(visibleRows.begin(), selected);
                clipper.ForceDisplayRangeByIndices(index, index + 1);
            }
        }
        while (clipper.Step())
        {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
            {
                const int index = visibleRows[row];
                const auto& mapping = draft.rows[index];
                ImGui::PushID(index);
                ImGui::TableNextRow(0, rowHeight);
                ImGui::TableNextColumn();
                std::string source = mapping.character.empty() ? tr("未设置", "Unset") : mapping.character;
                std::replace(source.begin(), source.end(), '\n', ' ');
                std::replace(source.begin(), source.end(), '\r', ' ');
                ensureGlyphs(source);
                if (!rowValid(mapping)) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, .5f, .4f, 1));
                if (ImGui::Selectable((source + "##mapping").c_str(), draft.selectedRow == index,
                    ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowItemOverlap))
                {
                    draft.selectedRow = index;
                    openEditor = true;
                }
                if (!rowValid(mapping)) ImGui::PopStyleColor();
                if (openEditor && draft.selectedRow == index) ImGui::SetScrollHereY();
                if (ImGui::IsItemHovered())
                {
                    uint32_t cp = 0;
                    const std::string code = font_tools::singleCodepoint(mapping.character, cp) ? font_tools::unicodeLabel(cp) : "";
                    ImGui::BeginTooltip();
                    ImGui::PushTextWrapPos(unit * 28);
                    if (!code.empty()) ImGui::TextUnformatted(code.c_str());
                    ensureGlyphs(mapping.text);
                    ImGui::TextWrapped("%s", mapping.text.empty() ? tr("保留原字符", "Keep original character") : mapping.text.c_str());
                    if (!rowValid(mapping)) ImGui::TextUnformatted(tr("请检查源字符是否唯一、替换文本是否含换行。", "Check the source is unique and replacements have no line breaks."));
                    ImGui::PopTextWrapPos();
                    ImGui::EndTooltip();
                }
                ImGui::TableNextColumn();
                std::string replacement = mapping.text;
                std::replace(replacement.begin(), replacement.end(), '\n', ' ');
                std::replace(replacement.begin(), replacement.end(), '\r', ' ');
                ensureGlyphs(replacement);
                if (replacement.empty()) ImGui::TextDisabled("%s", tr("保留原字", "Original"));
                else ImGui::TextUnformatted(replacement.c_str());
                ImGui::TableNextColumn();
                if (mapping.fonts.empty()) ImGui::TextDisabled("%s", tr("本页", "Page"));
                else ImGui::Text(tr("%zu 个", "%zu"), mapping.fonts.size());
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    if (draft.filter.IsActive())
        ImGui::TextDisabled(tr("显示 %zu / %zu 条", "Showing %zu / %zu"), visibleRows.size(), draft.rows.size());

    const char* editorTitle = tr("编辑字符映射###mapping_editor", "Edit character mapping###mapping_editor");
    if (openEditor) ImGui::OpenPopup(editorTitle);
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowSize(ImVec2(std::min(viewport->WorkSize.x * .9f, unit * 40), 0), ImGuiCond_Appearing);
    bool editorOpen = true;
    if (ImGui::BeginPopupModal(editorTitle, &editorOpen, ImGuiWindowFlags_AlwaysAutoResize))
    {
        if (draft.selectedRow >= 0 && draft.selectedRow < (int)draft.rows.size())
        {
            auto& mapping = draft.rows[draft.selectedRow];
            ImGui::TextDisabled(tr("映射 %d / %zu · 修改暂存为草稿", "Mapping %d / %zu - changes remain drafts"),
                draft.selectedRow + 1, draft.rows.size());
            ImGui::Spacing();
            ImGui::TextUnformatted(tr("源字符", "Source character"));
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (openEditor) ImGui::SetKeyboardFocusHere();
            ensureGlyphs(mapping.character);
            draft.edited |= ImGui::InputText("##mapping_source", &mapping.character);
            uint32_t cp = 0;
            const bool sourceValid = font_tools::singleCodepoint(mapping.character, cp) && cp != 0 && cp != '\n' && cp != '\r';
            if (!sourceValid)
                ImGui::TextColored(ImVec4(1, .5f, .4f, 1), "%s", tr("请输入恰好一个有效字符。", "Enter exactly one valid character."));
            else if (std::count_if(draft.rows.begin(), draft.rows.end(), [&](const auto& other) { return other.character == mapping.character; }) > 1)
                ImGui::TextColored(ImVec4(1, .5f, .4f, 1), "%s", tr("该源字符已有映射。", "This source character already has a mapping."));
            ImGui::TextUnformatted(tr("替换文本", "Replacement text"));
            ImGui::SetNextItemWidth(-FLT_MIN);
            ensureGlyphs(mapping.text);
            draft.edited |= ImGui::InputTextWithHint("##mapping_text", tr("留空保留原字符", "Leave empty to keep the original character"), &mapping.text);
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextUnformatted(tr("该字的后备字体", "Override fonts"));
            helpMarker("可填字体名、文件路径、目录或通配符。按列表顺序查找，再尝试本页字体和系统字体。",
                "Use a family name, file, directory or glob. Fonts are tried in this order, then page fonts and system fallback.");
            int removeFont = -1;
            int moveFont = -1;
            ImGui::BeginChild("##mapping_fonts", ImVec2(0, ImGui::GetFrameHeightWithSpacing() * 4), true);
            if (mapping.fonts.empty())
                ImGui::TextDisabled("%s", tr("使用本页字体与系统后备字体", "Use page fonts and system fallback"));
            for (size_t j = 0; j < mapping.fonts.size(); ++j)
            {
                ImGui::PushID((int)j);
                ImGui::BeginDisabled(j == 0);
                if (ImGui::ArrowButton("##up", ImGuiDir_Up)) moveFont = (int)j;
                ImGui::EndDisabled();
                ImGui::SameLine();
                ensureGlyphs(mapping.fonts[j]);
                const float removeWidth = ImGui::CalcTextSize(tr("删除", "Remove")).x + ImGui::GetStyle().FramePadding.x * 2;
                ImGui::SetNextItemWidth(-removeWidth - ImGui::GetStyle().ItemSpacing.x);
                draft.edited |= ImGui::InputText("##mapping_font", &mapping.fonts[j]);
                ImGui::SameLine();
                if (ImGui::Button(tr("删除", "Remove"))) removeFont = (int)j;
                ImGui::PopID();
            }
            ImGui::EndChild();
            if (moveFont > 0)
            {
                std::swap(mapping.fonts[moveFont], mapping.fonts[moveFont - 1]);
                draft.edited = true;
            }
            if (removeFont >= 0)
            {
                mapping.fonts.erase(mapping.fonts.begin() + removeFont);
                draft.edited = true;
            }
            if (ImGui::Button(tr("添加后备字体", "Add override font")))
            {
                mapping.fonts.emplace_back();
                draft.edited = true;
            }
            ImGui::Spacing();
            ImGui::Separator();
            if (ImGui::Button(tr("完成编辑", "Done editing"))) ImGui::CloseCurrentPopup();
            ImGui::SameLine();
            if (ImGui::Button(tr("删除此映射", "Delete mapping")))
            {
                draft.rows.erase(draft.rows.begin() + draft.selectedRow);
                draft.selectedRow = -1;
                draft.edited = true;
                ImGui::CloseCurrentPopup();
            }
        }
        else ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    if (draft.edited && draft.original != key)
        ImGui::TextWrapped("%s", tr("配置已更新；可重新载入映射，或应用当前草稿。", "Configuration changed; reload mappings or apply this draft."));
    std::unordered_set<uint32_t> sources;
    bool valid = true;
    for (const auto& mapping : draft.rows)
    {
        uint32_t cp = 0;
        valid &= font_tools::singleCodepoint(mapping.character, cp) && cp != 0 && cp != '\n' && cp != '\r';
        valid &= sources.insert(cp).second;
        valid &= mapping.text.find_first_of("\r\n") == std::string::npos && mapping.text.find('\0') == std::string::npos;
    }
    ImGui::BeginDisabled(!draft.edited || !valid);
    if (ImGui::Button(tr("应用映射", "Apply mappings")))
    {
        // Ignore empty optional font rows instead of serializing a draft placeholder.
        for (auto& mapping : draft.rows)
            mapping.fonts.erase(std::remove(mapping.fonts.begin(), mapping.fonts.end(), std::string()), mapping.fonts.end());
        page.character_mappings = draft.rows;
        draft.original = fontSettingsKey(page);
        draft.edited = false;
        refresh = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!draft.edited);
    if (ImGui::Button(tr("重新载入", "Reload mappings")))
    {
        draft.rows = page.character_mappings;
        draft.original = key;
        draft.edited = false;
        draft.selectedRow = -1;
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled("%s", tr("点击行编辑；应用后生效。", "Click a row to edit; apply to update the project."));
    if (!valid)
        ImGui::TextWrapped("%s", tr("红色项需要修正：源字符须唯一，替换文本不能包含换行。", "Fix the red rows: sources must be unique characters; replacements must not contain line breaks."));
}

void Editor::editCharacterMapping(int pageIndex, uint32_t codepoint)
{
    if (pageIndex < 0 || pageIndex >= (int)m_config.pages.size() || codepoint == 0 ||
        codepoint == '\n' || codepoint == '\r') return;
    const auto text = font_tools::encodeUtf8(codepoint);
    if (text.empty()) return;
    if (!m_fontTools) m_fontTools = std::make_shared<EditorFontToolsState>();
    const auto& page = m_config.pages[pageIndex];
    auto& draft = m_fontTools->mappingDrafts[pageIndex];
    const std::string key = fontSettingsKey(page);
    if (!draft.edited && draft.original != key)
    {
        draft.rows = page.character_mappings;
        draft.original = key;
    }
    const auto found = std::find_if(draft.rows.begin(), draft.rows.end(), [&](const auto& row) {
        return row.character == text;
    });
    if (found == draft.rows.end())
    {
        CharacterMapping mapping;
        mapping.character = text;
        draft.rows.push_back(std::move(mapping));
        draft.edited = true;
    }
    const bool pageChanged = m_showPage != pageIndex;
    m_showPage = pageIndex;
    m_section = Section::Content;
    m_focusMapping = codepoint;
    if (pageChanged) requestRender();
}

void Editor::drawFontTools()
{
    if (!m_fontTools && !m_showFontFinder && !m_showFontAnalysis) return;
    if (!m_fontTools) m_fontTools = std::make_shared<EditorFontToolsState>();
    auto& state = *m_fontTools;
    if (state.finding && state.finderTask.ready())
    {
        auto result = state.finderTask.get();
        state.matches = std::move(result.fonts);
        state.finderErrors = std::move(result.errors);
        state.finding = false;
        state.matchTextures.clear();
        state.matchPreviewErrors.clear();
        state.configuredCount = (size_t)std::count_if(state.matches.begin(), state.matches.end(),
            [](const auto& match) { return match.configured; });
    }
    if (state.analyzing && state.analysisTask.ready())
    {
        state.analysis = state.analysisTask.get();
        state.analysisTexture = uploadPreview(state.analysis.bitmap);
        state.analyzedText = std::move(state.pendingAnalysisText);
        state.analyzedOptions = state.pendingAnalysisOptions;
        state.analyzing = false;
    }
    const float unit = ImGui::GetFontSize();
    if (!m_showFontFinder) state.matchTextures.clear();
    auto beginTool = [&](const char* title, bool* open) {
        const auto* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowSize(ImVec2(std::min(viewport->WorkSize.x * .9f, unit * 55),
            std::min(viewport->WorkSize.y * .9f, unit * 43)), ImGuiCond_FirstUseEver);
        return ImGui::Begin(title, open);
    };
    auto pageSelector = [&](int& selected) {
        if (m_config.pages.empty())
        {
            ImGui::TextDisabled("%s", tr("当前配置没有页面。", "The configuration has no pages."));
            return false;
        }
        selected = std::clamp(selected, 0, (int)m_config.pages.size() - 1);
        bool changed = false;
        const std::string label = stringFormat(tr("第 %d 页", "Page %d"), selected + 1);
        ImGui::SetNextItemWidth(unit * 12);
        if (ImGui::BeginCombo(tr("配置页面", "Configuration page"), label.c_str()))
        {
            for (size_t i = 0; i < m_config.pages.size(); ++i)
            {
                const std::string name = stringFormat(tr("第 %d 页", "Page %d"), (int)i + 1);
                if (ImGui::Selectable(name.c_str(), selected == (int)i))
                {
                    selected = (int)i;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        return changed;
    };
    auto optionsControls = [&](font_tools::Options& options) {
        bool changed = ImGui::SliderFloat(tr("字号", "Font size"), &options.fontSize, 8, 144, "%.0f px");
        changed |= ImGui::Checkbox(tr("粗体", "Bold"), &options.bold);
        ImGui::SameLine();
        changed |= ImGui::Checkbox(tr("斜体", "Italic"), &options.italic);
        ImGui::SameLine();
        changed |= ImGui::Checkbox(tr("下划线", "Underline"), &options.underline);
        ImGui::SameLine();
        changed |= ImGui::Checkbox(tr("删除线", "Strikethrough"), &options.strikeThrough);
        return changed;
    };
    auto settingsKey = [&](int page) {
        return editor_io::pathToUtf8(configDir()) + ':' + std::to_string(page) + ':' +
            (page >= 0 && page < (int)m_config.pages.size() ? fontSettingsKey(m_config.pages[page]) : std::string());
    };
    if (m_showFontFinder)
    {
        const bool visible = beginTool(tr("查找字符字体###font_finder", "Find fonts for a character###font_finder"), &m_showFontFinder);
        if (visible)
        {
            if (state.finderFirst)
            {
                state.finderPage = m_showPage;
                state.finderOptions.fontSize = (float)std::clamp(m_config.text_style.font_size, 8, 144);
                state.finderOptions.bold = m_config.text_style.is_bold;
                state.finderOptions.italic = m_config.text_style.is_italic;
            }
            state.finderDirty |= pageSelector(state.finderPage);
            ensureGlyphs(state.character);
            if (ImGui::InputText(tr("字符", "Character"), &state.character))
            {
                uint32_t cp = 0;
                if (font_tools::singleCodepoint(state.character, cp) && cp != 0)
                {
                    state.unicode = font_tools::unicodeLabel(cp);
                    state.inputError.clear();
                }
                else state.inputError = tr("请输入恰好一个 Unicode 字符。", "Enter exactly one Unicode character.");
                state.finderDirty = true;
            }
            if (ImGui::InputText(tr("Unicode 编码", "Unicode code point"), &state.unicode))
            {
                uint32_t cp = 0;
                if (font_tools::parseUnicode(state.unicode, cp) && cp != 0)
                {
                    state.character = font_tools::encodeUtf8(cp);
                    state.inputError.clear();
                    ensureGlyphs(state.character);
                }
                else state.inputError = tr("无效码点。使用 U+1F60A、0x1F60A 或十六进制 1F60A。", "Invalid code point. Use U+1F60A, 0x1F60A or hexadecimal 1F60A.");
                state.finderDirty = true;
            }
            ImGui::TextDisabled("%s", tr("字符和编码双向同步；裸编码按十六进制解析。", "Character and code point stay in sync; bare numbers use hexadecimal."));
            state.finderDirty |= optionsControls(state.finderOptions);
            const std::string key = settingsKey(state.finderPage);
            if (key != state.foundKey) state.finderDirty = true;
            if (!state.inputError.empty())
                ImGui::TextColored(ImVec4(1, .5f, .4f, 1), "%s", state.inputError.c_str());
            ImGui::BeginDisabled(state.finding || !state.inputError.empty() || m_config.pages.empty());
            bool search = ImGui::Button(tr("查找 / 刷新", "Find / refresh"));
            ImGui::EndDisabled();
            search |= state.finderFirst && !state.finding && !m_config.pages.empty();
            state.finderFirst = false;
            if (search && !state.finding)
            {
                uint32_t cp = 0;
                if (font_tools::singleCodepoint(state.character, cp))
                {
                    const auto config = m_config;
                    const auto base = configDir();
                    const auto options = state.finderOptions;
                    const int page = state.finderPage;
                    state.foundText = state.character;
                    state.foundOptions = options;
                    state.foundKey = key;
                    state.matches.clear();
                    state.matchTextures.clear();
                    state.matchPreviewErrors.clear();
                    state.finderErrors.clear();
                    state.configuredCount = 0;
                    state.finderDirty = false;
                    state.finding = true;
                    state.finderTask = async::spawn([config, base, options, page, cp] {
                        FontSearchResult result;
                        try { result.fonts = font_tools::findFonts(config, page, base, cp, options, &result.errors); }
                        catch (const std::exception& error) { result.errors.push_back(error.what()); }
                        catch (...) { result.errors.push_back("Font search failed"); }
                        return result;
                    });
                }
            }
            ImGui::SameLine();
            if (state.finding) ImGui::TextUnformatted(tr("正在查找…", "Searching..."));
            else if (state.finderDirty) ImGui::TextDisabled("%s", tr("参数已更改，请刷新结果。", "Settings changed; refresh the results."));
            else ImGui::Text(tr("%zu 个字体", "%zu font faces"), state.matches.size());
            if (!state.finderErrors.empty() && ImGui::CollapsingHeader(
                stringFormat(tr("字体加载提示 (%zu)", "Font loading diagnostics (%zu)"), state.finderErrors.size()).c_str()))
            {
                ImGui::BeginChild("##font_diagnostics", ImVec2(0, unit * 5), true);
                for (const auto& error : state.finderErrors)
                {
                    ensureGlyphs(error);
                    ImGui::TextWrapped("%s", error.c_str());
                }
                ImGui::EndChild();
            }
            ImGui::Separator();
            if (!state.foundText.empty())
            {
                ensureGlyphs(state.foundText);
                ImGui::Text(tr("结果字符：%s", "Results for: %s"), state.foundText.c_str());
            }
            ImGui::BeginChild("##font_matches", ImVec2(0, 0), false);
            const float gap = ImGui::GetStyle().ItemSpacing.x;
            const float availableWidth = ImGui::GetContentRegionAvail().x;
            const int columns = std::clamp((int)((availableWidth + gap) / (unit * 17.0f + gap)), 1, 8);
            const float cardWidth = std::max(1.0f, (availableWidth - gap * (columns - 1)) / columns);
            const float cardHeight = std::max(unit * 9.0f, state.foundOptions.fontSize * 1.8f + unit * 7.0f);
            const float rowHeight = cardHeight + ImGui::GetStyle().ItemSpacing.y;
            std::unordered_set<int> visibleMatches;
            auto drawMatches = [&](int first, int count) {
                ImGuiListClipper clipper;
                // Clip whole grid rows, not individual cards, so scrolling and
                // texture lifetime tracking stay correct after a window resize.
                clipper.Begin((count + columns - 1) / columns, rowHeight);
                while (clipper.Step())
                {
                    for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
                    {
                        const float left = ImGui::GetCursorPosX();
                        const float top = ImGui::GetCursorPosY();
                        for (int column = 0; column < columns; ++column)
                        {
                            const int offset = row * columns + column;
                            if (offset >= count) break;
                            const int index = first + offset;
                            auto& match = state.matches[index];
                            ImGui::SetCursorPos(ImVec2(left + column * (cardWidth + gap), top));
                            ImGui::PushID(index);
                            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, unit * .3f);
                            if (ImGui::BeginChild("##font_card", ImVec2(cardWidth, cardHeight), true,
                                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
                            {
                                visibleMatches.insert(index);
                                ensureGlyphs(match.name);
                                ensureGlyphs(match.source);
                                // Keep the name on one clipped line; the full
                                // value is available on hover and via Copy name.
                                ImGui::TextUnformatted(match.name.c_str());
                                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", match.name.c_str());
                                ImGui::TextDisabled("%s", match.source.c_str());
                                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", match.source.c_str());
                                if (!state.matchTextures.count(index))
                                {
                                    auto preview = font_tools::renderFont(match, state.foundText, state.foundOptions);
                                    state.matchPreviewErrors[index] = preview.error;
                                    state.matchTextures[index] = uploadPreview(preview.bitmap);
                                }
                                const float copyButtonY = cardHeight - ImGui::GetStyle().WindowPadding.y - ImGui::GetFrameHeight();
                                const float previewHeight = std::max(1.0f, copyButtonY - ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y);
                                showPreview(state.matchTextures[index].get(), previewHeight);
                                const auto& previewError = state.matchPreviewErrors[index];
                                if (!previewError.empty())
                                {
                                    ensureGlyphs(previewError);
                                    ImGui::TextDisabled("%s", tr("预览失败（悬停查看）", "Preview failed (hover for details)"));
                                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", previewError.c_str());
                                }
                                ImGui::SetCursorPosY(copyButtonY);
                                if (ImGui::Button(tr("复制名称", "Copy name"), ImVec2(-FLT_MIN, 0)))
                                    ImGui::SetClipboardText((match.familyName.empty() ? match.name : match.familyName).c_str());
                            }
                            ImGui::EndChild();
                            ImGui::PopStyleVar();
                            ImGui::PopID();
                        }
                        ImGui::SetCursorPosX(left);
                        ImGui::SetCursorPosY(top + rowHeight - ImGui::GetStyle().ItemSpacing.y);
                        ImGui::Dummy(ImVec2(1, 0));
                    }
                }
            };
            ImGui::Text(tr("配置中的字体 (%zu)", "Configured fonts (%zu)"), state.configuredCount);
            drawMatches(0, (int)state.configuredCount);
            if (state.configuredCount == 0) ImGui::TextDisabled("%s", tr("配置字体中没有匹配。", "No configured font covers this character."));
            ImGui::Separator();
            ImGui::Text(tr("系统字体 (%zu)", "System fonts (%zu)"), state.matches.size() - state.configuredCount);
            drawMatches((int)state.configuredCount, (int)(state.matches.size() - state.configuredCount));
            if (state.matches.empty() && !state.finding)
                ImGui::TextWrapped("%s", tr("没有找到包含该字符的字体。请安装字体或在配置中添加字体文件。", "No matching font was found. Install a font or add a font file to the configuration."));
            ImGui::EndChild();
            // Keep this frame's texture IDs alive until ImGui has drawn them.
            for (auto it = state.matchTextures.begin(); state.matchTextures.size() > 64 && it != state.matchTextures.end();)
            {
                if (!visibleMatches.count(it->first))
                {
                    state.matchPreviewErrors.erase(it->first);
                    it = state.matchTextures.erase(it);
                }
                else ++it;
            }
        }
        ImGui::End();
    }
    if (m_showFontAnalysis)
    {
        const bool visible = beginTool(tr("文本字体分析###font_analysis", "Analyze text fonts###font_analysis"), &m_showFontAnalysis);
        if (visible)
        {
            if (state.analysisFirst)
            {
                state.analysisPage = m_showPage;
                state.analysisOptions.fontSize = (float)std::clamp(m_config.text_style.font_size, 8, 144);
                state.analysisOptions.bold = m_config.text_style.is_bold;
                state.analysisOptions.italic = m_config.text_style.is_italic;
            }
            state.analysisDirty |= pageSelector(state.analysisPage);
            ensureGlyphs(state.text);
            ImGui::TextUnformatted(tr("文本", "Text"));
            state.analysisDirty |= ImGui::InputTextMultiline("##analysis_text", &state.text, ImVec2(-FLT_MIN, unit * 5));
            state.analysisDirty |= optionsControls(state.analysisOptions);
            ImGui::TextDisabled("%s", tr("工具样式初始采用项目值；此处的样式覆盖仅用于本次分析。", "Styles start from the project values; these tool overrides apply to this analysis only."));
            ImGui::TextWrapped("%s", tr("按所选页面的单字映射与字体顺序分析。每行对应一个实际渲染字符；源字符列保留映射前的字符。",
                "Uses the selected page's character mappings and font order. Each row identifies one rendered character; Source preserves the character before mapping."));
            const std::string key = settingsKey(state.analysisPage);
            if (key != state.analyzedKey) state.analysisDirty = true;
            ImGui::BeginDisabled(state.analyzing || m_config.pages.empty());
            bool analyze = ImGui::Button(tr("渲染并分析 / 刷新", "Render and analyze / refresh"));
            ImGui::EndDisabled();
            analyze |= state.analysisFirst && !state.analyzing && !m_config.pages.empty();
            state.analysisFirst = false;
            if (analyze && !state.analyzing)
            {
                const auto config = m_config;
                const auto base = configDir();
                const auto options = state.analysisOptions;
                const int page = state.analysisPage;
                const std::string text = state.text;
                state.analyzedKey = key;
                state.pendingAnalysisText = text;
                state.pendingAnalysisOptions = options;
                state.analysisDirty = false;
                state.analyzing = true;
                state.analysisTask = async::spawn([config, base, options, page, text] {
                    try { return font_tools::analyzeText(config, page, base, text, options); }
                    catch (const std::exception& error)
                    {
                        font_tools::RenderedPreview result;
                        result.error = error.what();
                        return result;
                    }
                    catch (...)
                    {
                        font_tools::RenderedPreview result;
                        result.error = "Text analysis failed";
                        return result;
                    }
                });
            }
            ImGui::SameLine();
            if (state.analyzing) ImGui::TextUnformatted(tr("正在分析…", "Analyzing..."));
            else if (state.analysisDirty) ImGui::TextDisabled("%s", tr("参数已更改，请刷新结果。", "Settings changed; refresh the results."));
            if (!state.analysis.error.empty())
            {
                ensureGlyphs(state.analysis.error);
                ImGui::TextWrapped("%s", state.analysis.error.c_str());
            }
            if (state.analysisTexture)
            {
                ImGui::Text(tr("结果：%.0f px%s%s%s%s", "Results: %.0f px%s%s%s%s"), state.analyzedOptions.fontSize,
                    state.analyzedOptions.bold ? tr(" / 粗体", " / bold") : "",
                    state.analyzedOptions.italic ? tr(" / 斜体", " / italic") : "",
                    state.analyzedOptions.underline ? tr(" / 下划线", " / underline") : "",
                    state.analyzedOptions.strikeThrough ? tr(" / 删除线", " / strikethrough") : "");
                if (ImGui::CollapsingHeader(tr("结果中的输入文本", "Input text for these results")))
                {
                    ensureGlyphs(state.analyzedText);
                    ImGui::InputTextMultiline("##analyzed_text", &state.analyzedText, ImVec2(-FLT_MIN, unit * 3), ImGuiInputTextFlags_ReadOnly);
                }
                ImGui::BeginChild("##analysis_preview", ImVec2(0, unit * 9), true, ImGuiWindowFlags_HorizontalScrollbar);
                showPreview(state.analysisTexture.get(), FLT_MAX, false);
                ImGui::EndChild();
            }
            const auto flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable;
            ImGui::TextDisabled("%s", tr("右键单元格可复制字符、编码、字体名称或来源。", "Right-click a cell to copy its character, code point, font name or source."));
            if (ImGui::BeginTable("##glyph_fonts", 4, flags, ImVec2(0, 0)))
            {
                ImGui::TableSetupColumn(tr("源字符", "Source"), ImGuiTableColumnFlags_WidthFixed, unit * 8);
                ImGui::TableSetupColumn(tr("渲染字符", "Rendered"), ImGuiTableColumnFlags_WidthFixed, unit * 7);
                ImGui::TableSetupColumn(tr("字体", "Font"));
                ImGui::TableSetupColumn(tr("来源", "Font source"));
                ImGui::TableSetupScrollFreeze(0, 1);
                ImGui::TableHeadersRow();
                ImGuiListClipper clipper;
                clipper.Begin((int)state.analysis.glyphs.size());
                while (clipper.Step())
                {
                    for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
                    {
                        const auto& glyph = state.analysis.glyphs[row];
                        const std::string sourceCharacter = font_tools::encodeUtf8(glyph.codepoint);
                        const std::string codepoint = font_tools::unicodeLabel(glyph.codepoint);
                        const std::string source = sourceCharacter + " " + codepoint;
                        ensureGlyphs(source);
                        ensureGlyphs(glyph.text);
                        ensureGlyphs(glyph.fontName);
                        ensureGlyphs(glyph.source);
                        ImGui::PushID(row);
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(source.c_str());
                        if (ImGui::BeginPopupContextItem("##copy_source"))
                        {
                            if (ImGui::MenuItem(tr("复制源字符", "Copy source character")))
                                ImGui::SetClipboardText(sourceCharacter.c_str());
                            if (ImGui::MenuItem(tr("复制 Unicode 编码", "Copy Unicode code point")))
                                ImGui::SetClipboardText(codepoint.c_str());
                            ImGui::EndPopup();
                        }
                        ImGui::TableNextColumn();
                        ImGui::Text("%s%s", glyph.text.c_str(), glyph.mapped ? " *" : "");
                        if (ImGui::BeginPopupContextItem("##copy_rendered"))
                        {
                            if (ImGui::MenuItem(tr("复制渲染字符", "Copy rendered character")))
                                ImGui::SetClipboardText(glyph.text.c_str());
                            ImGui::EndPopup();
                        }
                        ImGui::TableNextColumn();
                        if (glyph.missing)
                            ImGui::TextColored(ImVec4(1, .5f, .4f, 1), "%s", tr("缺少字形", "Missing glyph"));
                        else ImGui::TextUnformatted(glyph.fontName.c_str());
                        if (ImGui::IsItemHovered() && !glyph.fontName.empty()) ImGui::SetTooltip("%s", glyph.fontName.c_str());
                        if (ImGui::BeginPopupContextItem("##copy_font"))
                        {
                            if (ImGui::MenuItem(tr("复制字体名称", "Copy font name"), nullptr, false, !glyph.fontName.empty()))
                                ImGui::SetClipboardText(glyph.fontName.c_str());
                            ImGui::EndPopup();
                        }
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(glyph.source.c_str());
                        if (ImGui::IsItemHovered() && !glyph.source.empty()) ImGui::SetTooltip("%s", glyph.source.c_str());
                        if (ImGui::BeginPopupContextItem("##copy_font_source"))
                        {
                            if (ImGui::MenuItem(tr("复制来源", "Copy font source"), nullptr, false, !glyph.source.empty()))
                                ImGui::SetClipboardText(glyph.source.c_str());
                            ImGui::EndPopup();
                        }
                        ImGui::PopID();
                    }
                }
                ImGui::EndTable();
            }
        }
        ImGui::End();
    }
}

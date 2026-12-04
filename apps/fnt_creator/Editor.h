#pragma once

#include <filesystem>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>
#include "Texture.h"
#include "Common.h"
#include "FntGen.h"
#include "EditorIO.h"
#include "EffectComposer.h"
#include "LabelPreview.h"
#include "Localization.h"
#include "async++.h"

#include <imgui.h>

struct GLFWwindow;
struct EditorFontToolsState;
struct EditorDiagnosticsState;
namespace editor_extra_tools { class Windows; }

// 预设文件保存效果及可选的本地化显示名；完整项目文件仍可作为预设读取。
struct PresetFile
{
	std::string name_zh;
	std::string name_en;
	TextStyle text_style;
};
AJSON(PresetFile, name_zh, name_en, text_style);

// 应用偏好与字体项目配置独立保存。
struct EditorPreferences
{
	std::string language;
	float inspectorWidth = 420.0f;
	float atlasRatio = 0.48f;
	int workspaceView = 0;
};
AJSON(EditorPreferences, language, inspectorWidth, atlasRatio, workspaceView);

class Editor
{
public:
	Editor();

	~Editor();

	// configPath 为空表示没有打开文件（使用内置模板），保存时需要另存为
	int run(const GenerateConfig& config, const std::string& configPath);

	// glfw 拖放回调
	void onDropFiles(int count, const char** paths);

private:
	struct RenderCompletion;

	// ---- 界面字体和语言 (Editor.cpp) ----

	void setupFonts(float contentScale);
	void loadLanguages();
	bool buildUiFont(const std::filesystem::path& path);
	void rebuildFontsIfNeeded();
	// 字体里缺少 text 中的字时，记下来在下一帧重建字体图集
	void ensureGlyphs(const char* text);
	void ensureGlyphs(const std::string& text) { ensureGlyphs(text.c_str()); }
	// 根据用户选择返回翻译；语言资源缺少条目时回退到英文。
	const char* tr(const char* zh, const char* en);

	// ---- 生成和预览 (Editor.cpp) ----

	// 配置有修改（needRender 为 true 时还需要重新生成图集）
	void markChanged(bool needRender = true);
	// 只重新生成，不算修改配置（例如切换显示的页）
	void requestRender();
	void fntRender();
	void startRender();
	void finishRender(RenderCompletion&& completion, double seconds);

	// ---- 文件 (Editor.cpp) ----

	std::filesystem::path configDir() const;
	// 相对路径的 output_file 相对于配置文件所在目录
	std::filesystem::path resolveOutputPath() const;
	bool saveConfigTo(const std::filesystem::path& path);
	void requestOpenConfig(const std::filesystem::path& path);
	bool loadConfigFrom(const std::filesystem::path& path);
	void openPendingConfig();
	void startExport();
	void pollExport();

	void refreshPresets();
	std::filesystem::path presetSaveDir() const;
	void applyPreset(size_t index);
	void saveCurrentAsPreset(bool overwrite);

	// ---- 界面 (EditorUI.cpp) ----

	void imguiDraw();
	void setupTheme();
	void loadPreferences();
	void savePreferences();
	void setLanguage(const std::string& language);
	void drawApplicationHeader();
	void drawVersionPopup();
	void drawOpenConfigPopups();
	void drawNavigation();
	void drawWorkspace();
	void drawStatusBar();
	void drawRenderSelector();
	void drawSettingsWindow();
	void drawFileSection();
	void drawSaveAsPopup();
	void drawPresetSection();
	void drawTextSection(bool& refresh);
	void drawFontSection(bool& refresh);
	void drawCharacterMappings(bool& refresh);
	void drawFontTools();
	void clearFontTools();
	void editCharacterMapping(int pageIndex, uint32_t codepoint);
	void drawAdditionalTools();
	void clearAdditionalTools();
	void drawStyleSection(bool& refresh);
	void drawLayoutSection(bool& refresh);
	void drawAtlasSettingsSection(bool& refresh);
	void drawAdvancedSection(bool& refresh, bool& styleRefresh);
	void drawAtlasView();
	void drawAtlasToolbar();
	void drawPreviewWindow();
	bool drawGlyphBackgroundControls();
	void drawPreviewBackgroundControls();
	// 图集画布的实际可用区域
	void atlasViewRect(ImVec2& min, ImVec2& max) const;
	void fitAtlasToView(bool allowEnlarge);
	void setAtlasZoom(float zoom, const ImVec2& anchor);

	void helpMarker(const char* zh, const char* en);
	bool imguiColor(const char* label, std::string* color);
	bool imguiBlendMode(const char* label, std::string* mode);
	bool imguiTextEffect(const char* id, TextEffect& effect);
	bool imguiTextShadows(const char* id, std::vector<TextShadow>& shadows);

private:
	GLFWwindow* m_window = nullptr;

	GenerateConfig m_config;
	// 打开的配置文件，空表示没有
	std::filesystem::path m_configPath;
	// 有未保存的修改
	bool m_dirty = false;

	// 界面字体
	bool m_chinese = false; // 当前字体是否支持中文，与界面语言无关
	std::vector<editor_localization::Language> m_languages;
	std::string m_language = "en";
	EditorPreferences m_preferences;
	std::filesystem::path m_preferencesPath;
	enum class Section { Content, Style, Presets, Spacing, Atlas, Export, Advanced };
	Section m_section = Section::Content;
	std::filesystem::path m_uiFontPath;
	int m_uiFontNo = 0;
	float m_uiFontSize = 16.0f;
	float m_uiFontRasterScale = 1.0f;
	std::set<unsigned int> m_extraGlyphs;
	bool m_fontRebuildPending = false;

	using PreviewGlyph = label_preview::Glyph;
	struct RenderResult
	{
		bool valid = false;
		bool usedGPU = false;
		int page = 0;
		int width = 0;
		int height = 0;
		int lineHeight = 0;
		int base = 0;
		std::unordered_map<uint32_t, PreviewGlyph> glyphs;
		std::vector<std::string> failedFonts;
		std::vector<TextFileInfo> textFiles;
	};
	struct RenderCompletion
	{
		uint64_t revision = 0;
		bool ok = false;
		bool usedGPU = false;
		int page = 0;
		int width = 0;
		int height = 0;
		int lineHeight = 0;
		int base = 0;
		uint32_t textureId = 0;
		std::vector<uint8_t> pixels;
		std::unordered_map<uint32_t, PreviewGlyph> glyphs;
		std::vector<std::string> failedFonts;
		std::vector<TextFileInfo> textFiles;
		std::string error;
	};
	struct TextFileEditDraft
	{
		bool loaded = false;
		bool open = false;
		bool existed = false;
		bool hadBom = false;
		bool dirty = false;
		std::string originalBytes;
		std::string text;
		std::string error;
	};

	// 生成：编辑模式只生成当前显示的页
	GLFWwindow* m_renderContextWindow = nullptr;
	bool m_gpuAvailable = false;
	int m_showPage = 0;
	bool m_needReRender = true;
	bool m_fntRenderBusy = false;
	uint64_t m_renderRevision = 0;
	uint64_t m_renderingRevision = 0;
	async::task<RenderCompletion> m_fntRenderTask;
	double m_lastChangeTime = 0.0;
	double m_renderStartTime = 0.0;
	double m_lastRenderStartTime = -1.0;
	double m_lastRenderSeconds = 0.0;

	RenderResult m_result;
	std::unique_ptr<Texture> m_texture;
	std::unordered_map<std::string, TextFileEditDraft> m_textFileDrafts;
	std::string m_newCharsInput;
	std::string m_newCharsError;

	// 图集视图
	float m_atlasZoom = 1.0f;
	// 图集左上角相对视图中心的偏移（屏幕坐标）
	ImVec2 m_atlasPan = ImVec2(0.0f, 0.0f);
	bool m_atlasNeedFit = true;
	ImVec2 m_atlasViewMin;
	ImVec2 m_atlasViewMax;
	bool m_preferencesChanged = false;

	// 排版预览
	label_preview::ViewState m_labelPreview;
	std::string m_previewText;
	int m_previewSpacingX = 0;
	float m_previewScale = 1.0f;
	bool m_previewShowBaseline = true;
	bool m_previewShowLineHeight = true;
	bool m_previewShowBoxes = false;
	float m_previewBgColor[3] = { 0.075f, 0.09f, 0.12f };
	int m_previewSelected = -1;
	uint32_t m_previewSelectedId = 0;

	// 导出
	struct ExportResult
	{
		bool ok = false;
		size_t pages = 0;
		double seconds = 0.0;
		std::string error;
	};
	std::unique_ptr<FntGen> m_exportGen;
	bool m_exporting = false;
	async::task<ExportResult> m_exportTask;
	std::filesystem::path m_exportPath;
	void finishExport(const ExportResult& result);

	// 状态栏消息
	std::string m_message;
	bool m_messageError = false;
	void setMessage(const std::string& message, bool error);

	// 另存为
	bool m_openSaveAs = false;
	std::string m_saveAsPath;
	bool m_openConfigPopup = false;
	std::string m_openConfigPath;
	std::filesystem::path m_openBrowserDir;
	bool m_confirmOpenConfig = false;
	bool m_openAfterSave = false;
	std::filesystem::path m_pendingOpenConfigPath;

	// 预设
	EffectComposerState m_effectComposer;
	std::vector<editor_io::PresetEntry> m_presets;
	int m_currentPreset = -1;
	std::optional<TextStyle> m_styleBeforePreset;
	std::string m_newPresetName;
	bool m_presetOverwritePending = false;

	// 添加字体的输入框
	std::string m_newFontPath;
	bool m_showFontFinder = false;
	bool m_showFontAnalysis = false;
	std::shared_ptr<EditorFontToolsState> m_fontTools;
	uint32_t m_focusMapping = 0;
	bool m_showProjectDiagnostics = false;
	bool m_showExportDiagnostics = false;
	bool m_showUnicodeBrowser = false;
	bool m_showFontComparison = false;
	std::shared_ptr<EditorDiagnosticsState> m_diagnostics;
	std::shared_ptr<editor_extra_tools::Windows> m_extraTools;
};

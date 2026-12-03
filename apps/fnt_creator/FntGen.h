#pragma once

#include "Common.h"
#include "TextSource.h"

struct PageRenderOpenglData
{
	std::vector<uint8_t> pixels;
	uint32_t texture_id;
	uint32_t width;
	uint32_t height;
};

class FntGen
{
public:

	FntGen();

	~FntGen();

	// 统一校验/归一化配置的副本，不修改调用方的设置；每次重新读取文字来源文件。
	// textBaseDir 为配置文件目录，省略时使用当前工作目录。
	bool run(const GenerateConfig& config, const std::filesystem::path& textBaseDir = {});

	void setEditorMode(bool value) { m_isEditorMode = value; }

	void setEditorShowPageIndex(int value) { m_editorShowPageIndex = value; }

	const PageRenderOpenglData& getPageRenderOpenglData() { return m_pageRenderOpenglData; }

	void clearPageRenderOpenglData()
	{
		m_pageRenderOpenglData.pixels.clear();
		m_pageRenderOpenglData.texture_id = 0;
		m_pageRenderOpenglData.width = 0;
		m_pageRenderOpenglData.height = 0;
	}

	bool supportGPU() { return m_context != nullptr; }

	// 最近一次 run 的结果。所有页参与字体匹配、去重及全局度量；编辑模式下仅当前页计算图集位置
	const FntInfo& getFntInfo() const { return m_fntInfo; }

	// 最近一次匹配字体时加载失败的字体（配置里写的路径或字体名）
	const std::vector<std::string>& getFailedFonts() const { return m_failedFonts; }

	const std::vector<TextFileInfo>& getTextFiles() const { return m_textFiles; }
	const std::string& getLastError() const { return m_lastError; }

private:

	bool matchFont(const GenerateConfig& config, const std::filesystem::path& baseDir);

	// 影响字体匹配结果的参数，相同时 run 跳过 matchFont，直接复用上次匹配到的字
	std::string makeMatchKey(const GenerateConfig& config, const std::filesystem::path& baseDir) const;

	// 计算所有页字形的图层边界，并根据字体及可选的特效范围计算 base 和 lineHeight
	void computeLineMetrics(const GenerateConfig& config);

	bool draw(const GenerateConfig& config);

	bool initPageData(const GenerateConfig& config, FntPage& page, int pageIndex);

	bool validatePageSize(const GenerateConfig& config, const FntPage& page);

	bool drawPage(const GenerateConfig& config, FntPage& page);

	bool saveBitmapToFile(const std::string& filename, SkBitmap& bitmap);

	void drawGlyphs(const GenerateConfig& config, const FntPage& page, SkCanvas* canvas);

	bool saveFont(const GenerateConfig& config);


private:
	bool m_isEditorMode;
	int m_editorShowPageIndex;
	PageRenderOpenglData m_pageRenderOpenglData;
	std::string m_outFileName;
	FntInfo m_fntInfo;
	std::vector<std::string> m_failedFonts;
	std::vector<TextFileInfo> m_textFiles;
	std::string m_lastError;
	// 在创建生成器的 GL 线程查询，CPU 工作线程也能在分配前检查设备上限。
	int m_maxTextureSize = 0;

	// 上次匹配字体的参数和结果（m_fntInfo.pages 中每页的 glyphs 和对应的配置页下标）
	std::string m_matchKey;
	std::vector<FntPage> m_matchedPages;

	sk_sp<GrDirectContext> m_context;
};

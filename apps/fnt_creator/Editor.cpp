#include "Editor.h"

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include "Utils.h"
#include "UiFont.h"
#include "BuiltinPresets.h"

namespace fs = std::filesystem;
using namespace editor_io;

namespace
{
    // 界面字体的字形范围，字体图集重建前必须一直有效
    ImVector<ImWchar> s_glyphRanges;

    // 修改参数时，如果有控件正在被拖动或输入：
    //   上次生成用时不超过 kFastRenderSeconds 时，最多每 kDragRenderInterval 秒生成一次；
    //   否则等松开（或停止改动 kIdleRenderDelay 秒）后再生成
    constexpr double kFastRenderSeconds = 0.15;
    constexpr double kDragRenderInterval = 0.1;
    constexpr double kIdleRenderDelay = 0.4;

    struct UiFontCandidate
    {
        fs::path path;
        int fontNo;
    };

    std::vector<UiFontCandidate> uiFontCandidates()
    {
        std::vector<UiFontCandidate> list;
        // 系统字体不在下面的路径时，可以用环境变量指定界面字体
        if (const char* custom = std::getenv("FNT_CREATOR_UI_FONT"); custom && *custom)
            list.push_back({ fs::path(custom), 0 });
#if defined(_WIN32)
        const char* windir = std::getenv("WINDIR");
        fs::path fonts = fs::path(windir ? windir : "C:\\Windows") / "Fonts";
        list.push_back({ fonts / "msyh.ttc", 0 });
        list.push_back({ fonts / "msyh.ttf", 0 });
        list.push_back({ fonts / "simhei.ttf", 0 });
#elif defined(__APPLE__)
        list.push_back({ "/System/Library/Fonts/PingFang.ttc", 0 });
        list.push_back({ "/System/Library/Fonts/STHeiti Medium.ttc", 0 });
        list.push_back({ "/System/Library/Fonts/STHeiti Light.ttc", 0 });
#else
        // Noto Sans CJK 的 ttc 里第 3 个字体 (index 2) 是简体中文 (SC)
        for (const char* dir : { "/usr/share/fonts/opentype/noto", "/usr/share/fonts/noto-cjk", "/usr/share/fonts/google-noto-cjk",
                                 "/usr/share/fonts/truetype/noto", "/usr/share/fonts/noto" })
        {
            list.push_back({ fs::path(dir) / "NotoSansCJK-Regular.ttc", 2 });
            list.push_back({ fs::path(dir) / "NotoSansCJKsc-Regular.otf", 0 });
        }
        for (const char* dir : { "/usr/share/fonts/truetype/wqy", "/usr/share/fonts/wqy-microhei", "/usr/share/fonts/wenquanyi/wqy-microhei" })
            list.push_back({ fs::path(dir) / "wqy-microhei.ttc", 0 });
#endif
        return list;
    }

    double nowSeconds()
    {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }

    void dropCallback(GLFWwindow* window, int count, const char** paths)
    {
        if (auto* editor = static_cast<Editor*>(glfwGetWindowUserPointer(window)))
            editor->onDropFiles(count, paths);
    }
}

Editor::Editor()
{
    m_previewText = "Hello, World!\n0123456789";
}

Editor::~Editor()
{
}

int Editor::run(const GenerateConfig& config, const std::string& configPath)
{
    m_config = config;
    if (!configPath.empty())
    {
        // 命令行参数是本地编码（Windows 上为 ANSI），直接构造 path
        std::error_code ec;
        m_configPath = fs::absolute(fs::path(configPath), ec);
        if (ec)
            m_configPath = fs::path(configPath);
    }

    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    // macOS 只有在 forward compatible 时才能创建 3.2+ core profile
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif

    // 首次启动适应屏幕工作区，避免小屏幕上操作按钮落到窗口外。
    int workX = 0, workY = 0, workWidth = 1600, workHeight = 1000;
    if (GLFWmonitor* monitor = glfwGetPrimaryMonitor())
        glfwGetMonitorWorkarea(monitor, &workX, &workY, &workWidth, &workHeight);
    const int windowWidth = std::min(1440, std::max(1040, workWidth - 64));
    const int windowHeight = std::min(900, std::max(680, workHeight - 64));
    GLFWwindow* window = glfwCreateWindow(windowWidth, windowHeight, "FNT Creator", NULL, NULL);
    if (window == NULL)
    {
        std::cerr << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }
    m_window = window;

    glfwSetWindowSizeLimits(window, 1040, 680, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1); // Enable vsync
    glfwSetWindowUserPointer(window, this);
    glfwSetDropCallback(window, dropCallback);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cerr << "Failed to initialize GLAD" << std::endl;
        glfwTerminate();
        return -1;
    }

    float xscale = 1.0f, yscale = 1.0f;
    glfwGetWindowContentScale(window, &xscale, &yscale);
    const float contentScale = std::max(1.0f, std::max(xscale, yscale));

    // Dear ImGui
    const char* glsl_version = "#version 330";
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    setupTheme();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glsl_version);
    setupFonts(contentScale);
    loadLanguages();
    loadPreferences();

    // Render previews on a shared OpenGL context so GPU work never blocks the UI thread.
    // If the shared context cannot be created, the worker still renders through Skia's CPU path.
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    m_renderContextWindow = glfwCreateWindow(1, 1, "FNT Creator renderer", nullptr, window);
    if (m_renderContextWindow)
    {
        glfwMakeContextCurrent(m_renderContextWindow);
        {
            FntGen gpuProbe;
            m_gpuAvailable = gpuProbe.supportGPU();
        }
        glfwMakeContextCurrent(window);
    }
    m_texture = std::make_unique<Texture>();

    for (auto& page : m_config.pages)
        ensureGlyphs(page.text);
    refreshPresets();

    const ImVec4 clear_color = ImVec4(0.055f, 0.067f, 0.09f, 1.0f);
    std::string windowTitle;

    while (!glfwWindowShouldClose(window))
    {
        rebuildFontsIfNeeded();

        std::string title = "FNT Creator";
        if (!m_configPath.empty())
            title += " - " + pathToUtf8(m_configPath);
        if (m_dirty)
            title += " *";
        if (title != windowTitle)
        {
            windowTitle = title;
            glfwSetWindowTitle(window, windowTitle.c_str());
        }

        int display_w, display_h;
        glfwGetFramebufferSize(window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(clear_color.x, clear_color.y, clear_color.z, clear_color.w);
        glClear(GL_COLOR_BUFFER_BIT);

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        imguiDraw();

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        fntRender();
        pollExport();

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // 等待后台渲染结束，并回收尚未交给主线程的共享纹理。
    if (m_fntRenderBusy && m_fntRenderTask.valid())
    {
        m_fntRenderTask.wait();
        try
        {
            const RenderCompletion completion = m_fntRenderTask.get();
            if (completion.textureId != 0)
            {
                GLuint texture = completion.textureId;
                glDeleteTextures(1, &texture);
            }
        }
        catch (const std::exception& e)
        {
            std::cerr << "render exception during shutdown: " << e.what() << std::endl;
        }
    }
    if (m_exporting && m_exportTask.valid())
        m_exportTask.wait();

    savePreferences();

    m_exportGen = nullptr;
    m_texture = nullptr;
    clearFontTools();
    clearAdditionalTools();

    if (m_renderContextWindow)
    {
        glfwMakeContextCurrent(window);
        glfwDestroyWindow(m_renderContextWindow);
        m_renderContextWindow = nullptr;
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwTerminate();
    return 0;
}
// ---------------------------------------------------------------------------
// 界面字体和语言
// ---------------------------------------------------------------------------

void Editor::loadLanguages()
{
    std::vector<fs::path> bases;
    if (const fs::path executableDir = getExecutableDir(); !executableDir.empty())
        bases.push_back(executableDir);

    std::error_code ec;
    const fs::path workingDir = fs::current_path(ec);
    if (!ec)
        bases.push_back(workingDir);

    m_languages = editor_localization::loadLanguages(bases);
}

void Editor::setupFonts(float contentScale)
{
    ImGuiIO& io = ImGui::GetIO();

#ifdef __APPLE__
    // macOS 的窗口坐标是逻辑点，按实际像素光栅化字体再缩小显示，文字才清晰
    m_uiFontRasterScale = contentScale;
    m_uiFontSize = 16.0f * contentScale;
    io.FontGlobalScale = 1.0f / contentScale;
#else
    // Windows / Linux 的窗口坐标就是像素，按系统缩放放大字体和控件
    m_uiFontRasterScale = 1.0f;
    m_uiFontSize = 16.0f * contentScale;
    ImGui::GetStyle().ScaleAllSizes(contentScale);
#endif

    for (auto& candidate : uiFontCandidates())
    {
        std::error_code ec;
        if (!fs::is_regular_file(candidate.path, ec))
            continue;

        m_uiFontPath = candidate.path;
        m_uiFontNo = candidate.fontNo;
        if (buildUiFont(candidate.path))
        {
            m_chinese = true;
            std::cout << "UI font: " << pathToUtf8(candidate.path) << std::endl;
            return;
        }
    }

    // 没有中文字体：使用 ImGui 默认字体，界面显示英文
    m_uiFontPath.clear();
    m_chinese = false;
    buildUiFont({});
    std::cout << "No Chinese UI font found, using the default font (English UI)" << std::endl;
}

bool Editor::buildUiFont(const fs::path& path)
{
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();

    // 常用简体中文 + 界面和用户内容里出现过、但不在常用范围内的字
    ImFontGlyphRangesBuilder builder;
    builder.AddRanges(io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
    for (unsigned int c : m_extraGlyphs)
        builder.AddChar((ImWchar)c);
    s_glyphRanges.clear();
    builder.BuildRanges(&s_glyphRanges);

    ImFontConfig cfg;
    cfg.FontNo = m_uiFontNo;
    // 中文字形多，不做横向超采样，图集小一些
    cfg.OversampleH = 1;
    cfg.OversampleV = 1;
    cfg.PixelSnapH = true;
    ImFont* font = nullptr;
    if (path.empty())
    {
        cfg.SizePixels = 13.0f * m_uiFontSize / 16.0f;
        font = io.Fonts->AddFontDefault(&cfg);
    }
    else
        font = io.Fonts->AddFontFromFileTTF(pathToUtf8(path).c_str(), m_uiFontSize, &cfg, s_glyphRanges.Data);
    if (font == nullptr || !io.Fonts->Build() || !addUiFallbackGlyphs(*io.Fonts, *font, m_extraGlyphs))
    {
        std::cerr << "failed to load UI font: " << pathToUtf8(path) << std::endl;
        io.Fonts->Clear();
        return false;
    }
    return true;
}

void Editor::rebuildFontsIfNeeded()
{
    if (!m_fontRebuildPending)
        return;
    m_fontRebuildPending = false;

    if (!buildUiFont(m_uiFontPath))
        return;

    ImGui_ImplOpenGL3_DestroyFontsTexture();
    ImGui_ImplOpenGL3_CreateFontsTexture();
}

void Editor::ensureGlyphs(const char* text)
{
    if (text == nullptr)
        return;

    ImGuiIO& io = ImGui::GetIO();
    if (io.Fonts->Fonts.empty())
        return;
    ImFont* font = io.Fonts->Fonts[0];

    const char* p = text;
    while (*p)
    {
        unsigned int c = 0;
        const int n = ImTextCharFromUtf8(&c, p, nullptr);
        if (n <= 0)
            break;
        p += n;
        if (c < 0x80 || c > IM_UNICODE_CODEPOINT_MAX)
            continue;
        if (m_extraGlyphs.count(c) != 0 || font->FindGlyphNoFallback((ImWchar)c) != nullptr)
            continue;
        // 字体文件里也没有的字会一直找不到，记在 m_extraGlyphs 里，不会反复重建
        m_extraGlyphs.insert(c);
        m_fontRebuildPending = true;
    }
}

const char* Editor::tr(const char* zh, const char* en)
{
    // External en/zh resources override built-in strings when present. An
    // omitted translation falls back to the language's built-in source text.
    for (const auto& language : m_languages)
    {
        if (language.id != m_language)
            continue;
        const auto it = language.translations.find(en ? en : "");
        if (it != language.translations.end() && !it->second.empty())
        {
            ensureGlyphs(it->second);
            return it->second.c_str();
        }
        break;
    }

    if (m_language == "zh" && m_chinese)
    {
        ensureGlyphs(zh);
        return zh;
    }

    ensureGlyphs(en);
    return en;
}

// ---------------------------------------------------------------------------
// 生成和预览
// ---------------------------------------------------------------------------

void Editor::markChanged(bool needRender)
{
    m_dirty = true;
    if (needRender)
        requestRender();
}

void Editor::requestRender()
{
    ++m_renderRevision;
    m_needReRender = true;
    m_lastChangeTime = nowSeconds();
}

void Editor::fntRender()
{
    if (m_fntRenderBusy)
    {
        if (!m_fntRenderTask.ready())
            return;

        RenderCompletion completion;
        try
        {
            completion = m_fntRenderTask.get();
        }
        catch (const std::exception& e)
        {
            std::cerr << "render exception: " << e.what() << std::endl;
            completion.revision = m_renderingRevision;
            completion.error = e.what();
        }
        m_fntRenderBusy = false;
        const double seconds = nowSeconds() - m_renderStartTime;
        if (completion.revision == m_renderRevision)
            finishRender(std::move(completion), seconds);
        else
        {
            // A newer edit arrived while this render was running; never display its stale atlas.
            m_lastRenderSeconds = seconds;
            if (completion.textureId != 0)
            {
                GLuint texture = completion.textureId;
                glDeleteTextures(1, &texture);
            }
        }
    }

    if (!m_needReRender)
        return;

    // 正在拖动滑条或输入时限制生成频率
    if (ImGui::IsAnyItemActive())
    {
        const double now = nowSeconds();
        const bool idle = now - m_lastChangeTime >= kIdleRenderDelay;
        const bool fast = m_lastRenderSeconds <= kFastRenderSeconds;
        const bool intervalPassed = now - m_lastRenderStartTime >= kDragRenderInterval;
        if (!idle && !(fast && intervalPassed))
            return;
    }

    startRender();
}

void Editor::startRender()
{
    m_needReRender = false;

    if (m_config.pages.empty())
    {
        m_result = RenderResult();
        return;
    }
    m_showPage = std::clamp(m_showPage, 0, (int)m_config.pages.size() - 1);

    m_renderStartTime = nowSeconds();
    m_lastRenderStartTime = m_renderStartTime;
    m_renderingRevision = m_renderRevision;

    // 后台线程只接收不可变快照；多次编辑只会保留最新配置供下一次渲染使用。
    GenerateConfig config = m_config;
    const fs::path textBaseDir = configDir();
    const int pageIndex = m_showPage;
    const uint64_t revision = m_renderingRevision;
    GLFWwindow* renderContext = m_renderContextWindow;
    m_fntRenderBusy = true;
    m_fntRenderTask = async::spawn([config = std::move(config), textBaseDir, pageIndex, revision, renderContext]() mutable {
        RenderCompletion completion;
        completion.revision = revision;
        completion.page = pageIndex;
        if (renderContext)
            glfwMakeContextCurrent(renderContext);
        try
        {
            FntGen gen;
            gen.setEditorMode(true);
            gen.setEditorShowPageIndex(pageIndex);
            completion.ok = gen.run(config, textBaseDir);
            completion.textFiles = gen.getTextFiles();
            completion.failedFonts = gen.getFailedFonts();
            if (completion.ok)
            {
                const auto& data = gen.getPageRenderOpenglData();
                const FntInfo& info = gen.getFntInfo();
                completion.textureId = data.texture_id;
                completion.usedGPU = data.texture_id != 0;
                completion.width = static_cast<int>(data.width);
                completion.height = static_cast<int>(data.height);
                completion.pixels = data.pixels;
                completion.lineHeight = info.commonLineHeight;
                completion.base = info.base;
                for (const auto& page : info.pages)
                {
                    if (page.configIndex != pageIndex || page.glyphs.empty())
                        continue;
                    for (const auto& glyph : page.glyphs)
                    {
                        PreviewGlyph preview;
                        preview.id = static_cast<uint32_t>(glyph.codepoint);
                        preview.x = glyph.x;
                        preview.y = glyph.y;
                        preview.width = glyph.width;
                        preview.height = glyph.height;
                        preview.xoffset = glyph.xoffset;
                        preview.yoffset = glyph.yoffset;
                        preview.xadvance = glyph.xadvance;
                        preview.page = glyph.page;
                        completion.glyphs[preview.id] = preview;
                    }
                    break;
                }
            }
            else
            {
                completion.textureId = gen.getPageRenderOpenglData().texture_id;
                completion.error = gen.getLastError();
            }
        }
        catch (const std::exception& e)
        {
            completion.error = e.what();
        }
        if (renderContext)
            glfwMakeContextCurrent(nullptr);
        return completion;
    });
}

void Editor::finishRender(RenderCompletion&& completion, double seconds)
{
    m_lastRenderSeconds = seconds;
    if (completion.ok)
    {
        const bool hadFileError = std::any_of(completion.textFiles.begin(), completion.textFiles.end(),
            [](const TextFileInfo& file) { return !file.error.empty(); });
        RenderResult result;
        result.page = completion.page;
        result.usedGPU = completion.usedGPU;
        result.failedFonts = std::move(completion.failedFonts);
        result.textFiles = std::move(completion.textFiles);
        if (completion.width > 0 && completion.height > 0)
        {
            bool uploaded = false;
            if (completion.textureId != 0)
            {
                uploaded = m_texture->initWithTextureId(completion.textureId, completion.width, completion.height);
                if (uploaded)
                    completion.textureId = 0; // ownership transferred to Texture
                m_texture->setPremultipliedAlpha(true);
            }
            else if (!completion.pixels.empty())
            {
                uploaded = m_texture->initWithData(completion.width, completion.height, completion.pixels.data(), true);
                m_texture->setPremultipliedAlpha(false);
            }
            if (uploaded)
            {
                result.valid = true;
                result.width = completion.width;
                result.height = completion.height;
                result.lineHeight = completion.lineHeight;
                result.base = completion.base;
                result.glyphs = std::move(completion.glyphs);
            }
        }
        if (completion.textureId != 0)
        {
            GLuint texture = completion.textureId;
            glDeleteTextures(1, &texture);
        }
        if (result.valid && (result.width != m_result.width || result.height != m_result.height || result.page != m_result.page))
            m_atlasNeedFit = true;
        m_result = std::move(result);
        if (hadFileError)
            setMessage(tr("文字文件已重新读取", "Text file reloaded"), false);
    }
    else
    {
        if (completion.textureId != 0)
        {
            GLuint texture = completion.textureId;
            glDeleteTextures(1, &texture);
        }
        m_result = RenderResult();
        m_result.page = completion.page;
        m_result.textFiles = std::move(completion.textFiles);
        const std::string& error = completion.error;
        setMessage(error.empty() ? tr("生成失败，详细信息见控制台输出", "Generation failed, see the console output") : error, true);
    }
}

void Editor::setMessage(const std::string& message, bool error)
{
    m_message = message;
    m_messageError = error;
    if (error)
        std::cerr << message << std::endl;
}
// ---------------------------------------------------------------------------
// 文件：保存、导出、预设、拖放
// ---------------------------------------------------------------------------

fs::path Editor::configDir() const
{
    if (!m_configPath.empty())
        return m_configPath.parent_path();
    std::error_code ec;
    fs::path cwd = fs::current_path(ec);
    return ec ? fs::path() : cwd;
}

fs::path Editor::resolveOutputPath() const
{
    fs::path out = pathFromUtf8(m_config.output_file);
    if (out.is_relative())
        out = configDir() / out;
    return out.lexically_normal();
}

bool Editor::saveConfigTo(const fs::path& path)
{
    std::error_code ec;
    const fs::path destination = fs::absolute(path, ec).lexically_normal();
    if (ec)
    {
        setMessage(stringFormat(tr("保存失败：%s（%s）", "Save failed: %s (%s)"), pathToUtf8(path).c_str(), ec.message().c_str()), true);
        return false;
    }
    const fs::path oldDir = configDir().lexically_normal();
    const bool dirChanged = oldDir != destination.parent_path();
    GenerateConfig savedConfig = m_config;
    if (dirChanged)
    {
        // 另存到其他目录时保留文字和字体来源；只在保存成功后更新内存配置。
        auto rebase = [&](std::string& value)
        {
            if (value.empty()) return;
            const fs::path source = pathFromUtf8(value);
            if (source.is_absolute()) return;
            const fs::path absoluteSource = (oldDir / source).lexically_normal();
            const fs::path relativeSource = absoluteSource.lexically_relative(destination.parent_path());
            value = pathToUtf8(relativeSource.empty() ? absoluteSource : relativeSource);
        };
        auto rebaseFont = [&](std::string& value)
        {
            if (value.empty()) return;
            // Family names are not paths. Existing bare filenames are paths too.
            std::error_code fontError;
            const fs::path source = pathFromUtf8(value);
            if (source.is_absolute()) return;
            const bool glob = value.find_first_of("*?") != std::string::npos;
            const auto probe = [&](const fs::path& path) { return glob ? path.parent_path() : path; };
            const bool configuredPathExists = fs::exists(probe(oldDir / source), fontError);
            fontError.clear();
            const bool legacyPathExists = fs::exists(probe(source), fontError);
            if (value.find_first_of("/\\*?") != std::string::npos ||
                endsWithIgnoreCase(value, ".ttf") || endsWithIgnoreCase(value, ".otf") ||
                endsWithIgnoreCase(value, ".ttc") || endsWithIgnoreCase(value, ".otc") ||
                configuredPathExists || legacyPathExists)
            {
                if (!configuredPathExists && legacyPathExists)
                {
                    fontError.clear();
                    const fs::path absoluteSource = fs::absolute(source, fontError).lexically_normal();
                    if (!fontError)
                    {
                        const auto relative = absoluteSource.lexically_relative(destination.parent_path());
                        value = pathToUtf8(relative.empty() ? absoluteSource : relative);
                        return;
                    }
                }
                rebase(value);
            }
        };
        for (auto& page : savedConfig.pages)
        {
            rebase(page.text_file);
            for (auto& font : page.fonts) rebaseFont(font);
            for (auto& mapping : page.character_mappings)
                for (auto& font : mapping.fonts) rebaseFont(font);
        }
    }
    std::string error;
    if (!saveJson(destination, savedConfig, &error))
    {
        setMessage(stringFormat(tr("保存失败：%s（%s）", "Save failed: %s (%s)"), pathToUtf8(destination).c_str(), error.c_str()), true);
        return false;
    }

    m_config = std::move(savedConfig);
    m_configPath = destination;
    m_dirty = false;
    setMessage(stringFormat(tr("已保存：%s", "Saved: %s"), pathToUtf8(destination).c_str()), false);
    if (dirChanged)
    {
        refreshPresets();
        requestRender();
    }
    if (m_openAfterSave)
    {
        m_openAfterSave = false;
        openPendingConfig();
    }
    return true;
}

void Editor::requestOpenConfig(const fs::path& path)
{
    if (path.empty())
        return;

    std::error_code ec;
    fs::path target = path;
    if (target.is_relative())
        target = configDir() / target;
    target = fs::absolute(target, ec).lexically_normal();
    if (ec)
    {
        setMessage(stringFormat(tr("打开失败：无法解析路径 %s", "Open failed: cannot resolve path %s"), pathToUtf8(path).c_str()), true);
        return;
    }

    m_pendingOpenConfigPath = std::move(target);
    if (m_dirty)
    {
        m_confirmOpenConfig = true;
        return;
    }
    openPendingConfig();
}

bool Editor::loadConfigFrom(const fs::path& path)
{
    GenerateConfig loaded;
    std::string error;
    if (!loadJson(path, loaded, &error))
    {
        setMessage(stringFormat(tr("打开失败：%s（%s）", "Open failed: %s (%s)"), pathToUtf8(path).c_str(), error.c_str()), true);
        return false;
    }
    if (loaded.schema_version != CURRENT_CONFIG_SCHEMA_VERSION)
    {
        setMessage(stringFormat(tr("打开失败：不支持的 schema_version %d（需要 %d）", "Open failed: unsupported schema_version %d (expected %d)"),
            loaded.schema_version, CURRENT_CONFIG_SCHEMA_VERSION), true);
        return false;
    }

    normalizeConfig(loaded);
    m_config = std::move(loaded);
    std::error_code ec;
    m_configPath = fs::absolute(path, ec).lexically_normal();
    if (ec)
        m_configPath = path.lexically_normal();
    m_dirty = false;
    m_showPage = 0;
    m_previewSelected = -1;
    m_previewSelectedId = 0;
    m_currentPreset = -1;
    m_styleBeforePreset.reset();
    m_presetOverwritePending = false;
    m_effectComposer.beforeApply.reset();
    m_effectComposer.draft = effectComposerFromStyle(m_config.text_style);
    m_atlasNeedFit = true;
    m_atlasZoom = 1.0f;
    m_atlasPan = ImVec2(0.0f, 0.0f);
    m_result = RenderResult();
    m_texture = std::make_unique<Texture>();
    m_textFileDrafts.clear();
    m_newCharsInput.clear();
    m_newCharsError.clear();
    clearFontTools();
    clearAdditionalTools();
    for (const auto& page : m_config.pages)
    {
        ensureGlyphs(page.text);
        ensureGlyphs(page.text_file);
        for (const auto& mapping : page.character_mappings)
        {
            ensureGlyphs(mapping.character);
            ensureGlyphs(mapping.text);
        }
    }
    refreshPresets();
    requestRender();
    setMessage(stringFormat(tr("已打开配置：%s", "Opened config: %s"), pathToUtf8(m_configPath).c_str()), false);
    return true;
}

void Editor::openPendingConfig()
{
    if (m_pendingOpenConfigPath.empty())
        return;
    const fs::path target = std::move(m_pendingOpenConfigPath);
    m_pendingOpenConfigPath.clear();
    loadConfigFrom(target);
}

void Editor::startExport()
{
    if (m_exporting)
        return;

    if (m_config.output_file.empty())
    {
        setMessage(tr("请先填写输出文件", "Please set the output file first"), true);
        return;
    }

    const fs::path out = resolveOutputPath();
    std::error_code ec;
    if (!out.parent_path().empty() && !fs::is_directory(out.parent_path(), ec))
    {
        setMessage(stringFormat(tr("输出目录不存在：%s", "Output directory does not exist: %s"), pathToUtf8(out.parent_path()).c_str()), true);
        return;
    }

    GenerateConfig config = m_config;
    try
    {
        // FntGen 用窄字符的文件接口打开文件（Windows 上是 ANSI 代码页）
        config.output_file = out.string();
    }
    catch (const std::exception&)
    {
        setMessage(tr("输出路径里有当前系统编码无法表示的字符，请换一个路径", "The output path contains characters that the system code page can not represent"), true);
        return;
    }
    m_exportPath = out;
    const fs::path textBaseDir = configDir();

    if (config.use_gpu)
    {
        if (!m_exportGen)
            m_exportGen = std::make_unique<FntGen>();
        if (m_exportGen->supportGPU())
        {
            // GPU 渲染只能在主线程执行
            ExportResult result;
            const double start = nowSeconds();
            result.ok = m_exportGen->run(config, textBaseDir);
            result.error = m_exportGen->getLastError();
            result.pages = m_exportGen->getFntInfo().pages.size();
            result.seconds = nowSeconds() - start;
            finishExport(result);
            return;
        }
    }

    // CPU 渲染在后台线程执行。在后台线程创建 FntGen，它拿不到 OpenGL 上下文，只会用 CPU
    m_exporting = true;
    setMessage(tr("正在导出…", "Exporting..."), false);
    m_exportTask = async::spawn([config, textBaseDir] {
        ExportResult result;
        const double start = nowSeconds();
        FntGen gen;
        result.ok = gen.run(config, textBaseDir);
        result.error = gen.getLastError();
        result.pages = gen.getFntInfo().pages.size();
        result.seconds = nowSeconds() - start;
        return result;
    });
}

void Editor::pollExport()
{
    if (!m_exporting || !m_exportTask.ready())
        return;

    ExportResult result;
    try
    {
        result = m_exportTask.get();
    }
    catch (const std::exception& e)
    {
        result.error = e.what();
        std::cerr << "export exception: " << e.what() << std::endl;
    }
    m_exporting = false;
    finishExport(result);
}

void Editor::finishExport(const ExportResult& result)
{
    if (result.ok)
    {
        setMessage(stringFormat(tr("已导出：%s（%d 页，用时 %.1f 秒）", "Exported: %s (%d page(s), %.1f s)"),
            pathToUtf8(m_exportPath).c_str(), (int)result.pages, result.seconds), false);
    }
    else
    {
        if (!result.error.empty())
            setMessage(stringFormat(tr("导出失败：%s", "Export failed: %s"), result.error.c_str()), true);
        else
            setMessage(stringFormat(tr("导出失败：%s，详细信息见控制台输出", "Export failed: %s, see the console output"), pathToUtf8(m_exportPath).c_str()), true);
    }
}

void Editor::refreshPresets()
{
    fs::path current;
    std::string currentBuiltinKey;
    if (m_currentPreset >= 0 && m_currentPreset < (int)m_presets.size())
    {
        const auto& selected = m_presets[m_currentPreset];
        current = selected.path;
        if (selected.builtin)
            currentBuiltinKey = selected.builtinKey;
    }

    std::vector<PresetEntry> refreshed;
    std::set<std::string> names;
    for (const auto& builtin : editor_presets::all())
    {
        PresetEntry entry;
        entry.name = (m_language == "zh" && m_chinese) ? builtin.nameZh : builtin.nameEn;
        entry.builtin = true;
        entry.builtinKey = builtin.id;
        entry.content = builtin.json;
        names.insert(entry.name);
        refreshed.push_back(std::move(entry));
    }
    std::set<std::string> builtinPresetSignatures;
    for (const auto& builtin : editor_presets::all())
    {
        PresetFile preset;
        std::string ignoredError;
        if (loadJsonString(builtin.json, preset, &ignoredError))
        {
            normalizeTextStyle(preset.text_style);
            builtinPresetSignatures.insert(toJsonString(preset.text_style) + toJsonString(preset.spacing));
        }
    }

    const fs::path executableDir = getExecutableDir();
    std::vector<PresetEntry> filePresets;
    if (!executableDir.empty())
        filePresets = listPresets({ executableDir });
    if (!m_configPath.empty() && executableDir.empty())
    {
        filePresets = listPresets({ configDir() });
    }
    else if (!m_configPath.empty() && configDir() != executableDir)
    {
        auto projectPresets = listPresets({ configDir() }, false);
        filePresets.insert(filePresets.end(), std::make_move_iterator(projectPresets.begin()),
            std::make_move_iterator(projectPresets.end()));
    }
    else if (executableDir.empty())
    {
        filePresets = listPresets({ configDir() });
    }

    for (auto& entry : filePresets)
    {
        PresetFile metadata;
        std::string content;
        std::string ignoredError;
        if (readFile(entry.path, content) && loadJsonString(content, metadata, &ignoredError))
        {
            const fs::path legacyExecutablePresets = (executableDir / "presets").lexically_normal();
            if (!executableDir.empty() && entry.path.parent_path().lexically_normal() == legacyExecutablePresets)
            {
                TextStyle style = metadata.text_style;
                normalizeTextStyle(style);
                // Older releases shipped built-in JSON files beside the
                // executable. Keep customized legacy files, but avoid showing
                // the unchanged copies next to the compiled-in catalog.
                if (builtinPresetSignatures.count(toJsonString(style) + toJsonString(metadata.spacing)) != 0)
                    continue;
            }
            const std::string& localized = (m_language == "zh" && m_chinese) ? metadata.name_zh : metadata.name_en;
            if (!localized.empty())
                entry.name = localized;
        }
        const std::string displayName = entry.name;
        for (int n = 2; names.count(entry.name) != 0; ++n)
            entry.name = displayName + " (" + std::to_string(n) + ")";
        names.insert(entry.name);
        refreshed.push_back(std::move(entry));
    }
    m_presets = std::move(refreshed);

    m_currentPreset = -1;
    for (size_t i = 0; i < m_presets.size(); ++i)
    {
        if ((!current.empty() && m_presets[i].path == current)
            || (!currentBuiltinKey.empty() && m_presets[i].builtin && m_presets[i].builtinKey == currentBuiltinKey))
            m_currentPreset = (int)i;
    }
}

fs::path Editor::presetSaveDir() const
{
    // Built-in resources live beside the executable. User-created presets are
    // kept in the same resources/presets directory so the editor can discover
    // them on its next refresh. If the executable location is unavailable,
    // fall back to the project directory.
    if (const fs::path executableDir = getExecutableDir(); !executableDir.empty())
        return executableDir / "resources" / "presets";
    return configDir() / "resources" / "presets";
}

void Editor::applyPreset(size_t index)
{
    if (index >= m_presets.size())
        return;
    const auto& entry = m_presets[index];

    PresetFile preset;
    std::string error;
    if (entry.builtin)
    {
        if (!loadJsonString(entry.content, preset, &error))
        {
            setMessage(stringFormat(tr("内置预设格式错误：%s（%s）", "Invalid built-in preset: %s (%s)"), entry.name.c_str(), error.c_str()), true);
            return;
        }
    }
    else
    {
        std::string content;
        if (!readFile(entry.path, content))
        {
            setMessage(stringFormat(tr("无法读取预设：%s", "Can't read preset: %s"), pathToUtf8(entry.path).c_str()), true);
            return;
        }
        if (content.find("\"text_style\"") == std::string::npos)
        {
            setMessage(stringFormat(tr("不是预设文件（没有 text_style）：%s", "Not a preset file (no text_style): %s"), pathToUtf8(entry.path).c_str()), true);
            return;
        }
        if (!loadJsonString(content, preset, &error))
        {
            setMessage(stringFormat(tr("预设格式错误：%s（%s）", "Invalid preset: %s (%s)"), pathToUtf8(entry.path).c_str(), error.c_str()), true);
            return;
        }
    }
    normalizeTextStyle(preset.text_style);

    // Remember the original style and, when first needed, the original spacing.
    if (!m_styleBeforePreset)
    {
        m_styleBeforePreset.emplace();
        m_styleBeforePreset->text_style = m_config.text_style;
    }
    if (preset.spacing && !m_styleBeforePreset->spacing)
        m_styleBeforePreset->spacing = PresetSpacing::fromConfig(m_config);
    preset.applyTo(m_config);
    m_currentPreset = (int)index;
    markChanged();
    setMessage(stringFormat(tr("已应用预设：%s", "Applied preset: %s"), entry.name.c_str()), false);
}

void Editor::saveCurrentAsPreset(bool overwrite)
{
    // 去掉首尾空白
    std::string name = m_newPresetName;
    const auto first = name.find_first_not_of(" \t");
    const auto last = name.find_last_not_of(" \t");
    name = first == std::string::npos ? std::string() : name.substr(first, last - first + 1);

    if (!isValidPresetName(name))
    {
        setMessage(tr("预设名不能为空，也不能包含 / \\ : * ? \" < > |", "The preset name can't be empty or contain / \\ : * ? \" < > |"), true);
        return;
    }

    const fs::path dir = presetSaveDir();
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec)
    {
        setMessage(stringFormat(tr("无法创建目录：%s（%s）", "Can't create directory: %s (%s)"), pathToUtf8(dir).c_str(), ec.message().c_str()), true);
        return;
    }

    const fs::path path = dir / pathFromUtf8(name + ".json");
    if (!overwrite && fs::exists(path, ec))
    {
        m_presetOverwritePending = true;
        return;
    }
    m_presetOverwritePending = false;

    PresetFile preset;
    preset.text_style = m_config.text_style;
    preset.spacing = PresetSpacing::fromConfig(m_config);
    preset.name_zh = name;
    preset.name_en = name;
    std::string error;
    if (!saveJson(path, preset, &error))
    {
        setMessage(stringFormat(tr("保存预设失败：%s（%s）", "Failed to save preset: %s (%s)"), pathToUtf8(path).c_str(), error.c_str()), true);
        return;
    }

    setMessage(stringFormat(tr("已保存预设：%s", "Saved preset: %s"), pathToUtf8(path).c_str()), false);
    refreshPresets();
    for (size_t i = 0; i < m_presets.size(); ++i)
    {
        if (m_presets[i].path == path)
            m_currentPreset = (int)i;
    }
}

void Editor::onDropFiles(int count, const char** paths)
{
    // A dropped project takes precedence over font/text imports in the same drop.
    for (int i = 0; i < count; ++i)
    {
        const std::string path = paths[i];
        if (endsWithIgnoreCase(path, ".json"))
        {
            requestOpenConfig(pathFromUtf8(path));
            return;
        }
    }

    if (m_config.pages.empty())
        m_config.pages.push_back(PageConfig());
    m_showPage = std::clamp(m_showPage, 0, (int)m_config.pages.size() - 1);
    auto& page = m_config.pages[m_showPage];
    auto& fonts = page.fonts;

    int added = 0;
    int ignored = 0;
    bool assignedText = false;
    bool changedText = false;
    for (int i = 0; i < count; ++i)
    {
        // glfw 给出的路径是 UTF-8。每页支持一个文字文件，字体仍可一次拖入多个。
        const std::string path = paths[i];
        if (endsWithIgnoreCase(path, ".ttf") || endsWithIgnoreCase(path, ".otf") || endsWithIgnoreCase(path, ".ttc"))
        {
            if (std::find(fonts.begin(), fonts.end(), path) != fonts.end()) continue;
            fonts.push_back(path);
            ensureGlyphs(path);
            ++added;
        }
        else if (!assignedText && (endsWithIgnoreCase(path, ".txt") || endsWithIgnoreCase(path, ".text")))
        {
            const fs::path source = pathFromUtf8(path);
            const fs::path relative = source.lexically_relative(configDir());
            const std::string stored = pathToUtf8(relative.empty() ? source : relative);
            changedText = page.text_file != stored;
            page.text_file = stored;
            ensureGlyphs(stored);
            assignedText = true;
        }
        else
            ++ignored;
    }

    if (added > 0 || changedText)
        markChanged();
    else if (assignedText)
        requestRender();

    if (ignored > 0)
        setMessage(stringFormat(tr("已添加 %d 个字体%s；忽略 %d 个文件（支持字体和每页一个 TXT）", "Added %d font(s)%s; ignored %d file(s) (fonts and one TXT per page supported)"),
            added, assignedText ? tr("并设置文字文件", " and set the text file") : "", ignored), added == 0 && !assignedText);
    else if (assignedText)
        setMessage(stringFormat(tr("已设置第 %d 页的文字文件：%s", "Text file for page %d: %s"), m_showPage + 1, page.text_file.c_str()), false);
    else
        setMessage(stringFormat(tr("已添加 %d 个字体到第 %d 页", "Added %d font(s) to page %d"), added, m_showPage + 1), false);
}

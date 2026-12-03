#include "FntGen.h"
#include "Utils.h"
#include "Clock.h"
#include "FontResolver.h"

// SK_GANESH / SK_GL 等 skia 宏由 CMake (cmake/Skia.cmake) 统一定义
#include "include/core/SkSurface.h"
#include "include/core/SkCanvas.h"
#include "include/gpu/GrDirectContext.h"
#include "include/gpu/gl/GrGLInterface.h"
#include "include/gpu/GrBackendSurface.h"
#include "include/gpu/ganesh/SkSurfaceGanesh.h"
#include "include/gpu/gl/GrGLAssembleInterface.h"

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <set>
#include <unordered_map>

FntGen::FntGen()
    : m_isEditorMode(false)
    , m_editorShowPageIndex(0)
{
    m_pageRenderOpenglData.texture_id = 0;
    m_pageRenderOpenglData.width = 0;
    m_pageRenderOpenglData.height = 0;

    m_context = nullptr;

    // 没有可用的 OpenGL 上下文时（例如无显示器的 Linux 服务器）只使用 CPU 渲染
    if (glfwGetCurrentContext() == nullptr)
        return;

    GLint maxTextureSize = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTextureSize);
    m_maxTextureSize = maxTextureSize;

#if defined(SK_ASSUME_GL_ES) && SK_ASSUME_GL_ES
    // 部分预编译 Skia 仅支持 GLES。桌面 OpenGL 可能创建出非空 context，
    // 却无法包装 render target；提前排除，避免将其显示为可用 GPU。
    const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    if (!version || std::strncmp(version, "OpenGL ES", 9) != 0)
        return;
#endif

    auto interface = GrGLMakeNativeInterface();
    if (!interface)
    {
        //backup plan. see https://gist.github.com/ad8e/dd150b775ae6aa4d5cf1a092e4713add?permalink_comment_id=4680136#gistcomment-4680136
        interface = GrGLMakeAssembledInterface(nullptr, [](void*, const char name[]) -> GrGLFuncPtr { return glfwGetProcAddress(name); });
    }
    if (interface)
        m_context = GrDirectContext::MakeGL(interface);
}

FntGen::~FntGen()
{
}

bool FntGen::run(const GenerateConfig& inputConfig, const std::filesystem::path& textBaseDir)
{
    m_textFiles.clear();
    m_lastError.clear();
    GenerateConfig config = inputConfig;
    if (config.schema_version != CURRENT_CONFIG_SCHEMA_VERSION)
    {
        m_lastError = "unsupported schema_version: " + std::to_string(config.schema_version);
        std::cerr << m_lastError << std::endl;
        return false;
    }
    normalizeConfig(config);
    clearPageRenderOpenglData();
    if (!font_resolver::validateMappings(config, m_lastError))
    {
        m_fntInfo.pages.clear();
        std::cerr << m_lastError << std::endl;
        return false;
    }
    // 先读取并验证所有来源文件，任何一页失败都不能开始写出图集，也不能使用旧缓存。
    // 解析后的 text 参与下方匹配缓存键，因此同一路径内容改变后也会重新匹配。
    if (!resolveTextFiles(config, textBaseDir, m_textFiles, m_lastError))
    {
        m_fntInfo.pages.clear();
        std::cerr << m_lastError << std::endl;
        return false;
    }
    if (!m_isEditorMode && config.output_file.empty())
    {
        m_lastError = "output_file is empty";
        std::cerr << m_lastError << std::endl;
        return false;
    }
    m_outFileName = config.output_file;
    if (endsWithIgnoreCase(m_outFileName, ".fnt"))
        m_outFileName = m_outFileName.substr(0, m_outFileName.length() - 4);

    m_fntInfo.fontSize = config.text_style.font_size;
    m_fntInfo.isBold = config.text_style.is_bold;
    m_fntInfo.isItalic = config.text_style.is_italic;
    m_fntInfo.useUnicode = true;
    m_fntInfo.scaleH = 100;
    m_fntInfo.useSmoothing = true;
    m_fntInfo.aa = 2;
    // Cocos 不读 info 里的 padding 和 spacing（spacing 固定写 0,0），描边、阴影和 glyph_padding_* 已经计入每个字的 xoffset/yoffset
    m_fntInfo.paddingUp = 0;
    m_fntInfo.paddingRight = 0;
    m_fntInfo.paddingDown = 0;
    m_fntInfo.paddingLeft = 0;
    m_fntInfo.outlineThickness = config.text_style.outline_thickness;
    m_fntInfo.commonLineHeight = 0;
    m_fntInfo.base = 0;

    do
    {
        Clock clock;

        // 匹配字体。只有字、字体、字号、粗体、斜体变化时才重新匹配，
        // 其他参数变化时复用上次的结果，字形的包围盒、位置等在 initPageData 中重新计算
        const std::string matchKey = makeMatchKey(config, textBaseDir);
        if (matchKey != m_matchKey)
        {
            m_fntInfo.pages.clear();
            m_failedFonts.clear();
            if (!matchFont(config, textBaseDir))
            {
                m_fntInfo.pages.clear();
                m_matchKey.clear();
                return false;
            }
            m_matchedPages = m_fntInfo.pages;
            m_matchKey = matchKey;
        }
        else
        {
            m_fntInfo.pages = m_matchedPages;
        }
        for (auto& page : m_fntInfo.pages)
        {
            if (page.configIndex >= 0 && page.configIndex < (int)config.pages.size())
                page.fixed_width_alignment = config.pages[page.configIndex].fixed_width_alignment;
        }
        if (m_fntInfo.pages.empty())
        {
            m_lastError = "No glyphs generated: check page text and available fonts";
            std::cerr << m_lastError << std::endl;
            return false;
        }
        computeLineMetrics(config);

        if (!m_isEditorMode && m_fntInfo.pages.size() > 1)
        {
            std::cerr << "warning: " << m_fntInfo.pages.size() << " pages, but Cocos only supports a single page per fnt file" << std::endl;
        }

        clock.update();
        printf("match font time: %.2fs(%dms)\n", clock.getDeltaTimeInSecs(), (int)clock.getDeltaTime());

        // 生成图片
        if (!draw(config))
        {
            if (m_lastError.empty())
                m_lastError = "Failed to render font atlas; see console output";
            break;
        }

        clock.update();
        printf("draw text time: %.2fs(%dms)\n", clock.getDeltaTimeInSecs(), (int)clock.getDeltaTime());

        // 保存字体
        if (!saveFont(config))
        {
            m_lastError = "Failed to save FNT file; see console output";
            break;
        }

        clock.update();
        printf("save font time: %.2fs(%dms)\n", clock.getDeltaTimeInSecs(), (int)clock.getDeltaTime());

        return true;
    } while (false);

    return false;
}

std::string FntGen::makeMatchKey(const GenerateConfig& config, const std::filesystem::path& baseDir) const
{
    // 字符串字段带长度前缀，避免不同内容拼出相同的 key
    std::string key = stringFormat("size=%d bold=%d italic=%d pages=%d;",
        config.text_style.font_size, (int)config.text_style.is_bold, (int)config.text_style.is_italic,
        (int)config.pages.size());
    auto append = [&](const std::string& value)
    {
        key += std::to_string(value.size());
        key += ':';
        key += value;
    };
    append(std::filesystem::absolute(baseDir.empty() ? std::filesystem::current_path() : baseDir).generic_string());
    // Directory membership and file versions take part in the cache key too.
    auto appendFonts = [&](const std::vector<std::string>& sources)
    {
        key += "sources=" + std::to_string(sources.size()) + ";";
        for (const auto& source : sources) append(source);
        const auto expanded = font_resolver::expandFontSources(sources, baseDir);
        key += "expanded=" + std::to_string(expanded.size()) + ";";
        for (const auto& source : expanded)
        {
            append(source);
            std::error_code ec;
            const auto path = std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(source.data()), source.size()));
            if (std::filesystem::is_regular_file(path, ec))
            {
                const auto time = std::filesystem::last_write_time(path, ec);
                if (!ec)
                {
                    // libc++ file clocks can use a wider rep than std::to_string supports.
                    const auto ticks = std::chrono::duration_cast<std::chrono::nanoseconds>(time.time_since_epoch());
                    append(std::to_string(ticks.count()));
                }
                const auto size = std::filesystem::file_size(path, ec);
                if (!ec) append(std::to_string(size));
            }
        }
    };
    for (auto& page : config.pages)
    {
        append(page.text);
        key += "chars";
        for (auto c : page.chars)
            key += stringFormat(",%u", (unsigned)c);
        key += "fonts";
        appendFonts(page.fonts);
        key += "mappings=" + std::to_string(page.character_mappings.size()) + ";";
        for (const auto& mapping : page.character_mappings)
        {
            append(mapping.character);
            append(mapping.text);
            appendFonts(mapping.fonts);
        }
        key += ';';
    }
    key += "mappingTextSpacing=" + std::to_string(config.mapping_text_spacing) + ";";
    return key;
}

bool FntGen::matchFont(const GenerateConfig& config, const std::filesystem::path& baseDir)
{
    font_resolver::Resolver resolver(baseDir, config.text_style.is_bold, config.text_style.is_italic);
    // Multiple pages containing the same source character still export only the first.
    std::set<char32_t> addedCodepoints;
    for (size_t i = 0; i < config.pages.size(); ++i)
    {
        const auto& pageCfg = config.pages[i];
        const int pageIndex = static_cast<int>(m_fntInfo.pages.size());
        std::vector<GlyphInfo> glyphs;
        // Load all page sources once even for an empty page, retaining diagnostics.
        resolver.configuredFonts(pageCfg.fonts);
        for (auto codepoint : collectCodepoints(pageCfg))
        {
            if (codepoint == U'\n' || codepoint == U'\r') continue;
            if (addedCodepoints.count(codepoint))
            {
                std::cerr << "warning: duplicate char id=" << static_cast<uint32_t>(codepoint)
                          << " in page " << i << ", only the first one is kept" << std::endl;
                continue;
            }
            GlyphInfo glyph;
            bool complete = false;
            try { complete = resolver.resolveGlyph(pageCfg, codepoint, config.text_style.font_size, glyph,
                config.mapping_text_spacing); }
            catch (const std::exception& e)
            {
                m_lastError = "Page " + std::to_string(i + 1) + ": " + e.what();
                std::cerr << m_lastError << std::endl;
                return false;
            }
            if (!complete)
            {
                if (font_resolver::mappingFor(pageCfg, codepoint))
                {
                    m_lastError = "Page " + std::to_string(i + 1) + " mapped character id=" +
                        std::to_string(static_cast<uint32_t>(codepoint)) + ": replacement contains a character without an available font";
                    m_failedFonts = resolver.errors();
                    std::cerr << m_lastError << std::endl;
                    return false;
                }
                std::cerr << "No matching font found for character: " << static_cast<uint32_t>(codepoint) << std::endl;
                continue;
            }
            glyph.page = pageIndex;
            glyphs.push_back(std::move(glyph));
            addedCodepoints.insert(codepoint);
        }
        if (!glyphs.empty())
        {
            m_fntInfo.pages.push_back(FntPage{
                .fixed_width_alignment = pageCfg.fixed_width_alignment,
                .width = 0,
                .height = 0,
                .glyphs = std::move(glyphs),
                .fileName = "",
                .configIndex = static_cast<int>(i),
            });
        }
    }
    m_failedFonts = resolver.errors();
    for (const auto& error : m_failedFonts) std::cerr << error << std::endl;
    return true;
}

void FntGen::computeLineMetrics(const GenerateConfig& config)
{
    // 所有页共用同一基线；预览与导出都在此计算全部字形的边界与行度量。
    // 手动模式使用字体 ascent/descent；推荐模式还容纳描边、阴影完整范围。
    SkScalar maxAscent = 0;
    SkScalar maxDescent = 0;
    const GlyphPaints paints = createGlyphPaints(config.text_style);
    std::set<uint32_t> visitedTypefaces;
    for (auto& page : m_fntInfo.pages)
    {
        for (auto& glyphInfo : page.glyphs)
        {
            auto includeMetrics = [&](const SkFont& font)
            {
                SkTypeface* typeface = font.getTypeface();
                if (typeface && visitedTypefaces.insert(typeface->uniqueID()).second)
                {
                    SkFontMetrics metrics;
                    font.getMetrics(&metrics);
                    maxAscent = std::max(maxAscent, -metrics.fAscent);
                    maxDescent = std::max(maxDescent, metrics.fDescent);
                }
            };
            if (glyphInfo.runs.empty()) includeMetrics(glyphInfo.font);
            else for (const auto& run : glyphInfo.runs) includeMetrics(run.font);
            computeGlyphLayerBounds(glyphInfo, paints,
                config.mapping_effect_scope == "whole_phrase" && glyphInfo.runs.size() > 1);
            if (config.auto_line_height && !glyphInfo.effectBounds.isEmpty())
            {
                maxAscent = std::max(maxAscent, std::ceil(-glyphInfo.effectBounds.fTop));
                maxDescent = std::max(maxDescent, std::ceil(glyphInfo.effectBounds.fBottom));
            }
        }
    }

    m_fntInfo.base = (int)std::ceil(maxAscent);
    m_fntInfo.commonLineHeight = (int)std::ceil(maxAscent + maxDescent) + config.line_spacing;
}

bool FntGen::draw(const GenerateConfig& config)
{
    // 先排版并检查所有待导出的页面，超限时不能分配位图、纹理或写出部分文件。
    for (size_t i = 0; i < m_fntInfo.pages.size(); ++i)
    {
        auto& page = m_fntInfo.pages[i];
        if (m_isEditorMode && m_editorShowPageIndex != page.configIndex)
            continue;
        if (!initPageData(config, page, (int)i))
            return false;
        if (!validatePageSize(config, page))
            return false;
    }
    for (auto& page : m_fntInfo.pages)
    {
        if (m_isEditorMode && m_editorShowPageIndex != page.configIndex)
            continue;
        if (!drawPage(config, page))
            return false;
    }
    return true;
}

bool FntGen::initPageData(const GenerateConfig& config, FntPage& page, int pageIndex)
{
    if (m_fntInfo.pages.size() > 1)
        page.fileName = stringFormat("%s%d.png", m_outFileName.c_str(), pageIndex);
    else
        page.fileName = stringFormat("%s.png", m_outFileName.c_str());

    // 每个字的包围盒都以「基线上的笔起点」为原点，x 向右、y 向下。
    // 包围盒 = 字形 ∪ 描边 ∪ 所有阴影的范围（外扩抗锯齿余量后取整），glyph_padding_* 只是额外留白
    int maxContentWidth = 0;
    for (auto& glyphInfo : page.glyphs)
    {
        maxContentWidth = std::max(maxContentWidth, glyphInfo.contentBox.width());
    }

    for (auto& glyphInfo : page.glyphs)
    {
        // 固定宽度对齐：按本页最宽的字左右补齐
        int alignLeft = 0;
        int alignRight = 0;
        if (page.fixed_width_alignment)
        {
            int diffWidth = maxContentWidth - glyphInfo.contentBox.width();
            alignLeft = diffWidth / 2;
            alignRight = diffWidth - alignLeft;
        }

        SkIRect box = glyphInfo.contentBox;
        box.fLeft -= config.glyph_padding_left + alignLeft;
        box.fTop -= config.glyph_padding_up;
        box.fRight += config.glyph_padding_right + alignRight;
        box.fBottom += config.glyph_padding_down;
        // 负的 glyph_padding_* 可能让包围盒翻转，保证宽高不小于 0
        box.fRight = std::max(box.fRight, box.fLeft);
        box.fBottom = std::max(box.fBottom, box.fTop);
        glyphInfo.box = box;

        // 先按原始基线设置字格偏移；自动留距在此基础上增加屏幕上的效果留白。
        glyphInfo.width = box.width();
        glyphInfo.height = box.height();
        glyphInfo.xoffset = box.fLeft;
        // glyph_padding_yadvance 为手动下移量（默认 0）
        glyphInfo.yoffset = m_fntInfo.base + box.fTop + config.glyph_padding_yadvance;
        glyphInfo.xadvance = (int)std::lround(glyphInfo.advance) + config.glyph_padding_xadvance;
        if (config.auto_spacing && !glyphInfo.effectBounds.isEmpty())
        {
            // 保留原字体的左右留白，并为各字的效果外扩增加步进。
            // xoffset 同时右移左侧留距，避免后一个字的阴影盖住前一个字。
            const int left = (int)std::ceil(std::max(0.0f, glyphInfo.glyphBounds.fLeft - glyphInfo.effectBounds.fLeft));
            const int right = (int)std::ceil(std::max(0.0f, glyphInfo.effectBounds.fRight - glyphInfo.glyphBounds.fRight));
            glyphInfo.xoffset += left;
            glyphInfo.xadvance += left + right;
        }
    }

    if (page.fixed_width_alignment)
    {
        int maxXadvance = 0;
        for (auto& glyphInfo : page.glyphs)
            maxXadvance = std::max(maxXadvance, glyphInfo.xadvance);
        for (auto& glyphInfo : page.glyphs)
            glyphInfo.xadvance = maxXadvance;
    }

    // POT 模式下最大宽度也必须是 2 的幂，不能在最终截成任意宽度。
    int widthLimit = config.max_width;
    if (config.power_of_two)
    {
        widthLimit = 1;
        while (widthLimit <= config.max_width / 2)
            widthLimit *= 2;
    }
    const int minWidth = getMinWidth(page, config);
    if (minWidth > widthLimit)
    {
        m_lastError = stringFormat("Page %d requires a glyph cell plus atlas padding of %dpx, "
            "exceeding the usable max_width %dpx. Reduce the font size, effects or padding.",
            page.configIndex, minWidth, widthLimit);
        std::cerr << m_lastError << std::endl;
        return false;
    }

    int width = std::min(2, widthLimit);
    while (width < widthLimit)
    {
        if (width >= minWidth && layoutGlyphs(page, config, width) <= width)
            break;
        width = width > widthLimit / 2 ? widthLimit : width * 2;
    }
    page.width = width;
    // 仅含空格的页仍有有效步进，使用至少 1px 的透明图集。
    page.height = std::max(layoutGlyphs(page, config, width), 1);
    return true;
}

bool FntGen::validatePageSize(const GenerateConfig& config, const FntPage& page)
{
    auto reject = [&](const std::string& reason)
    {
        const double memoryMiB = static_cast<double>(page.width) * page.height * 4 / (1024 * 1024);
        m_lastError = stringFormat("Page %d atlas %dx%d (%.2f MiB RGBA8) rejected: %s. "
            "Reduce the character set, font size, effects or padding, or split the font into smaller resources.",
            page.configIndex, page.width, page.height, memoryMiB, reason.c_str());
        std::cerr << m_lastError << std::endl;
        return false;
    };

    if (page.width <= 0 || page.height <= 0)
        return reject("invalid atlas dimensions");
    if (page.width > config.max_width || page.height > config.max_height)
        return reject(stringFormat("exceeds configured size limit %dx%d (max_width/max_height)",
            config.max_width, config.max_height));

    // 使用 64 位算术，检查时还没有分配任何图集像素。
    const uint64_t bytes = static_cast<uint64_t>(page.width) * page.height * 4;
    const uint64_t budget = static_cast<uint64_t>(config.max_memory_mb) * 1024 * 1024;
    if (bytes > budget)
        return reject(stringFormat("exceeds configured per-page memory limit %d MiB (max_memory_mb)",
            config.max_memory_mb));

    // 即使选择 CPU 渲染，也不能绕过已知设备的纹理尺寸限制。
    // 无 GL 上下文的命令行生成仍受上面的项目尺寸和内存预算约束。
    if (m_maxTextureSize > 0 && (page.width > m_maxTextureSize || page.height > m_maxTextureSize))
        return reject(stringFormat("exceeds device texture size limit %dx%d; CPU fallback cannot bypass this limit",
            m_maxTextureSize, m_maxTextureSize));
    return true;
}

bool FntGen::drawPage(const GenerateConfig& config, FntPage& page)
{
    bool useGPU = supportGPU() && config.use_gpu;

    // 使用GPU渲染
    if (useGPU)
    {
        std::cout << "Rendering with GPU (Opengl)" << std::endl;

        // 重置 OpenGL 状态
        m_context->resetContext(kAll_GrBackendState);


        GLuint fbo = 0;
        GLuint texture = 0;
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);

        // 清理各种缓冲区
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_STENCIL_TEST);
        glClearColor(1.0f, 1.0f, 1.0f, 0.0f);  // 颜色缓冲区清为透明黑色
        glClearDepth(1.0f);                    // 深度缓冲区清为1.0（最远）
        glClearStencil(0);                     // 模板缓冲区清为0
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

        // 创建用于离屏渲染的纹理
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, page.width, page.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        // 将纹理附加到 FBO
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);

        const bool framebufferComplete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;

        GrGLFramebufferInfo framebufferInfo;
        framebufferInfo.fFBOID = fbo; // assume default framebuffer
        // We are always using OpenGL and we use RGBA8 internal format for both RGBA and BGRA configs in OpenGL.
        //(replace line below with this one to enable correct color spaces) framebufferInfo.fFormat = GL_SRGB8_ALPHA8;
        framebufferInfo.fFormat = GL_RGBA8;

        SkColorType colorType = kRGBA_8888_SkColorType;
        GrBackendRenderTarget backendRenderTarget = GrBackendRenderTarget(page.width, page.height,
            0, // sample count
            0, // stencil bits
            framebufferInfo);
        auto surface = framebufferComplete
            ? SkSurfaces::WrapBackendRenderTarget(m_context.get(), backendRenderTarget, kTopLeft_GrSurfaceOrigin, colorType, nullptr, nullptr)
            : nullptr;
        if (!surface)
        {
            std::cerr << "GPU render target unavailable, using CPU rendering" << std::endl;
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glDeleteTextures(1, &texture);
            glDeleteFramebuffers(1, &fbo);
            useGPU = false;
        }
        else
        {
            auto canvas = surface->getCanvas();
            drawGlyphs(config, page, canvas);
            surface->flushAndSubmit();

            if (m_isEditorMode)
            {
                m_pageRenderOpenglData.texture_id = texture;
                m_pageRenderOpenglData.width = page.width;
                m_pageRenderOpenglData.height = page.height;
                glDeleteFramebuffers(1, &fbo);
            }
            else
            {
                SkImageInfo imageInfo = SkImageInfo::Make(page.width, page.height, kRGBA_8888_SkColorType, kUnpremul_SkAlphaType);
                SkBitmap bitmap;
                bitmap.allocPixels(imageInfo, imageInfo.minRowBytes());

                if (!surface->readPixels(bitmap, 0, 0))
                {
                    std::cerr << "readPixels failed" << std::endl;
                    return false;
                }

                glDeleteTextures(1, &texture);
                texture = 0;
                glDeleteFramebuffers(1, &fbo);
                return saveBitmapToFile(page.fileName, bitmap);
            }
        }
    }
    if (!useGPU)
    {
        std::cout << "Rendering with CPU" << std::endl;

        SkImageInfo imageInfo = SkImageInfo::Make(page.width, page.height, kRGBA_8888_SkColorType, kUnpremul_SkAlphaType);
        SkBitmap bitmap;
        bitmap.allocPixels(imageInfo, imageInfo.minRowBytes());

        SkCanvas cv(bitmap);
        drawGlyphs(config, page, &cv);

        if (m_isEditorMode)
        {
            uint8_t* pixels = static_cast<uint8_t*>(bitmap.getPixels());
            if (!pixels)
            {
                std::cerr << "Failed to get pixels from SkBitmap!" << std::endl;
                return false;
            }

            m_pageRenderOpenglData.texture_id = 0;
            m_pageRenderOpenglData.width = page.width;
            m_pageRenderOpenglData.height = page.height;

            size_t dataSize = static_cast<size_t>(page.width) * page.height * 4;
            m_pageRenderOpenglData.pixels.resize(dataSize);
            std::memcpy(&m_pageRenderOpenglData.pixels[0], pixels, dataSize);
        }
        else
        {
            return saveBitmapToFile(page.fileName, bitmap);
        }
    }
    return true;
}

bool FntGen::saveBitmapToFile(const std::string& filename, SkBitmap& bitmap)
{
    SkFILEWStream file(filename.c_str());
    if (!file.isValid())
    {
        std::cerr << "failed to open file: " << filename;
        return false;
    }
    if (!SkPngEncoder::Encode(&file, bitmap.pixmap(), {}))
    {
        std::cerr << "failed to write file: " << filename;
        return false;
    }
    return true;
}

void FntGen::drawGlyphs(const GenerateConfig& config, const FntPage& page, SkCanvas* canvas)
{
    canvas->clear(stringToSkColor(config.text_style.background_color));

    // 画笔与 initPageData 计算包围盒时使用的完全相同
    GlyphPaints paints = createGlyphPaints(config.text_style);

    // 调试画笔
    SkPaint debugPaint;
    debugPaint.setAntiAlias(true);                // 开启抗锯齿
    debugPaint.setStyle(SkPaint::kStroke_Style);  // 设置为描边模式
    debugPaint.setStrokeWidth(1);                 // 设置描边宽度
    // 整数像素的矩形向内缩 0.5px 再描边，1px 的线正好落在矩形内侧的一圈像素上，不会被格子的裁剪截掉一半
    auto drawDebugIRect = [&](const SkIRect& r, SkScalar dx, SkScalar dy, const std::string& color)
    {
        debugPaint.setColor(stringToSkColor(color));
        canvas->drawRect(SkRect::Make(r).makeOffset(dx, dy).makeInset(0.5f, 0.5f), debugPaint);
    };
    auto drawDebugRect = [&](const SkRect& r, const std::string& color)
    {
        debugPaint.setColor(stringToSkColor(color));
        canvas->drawRect(r, debugPaint);
    };

    auto drawGlyph = [&](const GlyphInfo& glyphInfo, SkScalar x, SkScalar y, const SkPaint& paint)
    {
        if (glyphInfo.runs.empty())
            canvas->drawSimpleText(&glyphInfo.codepoint, sizeof(glyphInfo.codepoint), SkTextEncoding::kUTF32, x, y, glyphInfo.font, paint);
        else
            for (const auto& run : glyphInfo.runs)
                if (run.font.getTypeface())
                    canvas->drawSimpleText(&run.codepoint, sizeof(run.codepoint), SkTextEncoding::kUTF32, x + run.x, y, run.font, paint);
    };
    auto drawScalarEffects = [&](const GlyphInfo& glyphInfo, SkScalar drawx, SkScalar drawy)
    {
        for (const auto& run : glyphInfo.runs)
        {
            if (!run.font.getTypeface()) continue;
            const auto scalar = getGlyphInfo(run.font, run.codepoint);
            GlyphInfo bounds = scalar;
            computeGlyphLayerBounds(bounds, paints);
            const SkScalar x = drawx + run.x;
            if (paints.hasOutline)
            {
                for (auto& shadowPaint : paints.outlineShadows)
                    canvas->drawSimpleText(&run.codepoint, sizeof(run.codepoint), SkTextEncoding::kUTF32, x, drawy, run.font, shadowPaint);
                setPaintShader(paints.outline, config.text_style.outline_effect,
                    bounds.outlineBounds.makeOffset(x, drawy));
                canvas->drawSimpleText(&run.codepoint, sizeof(run.codepoint), SkTextEncoding::kUTF32, x, drawy, run.font, paints.outline);
            }
            for (auto& shadowPaint : paints.textShadows)
                canvas->drawSimpleText(&run.codepoint, sizeof(run.codepoint), SkTextEncoding::kUTF32, x, drawy, run.font, shadowPaint);
            setPaintShader(paints.text, config.text_style.effect, bounds.glyphBounds.makeOffset(x, drawy));
            canvas->drawSimpleText(&run.codepoint, sizeof(run.codepoint), SkTextEncoding::kUTF32, x, drawy, run.font, paints.text);
        }
    };

    // 字在图集中的位置 (x, y) 已由 layoutGlyphs 算好，这里只负责绘制
    for (auto& glyphInfo : page.glyphs)
    {
        // 笔起点在图集中的位置：格子左上角对应包围盒的 (left, top)，两者都是整数，所以原点落在整数像素上
        const SkScalar drawx = (SkScalar)(glyphInfo.x - glyphInfo.box.fLeft);
        const SkScalar drawy = (SkScalar)(glyphInfo.y - glyphInfo.box.fTop);

        // 各图层在画布上的实际范围，同时作为渐变的参考矩形
        const SkRect glyphRect = glyphInfo.glyphBounds.makeOffset(drawx, drawy);
        const SkRect outlineRect = glyphInfo.outlineBounds.makeOffset(drawx, drawy);

        // 只在自己的格子里绘制，效果超出包围盒时也不会画到相邻的字上
        canvas->save();
        canvas->clipRect(SkRect::MakeXYWH((SkScalar)glyphInfo.x, (SkScalar)glyphInfo.y, (SkScalar)glyphInfo.width, (SkScalar)glyphInfo.height));

        const bool groupedPhrase = config.mapping_effect_scope == "whole_phrase" &&
            glyphInfo.runs.size() > 1 && glyphInfo.phrasePathValid;
        const bool perCharacter = (config.mapping_effect_scope == "per_character" || !glyphInfo.phrasePathValid) &&
            !glyphInfo.runs.empty();
        if (groupedPhrase)
        {
            // Draw the union silhouette once so adjacent mapped scalars share one outline and one effect field.
            canvas->save();
            canvas->translate(drawx, drawy);
            if (paints.hasOutline)
            {
                for (auto& shadowPaint : paints.outlineShadows)
                    canvas->drawPath(glyphInfo.phrasePath, shadowPaint);
                setPaintShader(paints.outline, config.text_style.outline_effect, glyphInfo.outlineBounds);
                canvas->drawPath(glyphInfo.phrasePath, paints.outline);
            }
            for (auto& shadowPaint : paints.textShadows)
                canvas->drawPath(glyphInfo.phrasePath, shadowPaint);
            setPaintShader(paints.text, config.text_style.effect, glyphInfo.glyphBounds);
            canvas->drawPath(glyphInfo.phrasePath, paints.text);
            canvas->restore();
        }
        else if (perCharacter)
        {
            // Each replacement scalar gets its own silhouette, shader bounds, outline and shadows.
            drawScalarEffects(glyphInfo, drawx, drawy);
        }
        else
        {
            // Non-mapped glyphs keep the standard glyph drawing path.
            if (paints.hasOutline)
            {
                for (auto& shadowPaint : paints.outlineShadows)
                    drawGlyph(glyphInfo, drawx, drawy, shadowPaint);
                setPaintShader(paints.outline, config.text_style.outline_effect, outlineRect);
                drawGlyph(glyphInfo, drawx, drawy, paints.outline);
            }
            for (auto& shadowPaint : paints.textShadows)
                drawGlyph(glyphInfo, drawx, drawy, shadowPaint);
            setPaintShader(paints.text, config.text_style.effect, glyphRect);
            drawGlyph(glyphInfo, drawx, drawy, paints.text);
        }

        if (config.is_draw_debug)
        {
            // 图集中的整格（包含 glyph_padding_* 和固定宽度对齐的补齐）
            if (config.is_debug_draw_glyph_all_area)
            {
                if (config.glyph_padding_left != 0 || config.glyph_padding_right != 0 || config.glyph_padding_up != 0 || config.glyph_padding_down != 0)
                    drawDebugIRect(glyphInfo.box, drawx, drawy, config.color_debug_draw_glyph_all_area);
            }

            // 字形 ∪ 描边 ∪ 阴影的范围（取整后，不含 glyph_padding_*）
            if (config.is_debug_draw_glyph_real_area && !glyphInfo.contentBox.isEmpty())
                drawDebugIRect(glyphInfo.contentBox, drawx, drawy, config.color_debug_draw_glyph_real_area);

            // 描边后的路径范围
            if (config.is_debug_draw_glyph_outline_thickness_area && paints.hasOutline && !outlineRect.isEmpty())
                drawDebugRect(outlineRect, config.color_debug_draw_glyph_outline_thickness_area);

            // 字形轮廓范围
            if (config.is_debug_draw_glyph_raw_area && !glyphRect.isEmpty())
                drawDebugRect(glyphRect, config.color_debug_draw_glyph_raw_area);
        }

        canvas->restore();
    }

    canvas->flush();
}

bool FntGen::saveFont(const GenerateConfig& config)
{
    if (m_isEditorMode)
        return true;

    FILE* f = std::fopen(stringFormat("%s.fnt", m_outFileName.c_str()).c_str(), "wb");
    if (f == nullptr)
    {
        std::cerr << "failed to open file: " << m_outFileName;
        return false;
    }

    int outWidth = 0;
    int outHeight = 0;
    int numPages = m_fntInfo.pages.size();
    int fourChnlPacked = 0;
    int alphaChnl = 1;
    int redChnl = 0;
    int greenChnl = 0;
    int blueChnl = 0;

    for (auto& page : m_fntInfo.pages)
    {
        if (outWidth < page.width)
            outWidth = page.width;
        if (outHeight < page.height)
            outHeight = page.height;
    }

    fprintf(f, "info face=\"arial\" size=%d bold=%d italic=%d charset=\"%s\" unicode=%d stretchH=%d smooth=%d aa=%d padding=%d,%d,%d,%d spacing=0,0 outline=%d\r\n", m_fntInfo.fontSize, m_fntInfo.isBold, m_fntInfo.isItalic, m_fntInfo.useUnicode ? "" : "ANSI", m_fntInfo.useUnicode, m_fntInfo.scaleH, m_fntInfo.useSmoothing, m_fntInfo.aa, m_fntInfo.paddingUp, m_fntInfo.paddingRight, m_fntInfo.paddingDown, m_fntInfo.paddingLeft, m_fntInfo.outlineThickness);
    fprintf(f, "common lineHeight=%d base=%d scaleW=%d scaleH=%d pages=%d packed=%d alphaChnl=%d redChnl=%d greenChnl=%d blueChnl=%d\r\n", m_fntInfo.commonLineHeight, m_fntInfo.base, outWidth, outHeight, int(numPages), fourChnlPacked, alphaChnl, redChnl, greenChnl, blueChnl);

    for (size_t n = 0; n < numPages; n++)
    {
        auto&& page = m_fntInfo.pages[n];
        fprintf(f, "page id=%d file=\"%s\"\r\n", (int)n, getBasename(page.fileName).c_str());
    }
    size_t charCount = 0;
    for (const auto& page : m_fntInfo.pages)
        charCount += page.glyphs.size();
    fprintf(f, "chars count=%zu\r\n", charCount);
    for (const auto& page : m_fntInfo.pages)
    {
        for (auto&& glyphInfo : page.glyphs)
        {
            fprintf(f, "char id=%lld   x=%d     y=%d     width=%d    height=%d    xoffset=%d     yoffset=%d     xadvance=%d    page=%d  chnl=%d\r\n", (long long)glyphInfo.codepoint, glyphInfo.x, glyphInfo.y, glyphInfo.width, glyphInfo.height, glyphInfo.xoffset, glyphInfo.yoffset, glyphInfo.xadvance, glyphInfo.page, glyphInfo.chnl);
        }
    }

    const bool ok = std::ferror(f) == 0;
    return std::fclose(f) == 0 && ok;
}

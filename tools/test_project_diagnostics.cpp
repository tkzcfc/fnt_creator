#include "ProjectDiagnostics.h"
#include "FntGen.h"
#include "FontResolver.h"
#include "EditorIO.h"

#include <include/core/SkString.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace
{
    namespace fs = std::filesystem;
    using namespace project_diagnostics;
    void require(bool condition, const char* description)
    {
        if (!condition) throw std::runtime_error(description);
    }
    std::string pathString(const fs::path& path)
    {
        const auto bytes = path.u8string();
        return { reinterpret_cast<const char*>(bytes.data()), bytes.size() };
    }
    struct TemporaryDirectory
    {
        fs::path path;
        TemporaryDirectory()
        {
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            for (int n = 0; n < 100; ++n)
            {
                path = fs::temp_directory_path() / ("fnt_diagnostics_" + std::to_string(stamp) + '_' + std::to_string(n));
                if (fs::create_directory(path)) return;
            }
            throw std::runtime_error("Cannot create temporary diagnostics directory");
        }
        ~TemporaryDirectory() { std::error_code ec; fs::remove_all(path, ec); }
    };
    void writeFile(const fs::path& path, const std::string& bytes)
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file.write(bytes.data(), (std::streamsize)bytes.size());
        file.close();
        require((bool)file, "Cannot write test fixture");
    }
    std::string readFile(const fs::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        require((bool)file, "Cannot read test fixture");
        return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
    }
    template<class Report>
    bool has(const Report& report, const std::string& code, int page = -2)
    {
        for (const auto& issue : report.issues)
            if (issue.code == code && (page == -2 || issue.page == page)) return true;
        return false;
    }
    CharacterMapping mapping(const std::string& character, const std::string& text,
        const std::vector<std::string>& fonts = {})
    {
        CharacterMapping result;
        result.character = character;
        result.text = text;
        result.fonts = fonts;
        return result;
    }
    GenerateConfig configFor(const std::string& font)
    {
        GenerateConfig result;
        result.use_gpu = false;
        result.text_style.font_size = 24;
        result.text_style.color = "#FFFFFFFF";
        result.pages.resize(1);
        result.pages[0].text = "A";
        result.pages[0].fonts = { font };
        return result;
    }
    void checkProject(const fs::path& fixture)
    {
        TemporaryDirectory temporary;
        fs::copy_file(fixture, temporary.path / "mapped.ttf");
        const std::string text = "\xEF\xBB\xBF" "CABAC\n B";
        writeFile(temporary.path / "source.txt", text);
        auto config = configFor("mapped.ttf");
        config.output_file = pathString(temporary.path / "actual.fnt");
        config.pages[0].text_file = "source.txt";
        config.pages[0].text = "Ignored inline text";
        config.pages[0].chars = { U'@', U'C', U'@' };
        config.pages[0].fonts = { "missing-file.ttf", "mapped.ttf" };
        config.pages[0].character_mappings = { mapping("A", "Hello", { "mapped.ttf" }) };
        config.pages.push_back(configFor("mapped.ttf").pages[0]);
        config.pages[1].text = "BZ";
        const auto before = editor_io::toJsonString(config);
        const auto report = inspectProject(config, temporary.path);
        require(report.ok, "Portable project unexpectedly failed diagnostics");
        require(has(report, "font-source", 0), "Missing configured font source was not diagnosed");
        require(has(report, "duplicate-characters", 1), "Cross-page duplicate source was not reported");
        require(has(report, "cocos-multiple-pages"), "Project multi-page Cocos warning missing");
        require(report.stats.pages == 2 && report.stats.inputCharacters == 12 &&
            report.stats.uniqueCharacters == 6 && report.stats.duplicateCharacters == 6,
            "Project source occurrences, first-order uniqueness or duplication statistics incorrect");
        require(report.stats.renderedGlyphs == 10 && report.stats.configuredGlyphs == 10 &&
            report.stats.systemGlyphs == 0 && report.stats.missingGlyphs == 0,
            "Project did not account for mapping expansion and configured font use");
        require(report.textFiles.size() == 1 && report.textFiles[0].configIndex == 0 &&
            report.textFiles[0].characterCount == 7 && report.textFiles[0].resolvedPath.find("source.txt") != std::string::npos,
            "Project lost source file provenance/counts");
        require(editor_io::toJsonString(config) == before && readFile(temporary.path / "source.txt") == text &&
            !fs::exists(temporary.path / "actual.fnt") && !fs::exists(temporary.path / "actual.png"),
            "Project diagnostics modified input/config or created output artifacts");
        FntGen generator;
        require(generator.run(config, temporary.path), "Cannot export comparison atlas");
        size_t offset = 0;
        for (const auto& page : generator.getFntInfo().pages)
            for (const auto& glyph : page.glyphs)
                for (const auto& run : glyph.runs)
                {
                    require(offset < report.glyphs.size(), "Diagnostics omitted an exported render run");
                    const auto& use = report.glyphs[offset++];
                    require(use.page == page.configIndex && use.sourceCodepoint == (uint32_t)glyph.codepoint &&
                        use.renderedCodepoint == (uint32_t)run.codepoint && use.fontName == run.name && use.fontSource == run.source,
                        "Diagnostics font/mapping result differs from actual export");
                }
        require(offset == report.glyphs.size(), "Diagnostics invented an extra exported render run");
        const auto exported = inspectExport(temporary.path / "actual.fnt");
        require(exported.ok && exported.pages.size() == 2 && has(exported, "cocos-multiple-pages"),
            "Read-only checker rejected a real generated multi-page export");

        auto damaged = configFor("mapped.ttf");
        damaged.pages[0].text_file = "does-not-exist.txt";
        damaged.pages.push_back(configFor("mapped.ttf").pages[0]);
        damaged.pages.push_back(configFor("mapped.ttf").pages[0]);
        damaged.pages[2].character_mappings = { mapping("A", "X"), mapping("A", "Y") };
        const auto damagedReport = inspectProject(damaged, temporary.path);
        require(!damagedReport.ok && has(damagedReport, "text-source", 0) && has(damagedReport, "invalid-mapping", 2),
            "One bad page prevented independent source/mapping diagnostics on another page");
        require(!damagedReport.glyphs.empty() && damagedReport.glyphs[0].page == 1,
            "An unreadable source prevented scanning the remaining valid page");

        auto missing = configFor("mapped.ttf");
        missing.pages[0].character_mappings = { mapping("A", "Hi" + font_resolver::encodeUtf8(0x10FFFF)) };
        const auto missingReport = inspectProject(missing, temporary.path);
        require(!missingReport.ok && missingReport.stats.missingGlyphs == 1 && has(missingReport, "missing-replacement", 0),
            "Missing mapped replacement was not reported separately");
        require(missingReport.glyphs.size() == 3 && missingReport.glyphs[2].sourceCodepoint == U'A' &&
            missingReport.glyphs[2].renderedCodepoint == 0x10FFFF && missingReport.glyphs[2].missing,
            "Mapped missing run lost source/rendered character provenance");
        missing.pages[0].character_mappings.clear();
        missing.pages[0].text = "A" + font_resolver::encodeUtf8(0x10FFFF);
        require(has(inspectProject(missing, temporary.path), "missing-glyph"), "Ordinary missing character was not diagnosed");

        const auto manager = SkFontMgr::RefDefault();
        const auto face = manager ? manager->matchFamilyStyleCharacter(nullptr, SkFontStyle::Normal(), nullptr, 0, U'A') : nullptr;
        if (face && face->unicharToGlyph(U'A'))
        {
            auto system = configFor("");
            system.pages[0].fonts.clear();
            const auto fallback = inspectProject(system, temporary.path);
            require(fallback.ok && fallback.stats.systemGlyphs == 1 && !fallback.glyphs[0].configured && has(fallback, "system-fallback"),
                "Successful system fallback was misreported as a missing/configured glyph");
        }
        else std::cout << "SKIP: no system ASCII font available for fallback diagnostics\n";
    }

    void writePng(const fs::path& path, int width = 32, int height = 32, bool opaque = false)
    {
        SkBitmap bitmap;
        require(bitmap.tryAllocPixels(SkImageInfo::MakeN32Premul(width, height)), "Cannot allocate PNG fixture");
        bitmap.eraseColor(opaque ? SK_ColorWHITE : SK_ColorTRANSPARENT);
        if (!opaque)
        {
            SkCanvas canvas(bitmap);
            SkPaint paint;
            paint.setColor(SK_ColorWHITE);
            canvas.drawRect(SkRect::MakeXYWH(4, 4, 8, 8), paint);
        }
        SkDynamicMemoryWStream stream;
        require(SkPngEncoder::Encode(&stream, bitmap.pixmap(), {}), "Cannot encode PNG fixture");
        const auto data = stream.detachAsData();
        writeFile(path, std::string((const char*)data->data(), data->size()));
    }
    std::string validFnt()
    {
        return "info face=\"Diagnostic fixture\" size=24 unicode=1\n"
            "common lineHeight=24 base=20 scaleW=32 scaleH=32 pages=1 packed=0\n"
            "page id=0 file=\"atlas space.png\"\n"
            "chars count=1\n"
            "char id=65 x=2 y=2 width=12 height=16 xoffset=0 yoffset=4 xadvance=14 page=0 chnl=15\n";
    }
    std::string replace(std::string text, const std::string& from, const std::string& to)
    {
        const auto position = text.find(from);
        require(position != std::string::npos, "Bad test mutation");
        text.replace(position, from.size(), to);
        return text;
    }
    void checkExport()
    {
        TemporaryDirectory temporary;
        const auto fnt = temporary.path / "font.fnt";
        const auto image = temporary.path / "atlas space.png";
        writePng(image);
        writeFile(fnt, validFnt());
        const auto oldFnt = readFile(fnt), oldPng = readFile(image);
        auto report = inspectExport(fnt);
        require(report.ok && report.pages.size() == 1 && report.glyphs.size() == 1 && report.width == 32 && report.base == 20,
            "Valid text BMFont export was rejected");
        require(report.pages[0].width == 32 && report.pages[0].height == 32 &&
            report.glyphs[0].pixelsChecked && report.glyphs[0].hasInk && !report.glyphs[0].touchesCellEdge,
            "PNG geometry, visible pixels or transparent cell margin incorrect");
        require(readFile(fnt) == oldFnt && readFile(image) == oldPng, "Export inspection modified files");
        require(!inspectExport(fnt, false).glyphs[0].pixelsChecked, "Disabled pixel inspection still claimed pixel results");
        const auto check = [&](const std::string& text, const std::string& code) {
            writeFile(fnt, text);
            const auto result = inspectExport(fnt);
            require(!result.ok && has(result, code), ("Missing export error: " + code).c_str());
        };
        check(replace(validFnt(), "x=2", "x=2147483647"), "glyph-bounds");
        check(replace(validFnt(), "width=12", "width=-1"), "glyph-bounds");
        check(replace(validFnt(), "page=0", "page=9"), "missing-page-reference");
        check(replace(validFnt(), "scaleW=32", "scaleW=31"), "image-dimensions");
        check(replace(validFnt(), "lineHeight=24", "lineHeight=0"), "invalid-metrics");
        check(replace(validFnt(), "base=20", "base=-1"), "invalid-metrics");
        check(replace(validFnt(), "count=1", "count=2"), "glyph-count");
        check(replace(validFnt(), "id=65", "id=65 id=66"), "fnt-syntax");
        check(replace(validFnt(), "id=65", "id=55296"), "char-fields");
        check(replace(validFnt(), "page id=0", "page id=2"), "page-id-gap");
        check(validFnt() + "page id=0 file=\"atlas space.png\"\n", "duplicate-page");
        check(replace(validFnt(), "count=1", "count=2") +
            "char id=65 x=2 y=2 width=12 height=16 xoffset=0 yoffset=4 xadvance=14 page=0\n", "duplicate-character");
        check("BMF\x03\x01", "fnt-format");
        writeFile(fnt, replace(validFnt(), "xadvance=14", "xadvance=-1"));
        report = inspectExport(fnt);
        require(report.ok && has(report, "negative-advance"), "Negative advance did not receive a nonfatal layout warning");
        writeFile(fnt, replace(validFnt(), "base=20", "base=25"));
        require(has(inspectExport(fnt), "baseline-outside-line"), "Baseline outside lineHeight was not diagnosed");
        writeFile(fnt, validFnt());
        writePng(image, 32, 32, true);
        report = inspectExport(fnt);
        require(report.ok && report.glyphs[0].touchesCellEdge && has(report, "cell-edge-ink"),
            "Nontransparent cell edges must be advisory, not an asserted clipping error");
        writeFile(image, "not a PNG");
        require(has(inspectExport(fnt), "page-image"), "Invalid PNG content was accepted");
        writeFile(image, oldPng.substr(0, oldPng.size() / 2));
        require(!inspectExport(fnt).ok, "Truncated PNG was accepted");
        fs::remove(image);
        require(has(inspectExport(fnt), "page-image"), "Missing PNG reference was not reported");
        writePng(image);
        writePng(temporary.path / "second.png", 16, 16);
        std::string multi = replace(validFnt(), "pages=1", "pages=2");
        multi = replace(multi, "chars count=1", "page id=1 file=\"second.png\"\nchars count=2");
        multi += "char id=66 x=2 y=2 width=12 height=12 xoffset=0 yoffset=4 xadvance=14 page=1\n";
        writeFile(fnt, multi);
        report = inspectExport(fnt);
        require(report.ok && report.pages[1].width == 16 && has(report, "cocos-multiple-pages"),
            "Valid differently sized atlas pages were rejected or missing Cocos warning");
    }
}

int main(int argc, char** argv)
{
    try
    {
        require(argc == 2, "Pass the fixture TTF path");
        checkProject(fs::absolute(argv[1]));
        checkExport();
        std::cout << "Read-only project and export diagnostics passed\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

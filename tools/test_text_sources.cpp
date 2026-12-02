// Headless source-loading and real-export regressions; font pixels need not match.
#include "TextSource.h"
#include "FntGen.h"
#include "Utils.h"
#include "EditorIO.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace
{
    namespace fs = std::filesystem;
    using Order = std::vector<std::pair<uint32_t, int>>;

    void require(bool condition, const char* message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    fs::path fromUtf8(const std::string& value)
    {
        return fs::path(std::u8string(reinterpret_cast<const char8_t*>(value.data()), value.size()));
    }

    std::string toUtf8(const fs::path& value)
    {
        const auto bytes = value.u8string();
        return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }

    struct TempDirectory
    {
        fs::path path;
        TempDirectory()
        {
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            for (int n = 0; n < 100; ++n)
            {
                path = fs::temp_directory_path() / ("fnt_text_sources_" + std::to_string(stamp) + "_" + std::to_string(n));
                if (fs::create_directory(path)) return;
            }
            throw std::runtime_error("Cannot create a temporary directory");
        }
        ~TempDirectory()
        {
            std::error_code error;
            fs::remove_all(path, error);
        }
    };

    void writeFile(const fs::path& path, const std::string& text)
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file.write(text.data(), (std::streamsize)text.size());
        file.close();
        require((bool)file, "Cannot write test fixture");
    }

    std::string readFile(const fs::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        require((bool)file, "Cannot read test fixture");
        return std::string(std::istreambuf_iterator<char>(file), {});
    }

    GenerateConfig fileConfig(const std::string& file)
    {
        GenerateConfig config;
        config.pages.resize(1);
        config.pages.front().text_file = file;
        return config;
    }

    void checkLegacyAndRoundTrip()
    {
        const std::string oldJson = R"({"pages":[{"text":"BAAB","chars":[90,65]}]})";
        GenerateConfig old;
        ajson::load_from_buff(old, oldJson.c_str(), oldJson.size());
        require(old.pages.size() == 1 && old.pages[0].text_file.empty(), "Legacy projects activated file mode");
        require(collectCodepoints(old.pages[0]) == std::vector<char32_t>({ U'Z', U'A', U'B' }),
            "Legacy inline character order changed");
        std::vector<TextFileInfo> files;
        std::string error;
        require(resolveTextFiles(old, {}, files, error), "Inline projects require a source file");
        require(files.empty() && old.pages[0].text == "BAAB", "Inline projects were rewritten by the resolver");

        auto original = fileConfig("文字/角色对白.txt");
        original.pages[0].text = "Preserved inline draft";
        original.pages[0].chars = { U'Z', U'A' };
        const auto json = editor_io::toJsonString(original);
        GenerateConfig reopened;
        ajson::load_from_buff(reopened, json.c_str(), json.size());
        require(reopened.pages[0].text_file == original.pages[0].text_file,
            "Saving/reopening dropped or corrupted text_file");
        require(reopened.pages[0].text == original.pages[0].text && reopened.pages[0].chars == original.pages[0].chars,
            "Saving a file source changed inline text or supplementary characters");
    }

    void checkUnicodeSources()
    {
        TempDirectory temp;
        const auto directory = temp.path / fromUtf8("文字来源");
        fs::create_directory(directory);
        const auto source = directory / fromUtf8("角色对白.txt");
        const std::string bytes = std::string("\xef\xbb\xbf") + "B中B😀A中😃𠮷A\r\n😀";
        writeFile(source, bytes);
        auto config = fileConfig("文字来源/角色对白.txt");
        std::vector<TextFileInfo> files;
        std::string error;
        require(resolveTextFiles(config, temp.path, files, error), "Cannot load UTF-8/BOM source with a Unicode path");
        require(files.size() == 1 && files[0].configIndex == 0, "Source diagnostics do not identify the page");
        require(files[0].file == "文字来源/角色对白.txt", "Source diagnostics lost the configured relative path");
        require(fromUtf8(files[0].resolvedPath).lexically_normal() == fs::absolute(source).lexically_normal(),
            "The source path was not resolved from the project directory");
        require(config.pages[0].text == "B中😀A😃𠮷" && files[0].text == config.pages[0].text,
            "File-only input mixed in default inline characters or broke Unicode first-occurrence order");
        require(files[0].characterCount == 10 && files[0].uniqueCount == 6,
            "Source character counts include BOM/newlines or count UTF-8 bytes");
        require(readFile(source) == bytes, "Loading/deduplication rewrote the source file");

        auto absolute = fileConfig(toUtf8(source));
        require(resolveTextFiles(absolute, temp.path / "unrelated", files, error), "Absolute source paths depend on the project directory");
        require(absolute.pages[0].text == "B中😀A😃𠮷", "Absolute source paths changed character order");

        const auto empty = temp.path / "empty.txt";
        for (const std::string& text : { std::string(), std::string("\xef\xbb\xbf"), std::string("\r\n\r\n") })
        {
            writeFile(empty, text);
            auto value = fileConfig("empty.txt");
            require(resolveTextFiles(value, temp.path, files, error), "Empty/newline-only UTF-8 source is not readable");
            require(value.pages[0].text.empty() && files[0].uniqueCount == 0 && files[0].characterCount == 0,
                "An empty file unexpectedly restored default inline text");
        }
        writeFile(empty, " \t \r\n\t");
        auto spaces = fileConfig("empty.txt");
        require(resolveTextFiles(spaces, temp.path, files, error), "Whitespace source is not readable");
        require(spaces.pages[0].text == " \t" && files[0].characterCount == 4 && files[0].uniqueCount == 2,
            "Deduplication removed spaces/tabs or retained CR/LF");
    }

    void checkSourceErrors()
    {
        TempDirectory temp;
        std::vector<TextFileInfo> files;
        std::string error;
        auto expectFailure = [&](const std::string& name) {
            auto config = fileConfig(name);
            config.pages[0].text = "Do not fall back to this text";
            require(!resolveTextFiles(config, temp.path, files, error), "Unreadable/unsupported source was silently accepted");
            require(!error.empty() && error.find(name) != std::string::npos, "Source error omits the failing path");
            require(!files.empty() && !files.back().error.empty(), "Source diagnostics omit the failing page");
        };
        expectFailure("missing.txt");
        fs::create_directory(temp.path / "directory.txt");
        expectFailure("directory.txt");
        const std::vector<std::string> invalid = {
            std::string("\xff\xfe\x41\x00", 4), // UTF-16 LE
            std::string("\xfe\xff\x00\x41", 4), // UTF-16 BE
            std::string("A\0B", 3),
            std::string("\xc0\xaf", 2),         // Overlong UTF-8
            std::string("\xe4\xb8", 2),         // Truncated sequence
            std::string("\x80", 1),             // Isolated continuation
            std::string("\xed\xa0\x80", 3),    // UTF-16 surrogate
            std::string("\xf4\x90\x80\x80", 4), // Above U+10FFFF
            std::string("\xe4\x41\x80", 3),    // Invalid continuation
        };
        for (const auto& bytes : invalid)
        {
            writeFile(temp.path / "invalid.txt", bytes);
            expectFailure("invalid.txt");
        }
    }

    Order generatedOrder(const FntGen& generator)
    {
        Order result;
        for (const auto& page : generator.getFntInfo().pages)
            for (const auto& glyph : page.glyphs)
                result.emplace_back((uint32_t)glyph.codepoint, glyph.page);
        return result;
    }

    Order writtenOrder(const fs::path& path)
    {
        std::istringstream file(readFile(path));
        std::string line;
        Order result;
        while (std::getline(file, line))
        {
            if (line.rfind("char id=", 0) != 0) continue;
            std::istringstream fields(line);
            std::string field;
            uint32_t cp = 0;
            int page = -1;
            while (fields >> field)
            {
                if (field.rfind("id=", 0) == 0) cp = (uint32_t)std::stoul(field.substr(3));
                if (field.rfind("page=", 0) == 0) page = std::stoi(field.substr(5));
            }
            result.emplace_back(cp, page);
        }
        return result;
    }

    void checkRealExports(const std::string& font)
    {
        TempDirectory temp;
        const auto project = temp.path / "project";
        fs::create_directory(project);
        const auto first = project / "first.txt";
        const auto second = project / "second.txt";
        writeFile(first, "BABA");
        writeFile(second, "YBZY");
        auto config = fileConfig("first.txt");
        config.pages.push_back(PageConfig());
        config.pages[1].text_file = "second.txt";
        config.pages[0].chars = { U'Z', U'A', U'Z' };
        for (auto& page : config.pages) page.fonts = { font };
        config.output_file = (temp.path / "order.fnt").string();
        config.use_gpu = false;
        config.text_style.font_size = 20;
        config.text_style.color = "#FFFFFFFF";
        config.text_style.background_color = "#00000000";
        const auto original = editor_io::toJsonString(config);
        const Order initial = { { U'Z', 0 }, { U'A', 0 }, { U'B', 0 }, { U'Y', 1 } };
        FntGen generator;
        require(generator.run(config, project), "Real export from relative text files failed");
        require(generatedOrder(generator) == initial && writtenOrder(config.output_file) == initial,
            "File/char or cross-page deduplication changed actual FNT order");
        require(editor_io::toJsonString(config) == original, "Generation replaced the caller's inline text with file content");
        require(generator.getTextFiles().size() == 2, "Generation did not expose all loaded text files");

        generator.setEditorMode(true);
        for (int page : { 1, 0, 1 })
        {
            generator.setEditorShowPageIndex(page);
            require(generator.run(config, project), "File-backed page preview failed");
            require(generatedOrder(generator) == initial, "File-backed preview and export use different character sets/order");
            require(generator.getPageRenderOpenglData().width > 0, "Preview did not render the selected file-backed page");
        }
        generator.setEditorMode(false);
        const auto modifiedTime = fs::last_write_time(first);
        writeFile(first, "CACA"); // Same byte count and deliberately unchanged timestamp.
        fs::last_write_time(first, modifiedTime);
        const Order changed = { { U'Z', 0 }, { U'A', 0 }, { U'C', 0 }, { U'Y', 1 }, { U'B', 1 } };
        require(generator.run(config, project), "Export after a source edit failed");
        require(generatedOrder(generator) == changed && writtenOrder(config.output_file) == changed,
            "Matching cache ignored source content changes with the same size/mtime");
        require(generator.getTextFiles()[0].text == "CA", "Source preview metadata is stale after reloading");

        GenerateConfig reopened;
        ajson::load_from_buff(reopened, original.c_str(), original.size());
        FntGen fresh;
        require(fresh.run(reopened, project) && generatedOrder(fresh) == changed,
            "Saving/reopening text_file changed the latest source characters");
        std::vector<fs::path> outputs = { temp.path / "order.fnt", temp.path / "order0.png", temp.path / "order1.png" };
        std::vector<std::string> before;
        for (const auto& path : outputs) before.push_back(readFile(path));
        fs::remove(second);
        require(!generator.run(config, project), "Deleting a source silently used cached/inline text");
        require(!generator.getLastError().empty(), "Failed file-backed export has no diagnostic");
        for (size_t n = 0; n < outputs.size(); ++n)
            require(readFile(outputs[n]) == before[n], "A failed source read overwrote an existing export");
        config.output_file = (temp.path / "failed.fnt").string();
        require(!generator.run(config, project), "Missing second-page source was ignored");
        require(!fs::exists(temp.path / "failed.fnt") && !fs::exists(temp.path / "failed0.png")
            && !fs::exists(temp.path / "failed1.png"), "Source validation failure left partial output files");
        writeFile(second, "YBZY");
        require(generator.run(config, project) && generatedOrder(generator) == changed,
            "Generator did not recover after the missing source was restored");
        writeFile(first, "");
        config.pages.resize(1);
        config.pages[0].chars.clear();
        require(!generator.run(config, project), "An empty file fell back to the page's default inline text");
    }
}

int main(int argc, char** argv)
{
    try
    {
        require(argc == 2, "Usage: fnt_text_source_tests path/to/montserrat_bold.ttf");
        checkLegacyAndRoundTrip();
        checkUnicodeSources();
        checkSourceErrors();
        checkRealExports(argv[1]);
        std::cout << "PASS: text_file compatibility, Unicode/BOM paths, stable deduplication, source errors, cache reload, previews and real exports\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}

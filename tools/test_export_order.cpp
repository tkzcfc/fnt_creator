// Check logical export order, deliberately allowing rasterization and metric differences.
#include "FntGen.h"
#include "Utils.h"
#include "EditorIO.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace
{
    namespace fs = std::filesystem;
    using Order = std::vector<std::pair<uint32_t, int>>;
    const std::vector<std::vector<char32_t>> expectedPages = {
        { U'Z', U'2', U'A', U'B', U'9', U' ' },
        { U'Y', U'x', U'0' },
    };
    const std::vector<int> expectedConfigIndices = { 1, 3 };

    void require(bool condition, const char* message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    struct TempDirectory
    {
        fs::path path;
        TempDirectory()
        {
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            for (int n = 0; n < 100; ++n)
            {
                path = fs::temp_directory_path() / ("fnt_export_order_" + std::to_string(stamp) + "_" + std::to_string(n));
                if (fs::create_directory(path)) return;
            }
            throw std::runtime_error("Cannot create temporary export directory");
        }
        ~TempDirectory()
        {
            std::error_code ec;
            fs::remove_all(path, ec);
        }
    };

    void checkCollection()
    {
        PageConfig page;
        page.chars = { U'Z', U'\U0001F600', U'A', U'Z' };
        page.text = "B中A😀😃B𠮷\r\n中";
        const std::vector<char32_t> expected = {
            U'Z', U'\U0001F600', U'A', U'B', U'中', U'\U0001F603', U'\U00020BB7', U'\r', U'\n'
        };
        require(collectCodepoints(page) == expected, "chars/text first-occurrence order or Unicode deduplication changed");
        const std::string json = editor_io::toJsonString(page);
        PageConfig reopened;
        ajson::load_from_buff(reopened, json.c_str(), json.size());
        require(collectCodepoints(reopened) == expected, "JSON round trip changed Unicode character order");
        page.chars.clear();
        page.text.clear();
        require(collectCodepoints(page).empty(), "Empty input produced characters");
    }

    void checkConfigSerialization()
    {
        GenerateConfig original;
        original.schema_version = CURRENT_CONFIG_SCHEMA_VERSION;
        original.use_gpu = false;
        original.is_draw_debug = true;
        original.is_debug_draw_glyph_all_area = false;
        original.is_debug_draw_glyph_outline_thickness_area = true;
        original.is_debug_draw_glyph_raw_area = true;
        original.is_debug_draw_glyph_real_area = false;
        original.color_debug_draw_glyph_all_area = "#12345678";
        original.color_debug_draw_glyph_outline_thickness_area = "#23456789";
        original.color_debug_draw_glyph_raw_area = "#3456789A";
        original.color_debug_draw_glyph_real_area = "#456789AB";

        const std::string json = editor_io::toJsonString(original);
        GenerateConfig reopened;
        ajson::load_from_buff(reopened, json.c_str(), json.size());
        require(reopened.schema_version == CURRENT_CONFIG_SCHEMA_VERSION, "JSON round trip changed schema_version");
        require(!reopened.use_gpu, "JSON round trip dropped use_gpu");
        require(reopened.is_draw_debug && !reopened.is_debug_draw_glyph_all_area &&
                reopened.is_debug_draw_glyph_outline_thickness_area && reopened.is_debug_draw_glyph_raw_area &&
                !reopened.is_debug_draw_glyph_real_area,
                "JSON round trip dropped debug drawing options");
        require(reopened.color_debug_draw_glyph_all_area == original.color_debug_draw_glyph_all_area &&
                reopened.color_debug_draw_glyph_outline_thickness_area == original.color_debug_draw_glyph_outline_thickness_area &&
                reopened.color_debug_draw_glyph_raw_area == original.color_debug_draw_glyph_raw_area &&
                reopened.color_debug_draw_glyph_real_area == original.color_debug_draw_glyph_real_area,
                "JSON round trip dropped debug drawing colors");
    }

    GenerateConfig makeConfig(const std::string& font, const fs::path& output)
    {
        GenerateConfig config;
        config.use_gpu = false;
        config.output_file = output.string();
        config.max_width = 128;
        config.text_style.font_size = 20;
        config.text_style.color = "#FFFFFFFF";
        config.text_style.background_color = "#00000000";
        config.pages.resize(4);
        for (auto& page : config.pages)
        {
            page.text.clear();
            page.fonts = { font };
        }
        config.pages[0].text = "\r\n";
        config.pages[1].chars = { U'Z', U'2', U'A', U'Z' };
        config.pages[1].text = "BA9Z \r\nB";
        config.pages[2].text = "A2 "; // Entirely removed by cross-page deduplication.
        config.pages[3].chars = { U'Y', U'B', U'x' };
        config.pages[3].text = "Z0Yx0";
        return config;
    }

    Order expectedOrder()
    {
        Order order;
        for (size_t p = 0; p < expectedPages.size(); ++p)
            for (char32_t cp : expectedPages[p])
                order.emplace_back((uint32_t)cp, (int)p);
        return order;
    }

    void checkGenerated(const FntGen& generator, int previewConfigIndex = -1)
    {
        const auto& pages = generator.getFntInfo().pages;
        require(pages.size() == expectedPages.size(), "Empty or duplicate pages changed page order");
        Order actual;
        for (size_t p = 0; p < pages.size(); ++p)
        {
            const auto& page = pages[p];
            require(page.configIndex == expectedConfigIndices[p], "Source page order changed");
            std::pair<int, int> previous = { -1, -1 };
            for (const auto& glyph : page.glyphs)
            {
                actual.emplace_back((uint32_t)glyph.codepoint, glyph.page);
                if (previewConfigIndex < 0 || page.configIndex == previewConfigIndex)
                {
                    const auto position = std::make_pair(glyph.y, glyph.x);
                    require(position > previous, "Atlas cells are not in left-to-right, top-to-bottom order");
                    previous = position;
                }
            }
        }
        require(actual == expectedOrder(), "Generated glyphs changed character or page order");
    }

    void checkWritten(const fs::path& output)
    {
        std::ifstream file(output, std::ios::binary);
        require((bool)file, "No FNT file was exported");
        Order actual;
        std::string line;
        size_t declaredCount = 0;
        while (std::getline(file, line))
        {
            if (line.rfind("chars count=", 0) == 0)
                declaredCount = std::stoul(line.substr(12));
            if (line.rfind("char id=", 0) != 0) continue;
            uint32_t cp = 0;
            int page = -1;
            std::istringstream fields(line);
            std::string field;
            while (fields >> field)
            {
                if (field.rfind("id=", 0) == 0) cp = (uint32_t)std::stoul(field.substr(3));
                if (field.rfind("page=", 0) == 0) page = std::stoi(field.substr(5));
            }
            actual.emplace_back(cp, page);
        }
        require(actual == expectedOrder(), "Written FNT records changed character or page order");
        require(declaredCount == actual.size(), "FNT character count does not match records");
        for (int p = 0; p < 2; ++p)
        {
            const auto image = output.parent_path() / (output.stem().string() + std::to_string(p) + ".png");
            require(fs::is_regular_file(image) && fs::file_size(image) > 0, "A PNG page was not exported");
        }
    }

    void checkExports(const std::string& font)
    {
        TempDirectory temp;
        const auto output = temp.path / "order.fnt";
        GenerateConfig config = makeConfig(font, output);
        FntGen generator;
        auto exportAndCheck = [&] {
            require(generator.run(config), "Real font export failed");
            checkGenerated(generator);
            checkWritten(output);
        };
        exportAndCheck();
        exportAndCheck(); // Reuse the matching cache.
        config.text_style.outline_thickness = 2;
        exportAndCheck(); // Recompute bounds without rematching.
        config.text_style.font_size = 28;
        config.pages[3].fixed_width_alignment = true;
        exportAndCheck(); // Invalidate matching cache; use different glyph sizes.

        generator.setEditorMode(true);
        for (int page : { 3, 1, 3 })
        {
            generator.setEditorShowPageIndex(page);
            require(generator.run(config), "Page preview failed");
            checkGenerated(generator, page);
        }
        generator.setEditorMode(false);
        exportAndCheck(); // Export all pages after previewing only one.

        const auto project = temp.path / "project.json";
        {
            std::ofstream saved(project, std::ios::binary);
            saved << editor_io::toJsonString(config);
            saved.close();
            require((bool)saved, "Saving test project failed");
        }
        GenerateConfig reopened;
        ajson::load_from_file(reopened, project.string().c_str());
        FntGen fresh;
        require(fresh.run(reopened), "Export after saving and reopening failed");
        checkGenerated(fresh);
        checkWritten(output);
    }
}

int main(int argc, char** argv)
{
    try
    {
        require(argc == 2, "Usage: fnt_export_order_tests path/to/montserrat_bold.ttf");
        checkCollection();
        checkConfigSerialization();
        checkExports(argv[1]);
        std::cout << "PASS: stable Unicode collection, repeated exports, cache changes, previews, JSON save/reopen and FNT order\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}

// Headless regressions for Unicode, font-source expansion and shared resolution.
#include "FontTools.h"
#include "FontResolver.h"
#include "FntGen.h"
#include "Utils.h"
#include "EditorIO.h"

#include <include/core/SkString.h>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace
{
    namespace fs = std::filesystem;

    void require(bool value, const char* description)
    {
        if (!value) throw std::runtime_error(description);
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
            for (int i = 0; i < 100; ++i)
            {
                path = fs::temp_directory_path() / ("fnt_font_tools_" + std::to_string(stamp) + '_' + std::to_string(i));
                if (fs::create_directory(path)) return;
            }
            throw std::runtime_error("Cannot create temporary font directory");
        }
        ~TemporaryDirectory()
        {
            std::error_code error;
            fs::remove_all(path, error);
        }
    };

    std::string readBytes(const fs::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        require((bool)file, "Cannot read exported fixture");
        return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
    }


    void checkUnicode()
    {
        uint32_t cp = 42;
        for (const std::string input : { "U+1F60A", "u+1f60a", "0x1f60a", "1F60A", "  0X1F60A\t" })
        {
            require(font_tools::parseUnicode(input, cp) && cp == 0x1F60A, "Emoji Unicode input failed");
            require(font_tools::encodeUtf8(cp) == "😊", "Emoji UTF-8 encoding failed");
        }
        require(font_tools::unicodeLabel(0x41) == "U+0041", "ASCII Unicode label incorrect");
        require(font_tools::unicodeLabel(0x1F60A) == "U+1F60A", "Non-BMP Unicode label incorrect");
        for (const std::string input : { "", " ", "U+", "0x", "D800", "DFFF", "110000", "FFFFFFFF", "-1", "+41", "41foo", "U+0041 U+0042", "0x0x41" })
        {
            cp = 42;
            require(!font_tools::parseUnicode(input, cp), "Invalid Unicode input accepted");
            require(cp == 42, "Failed Unicode parse modified result");
        }
        for (uint32_t expected : { 0u, 0x7Fu, 0x80u, 0x7FFu, 0x800u, 0xD7FFu, 0xE000u, 0xFFFFu, 0x10000u, 0x10FFFFu })
        {
            require(font_tools::singleCodepoint(font_tools::encodeUtf8(expected), cp) && cp == expected,
                "Unicode scalar round trip failed");
            require(font_tools::parseUnicode(font_tools::unicodeLabel(expected), cp) && cp == expected,
                "Unicode label round trip failed");
        }
        for (const auto& invalid : std::vector<std::string>{ "", "Hello", "😊A", "\xC0\xAF", "\xE2\x82", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\x80" })
            require(!font_tools::singleCodepoint(invalid, cp), "Malformed or multiple-character UTF-8 accepted");
        require(font_tools::encodeUtf8(0xD800).empty() && font_tools::encodeUtf8(0x110000).empty(),
            "Invalid scalar encoded to UTF-8");
    }

    GenerateConfig configFor(const std::string& font)
    {
        GenerateConfig config;
        config.use_gpu = false;
        config.pages.resize(1);
        config.pages[0].text = "AB";
        config.pages[0].fonts = { font };
        config.text_style.font_size = 36;
        config.text_style.color = "#FFFFFFFF";
        return config;
    }

    CharacterMapping mapping(const std::string& character, const std::string& text,
        std::vector<std::string> fonts = {})
    {
        CharacterMapping value;
        value.character = character;
        value.text = text;
        value.fonts = std::move(fonts);
        return value;
    }

    size_t visiblePixels(const SkBitmap& bitmap)
    {
        size_t result = 0;
        for (int y = 0; y < bitmap.height(); ++y)
            for (int x = 0; x < bitmap.width(); ++x)
                if (SkColorGetA(bitmap.getColor(x, y)) != 0) ++result;
        return result;
    }

    void checkSourcesAndCoverage(const fs::path& fixture)
    {
        TemporaryDirectory directory;
        fs::create_directories(directory.path / "fonts" / "nested");
        fs::copy_file(fixture, directory.path / "fonts" / "a.ttf");
        fs::copy_file(fixture, directory.path / "fonts" / "nested" / "b.ttf");
        std::ofstream(directory.path / "fonts" / "ignore.txt") << "not a font";
        font_resolver::Resolver resolver(directory.path);
        const auto expanded = resolver.configuredFonts({ "fonts/" });
        require(!expanded.empty(), "Directory font source did not expand");
        require(expanded.front().typeface && expanded.front().configured, "Expanded font lost configuration origin");
        require(expanded.front().source.find("a.ttf") != std::string::npos, "Directory expansion is not deterministically sorted");
        require(resolver.errors().empty(), "Non-font files were treated as font errors");
        font_resolver::Resolver globResolver(directory.path);
        const auto glob = globResolver.configuredFonts({ "fonts/*.ttf" });
        require(!glob.empty(), "Glob font source did not expand");
        for (const auto& font : glob)
            require(font.source.find("nested") == std::string::npos, "Single-star font glob was unexpectedly recursive");

        auto config = configFor("fonts/");
        font_tools::Options options;
        std::vector<std::string> errors;
        const auto matches = font_tools::findFonts(config, 0, directory.path, U'A', options, &errors);
        require(!matches.empty() && matches.front().configured, "Configured font was not first in font search");
        require(errors.empty(), "Valid directory fonts emitted search errors");
        bool sawSystem = false;
        for (const auto& match : matches)
        {
            require(match.typeface && match.typeface->unicharToGlyph(U'A') != 0,
                "Font search returned a face without requested glyph");
            if (!match.configured) sawSystem = true;
            else require(!sawSystem, "Configured font appeared below system-font divider");
        }
        // A system family copied by either tool can be pasted back into fonts.
        for (const auto& match : matches)
        {
            if (match.configured) continue;
            require(!match.familyName.empty(), "System match has no reusable family name");
            font_resolver::Resolver copied;
            const auto loaded = copied.configuredFonts({ match.familyName });
            require(!loaded.empty(), "Copied system font family cannot be loaded from config");
            break;
        }
        // The system section promises all installed supporting faces. A family
        // configured above the divider must therefore still appear below it.
        bool checkedSeparateGroups = false;
        for (const auto& match : matches)
        {
            if (match.configured) continue;
            auto systemConfigured = configFor(match.familyName);
            const auto grouped = font_tools::findFonts(systemConfigured, 0, directory.path, U'A', options);
            const auto identity = [](const font_tools::FontMatch& value) {
                SkString name;
                if (!value.typeface->getPostScriptName(&name) || name.isEmpty())
                    value.typeface->getFamilyName(&name);
                const auto style = value.typeface->fontStyle();
                return std::string(name.c_str()) + ':' + std::to_string(style.weight()) + ':' +
                    std::to_string(style.width()) + ':' + std::to_string((int)style.slant());
            };
            std::set<std::string> configuredFaces;
            std::set<std::string> systemFaces;
            bool reachedSystem = false;
            for (const auto& value : grouped)
            {
                const auto key = identity(value);
                if (value.configured)
                {
                    require(!reachedSystem, "Configured font appeared after system section");
                    require(configuredFaces.insert(key).second, "Configured section contains duplicate faces");
                }
                else
                {
                    reachedSystem = true;
                    require(systemFaces.insert(key).second, "System section contains duplicate faces");
                }
            }
            if (configuredFaces.empty()) continue; // Family's nearest style may lack this scalar.
            bool sharedFace = false;
            for (const auto& key : configuredFaces)
                sharedFace |= systemFaces.count(key) != 0;
            require(sharedFace, "Configuring a system face removed it from the complete system section");
            checkedSeparateGroups = true;
            break;
        }
        if (sawSystem) require(checkedSeparateGroups, "Could not verify independently complete font sections");

        const auto preview = font_tools::renderFont(matches.front(), "A", options);
        require(!preview.bitmap.empty() && visiblePixels(preview.bitmap) > 0, "Font search sample has no pixels");
        require(preview.bitmap.colorType() == kRGBA_8888_SkColorType &&
            preview.bitmap.alphaType() == kUnpremul_SkAlphaType &&
            preview.bitmap.rowBytes() == (size_t)preview.bitmap.width() * 4,
            "Preview bitmap is not tightly packed straight-alpha RGBA");
        options.underline = true;
        options.strikeThrough = true;
        const auto decorated = font_tools::renderFont(matches.front(), "A", options);
        require(visiblePixels(decorated.bitmap) > visiblePixels(preview.bitmap), "Preview decorations were not drawn");
        options.bold = true;
        options.italic = true;
        require(visiblePixels(font_tools::renderFont(matches.front(), "A", options).bitmap) > 0,
            "Bold italic preview failed");
        require(font_tools::findFonts(config, -1, directory.path, U'A', options).empty(), "Invalid page was accepted");
        require(font_tools::findFonts(config, 0, directory.path, 0x110000, options).empty(), "Invalid scalar was searched");
    }

    void checkMappingAndExport(const fs::path& fixture)
    {
        TemporaryDirectory directory;
        fs::copy_file(fixture, directory.path / "mapped.ttf");
        auto config = configFor("mapped.ttf");
        config.pages[0].character_mappings = { mapping("A", "Hello", { "mapped.ttf" }) };
        font_tools::Options options;
        const auto analysis = font_tools::analyzeText(config, 0, directory.path, "AA\nB", options);
        require(analysis.error.empty(), "Valid text analysis reported an error");
        require(analysis.glyphs.size() == 11, "Repeated/multichar mapped input lost analysis rows");
        const std::string expected = "HelloHelloB";
        for (size_t i = 0; i < expected.size(); ++i)
        {
            const auto& use = analysis.glyphs[i];
            require(use.codepoint == (uint32_t)(i < 10 ? U'A' : U'B'), "Analysis lost original source character");
            require(use.text == expected.substr(i, 1), "Analysis did not render mapping text");
            require(!use.missing && !use.fontName.empty(), "Mapped font could not be resolved");
            require(use.mapped == (i < 10), "Mapping flag incorrect");
        }
        require(!analysis.bitmap.empty() && analysis.bitmap.height() > options.fontSize * 2,
            "Multiline text preview lost line breaks");

        // Use another available system font as the page default when possible,
        // proving the per-character configured file overrides it.
        auto manager = SkFontMgr::RefDefault();
        if (manager && manager->countFamilies() > 0)
        {
            SkString family;
            manager->getFamilyName(0, &family);
            config.pages[0].fonts = { family.c_str() };
        }
        font_resolver::Resolver resolver(directory.path);
        GlyphInfo resolved;
        require(resolver.resolveGlyph(config.pages[0], U'A', options.fontSize, resolved), "Mapping resolution failed");
        require(resolved.runs.size() == 5, "Mapping did not create five render runs");
        for (const auto& run : resolved.runs)
            require(run.configured && run.source.find("mapped.ttf") != std::string::npos,
                "Mapping-specific font was not used before page/system fonts");
        GlyphInfo spaced;
        require(resolver.resolveGlyph(config.pages[0], U'A', options.fontSize, spaced, 2),
            "Spaced mapping resolution failed");
        require(std::abs((spaced.advance - resolved.advance) - 8.0f) < 0.01f &&
            std::abs((spaced.runs[4].x - resolved.runs[4].x) - 8.0f) < 0.01f,
            "Mapped-character spacing did not update run positions and total advance");
        config.output_file = pathString(directory.path / "mapped.fnt");
        FntGen generator;
        require(generator.run(config, directory.path), "Mapped atlas export failed");
        const auto& pages = generator.getFntInfo().pages;
        require(pages.size() == 1 && pages[0].glyphs.size() == 2, "Mapping altered exported source character count");
        const auto& exported = pages[0].glyphs[0];
        require(exported.codepoint == U'A' && exported.runs.size() == resolved.runs.size(),
            "Mapped export lost source id or render runs");
        for (size_t i = 0; i < resolved.runs.size(); ++i)
            require(exported.runs[i].codepoint == resolved.runs[i].codepoint &&
                exported.runs[i].name == resolved.runs[i].name && exported.runs[i].source == resolved.runs[i].source,
                "Analysis/export font resolution diverged");

        auto phraseConfig = config;
        phraseConfig.mapping_effect_scope = "whole_phrase";
        phraseConfig.mapping_text_spacing = 2;
        phraseConfig.output_file = pathString(directory.path / "phrase.fnt");
        FntGen phraseGenerator;
        require(phraseGenerator.run(phraseConfig, directory.path), "Whole-phrase mapping export failed");
        const auto& phraseGlyphs = phraseGenerator.getFntInfo().pages[0].glyphs;
        require(phraseGlyphs.size() == 2 && phraseGlyphs[0].codepoint == U'A' &&
            phraseGlyphs[0].phrasePathValid && phraseGlyphs[1].codepoint == U'B' &&
            !phraseGlyphs[1].phrasePathValid,
            "Whole-phrase effects grouped ordinary single-character glyphs or missed mapped text");
        require(std::abs((phraseGlyphs[0].advance - exported.advance) - 8.0f) < 0.01f,
            "Mapped spacing was not applied to the exported glyph advance");

        const auto aAnalysis = font_tools::analyzeText(config, 0, directory.path, "A", options);
        require(aAnalysis.glyphs.size() == exported.runs.size(), "Analysis/export run count diverged");
        for (size_t i = 0; i < exported.runs.size(); ++i)
            require(aAnalysis.glyphs[i].fontName == exported.runs[i].name &&
                aAnalysis.glyphs[i].source == exported.runs[i].source,
                "Text analysis font identity differs from actual exported glyph");

        // The same source code point must invalidate FntGen's match cache when
        // the replacement text changes.
        const float firstAdvance = exported.advance;
        config.pages[0].character_mappings[0].text = "Hi";
        require(generator.run(config, directory.path), "Changed mapped atlas export failed");
        const auto& changed = generator.getFntInfo().pages[0].glyphs[0];
        require(changed.runs.size() == 2 && changed.advance != firstAdvance, "Mapping edit reused a stale font-match cache");

        config.pages[0].character_mappings[0].fonts = { "missing-font-file.ttf" };
        config.pages[0].fonts = { "mapped.ttf" };
        font_resolver::Resolver fallback(directory.path);
        require(fallback.resolveGlyph(config.pages[0], U'A', options.fontSize, resolved), "Missing mapping font prevented page fallback");
        for (const auto& run : resolved.runs)
            require(run.source.find("mapped.ttf") != std::string::npos, "Page font was not used after missing mapping font");

        config.pages[0].character_mappings[0].fonts = { "mapped.ttf" };
        config.pages[0].character_mappings[0].text.clear();
        font_resolver::Resolver fontOnly(directory.path);
        require(fontOnly.resolveGlyph(config.pages[0], U'A', options.fontSize, resolved), "Font-only mapping failed");
        require(resolved.runs.size() == 1 && resolved.runs[0].codepoint == U'A',
            "Empty replacement did not preserve original character");

        auto cwdConfig = configFor(pathString(fs::relative(fixture, fs::current_path())));
        font_resolver::Resolver cwdFallback(directory.path);
        require(cwdFallback.resolveGlyph(cwdConfig.pages[0], U'A', options.fontSize, resolved),
            "Legacy CWD-relative font path stopped resolving");
        require(!resolved.runs.empty() && resolved.runs[0].configured,
            "Legacy font path silently fell back to a system font");

        config.pages[0].character_mappings[0].text = font_tools::encodeUtf8(0x10FFFF);
        const auto missing = font_tools::analyzeText(config, 0, directory.path, "A", options);
        require(missing.glyphs.size() == 1 && missing.glyphs[0].missing,
            "Missing mapped glyph was silently removed from analysis");
        require(visiblePixels(missing.bitmap) > 0, "Missing glyph has no visible placeholder");
        require(!generator.run(config, directory.path), "Mapped missing glyph silently exported a partial replacement");
        const auto invalid = font_tools::analyzeText(config, 0, directory.path, "\xC0\xAF", options);
        require(!invalid.error.empty(), "Malformed UTF-8 analysis did not report an error");

        config.pages[0].character_mappings = { mapping("AB", "x") };
        require(!font_tools::analyzeText(config, 0, directory.path, "A", options).error.empty(),
            "Invalid mapping source was accepted by analyzer");
    }
    void checkMappingSerialization()
    {
        auto original = configFor("fonts/");
        original.pages[0].character_mappings = {
            mapping("A", "😊", { "Noto Color Emoji", "fonts/*.ttf" }),
            mapping("😊", "Hello", { "font-with-quotes-\".ttf", "路径/" }),
            mapping("B", "", { "fonts/" })
        };
        const auto json = editor_io::toJsonString(original);
        GenerateConfig reopened;
        ajson::load_from_buff(reopened, json.c_str(), json.size());
        require(reopened.pages.size() == 1, "Mapping serialization lost page");
        const auto& rows = reopened.pages[0].character_mappings;
        require(rows.size() == original.pages[0].character_mappings.size(), "Mapping serialization lost rows");
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const auto& expected = original.pages[0].character_mappings[i];
            require(rows[i].character == expected.character && rows[i].text == expected.text && rows[i].fonts == expected.fonts,
                "Mapping serialization corrupted Unicode, replacement text or fallback ordering");
        }
        GenerateConfig defaults;
        const std::string defaultJson = R"({"pages":[{"text":"A","fonts":[]}]})";
        ajson::load_from_buff(defaults, defaultJson.c_str(), defaultJson.size());
        require(defaults.pages.size() == 1 && defaults.pages[0].character_mappings.empty() &&
            defaults.mapping_effect_scope == "per_character" && defaults.mapping_text_spacing == 0,
            "Mapping behavior defaults were not applied");
    }

    void checkInvalidMappingsPreserveOutput(const fs::path& fixture)
    {
        TemporaryDirectory directory;
        fs::copy_file(fixture, directory.path / "mapped.ttf");
        auto baseline = configFor("mapped.ttf");
        baseline.output_file = pathString(directory.path / "preserved.fnt");
        baseline.pages[0].character_mappings = { mapping("A", "Hello", { "mapped.ttf" }) };
        FntGen generator;
        require(generator.run(baseline, directory.path), "Cannot establish valid output before invalid-mapping checks");
        const auto oldFnt = readBytes(directory.path / "preserved.fnt");
        const auto oldPng = readBytes(directory.path / "preserved.png");
        require(!oldFnt.empty() && !oldPng.empty(), "Baseline export did not produce both output files");
        const std::vector<std::vector<CharacterMapping>> invalidCases = {
            { mapping("", "Hello") },
            { mapping("AB", "Hello") },
            { mapping("A", "Hello"), mapping("A", "Different") },
            { mapping("\n", "Hello") },
            { mapping("A", "Hello\nworld") },
            { mapping("A", "Hello\rworld") },
            { mapping(std::string(1, '\0'), "Hello") },
            { mapping("A", std::string("Hello\0world", 11)) },
            { mapping("\xED\xA0\x80", "Hello") },
            { mapping("A", "\xC0\xAF") },
            { mapping("A", "Hello", { std::string("font\0.ttf", 9) }) }
        };
        for (const auto& rows : invalidCases)
        {
            auto invalid = baseline;
            invalid.pages[0].character_mappings = rows;
            require(!generator.run(invalid, directory.path), "Invalid mapping was accepted by actual exporter");
            require(!generator.getLastError().empty(), "Invalid mapping export did not report a diagnostic");
            require(readBytes(directory.path / "preserved.fnt") == oldFnt,
                "Invalid mapping overwrote an existing FNT output");
            require(readBytes(directory.path / "preserved.png") == oldPng,
                "Invalid mapping overwrote an existing atlas PNG");
            require(!font_tools::analyzeText(invalid, 0, directory.path, "A", {}).error.empty(),
                "Analyzer accepted a mapping rejected by the exporter");
        }
    }

    void checkNonBmpAndMixedFallback(const fs::path& fixture)
    {
        TemporaryDirectory directory;
        fs::copy_file(fixture, directory.path / "mapped.ttf");
        auto config = configFor("mapped.ttf");
        config.pages[0].text = "A";
        config.output_file = pathString(directory.path / "emoji.fnt");
        font_tools::Options options;
        font_resolver::Resolver configured(directory.path);
        const auto local = configured.configuredFonts({ "mapped.ttf" });
        require(!local.empty(), "Cannot load fixture for mixed fallback checks");
        const auto manager = SkFontMgr::RefDefault();
        const auto systemFace = [&](char32_t cp) -> sk_sp<SkTypeface> {
            if (!manager) return nullptr;
            auto face = manager->matchFamilyStyleCharacter(nullptr, SkFontStyle::Normal(), nullptr, 0, cp);
            return face && face->unicharToGlyph(cp) != 0 ? face : nullptr;
        };
        const auto emojiFace = systemFace(U'😊');
        if (!emojiFace)
        {
            std::cout << "SKIP: no system font covers 😊; install an Emoji font to verify non-BMP mapping pixels\n";
        }
        else
        {
            config.pages[0].character_mappings = { mapping("A", "😊", { "mapped.ttf" }) };
            font_resolver::Resolver resolver(directory.path);
            GlyphInfo glyph;
            require(resolver.resolveGlyph(config.pages[0], U'A', options.fontSize, glyph), "Non-BMP mapped glyph resolution failed");
            require(glyph.codepoint == U'A' && glyph.runs.size() == 1 && glyph.runs[0].codepoint == U'😊',
                "Non-BMP replacement lost source id or was split into UTF-16 surrogate halves");
            require(glyph.runs[0].font.getTypeface() && glyph.runs[0].font.unicharToGlyph(U'😊') != 0,
                "Non-BMP replacement resolved to an empty glyph");
            const auto analysis = font_tools::analyzeText(config, 0, directory.path, "A", options);
            require(analysis.error.empty() && analysis.glyphs.size() == 1 && !analysis.glyphs[0].missing &&
                analysis.glyphs[0].codepoint == U'A' && analysis.glyphs[0].text == "😊",
                "Non-BMP analysis did not preserve source and rendered characters");
            require(visiblePixels(analysis.bitmap) > 0 && analysis.bitmap.colorType() == kRGBA_8888_SkColorType &&
                analysis.bitmap.alphaType() == kUnpremul_SkAlphaType,
                "Non-BMP mapping did not render visible RGBA pixels");
            FntGen generator;
            require(generator.run(config, directory.path), "Non-BMP mapped atlas export failed");
            const auto& actual = generator.getFntInfo().pages[0].glyphs[0];
            require(actual.codepoint == U'A' && actual.runs.size() == 1 && actual.runs[0].codepoint == U'😊' &&
                actual.runs[0].source == analysis.glyphs[0].source && actual.runs[0].name == analysis.glyphs[0].fontName,
                "Non-BMP analysis disagrees with exported glyph and font");
            require(!readBytes(directory.path / "emoji.png").empty(), "Non-BMP atlas PNG was not saved");
            std::cout << "Non-BMP mapped Emoji pixels verified using " << analysis.glyphs[0].fontName << '\n';
        }

        // The fixture supplies ASCII; pick a system CJK/Emoji character that it
        // genuinely lacks, then prove that a single replacement can mix fonts.
        char32_t fallbackCp = 0;
        sk_sp<SkTypeface> fallbackFace;
        for (char32_t candidate : { U'😊', U'中', U'漢', U'Ω', U'Ж' })
        {
            if (local[0].typeface->unicharToGlyph(candidate) != 0) continue;
            auto face = systemFace(candidate);
            if (face) { fallbackCp = candidate; fallbackFace = std::move(face); break; }
        }
        if (!fallbackFace)
        {
            std::cout << "SKIP: no system character outside fixture coverage for mixed-font fallback\n";
            return;
        }
        config.pages[0].character_mappings = { mapping("A", "H" + font_tools::encodeUtf8((uint32_t)fallbackCp) + "i", { "mapped.ttf" }) };
        config.pages[0].fonts = { "mapped.ttf" };
        const auto verifyMixed = [&](const font_tools::RenderedPreview& preview, bool pageFallback) {
            require(preview.error.empty() && preview.glyphs.size() == 3, "Mixed replacement failed to render three characters");
            for (const auto& use : preview.glyphs)
                require(use.codepoint == U'A' && use.mapped && !use.missing, "Mixed replacement lost source or mapping state");
            require(preview.glyphs[0].source.find("mapped.ttf") != std::string::npos &&
                preview.glyphs[2].source.find("mapped.ttf") != std::string::npos,
                "Mixed replacement failed to preserve mapping-font priority for ASCII");
            require(preview.glyphs[1].text == font_tools::encodeUtf8((uint32_t)fallbackCp) &&
                preview.glyphs[1].source.find("mapped.ttf") == std::string::npos,
                "Unsupported replacement character did not leave mapping font");
            require(pageFallback ? preview.glyphs[1].source != "system" : preview.glyphs[1].source == "system",
                "Mixed replacement used an incorrect page/system fallback tier");
            require(visiblePixels(preview.bitmap) > 0, "Mixed replacement produced no preview pixels");
        };
        verifyMixed(font_tools::analyzeText(config, 0, directory.path, "A", options), false);
        SkString family;
        fallbackFace->getFamilyName(&family);
        font_resolver::Resolver pageResolver(directory.path);
        const auto pageFaces = pageResolver.configuredFonts({ family.c_str() });
        bool pageCovers = false;
        for (const auto& face : pageFaces)
            pageCovers |= face.typeface && face.typeface->unicharToGlyph(fallbackCp) != 0;
        if (pageCovers)
        {
            config.pages[0].fonts = { family.c_str() };
            verifyMixed(font_tools::analyzeText(config, 0, directory.path, "A", options), true);
        }
        else std::cout << "SKIP: system fallback face is not reloadable as a configured family for page-tier coverage\n";
    }

}

int main(int argc, char** argv)
{
    try
    {
        require(argc == 2, "Pass path to fixture TTF");
        const fs::path fixture = fs::absolute(argv[1]);
        require(fs::is_regular_file(fixture), "Fixture font not found");
        checkUnicode();
        checkSourcesAndCoverage(fixture);
        checkMappingAndExport(fixture);
        checkMappingSerialization();
        checkInvalidMappingsPreserveOutput(fixture);
        checkNonBmpAndMixedFallback(fixture);
        std::cout << "Font tools, mapping, source expansion and export agreement passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

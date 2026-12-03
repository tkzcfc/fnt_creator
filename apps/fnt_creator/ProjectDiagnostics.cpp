#include "ProjectDiagnostics.h"
#include "FontResolver.h"
#include "Utils.h"

#include <include/core/SkData.h>
#include <charconv>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>

namespace project_diagnostics
{
namespace
{
    namespace fs = std::filesystem;
    constexpr size_t kPixelLimit = 16 * 1024 * 1024;
    std::string pathString(const fs::path& path)
    {
        const auto bytes = path.u8string();
        return { reinterpret_cast<const char*>(bytes.data()), bytes.size() };
    }
    fs::path nativePath(const std::string& path)
    {
        return fs::path(std::u8string(reinterpret_cast<const char8_t*>(path.data()), path.size()));
    }
    std::string label(uint32_t cp)
    {
        char buffer[20];
        std::snprintf(buffer, sizeof(buffer), "U+%04X", (unsigned)cp);
        return buffer;
    }
    bool scalar(uint32_t cp) { return cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF); }
    template<class Report>
    void issue(Report& report, Severity severity, const std::string& code, const std::string& message,
        int page = -1, const std::string& file = {}, uint32_t source = 0, uint32_t rendered = 0)
    {
        if (severity == Severity::Error) report.ok = false;
        report.issues.push_back({ severity, code, message, file, page, source, rendered });
    }
    bool readFile(const fs::path& path, std::string& bytes, size_t limit)
    {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) return false;
        const auto end = file.tellg();
        if (end < 0 || static_cast<uint64_t>(end) > limit) return false;
        bytes.resize(static_cast<size_t>(end));
        file.seekg(0);
        if (!bytes.empty()) file.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        return (bool)file;
    }
    using Fields = std::unordered_map<std::string, std::string>;
    bool lineFields(const std::string& line, std::string& tag, Fields& fields)
    {
        size_t pos = 0;
        const auto space = [&] { while (pos < line.size() && std::isspace((unsigned char)line[pos])) ++pos; };
        space();
        const size_t begin = pos;
        while (pos < line.size() && !std::isspace((unsigned char)line[pos])) ++pos;
        tag = line.substr(begin, pos - begin);
        while (true)
        {
            space();
            if (pos == line.size()) return true;
            const size_t start = pos;
            while (pos < line.size() && (std::isalnum((unsigned char)line[pos]) || line[pos] == '_')) ++pos;
            if (pos == start) return false;
            const auto key = line.substr(start, pos - start);
            space();
            if (pos == line.size() || line[pos++] != '=') return false;
            space();
            std::string value;
            if (pos < line.size() && line[pos] == '"')
            {
                ++pos;
                bool closed = false;
                while (pos < line.size())
                {
                    char c = line[pos++];
                    if (c == '"') { closed = true; break; }
                    if (c == '\\' && pos < line.size() && (line[pos] == '\\' || line[pos] == '"')) c = line[pos++];
                    value += c;
                }
                if (!closed || (pos < line.size() && !std::isspace((unsigned char)line[pos]))) return false;
            }
            else
            {
                const size_t valueStart = pos;
                while (pos < line.size() && !std::isspace((unsigned char)line[pos])) ++pos;
                value = line.substr(valueStart, pos - valueStart);
            }
            if (!fields.emplace(key, std::move(value)).second) return false;
        }
    }
    bool number(const Fields& fields, const char* key, int& output)
    {
        const auto found = fields.find(key);
        if (found == fields.end() || found->second.empty()) return false;
        const auto& text = found->second;
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), output);
        return parsed.ec == std::errc() && parsed.ptr == text.data() + text.size();
    }
    bool inside(const ExportGlyph& glyph, const AtlasPage& page)
    {
        return glyph.x >= 0 && glyph.y >= 0 && glyph.width >= 0 && glyph.height >= 0 &&
            int64_t(glyph.x) + glyph.width <= page.width && int64_t(glyph.y) + glyph.height <= page.height;
    }
}

ProjectReport inspectProject(const GenerateConfig& input, const fs::path& baseDir)
{
    ProjectReport report;
    report.stats.pages = input.pages.size();
    if (input.schema_version != CURRENT_CONFIG_SCHEMA_VERSION)
    {
        issue(report, Severity::Error, "schema-version", "Unsupported project schema_version");
        return report;
    }
    GenerateConfig config = input;
    normalizeConfig(config);
    if (config.pages.empty()) issue(report, Severity::Error, "no-pages", "The project has no pages");
    std::set<char32_t> allSources, exportedSources;
    size_t nonemptyPages = 0;
    for (size_t index = 0; index < config.pages.size(); ++index)
    {
        const int pageIndex = static_cast<int>(index);
        GenerateConfig single = config;
        single.pages = { config.pages[index] };
        std::string error;
        const bool validMappings = font_resolver::validateMappings(single, error);
        if (!validMappings) issue(report, Severity::Error, "invalid-mapping", error, pageIndex);
        std::vector<TextFileInfo> files;
        const bool validSource = resolveTextFiles(single, baseDir, files, error);
        std::string sourceFile;
        size_t fileOccurrences = 0;
        for (auto& file : files)
        {
            file.configIndex = pageIndex;
            sourceFile = file.resolvedPath;
            fileOccurrences = file.characterCount;
            report.textFiles.push_back(file);
        }
        if (!validSource)
        {
            issue(report, Severity::Error, "text-source", error, pageIndex, sourceFile);
            continue;
        }
        const auto& page = single.pages[0];
        std::vector<char32_t> inputText;
        try { inputText = font_resolver::decodeUtf8(page.text); }
        catch (const std::exception& e)
        {
            issue(report, Severity::Error, "invalid-text", e.what(), pageIndex, sourceFile);
            continue;
        }
        std::vector<char32_t> sources;
        std::set<char32_t> local;
        const auto append = [&](uint32_t cp) {
            if (!scalar(cp))
            {
                issue(report, Severity::Error, "invalid-codepoint", "Invalid source " + label(cp), pageIndex, sourceFile, cp, cp);
                return;
            }
            if (cp == '\n' || cp == '\r') return;
            if (local.insert((char32_t)cp).second) sources.push_back((char32_t)cp);
        };
        for (uint32_t cp : page.chars)
        {
            if (scalar(cp) && cp != '\n' && cp != '\r') ++report.stats.inputCharacters;
            append(cp);
        }
        if (!page.text_file.empty()) report.stats.inputCharacters += fileOccurrences;
        for (auto cp : inputText)
        {
            if (page.text_file.empty() && cp != U'\n' && cp != U'\r') ++report.stats.inputCharacters;
            append((uint32_t)cp);
        }
        allSources.insert(sources.begin(), sources.end());
        if (!validMappings) continue;
        font_resolver::Resolver resolver(baseDir, config.text_style.is_bold, config.text_style.is_italic);
        size_t reportedErrors = 0, pageSystem = 0, duplicates = 0;
        const auto fontErrors = [&] {
            while (reportedErrors < resolver.errors().size())
                issue(report, Severity::Warning, "font-source", resolver.errors()[reportedErrors++], pageIndex, sourceFile);
        };
        resolver.configuredFonts(page.fonts);
        fontErrors();
        bool hasComplete = false;
        for (auto cp : sources)
        {
            if (exportedSources.count(cp)) { ++duplicates; continue; }
            GlyphInfo glyph;
            bool complete = false;
            try { complete = resolver.resolveGlyph(page, cp, (float)config.text_style.font_size, glyph); }
            catch (const std::exception& e)
            {
                issue(report, Severity::Error, "resolve-character", e.what(), pageIndex, sourceFile, (uint32_t)cp);
                continue;
            }
            fontErrors();
            const bool mapped = font_resolver::mappingFor(page, cp) != nullptr;
            for (const auto& run : glyph.runs)
            {
                const bool missing = run.font.getTypeface() == nullptr;
                report.glyphs.push_back({ pageIndex, (uint32_t)cp, (uint32_t)run.codepoint,
                    font_resolver::encodeUtf8(run.codepoint), run.name, run.source, mapped, missing, run.configured });
                ++report.stats.renderedGlyphs;
                if (missing)
                {
                    ++report.stats.missingGlyphs;
                    issue(report, Severity::Error, mapped ? "missing-replacement" : "missing-glyph",
                        mapped ? "Source " + label((uint32_t)cp) + " maps to missing " + label((uint32_t)run.codepoint) :
                        "No available font for " + label((uint32_t)cp), pageIndex, sourceFile, (uint32_t)cp, (uint32_t)run.codepoint);
                }
                else if (run.configured) ++report.stats.configuredGlyphs;
                else { ++report.stats.systemGlyphs; ++pageSystem; }
            }
            if (complete) { exportedSources.insert(cp); hasComplete = true; }
        }
        if (duplicates) issue(report, Severity::Info, "duplicate-characters",
            std::to_string(duplicates) + " source characters already exported by earlier pages are skipped", pageIndex, sourceFile);
        if (pageSystem) issue(report, Severity::Info, "system-fallback",
            std::to_string(pageSystem) + " rendered characters use system font fallback; inspect glyph rows for font names", pageIndex, sourceFile);
        if (hasComplete) ++nonemptyPages;
    }
    report.stats.uniqueCharacters = allSources.size();
    report.stats.duplicateCharacters = report.stats.inputCharacters >= allSources.size() ?
        report.stats.inputCharacters - allSources.size() : 0;
    if (!nonemptyPages) issue(report, Severity::Error, "no-exportable-glyphs", "No complete source glyphs are available for export");
    if (nonemptyPages > 1) issue(report, Severity::Warning, "cocos-multiple-pages", "Cocos BMFont labels support a single texture page");
    return report;
}

ExportReport inspectExport(const fs::path& fntPath, bool inspectPixels)
{
    ExportReport report;
    const std::string fileName = pathString(fntPath);
    try
    {
        std::string contents;
        if (!readFile(fntPath, contents, 64 * 1024 * 1024))
        {
            issue(report, Severity::Error, "fnt-file", "Cannot read FNT file (or it exceeds 64 MiB)", -1, fileName);
            return report;
        }
        if (contents.compare(0, 3, "BMF") == 0)
        {
            issue(report, Severity::Error, "fnt-format", "Only BMFont text format is supported; this file is binary", -1, fileName);
            return report;
        }
        if (contents.compare(0, 3, "\xEF\xBB\xBF") == 0) contents.erase(0, 3);
        std::istringstream stream(contents);
        std::string line;
        std::map<int, size_t> pageIndices;
        std::set<uint32_t> glyphIds;
        int declaredPages = -1, declaredChars = -1;
        bool haveCommon = false;
        size_t lineNumber = 0;
        while (std::getline(stream, line))
        {
            ++lineNumber;
            Fields fields;
            std::string tag;
            if (!lineFields(line, tag, fields))
            {
                issue(report, Severity::Error, "fnt-syntax", "Malformed BMFont fields at line " + std::to_string(lineNumber), -1, fileName);
                continue;
            }
            if (tag.empty()) continue;
            if (tag == "common")
            {
                if (haveCommon) issue(report, Severity::Error, "duplicate-common", "Duplicate common record", -1, fileName);
                haveCommon = true;
                if (!number(fields, "lineHeight", report.lineHeight) || !number(fields, "base", report.base) ||
                    !number(fields, "scaleW", report.width) || !number(fields, "scaleH", report.height) || !number(fields, "pages", declaredPages))
                    issue(report, Severity::Error, "common-fields", "Missing or invalid common metrics", -1, fileName);
            }
            else if (tag == "page")
            {
                AtlasPage page;
                const auto file = fields.find("file");
                if (!number(fields, "id", page.id) || page.id < 0 || file == fields.end() || file->second.empty() || file->second.find('\0') != std::string::npos)
                {
                    issue(report, Severity::Error, "page-fields", "Invalid page id or filename", -1, fileName);
                    continue;
                }
                page.file = file->second;
                const auto resolved = fs::absolute(fntPath.parent_path() / nativePath(page.file)).lexically_normal();
                page.resolvedFile = pathString(resolved);
                if (!pageIndices.emplace(page.id, report.pages.size()).second)
                    issue(report, Severity::Error, "duplicate-page", "Duplicate page id " + std::to_string(page.id), page.id, page.resolvedFile);
                report.pages.push_back(std::move(page));
            }
            else if (tag == "chars")
            {
                if (declaredChars != -1) issue(report, Severity::Error, "duplicate-count", "Duplicate chars count", -1, fileName);
                if (!number(fields, "count", declaredChars) || declaredChars < 0)
                    issue(report, Severity::Error, "chars-count", "Invalid chars count", -1, fileName);
            }
            else if (tag == "char")
            {
                ExportGlyph glyph;
                int id = -1;
                if (!number(fields, "id", id) || id < 0 || !scalar((uint32_t)id) || !number(fields, "page", glyph.page) ||
                    !number(fields, "x", glyph.x) || !number(fields, "y", glyph.y) || !number(fields, "width", glyph.width) ||
                    !number(fields, "height", glyph.height) || !number(fields, "xoffset", glyph.xoffset) ||
                    !number(fields, "yoffset", glyph.yoffset) || !number(fields, "xadvance", glyph.xadvance))
                {
                    issue(report, Severity::Error, "char-fields", "Invalid char record at line " + std::to_string(lineNumber), -1, fileName);
                    continue;
                }
                glyph.id = (uint32_t)id;
                if (!glyphIds.insert(glyph.id).second)
                    issue(report, Severity::Error, "duplicate-character", "Duplicate character id " + label(glyph.id), glyph.page, fileName, glyph.id, glyph.id);
                if (glyph.xadvance < 0)
                    issue(report, Severity::Warning, "negative-advance", "Negative advance; verify intended layout for " + label(glyph.id), glyph.page, fileName, glyph.id);
                else if (glyph.xadvance == 0 && glyph.width > 0)
                    issue(report, Severity::Info, "zero-advance", "Visible zero-advance glyph; valid for combining marks but verify intended layout", glyph.page, fileName, glyph.id);
                const int64_t scale = std::max({ int64_t(1), int64_t(glyph.width), int64_t(report.lineHeight) });
                if (int64_t(glyph.xadvance) > scale * 16 + 4096)
                    issue(report, Severity::Warning, "large-advance", "Advance is unusually large relative to the glyph/line metrics", glyph.page, fileName, glyph.id);
                report.glyphs.push_back(glyph);
            }
        }
        if (!haveCommon || report.width <= 0 || report.height <= 0 || report.lineHeight <= 0 || report.base < 0)
            issue(report, Severity::Error, "invalid-metrics", "Common dimensions and lineHeight must be positive; base must be nonnegative", -1, fileName);
        else if (report.base > report.lineHeight)
            issue(report, Severity::Warning, "baseline-outside-line", "Baseline is below lineHeight; verify intentional negative line spacing", -1, fileName);
        if (declaredPages != (int)pageIndices.size() || report.pages.empty())
            issue(report, Severity::Error, "page-count", "Declared page count differs from unique page records", -1, fileName);
        for (size_t index = 0; index < pageIndices.size(); ++index)
            if (!pageIndices.count((int)index)) issue(report, Severity::Error, "page-id-gap", "Page IDs must start at zero and be contiguous", -1, fileName);
        if (declaredChars != (int)report.glyphs.size() || report.glyphs.empty())
            issue(report, Severity::Error, "glyph-count", "Declared char count differs from parsed glyphs, or no glyphs exist", -1, fileName);
        if (pageIndices.size() > 1) issue(report, Severity::Warning, "cocos-multiple-pages", "Cocos BMFont labels support a single texture page", -1, fileName);
        for (const auto& glyph : report.glyphs)
            if (!pageIndices.count(glyph.page))
                issue(report, Severity::Error, "missing-page-reference", "Character references undeclared page " + std::to_string(glyph.page), glyph.page, fileName, glyph.id);
        int maxWidth = 0, maxHeight = 0;
        bool allImagesRead = true;
        for (auto& page : report.pages)
        {
            std::string png;
            if (!readFile(nativePath(page.resolvedFile), png, 256 * 1024 * 1024) || png.size() < 8 || png.compare(0, 8, "\x89PNG\r\n\x1A\n", 8) != 0)
            {
                issue(report, Severity::Error, "page-image", "Missing, unreadable or invalid PNG page", page.id, page.resolvedFile);
                allImagesRead = false;
                continue;
            }
            auto codec = SkCodec::MakeFromData(SkData::MakeWithCopy(png.data(), png.size()));
            if (!codec)
            {
                issue(report, Severity::Error, "page-image", "Cannot decode PNG page header", page.id, page.resolvedFile);
                allImagesRead = false;
                continue;
            }
            page.width = codec->getInfo().width();
            page.height = codec->getInfo().height();
            maxWidth = std::max(maxWidth, page.width);
            maxHeight = std::max(maxHeight, page.height);
            if (page.width > report.width || page.height > report.height)
                issue(report, Severity::Error, "image-dimensions", "PNG exceeds declared common scaleW/scaleH", page.id, page.resolvedFile);
            for (const auto& glyph : report.glyphs)
                if (glyph.page == page.id && !inside(glyph, page))
                    issue(report, Severity::Error, "glyph-bounds", "Character rectangle extends outside its PNG: " + label(glyph.id), page.id, page.resolvedFile, glyph.id);
            if (!inspectPixels) continue;
            const auto pixels = uint64_t(page.width) * uint64_t(page.height);
            if (pixels > kPixelLimit)
            {
                issue(report, Severity::Info, "pixel-limit", "Pixel inspection skipped for image larger than 16M pixels", page.id, page.resolvedFile);
                continue;
            }
            SkBitmap bitmap;
            const auto info = SkImageInfo::Make(page.width, page.height, kRGBA_8888_SkColorType, kUnpremul_SkAlphaType);
            if (!bitmap.tryAllocPixels(info) || codec->getPixels(info, bitmap.getPixels(), bitmap.rowBytes()) != SkCodec::kSuccess)
            {
                issue(report, Severity::Error, "png-pixels", "PNG pixels are truncated or cannot be decoded", page.id, page.resolvedFile);
                continue;
            }
            size_t remaining = kPixelLimit, edgeCells = 0;
            for (auto& glyph : report.glyphs)
            {
                if (glyph.page != page.id || !inside(glyph, page)) continue;
                const auto area = uint64_t(glyph.width) * uint64_t(glyph.height);
                if (area > remaining)
                {
                    issue(report, Severity::Info, "pixel-limit", "Remaining glyph pixel inspection skipped after 16M cell pixels", page.id, page.resolvedFile);
                    break;
                }
                remaining -= (size_t)area;
                glyph.pixelsChecked = true;
                for (int y = 0; y < glyph.height; ++y)
                {
                    const auto* row = static_cast<const unsigned char*>(bitmap.getPixels()) + bitmap.rowBytes() * size_t(glyph.y + y);
                    for (int x = 0; x < glyph.width; ++x)
                    {
                        if (row[size_t(glyph.x + x) * 4 + 3] == 0) continue;
                        glyph.hasInk = true;
                        if (x == 0 || y == 0 || x + 1 == glyph.width || y + 1 == glyph.height) glyph.touchesCellEdge = true;
                    }
                }
                if (glyph.touchesCellEdge) ++edgeCells;
            }
            if (edgeCells) issue(report, Severity::Warning, "cell-edge-ink",
                std::to_string(edgeCells) + " glyph cells have nontransparent outer-edge pixels. This may be intentional debug/background or tight padding; it does not prove clipping", page.id, page.resolvedFile);
        }
        if (allImagesRead && !report.pages.empty() && (maxWidth != report.width || maxHeight != report.height))
            issue(report, Severity::Error, "image-dimensions", "Declared common scaleW/scaleH differ from the maximum actual PNG dimensions", -1, fileName);
    }
    catch (const std::exception& e)
    {
        issue(report, Severity::Error, "inspection-error", e.what(), -1, fileName);
    }
    return report;
}
}

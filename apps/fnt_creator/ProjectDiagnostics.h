#pragma once

#include "TextSource.h"
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

// Read-only diagnostics, independent of Editor and OpenGL. Font selection and
// mapping use the same resolver as real atlas generation.
namespace project_diagnostics
{
    enum class Severity { Info, Warning, Error };
    struct Issue
    {
        Severity severity = Severity::Info;
        std::string code;
        std::string message;
        std::string file;
        // Project reports use configuration-page indices; exports use BMFont page IDs.
        int page = -1;
        uint32_t sourceCodepoint = 0;
        uint32_t renderedCodepoint = 0;
    };
    struct GlyphUse
    {
        int page = -1;
        uint32_t sourceCodepoint = 0;
        uint32_t renderedCodepoint = 0;
        std::string renderedText;
        std::string fontName;
        std::string fontSource;
        bool mapped = false;
        bool missing = false;
        bool configured = false;
    };
    struct Statistics
    {
        size_t pages = 0;
        // chars entries plus source text occurrences, excluding CR/LF. Counts
        // preserve text_file repetition, even though its resolved text is unique.
        size_t inputCharacters = 0;
        size_t uniqueCharacters = 0;
        size_t duplicateCharacters = 0;
        size_t renderedGlyphs = 0;
        size_t configuredGlyphs = 0;
        size_t systemGlyphs = 0;
        size_t missingGlyphs = 0;
    };
    struct ProjectReport
    {
        bool ok = true;
        std::vector<Issue> issues;
        std::vector<GlyphUse> glyphs;
        std::vector<TextFileInfo> textFiles;
        Statistics stats;
    };
    ProjectReport inspectProject(const GenerateConfig& config,
        const std::filesystem::path& baseDir = {});

    struct AtlasPage
    {
        int id = -1;
        std::string file;
        std::string resolvedFile;
        int width = 0;
        int height = 0;
    };
    struct ExportGlyph
    {
        uint32_t id = 0;
        int page = -1;
        int x = 0, y = 0, width = 0, height = 0;
        int xoffset = 0, yoffset = 0, xadvance = 0;
        // These pixel results are meaningful only when pixelsChecked is true.
        bool hasInk = false;
        bool touchesCellEdge = false;
        bool pixelsChecked = false;
    };
    struct ExportReport
    {
        bool ok = true;
        std::vector<Issue> issues;
        std::vector<AtlasPage> pages;
        std::vector<ExportGlyph> glyphs;
        int width = 0, height = 0, lineHeight = 0, base = 0;
    };
    // BMFont text format and actual PNG files. No file is created or modified.
    // PNG decoding and cumulative glyph scans are each bounded to 16M pixels per page. Edge ink is
    // an advisory observation, never proof of clipping (debug/background may be intentional).
    ExportReport inspectExport(const std::filesystem::path& fntPath, bool inspectPixels = true);
}

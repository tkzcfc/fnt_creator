#include "TextSource.h"

#include <fstream>
#include <set>
#include <system_error>

namespace
{
    namespace fs = std::filesystem;

    fs::path pathFromUtf8(const std::string& value)
    {
        return fs::path(std::u8string(reinterpret_cast<const char8_t*>(value.data()), value.size()));
    }

    std::string pathToUtf8(const fs::path& value)
    {
        const auto text = value.u8string();
        return std::string(reinterpret_cast<const char*>(text.data()), text.size());
    }

    bool fail(TextFileInfo& info, std::string& error, const std::string& reason)
    {
        info.error = "Page " + std::to_string(info.configIndex + 1) + " text_file \"" + info.file + "\"";
        if (!info.resolvedPath.empty()) info.error += " (" + info.resolvedPath + ")";
        info.error += ": " + reason;
        error = info.error;
        return false;
    }

    bool decodeText(const std::string& source, TextFileInfo& info, std::string& error)
    {
        if (source.size() >= 2)
        {
            const auto first = static_cast<unsigned char>(source[0]);
            const auto second = static_cast<unsigned char>(source[1]);
            if ((first == 0xFF && second == 0xFE) || (first == 0xFE && second == 0xFF))
                return fail(info, error, "UTF-16/UTF-32 is not supported; save the file as UTF-8");
        }

        std::size_t pos = source.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
        std::set<char32_t> seen;
        while (pos < source.size())
        {
            const auto first = static_cast<unsigned char>(source[pos]);
            std::size_t length;
            char32_t cp;
            char32_t minimum;
            if (first < 0x80)
            {
                length = 1;
                cp = first;
                minimum = 0;
            }
            else if (first >= 0xC2 && first <= 0xDF)
            {
                length = 2;
                cp = first & 0x1F;
                minimum = 0x80;
            }
            else if (first >= 0xE0 && first <= 0xEF)
            {
                length = 3;
                cp = first & 0x0F;
                minimum = 0x800;
            }
            else if (first >= 0xF0 && first <= 0xF4)
            {
                length = 4;
                cp = first & 0x07;
                minimum = 0x10000;
            }
            else
            {
                return fail(info, error, "invalid UTF-8 at byte " + std::to_string(pos + 1) + "; save the file as UTF-8");
            }
            if (source.size() - pos < length)
                return fail(info, error, "incomplete UTF-8 at byte " + std::to_string(pos + 1));
            for (std::size_t i = 1; i < length; ++i)
            {
                const auto next = static_cast<unsigned char>(source[pos + i]);
                if ((next & 0xC0) != 0x80)
                    return fail(info, error, "invalid UTF-8 at byte " + std::to_string(pos + i + 1));
                cp = (cp << 6) | (next & 0x3F);
            }
            if (cp < minimum || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
                return fail(info, error, "invalid UTF-8 code point at byte " + std::to_string(pos + 1));
            if (cp == 0)
                return fail(info, error, "NUL bytes are not supported; use a UTF-8 plain text file");
            if (cp != U'\r' && cp != U'\n')
            {
                ++info.characterCount;
                if (seen.insert(cp).second)
                {
                    info.text.append(source, pos, length);
                    ++info.uniqueCount;
                }
            }
            pos += length;
        }
        return true;
    }
}

bool resolveTextFiles(GenerateConfig& config, const std::filesystem::path& baseDir,
    std::vector<TextFileInfo>& files, std::string& error)
{
    files.clear();
    error.clear();
    for (std::size_t i = 0; i < config.pages.size(); ++i)
    {
        const auto& page = config.pages[i];
        if (page.text_file.empty()) continue;
        files.emplace_back();
        auto& info = files.back();
        info.configIndex = static_cast<int>(i);
        info.file = page.text_file;
        if (info.file.find('\0') != std::string::npos)
            return fail(info, error, "file path contains a NUL byte");
        try
        {
            fs::path path = pathFromUtf8(info.file);
            if (path.is_relative()) path = baseDir / path;
            path = fs::absolute(path).lexically_normal();
            info.resolvedPath = pathToUtf8(path);
            std::error_code ec;
            if (!fs::is_regular_file(path, ec))
                return fail(info, error, ec ? "cannot access file: " + ec.message() : "file does not exist or is not a regular file");
            std::ifstream input(path, std::ios::binary);
            if (!input)
                return fail(info, error, "cannot open file for reading");
            std::string content;
            char buffer[16384];
            while (input)
            {
                input.read(buffer, sizeof(buffer));
                content.append(buffer, static_cast<std::size_t>(input.gcount()));
            }
            if (input.bad() || !input.eof())
                return fail(info, error, "failed while reading file");
            if (!decodeText(content, info, error))
                return false;
        }
        catch (const fs::filesystem_error& e)
        {
            return fail(info, error, e.what());
        }
    }

    // 不逐页覆盖调用方副本，避免后面的文件失败时留下部分解析结果。
    for (const auto& info : files)
        config.pages[static_cast<std::size_t>(info.configIndex)].text = info.text;
    return true;
}

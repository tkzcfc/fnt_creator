#include "EditorIO.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>
#include <system_error>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace editor_io
{
    fs::path pathFromUtf8(const std::string& s)
    {
        return fs::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()), s.size()));
    }

    std::string pathToUtf8(const fs::path& p)
    {
        const std::u8string s = p.u8string();
        return std::string(reinterpret_cast<const char*>(s.data()), s.size());
    }

    fs::path getExecutableDir()
    {
        std::error_code ec;
#if defined(_WIN32)
        std::wstring buffer(MAX_PATH, L'\0');
        for (;;)
        {
            DWORD n = GetModuleFileNameW(nullptr, buffer.data(), (DWORD)buffer.size());
            if (n == 0)
                return {};
            if (n < buffer.size())
            {
                buffer.resize(n);
                break;
            }
            buffer.resize(buffer.size() * 2);
        }
        return fs::path(buffer).parent_path();
#elif defined(__APPLE__)
        uint32_t size = 0;
        _NSGetExecutablePath(nullptr, &size);
        std::string buffer(size, '\0');
        if (_NSGetExecutablePath(buffer.data(), &size) != 0)
            return {};
        buffer.resize(std::strlen(buffer.c_str()));
        fs::path exe = fs::weakly_canonical(fs::path(buffer), ec);
        if (ec)
            exe = fs::path(buffer);
        return exe.parent_path();
#else
        fs::path exe = fs::read_symlink("/proc/self/exe", ec);
        if (ec)
            return {};
        return exe.parent_path();
#endif
    }

    bool readFile(const fs::path& path, std::string& content)
    {
        std::ifstream in(path, std::ios::binary);
        if (!in)
            return false;
        std::ostringstream ss;
        ss << in.rdbuf();
        content = ss.str();
        return !in.bad();
    }

    bool writeFileAtomic(const fs::path& path, const std::string& content, std::string* error)
    {
        fs::path tmp = path;
        tmp += ".tmp";
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out)
            {
                if (error)
                    *error = "can't open file for writing";
                return false;
            }
            out.write(content.data(), (std::streamsize)content.size());
            out.close();
            if (!out)
            {
                if (error)
                    *error = "write failed";
                std::error_code ec;
                fs::remove(tmp, ec);
                return false;
            }
        }

        std::error_code ec;
        fs::rename(tmp, path, ec);
        if (ec)
        {
            if (error)
                *error = ec.message();
            fs::remove(tmp, ec);
            return false;
        }
        return true;
    }

    std::vector<PresetEntry> listPresets(const std::vector<fs::path>& baseDirs, bool includeResourcePresets)
    {
        std::vector<PresetEntry> result;
        std::set<fs::path> visited;
        std::set<std::string> names;

        for (auto& base : baseDirs)
        {
            if (base.empty())
                continue;

            std::error_code ec;
            std::vector<fs::path> relativeDirs = { fs::path("presets") };
            if (includeResourcePresets)
                relativeDirs.push_back(fs::path("resources") / "presets");
            for (const fs::path& relativeDir : relativeDirs)
            {
                ec.clear();
                const fs::path dir = base / relativeDir;
                if (!fs::is_directory(dir, ec))
                    continue;

                std::vector<fs::path> files;
                for (auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
                {
                    const fs::path& p = it->path();
                    std::string ext = pathToUtf8(p.extension());
                    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
                    if (ext != ".json" || !it->is_regular_file(ec))
                        continue;
                    files.push_back(p);
                }
                std::sort(files.begin(), files.end());

                for (auto& p : files)
                {
                    fs::path canonical = fs::weakly_canonical(p, ec);
                    if (ec)
                        canonical = p;
                    if (!visited.insert(canonical).second)
                        continue;

                    std::string name = pathToUtf8(p.stem());
                    std::string unique = name;
                    for (int n = 2; names.count(unique) != 0; ++n)
                        unique = name + " (" + std::to_string(n) + ")";
                    names.insert(unique);
                    result.push_back(PresetEntry{ unique, p, false, {}, {} });
                }
            }
        }
        return result;
    }

    bool isValidPresetName(const std::string& name)
    {
        if (name.empty() || name == "." || name == "..")
            return false;
        for (unsigned char c : name)
        {
            if (c < 0x20 || std::string("/\\:*?\"<>|").find((char)c) != std::string::npos)
                return false;
        }
        return true;
    }
}

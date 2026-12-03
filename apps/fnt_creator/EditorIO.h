#pragma once

// 编辑器用到的文件读写：JSON 读写、路径编码转换、程序目录、预设列表

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "ajson.hpp"

namespace ajson
{
// 输出带缩进的 JSON：布尔值写成 true/false，非 ASCII 字符按 UTF-8 原样写出。
// 接口与 ajson::lite_write 相同，供 ajson::save_to 使用。
// 必须放在 ajson 命名空间里：ajson 内部递归调用 write_members 时依赖参数相关查找
struct pretty_write
{
    std::string& out;
    int indent = 0;
    // 刚写出 { 或 [，还没决定是否换行（空的 {} [] 写在同一行）
    bool pendingOpen = false;

    explicit pretty_write(std::string& s) : out(s) {}

    void newline()
    {
        out += '\n';
        out.append((size_t)indent * 4, ' ');
    }

    void flushOpen()
    {
        if (pendingOpen)
        {
            pendingOpen = false;
            ++indent;
            newline();
        }
    }

    void put(char c)
    {
        switch (c)
        {
        case '{':
        case '[':
            flushOpen();
            out += c;
            pendingOpen = true;
            return;
        case '}':
        case ']':
            if (pendingOpen)
            {
                pendingOpen = false;
            }
            else
            {
                --indent;
                newline();
            }
            out += c;
            return;
        case ',':
            out += c;
            newline();
            return;
        case ':':
            out += ": ";
            return;
        default:
            flushOpen();
            out += c;
            return;
        }
    }

    void write_liter(const char* str, size_t len)
    {
        flushOpen();
        out.append(str, len);
    }

    void write_bool(bool v)
    {
        flushOpen();
        out += v ? "true" : "false";
    }

    void write_str(const char* str, size_t len)
    {
        static const char* hex = "0123456789abcdef";
        flushOpen();
        out += '"';
        for (size_t i = 0; i < len && str[i] != 0; ++i)
        {
            const unsigned char c = (unsigned char)str[i];
            switch (c)
            {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20)
                {
                    out += "\\u00";
                    out += hex[c >> 4];
                    out += hex[c & 0xF];
                }
                else
                {
                    out += (char)c;
                }
                break;
            }
        }
        out += '"';
    }
};
}

namespace editor_io
{
    namespace fs = std::filesystem;

    // 界面、JSON 里的字符串都是 UTF-8。Windows 上 std::string 构造的 path 按 ANSI 代码页解释，
    // 所以 UTF-8 字符串和 path 之间必须用下面两个函数转换
    fs::path pathFromUtf8(const std::string& s);
    std::string pathToUtf8(const fs::path& p);

    // 当前可执行文件所在目录，取不到时返回空
    fs::path getExecutableDir();

    // 写 JSON 用的 writer，见文件开头的 ajson::pretty_write
    using PrettyJsonWriter = ajson::pretty_write;

    bool readFile(const fs::path& path, std::string& content);

    // 先写到同目录的临时文件再改名，写到一半失败时不会损坏原文件
    bool writeFileAtomic(const fs::path& path, const std::string& content, std::string* error);

    template<typename T>
    bool loadJsonString(const std::string& content, T& value, std::string* error);

    template<typename T>
    bool loadJson(const fs::path& path, T& value, std::string* error)
    {
        std::string content;
        if (!readFile(path, content))
        {
            if (error)
                *error = "can't open file";
            return false;
        }
        return loadJsonString(content, value, error);
    }

    template<typename T>
    bool loadJsonString(const std::string& content, T& value, std::string* error)
    {
        size_t offset = 0;
        if (content.size() >= 3 && (unsigned char)content[0] == 0xEF && (unsigned char)content[1] == 0xBB && (unsigned char)content[2] == 0xBF)
            offset = 3;
        try
        {
            ajson::load_from_buff(value, content.c_str() + offset, content.size() - offset);
        }
        catch (const std::exception& e)
        {
            if (error)
                *error = e.what();
            return false;
        }
        return true;
    }

    template<typename T>
    std::string toJsonString(T& value)
    {
        std::string out;
        ajson::save_to<T, std::string, PrettyJsonWriter>(out, value);
        out += '\n';
        return out;
    }

    template<typename T>
    bool saveJson(const fs::path& path, T& value, std::string* error)
    {
        return writeFileAtomic(path, toJsonString(value), error);
    }

    struct PresetEntry
    {
        // 显示的名字（内置预设使用本地化名称，文件预设使用文件名）
        std::string name;
        fs::path path;
        // Built-in entries carry their JSON payload in memory and have no path.
        bool builtin = false;
        std::string builtinKey;
        std::string content;
    };

    // 列出各目录下 presets/ 中的 json 文件；可选读取 resources/presets/。排序并按路径去重。
    std::vector<PresetEntry> listPresets(const std::vector<fs::path>& baseDirs, bool includeResourcePresets = true);

    // 预设名能否作为文件名（不能为空，不能含路径分隔符和 Windows 不允许的字符）
    bool isValidPresetName(const std::string& name);
}

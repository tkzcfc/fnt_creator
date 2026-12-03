#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct GenerateConfig;

namespace editor_extra_tools
{
    inline bool isUnicodeScalar(uint32_t value)
    {
        return value <= 0x10FFFF && !(value >= 0xD800 && value <= 0xDFFF);
    }

    // A JSON string escape sequence, without surrounding quotes. Supplementary
    // scalars produce a UTF-16 surrogate pair; invalid scalars return empty.
    inline std::string jsonEscape(uint32_t value)
    {
        if (!isUnicodeScalar(value)) return {};
        const char* hex = "0123456789ABCDEF";
        std::string result;
        const auto append = [&](uint32_t unit) {
            result += "\\u";
            for (int shift = 12; shift >= 0; shift -= 4)
                result += hex[(unit >> shift) & 15];
        };
        if (value <= 0xFFFF) append(value);
        else
        {
            value -= 0x10000;
            append(0xD800 + (value >> 10));
            append(0xDC00 + (value & 0x3FF));
        }
        return result;
    }

    struct Context
    {
        const GenerateConfig& config;
        int currentPage = 0;
        std::filesystem::path baseDir;
        std::function<const char*(const char*, const char*)> tr;
        std::function<void(const std::string&)> ensureGlyphs;
    };

    struct Action
    {
        enum class Kind { AddCharacter, EditMapping };
        Kind kind = Kind::AddCharacter;
        int pageIndex = 0;
        uint32_t codepoint = 0;
    };

    class Windows
    {
    public:
        Windows();
        ~Windows();
        Windows(const Windows&) = delete;
        Windows& operator=(const Windows&) = delete;

        // Call each frame, including while both windows are closed, to collect
        // finished background work. Returned actions never modify the project.
        void draw(const Context& context, bool& unicodeOpen, bool& comparisonOpen,
            std::vector<Action>& actions);
        // Waits for workers and releases textures. Call before destroying GL.
        void clear();

    private:
        struct State;
        std::unique_ptr<State> m_state;
    };
}

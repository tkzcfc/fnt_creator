#include "EditorExtraTools.h"
#include "ajson.hpp"
#include <iostream>
#include <stdexcept>
#include <utility>

namespace
{
    void check(bool ok, const char* message)
    {
        if (!ok) throw std::runtime_error(message);
    }
}

int main()
{
    try
    {
        using editor_extra_tools::jsonEscape;
        using editor_extra_tools::isUnicodeScalar;
        check(jsonEscape(0) == "\\u0000", "NUL escape");
        check(jsonEscape('A') == "\\u0041", "ASCII escape");
        check(jsonEscape(0x4E2D) == "\\u4E2D", "BMP escape");
        check(jsonEscape(0x1F60A) == "\\uD83D\\uDE0A", "Emoji surrogate pair");
        check(jsonEscape(0x10000) == "\\uD800\\uDC00", "first supplementary scalar");
        check(jsonEscape(0x10FFFF) == "\\uDBFF\\uDFFF", "last supplementary scalar");
        for (uint32_t bad : {0xD800u, 0xDBFFu, 0xDC00u, 0xDFFFu, 0x110000u, 0xFFFFFFFFu})
            check(!isUnicodeScalar(bad) && jsonEscape(bad).empty(), "reject invalid scalar");
        // Browser clipboard output must be usable directly by the config parser.
        const std::pair<uint32_t, std::string> samples[] = {
            {0, std::string(1, '\0')}, {0x7F, "\x7F"}, {0x80, "\xC2\x80"},
            {0x7FF, "\xDF\xBF"}, {0x800, "\xE0\xA0\x80"},
            {0xD7FF, "\xED\x9F\xBF"}, {0xE000, "\xEE\x80\x80"},
            {0xFFFF, "\xEF\xBF\xBF"}, {0x10000, "\xF0\x90\x80\x80"},
            {0x1F60A, "\xF0\x9F\x98\x8A"}, {0x10FFFF, "\xF4\x8F\xBF\xBF"}
        };
        for (const auto& [codepoint, expected] : samples)
        {
            std::string decoded;
            const std::string json = "\"" + jsonEscape(codepoint) + "\"";
            ajson::load_from_buff(decoded, json.data(), json.size());
            check(decoded == expected, "JSON escape round trip");
        }
        std::cout << "Unicode browser escape tests passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

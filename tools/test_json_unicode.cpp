// Exercise the application's real JSON decoder without Skia or UI dependencies.
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include "ajson.hpp"

struct UnicodeMappingFixture
{
    std::string character;
    std::string text;
};
AJSON(UnicodeMappingFixture, character, text);

struct UnicodeConfigFixture
{
    std::string text;
    std::vector<UnicodeMappingFixture> character_mappings;
};
AJSON(UnicodeConfigFixture, text, character_mappings);

namespace
{
    void require(bool condition, const std::string& message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    std::string decode(const std::string& json)
    {
        std::string result;
        ajson::load_from_buff(result, json.data(), json.size());
        return result;
    }

    void expectText(const std::string& json, const std::string& expected)
    {
        require(decode(json) == expected, "JSON decoding changed: " + json);
    }

    void expectInvalid(const std::string& json)
    {
        try
        {
            decode(json);
        }
        catch (const ajson::exception&)
        {
            return;
        }
        throw std::runtime_error("Malformed Unicode escape was accepted: " + json);
    }

    void checkEscapesAndBmp()
    {
        expectText(R"("")", "");
        expectText(R"("ASCII 0123")", "ASCII 0123");
        expectText(R"("\"\\\/\b\f\n\r\t")", "\"\\/\b\f\n\r\t");
        expectText(R"("\u0041\u007a\u00E9\u03a9\u4e2d\u6587")",
            "Az\xC3\xA9\xCE\xA9\xE4\xB8\xAD\xE6\x96\x87");
        // U+0000 is legal inside a JSON escape and must not be an error sentinel.
        expectText(R"("A\u0000B\u0001\u001f")", std::string("A\0B\x01\x1F", 5));
        expectText(R"("\u007F\u0080\u07ff\u0800\uD7ff\uE000\uFFFF")",
            "\x7F\xC2\x80\xDF\xBF\xE0\xA0\x80\xED\x9F\xBF\xEE\x80\x80\xEF\xBF\xBF");
    }

    void checkSurrogatePairs()
    {
        expectText(R"("\uD800\uDC00")", "\xF0\x90\x80\x80"); // U+10000
        expectText(R"("\ud83d\ude0a")", "\xF0\x9F\x98\x8A"); // U+1F60A
        expectText(R"("\uD842\uDFB7")", "\xF0\xA0\xAE\xB7"); // U+20BB7
        expectText(R"("\uDBFF\uDFFF")", "\xF4\x8F\xBF\xBF"); // U+10FFFF
        expectText(R"("\uD800\uDC00\uDBFF\uDFFF")", "\xF0\x90\x80\x80\xF4\x8F\xBF\xBF");
    }

    void checkSinglePassAndRawUtf8()
    {
        expectText(R"("\\u4E2D \\uD83D\\uDE0A \\n")", R"(\u4E2D \uD83D\uDE0A \n)");
        expectText(R"("\u005Cu4E2D")", R"(\u4E2D)");
        expectText(R"("\u005C\u0075\u0034\u0045\u0032\u0044")", R"(\u4E2D)");
        const std::string raw = "\xE4\xB8\xAD\xF0\x9F\x98\x8A";
        expectText('"' + raw + '"', raw);
        expectText('"' + raw + R"( |\u4E2D\uD83D\uDE0A| \\u4E2D")",
            raw + " |" + raw + R"(| \u4E2D)");
    }

    void checkMalformedInput()
    {
        for (const auto* json : {
            R"("\uD800")", R"("\uDBFF")", R"("\uDC00")", R"("\uDFFF")",
            R"("\uDE0A\uD83D")", R"("\uD800\uD800")", R"("\uD83D\u0041")",
            R"("\uD83Dabc")", R"("\uD83D\t\uDE0A")", R"("\uD83D\\uDE0A")",
            R"("\uD83D\UDE0A")", R"("\uD83D\uDE0")", R"("\uD83D\uDExA")",
            R"("\u")", R"("\u0")", R"("\u00")", R"("\u000")",
            R"("\ux000")", R"("\u0G00")", R"("\u00/0")", R"("\u000:")",
            R"("\u-001")", R"("\u+001")", R"("\u 001")", R"("\U0041")",
            R"("\q")", R"("\uD800\n")",
        }) expectInvalid(json);
        // These buffers end in the middle of the string, not only before its quote.
        for (const std::string& json : { std::string("\"\\u"), std::string("\"\\uD8"),
            std::string("\"\\uD800\\uDC0"), std::string("\"abc\\") }) expectInvalid(json);
        expectInvalid(std::string("\"\\uD83D") + "\xF0\x9F\x98\x8A" + '"');
        expectInvalid(std::string("\"\\u") + "\xFF" + "000\"");
    }

    void checkRealObjectFields()
    {
        const std::string json = R"({"text":"\u4E2D\uD83D\uDE0A", "character_mappings":[
            {"character":"\uD83D\uDE0A","text":"Hello"},
            {"character":"\u0041","text":"\u4E2D"}]})";
        UnicodeConfigFixture config;
        ajson::load_from_buff(config, json.data(), json.size());
        require(config.text == "\xE4\xB8\xAD\xF0\x9F\x98\x8A", "Object field Unicode text is corrupt");
        require(config.character_mappings.size() == 2, "Mapping list changed");
        require(config.character_mappings[0].character == "\xF0\x9F\x98\x8A" &&
            config.character_mappings[0].text == "Hello", "Emoji mapping source was not decoded");
        require(config.character_mappings[1].character == "A" &&
            config.character_mappings[1].text == "\xE4\xB8\xAD", "BMP mapping source/target was not decoded");
    }
}

int main()
{
    try
    {
        checkEscapesAndBmp();
        checkSurrogatePairs();
        checkSinglePassAndRawUtf8();
        checkMalformedInput();
        checkRealObjectFields();
        std::cout << "JSON Unicode escape regressions passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace editor_localization
{
    struct Language
    {
        // Stable identifier used in editor preferences and the resource filename.
        std::string id;
        // Native language name shown in the language menu.
        std::string name;
        // Keys are the English fallback strings passed to Editor::tr().
        std::unordered_map<std::string, std::string> translations;
    };

    // The built-in English and Simplified Chinese entries are always available.
    // Additional entries are read from <base>/locales/*.json and de-duplicated by id.
    std::vector<Language> loadLanguages(const std::vector<std::filesystem::path>& bases);
}

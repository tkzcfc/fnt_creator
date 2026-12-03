#include "Localization.h"

#include "EditorIO.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <set>
#include <utility>

namespace editor_localization
{
    struct LanguageFile
    {
        std::string id;
        std::string name;
        std::unordered_map<std::string, std::string> translations;
    };
}
AJSON(editor_localization::LanguageFile, id, name, translations);

namespace editor_localization
{
    namespace fs = std::filesystem;
    using namespace editor_io;

    namespace
    {
        bool validId(const std::string& id)
        {
            if (id.empty())
                return false;
            for (unsigned char c : id)
            {
                const bool asciiAlphaNumeric = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                    || (c >= '0' && c <= '9');
                if (!(asciiAlphaNumeric || c == '-' || c == '_'))
                    return false;
            }
            return true;
        }

        void addLocaleDirectories(const fs::path& base, std::vector<fs::path>& result)
        {
            if (base.empty())
                return;
            result.push_back(base / "locales");
            // This path makes running from the source tree work without a post-build copy.
            result.push_back(base / "resources" / "locales");
        }
    }

    std::vector<Language> loadLanguages(const std::vector<fs::path>& bases)
    {
        std::vector<Language> result = {
            { "en", "English", {} },
            { "zh", "简体中文", {} },
        };
        std::set<std::string> ids = { "en", "zh" };
        std::set<std::string> loadedExternalIds;

        std::vector<fs::path> directories;
        for (const fs::path& base : bases)
            addLocaleDirectories(base, directories);
        if (const char* custom = std::getenv("FNT_CREATOR_LOCALES"); custom && *custom)
            directories.emplace_back(custom);

        std::set<fs::path> visited;
        for (const fs::path& directory : directories)
        {
            std::error_code ec;
            const fs::path canonical = fs::weakly_canonical(directory, ec);
            const fs::path key = ec ? directory : canonical;
            if (!visited.insert(key).second || !fs::is_directory(directory, ec))
                continue;

            std::vector<fs::path> files;
            for (fs::directory_iterator it(directory, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
            {
                if (!it->is_regular_file(ec))
                    continue;
                std::string extension = pathToUtf8(it->path().extension());
                std::transform(extension.begin(), extension.end(), extension.begin(),
                    [](unsigned char c) { return (char)std::tolower(c); });
                if (extension == ".json")
                    files.push_back(it->path());
            }
            std::sort(files.begin(), files.end());

            for (const fs::path& path : files)
            {
                LanguageFile file;
                std::string error;
                if (!loadJson(path, file, &error))
                {
                    std::cerr << "Unable to load language file " << pathToUtf8(path) << ": " << error << std::endl;
                    continue;
                }
                if (!validId(file.id) || file.name.empty())
                {
                    std::cerr << "Ignoring language file with invalid id or name: " << pathToUtf8(path) << std::endl;
                    continue;
                }

                // English and Simplified Chinese have built-in translations
                // supplied by Editor::tr(). An external file can override any
                // subset while the built-in strings remain the fallback.
                if (file.id == "en" || file.id == "zh")
                {
                    if (!loadedExternalIds.insert(file.id).second)
                        continue;
                    const auto language = std::find_if(result.begin(), result.end(),
                        [&](const Language& value) { return value.id == file.id; });
                    if (language != result.end())
                        language->translations = std::move(file.translations);
                    continue;
                }

                if (!ids.insert(file.id).second)
                    continue;
                loadedExternalIds.insert(file.id);
                result.push_back(Language{ std::move(file.id), std::move(file.name), std::move(file.translations) });
            }
        }

        return result;
    }
}

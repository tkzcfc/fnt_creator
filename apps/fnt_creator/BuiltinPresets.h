#pragma once

#include <vector>

namespace editor_presets
{
    // The effect data is compiled into the editor so the built-in catalog does
    // not depend on writable or separately packaged files. The JSON payload is
    // still the same text_style and optional spacing format used by user presets.
    struct BuiltinPreset
    {
        const char* id;
        const char* nameZh;
        const char* nameEn;
        const char* json;
    };

    const std::vector<BuiltinPreset>& all();
}

#pragma once

#include "Common.h"
#include <optional>
#include <utility>

// Spacing is optional so older style-only presets keep the project's layout.
struct PresetSpacing
{
    bool auto_spacing = false;
    int glyph_padding_xadvance = 0;
    bool auto_line_height = false;
    int line_spacing = 0;
    int glyph_padding_yadvance = 0;
    std::string mapping_effect_scope = "per_character";
    int mapping_text_spacing = 0;

    static PresetSpacing fromConfig(const GenerateConfig& config)
    {
        return { config.auto_spacing, config.glyph_padding_xadvance, config.auto_line_height,
            config.line_spacing, config.glyph_padding_yadvance, config.mapping_effect_scope,
            config.mapping_text_spacing };
    }

    void applyTo(GenerateConfig& config) const
    {
        config.auto_spacing = auto_spacing;
        config.glyph_padding_xadvance = glyph_padding_xadvance;
        config.auto_line_height = auto_line_height;
        config.line_spacing = line_spacing;
        config.glyph_padding_yadvance = glyph_padding_yadvance;
        config.mapping_effect_scope = mapping_effect_scope == "whole_phrase" ? "whole_phrase" : "per_character";
        config.mapping_text_spacing = std::clamp(mapping_text_spacing, -1000, 1000);
    }
};
AJSON(PresetSpacing, auto_spacing, glyph_padding_xadvance, auto_line_height, line_spacing,
    glyph_padding_yadvance, mapping_effect_scope, mapping_text_spacing);

namespace ajson
{
    template<>
    struct json_impl<std::optional<PresetSpacing>, void>
    {
        static void read(reader& rd, std::optional<PresetSpacing>& value)
        {
            const auto& token = rd.peek();
            if (token.str.len == 4 && std::memcmp(token.str.str, "null", 4) == 0)
            {
                value.reset();
                rd.next();
                return;
            }
            PresetSpacing spacing;
            json_impl<PresetSpacing>::read(rd, spacing);
            value = std::move(spacing);
        }

        template<typename Writer>
        static void write(Writer& writer, const std::optional<PresetSpacing>& value)
        {
            if (value)
                json_impl<PresetSpacing>::write(writer, *value);
            else
                writer.write_liter("null", 4);
        }
    };
}

// Full projects can still be read as style-only presets; only the explicit
// spacing object opts a preset into replacing layout settings.
struct PresetFile
{
    std::string name_zh;
    std::string name_en;
    TextStyle text_style;
    std::optional<PresetSpacing> spacing;

    void applyTo(GenerateConfig& config) const
    {
        config.text_style = text_style;
        if (spacing)
            spacing->applyTo(config);
    }
};
AJSON(PresetFile, name_zh, name_en, text_style, spacing);

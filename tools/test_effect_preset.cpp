#include "EffectPreset.h"
#include "BuiltinPresets.h"
#include "EditorIO.h"

#include <stdexcept>

namespace
{
    void require(bool value, const char* message)
    {
        if (!value) throw std::runtime_error(message);
    }

    PresetFile parse(const std::string& json)
    {
        PresetFile preset;
        ajson::load_from_buff(preset, json.c_str(), json.size());
        return preset;
    }

    std::string spacingJson(const GenerateConfig& config)
    {
        auto spacing = PresetSpacing::fromConfig(config);
        return editor_io::toJsonString(spacing);
    }

    void checkLegacyPresets()
    {
        GenerateConfig config;
        config.auto_spacing = true;
        config.auto_line_height = true;
        config.glyph_padding_xadvance = 27;
        config.line_spacing = -8;
        config.glyph_padding_yadvance = 3;
        config.mapping_text_spacing = 6;
        config.mapping_effect_scope = "whole_phrase";
        const auto spacing = spacingJson(config);
        for (const auto& json : {
            R"({"text_style":{"font_size":73}})",
            R"({"text_style":{"font_size":73},"spacing":null})",
            R"({"text_style":{"font_size":73},"glyph_padding_xadvance":0,"line_spacing":0})" })
        {
            auto preset = parse(json);
            require(!preset.spacing, "Legacy preset unexpectedly contains spacing");
            preset.applyTo(config);
            require(config.text_style.font_size == 73, "Legacy style was not applied");
            require(spacingJson(config) == spacing,
                "Legacy preset changed project spacing");
            require(!parse(editor_io::toJsonString(preset)).spacing, "Null spacing did not round trip");
        }
    }

    void checkSpacingRoundTripAndRestore()
    {
        GenerateConfig original;
        original.auto_spacing = true;
        original.auto_line_height = true;
        original.glyph_padding_xadvance = 33;
        original.line_spacing = -7;
        original.glyph_padding_yadvance = 4;
        original.mapping_effect_scope = "whole_phrase";
        original.mapping_text_spacing = 9;
        original.text_style.font_size = 81;
        PresetFile saved;
        saved.name_zh = "间距预设";
        saved.name_en = "Spacing preset";
        saved.text_style = original.text_style;
        saved.spacing = PresetSpacing::fromConfig(original);
        auto reopened = parse(editor_io::toJsonString(saved));
        require(reopened.spacing.has_value(), "Saved preset lost spacing");
        require(reopened.name_zh == saved.name_zh && reopened.name_en == saved.name_en,
            "Saved preset lost localized names");

        GenerateConfig target;
        target.pages.emplace_back();
        target.pages[0].text = "Keep these characters";
        target.pages[0].fonts = { "Keep this font" };
        target.output_file = "keep.fnt";
        target.max_width = 1024;
        const auto before = editor_io::toJsonString(target);
        PresetFile undo;
        undo.text_style = target.text_style;
        undo.spacing = PresetSpacing::fromConfig(target);
        reopened.applyTo(target);
        require(spacingJson(target) ==
            editor_io::toJsonString(*saved.spacing), "Saved spacing was not fully applied");
        require(target.text_style.font_size == 81, "Saved style was not applied");
        require(target.pages[0].text == "Keep these characters" &&
            target.pages[0].fonts == std::vector<std::string>{ "Keep this font" } &&
            target.output_file == "keep.fnt" && target.max_width == 1024,
            "Preset replaced content, fonts or output settings");
        undo.applyTo(target);
        require(editor_io::toJsonString(target) == before, "Undo did not restore effects and spacing");
    }

    void checkCyberNeon()
    {
        bool found = false;
        for (const auto& builtin : editor_presets::all())
        {
            auto preset = parse(builtin.json);
            if (std::string(builtin.id) != "cyber_neon")
            {
                require(!preset.spacing, "Unrelated built-in gained spacing overrides");
                continue;
            }
            found = true;
            require(preset.spacing.has_value(), "Cyber Neon is missing spacing settings");
            GenerateConfig config;
            config.auto_spacing = config.auto_line_height = true;
            config.line_spacing = 20;
            config.glyph_padding_yadvance = 8;
            config.mapping_text_spacing = 10;
            config.mapping_effect_scope = "whole_phrase";
            preset.applyTo(config);
            require(!config.auto_spacing && config.glyph_padding_xadvance == 14 &&
                !config.auto_line_height && config.line_spacing == 0 &&
                config.glyph_padding_yadvance == 0 && config.mapping_text_spacing == 0 &&
                config.mapping_effect_scope == "per_character", "Cyber Neon differs from requested spacing");
        }
        require(found, "Cyber Neon preset is missing");
    }
}

int main()
{
    try
    {
        checkLegacyPresets();
        checkSpacingRoundTripAndRestore();
        checkCyberNeon();
        std::cout << "Effect preset tests passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

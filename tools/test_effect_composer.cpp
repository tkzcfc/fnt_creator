#include "EffectComposer.h"
#include "EditorIO.h"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace
{
    void require(bool condition, const char* message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    TextStyle sample()
    {
        TextStyle value;
        value.font_size = 83;
        value.is_bold = true;
        value.is_italic = true;
        value.background_color = "#40506080";
        value.blend_mode = "Clear";
        value.outline_blend_mode = "DstOut";
        value.outline_thickness_render_scale = 4;
        value.outline_effect.effect_type = "linear_gradient";
        value.shadows.resize(6);
        value.outline_shadows.resize(4);
        return value;
    }

    void checkPreservationAndReset()
    {
        TextStyle source = sample();
        const std::string before = editor_io::toJsonString(source);
        QuickEffectOptions options;
        auto result = composeTextEffects(source, options);
        require(editor_io::toJsonString(source) == before, "Composition mutated the source");
        require(result.font_size == 83 && result.is_bold && result.is_italic, "Font properties were replaced");
        require(result.background_color == "#40506080", "Glyph background was replaced");
        require(result.blend_mode == "SrcOver" && result.outline_blend_mode == "SrcOver", "Old blending leaked into composition");
        require(result.effect.effect_type == "none" && result.outline_effect.effect_type == "none", "Old gradients leaked");
        require(result.outline_thickness == 0 && result.shadows.empty() && result.outline_shadows.empty(), "Old layers leaked");
        require(result.outline_thickness_render_scale == 2, "Outline has unexpected thickness scaling");
    }

    void checkIndependentToggles()
    {
        QuickEffectOptions options;
        TextStyle source;
        options.shadow = true;
        auto result = composeTextEffects(source, options);
        require(result.shadows.size() == 1 && result.outline_shadows.empty(), "Shadow needs an outline or produced extra layers");
        require(result.shadows[0].offsetx == 4 && result.shadows[0].offsety == 4, "Unexpected shadow offset");
        options.outline = true;
        result = composeTextEffects(source, options);
        require(result.shadows.empty() && result.outline_shadows.size() == 1, "Outlined shadow is not behind the silhouette");
        options.glow = options.extrusion = true;
        result = composeTextEffects(source, options);
        require(result.outline_shadows.size() == 9, "Glow, shadow and extrusion did not combine");
        require(result.outline_shadows[0].blur_radius == 6 && result.outline_shadows[1].blur_radius == 3, "Glow layers have wrong spread");
        require(result.outline_shadows[3].offsetx == 6 && result.outline_shadows.back().offsetx == 1, "Extrusion was not drawn far-to-near");
    }

    void checkGradientAndRoundTrip()
    {
        QuickEffectOptions options;
        options.gradient = true;
        for (int direction = 0; direction < 3; ++direction)
        {
            options.gradientDirection = direction;
            TextStyle result = composeTextEffects(TextStyle(), options);
            const auto& g = result.effect.linear_gradient;
            require(g.colors.size() == 2 && g.pos == std::vector<float>({0, 1}), "Gradient stops are not valid");
            require((direction == 0 && g.begin.x == g.end.x && g.begin.y < g.end.y)
                || (direction == 1 && g.begin.y == g.end.y && g.begin.x < g.end.x)
                || (direction == 2 && g.begin.x < g.end.x && g.begin.y < g.end.y), "Wrong gradient direction");
            const std::string json = editor_io::toJsonString(result);
            TextStyle reopened;
            ajson::load_from_buff(reopened, json.c_str(), json.size());
            require(editor_io::toJsonString(reopened) == json, "Composed style cannot be saved/reopened unchanged");
        }
    }

    void checkLimits()
    {
        QuickEffectOptions options;
        options.outline = options.shadow = options.glow = options.extrusion = true;
        options.outlineWidth = 100000;
        options.shadowDistance = -100;
        options.shadowDirection = -100;
        options.shadowBlur = std::numeric_limits<float>::quiet_NaN();
        options.glowLayers = 100000;
        options.glowRadius = std::numeric_limits<float>::infinity();
        options.extrusionDepth = 100000;
        options.extrusionDirection = 1000;
        auto result = composeTextEffects(TextStyle(), options);
        require(result.outline_thickness == 30, "Outline not bounded");
        require(result.outline_shadows.size() == 36, "Layer count not bounded");
        for (const auto& layer : result.outline_shadows)
            require(std::isfinite(layer.blur_radius) && layer.blur_radius >= 0 && std::abs(layer.offsetx) <= 32
                && std::abs(layer.offsety) <= 32, "Invalid draft generated unsafe layer values");
    }

    void checkImportDoesNotApply()
    {
        QuickEffectOptions options;
        options.outline = options.shadow = options.glow = options.extrusion = options.gradient = true;
        auto source = composeTextEffects(sample(), options);
        const std::string before = editor_io::toJsonString(source);
        const auto imported = effectComposerFromStyle(source);
        require(editor_io::toJsonString(source) == before, "Import mutated the source");
        require(imported.outline && imported.shadow && imported.glow && imported.extrusion && imported.gradient, "Simple composition was not recognized");
        require(imported.extrusionDepth == 6 && imported.shadowDistance == 4 && imported.glowLayers == 2, "Common values were not imported");
        source.effect.linear_gradient.begin.y = 1;
        source.effect.linear_gradient.end.y = 0;
        const auto reversed = effectComposerFromStyle(source);
        require(reversed.fillColor == options.gradientEndColor && reversed.gradientEndColor == options.fillColor, "Reversed gradient was not preserved visually");
        QuickEffectOptions hard;
        hard.shadow = true;
        hard.shadowBlur = 0;
        auto single = effectComposerFromStyle(composeTextEffects(TextStyle(), hard));
        require(single.shadow && !single.extrusion && single.shadowBlur == 0, "A single hard shadow was mistaken for extrusion");
    }
}

int main()
{
    try
    {
        checkPreservationAndReset();
        checkIndependentToggles();
        checkGradientAndRoundTrip();
        checkLimits();
        checkImportDoesNotApply();
        std::cout << "PASS: composition preserves font properties, combines independent layers, bounds values, imports and round-trips JSON\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}

#include "EffectComposer.h"

#include <algorithm>
#include <cmath>

namespace
{
    constexpr int directions[8][2] = {
        {1, 1}, {0, 1}, {-1, 1}, {1, 0}, {-1, 0}, {1, -1}, {0, -1}, {-1, -1}
    };

    float safeRange(float value, float maximum)
    {
        return std::isfinite(value) ? std::clamp(value, 0.0f, maximum) : 0.0f;
    }

    TextShadow makeShadow(int x, int y, float blur, const std::string& color)
    {
        TextShadow result;
        result.offsetx = x;
        result.offsety = y;
        result.blur_radius = blur;
        result.color = color;
        result.blend_mode = "SrcOver";
        return result;
    }

    int directionIndex(int x, int y)
    {
        const int sx = (x > 0) - (x < 0), sy = (y > 0) - (y < 0);
        for (int i = 0; i < 8; ++i)
            if (directions[i][0] == sx && directions[i][1] == sy)
                return i;
        return 0;
    }
}

TextStyle composeTextEffects(const TextStyle& source, const QuickEffectOptions& options)
{
    TextStyle result = source;
    result.color = options.fillColor;
    result.blend_mode = "SrcOver";
    result.effect = TextEffect();
    result.outline_effect = TextEffect();
    result.outline_blend_mode = "SrcOver";
    result.outline_thickness_render_scale = 2.0f;
    result.outline_thickness = options.outline ? std::clamp(options.outlineWidth, 0, 30) : 0;
    result.outline_color = options.outlineColor;
    result.shadows.clear();
    result.outline_shadows.clear();

    if (options.gradient)
    {
        result.effect.effect_type = "linear_gradient";
        auto& gradient = result.effect.linear_gradient;
        gradient.colors = {options.fillColor, options.gradientEndColor};
        gradient.pos = {0.0f, 1.0f};
        switch (options.gradientDirection)
        {
        case 1: gradient.begin = Position(0, 0.5f); gradient.end = Position(1, 0.5f); break;
        case 2: gradient.begin = Position(0, 0); gradient.end = Position(1, 1); break;
        default: gradient.begin = Position(0.5f, 0); gradient.end = Position(0.5f, 1); break;
        }
    }

    // With an outline, effects come from the outline silhouette and stay behind it.
    // The same simple combination also works with no outline at all.
    auto& layers = result.outline_thickness > 0 ? result.outline_shadows : result.shadows;
    if (options.glow)
    {
        const int count = std::clamp(options.glowLayers, 1, 3);
        const float radius = safeRange(options.glowRadius, 24.0f);
        for (int i = count; i >= 1; --i)
            layers.push_back(makeShadow(0, 0, radius * (float)i / (float)count, options.glowColor));
    }
    if (options.shadow)
    {
        const int direction = std::clamp(options.shadowDirection, 0, 7);
        const int distance = std::clamp(options.shadowDistance, 0, 80);
        layers.push_back(makeShadow(directions[direction][0] * distance,
            directions[direction][1] * distance, safeRange(options.shadowBlur, 30.0f), options.shadowColor));
    }
    if (options.extrusion)
    {
        const int direction = std::clamp(options.extrusionDirection, 0, 7);
        const int depth = std::clamp(options.extrusionDepth, 0, 32);
        // Farthest first, then fill gaps towards the face for a continuous extrusion.
        for (int step = depth; step >= 1; --step)
            layers.push_back(makeShadow(directions[direction][0] * step,
                directions[direction][1] * step, 0.0f, options.extrusionColor));
    }
    return result;
}

QuickEffectOptions effectComposerFromStyle(const TextStyle& style)
{
    QuickEffectOptions result;
    result.fillColor = style.color;
    result.outline = style.outline_thickness > 0;
    result.outlineWidth = std::clamp(style.outline_thickness, 0, 30);
    result.outlineColor = style.outline_color;
    if (style.effect.effect_type == "linear_gradient" && style.effect.linear_gradient.colors.size() >= 2)
    {
        const auto& gradient = style.effect.linear_gradient;
        result.gradient = true;
        result.fillColor = gradient.colors.front();
        result.gradientEndColor = gradient.colors.back();
        const float dx = gradient.end.x - gradient.begin.x;
        const float dy = gradient.end.y - gradient.begin.y;
        result.gradientDirection = std::abs(dx) > 2 * std::abs(dy) ? 1
            : (std::abs(dy) > 2 * std::abs(dx) ? 0 : 2);
        const bool reversed = result.gradientDirection == 1 ? dx < 0 : dy < 0;
        if (reversed)
            std::swap(result.fillColor, result.gradientEndColor);
    }

    int hardLayers = 0, glowLayers = 0;
    auto importLayers = [&](const std::vector<TextShadow>& layers) {
        for (const auto& layer : layers)
        {
            if (layer.offsetx == 0 && layer.offsety == 0 && layer.blur_radius > 0)
            {
                if (!result.glow || layer.blur_radius >= result.glowRadius)
                {
                    result.glowRadius = safeRange(layer.blur_radius, 24);
                    result.glowColor = layer.color;
                }
                result.glow = true;
                ++glowLayers;
            }
            else if (layer.blur_radius > 0)
            {
                result.shadow = true;
                result.shadowDistance = (int)std::min(80.0, std::max(std::abs((double)layer.offsetx), std::abs((double)layer.offsety)));
                result.shadowDirection = directionIndex(layer.offsetx, layer.offsety);
                result.shadowBlur = safeRange(layer.blur_radius, 30);
                result.shadowColor = layer.color;
            }
            else if (layer.offsetx != 0 || layer.offsety != 0)
            {
                ++hardLayers;
                if (!result.extrusion || std::max(std::abs((double)layer.offsetx), std::abs((double)layer.offsety)) > result.extrusionDepth)
                {
                    result.extrusion = true;
                    result.extrusionDepth = (int)std::min(32.0, std::max(std::abs((double)layer.offsetx), std::abs((double)layer.offsety)));
                    result.extrusionDirection = directionIndex(layer.offsetx, layer.offsety);
                    result.extrusionColor = layer.color;
                }
            }
        }
    };
    importLayers(style.shadows);
    importLayers(style.outline_shadows);
    result.glowLayers = std::clamp(glowLayers, 1, 3);
    // A single hard offset is a hard shadow, not a multi-layer extrusion.
    if (hardLayers == 1 && !result.shadow)
    {
        result.shadow = true;
        result.shadowDistance = result.extrusionDepth;
        result.shadowDirection = result.extrusionDirection;
        result.shadowBlur = 0;
        result.shadowColor = result.extrusionColor;
        result.extrusion = false;
    }
    return result;
}

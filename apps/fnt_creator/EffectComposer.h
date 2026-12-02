#pragma once

#include "Common.h"
#include <optional>
#include <string>

// Editor-only draft. Opening a mode never converts an existing project's style.
struct QuickEffectOptions
{
    std::string fillColor = "#FFFFFFFF";
    bool gradient = false;
    std::string gradientEndColor = "#50BFFFFF";
    int gradientDirection = 0; // top-bottom, left-right, top-left to bottom-right
    bool outline = false;
    int outlineWidth = 2;
    std::string outlineColor = "#243047FF";
    bool shadow = false;
    int shadowDistance = 4;
    int shadowDirection = 0; // down-right, down, down-left, right, left, up-right, up, up-left
    float shadowBlur = 3.0f;
    std::string shadowColor = "#000000A0";
    bool glow = false;
    float glowRadius = 6.0f;
    int glowLayers = 2;
    std::string glowColor = "#40BFFFFF";
    bool extrusion = false;
    int extrusionDepth = 6;
    int extrusionDirection = 0;
    std::string extrusionColor = "#263665FF";
};

struct EffectComposerState
{
    int mode = 0; // one-click presets, simple composer, individual controls
    bool keepPresetFontSize = true;
    std::string presetFilter;
    QuickEffectOptions draft;
    std::optional<TextStyle> beforeApply;
};

// Replace effect layers only; keep size, font selection flags and glyph background.
// No UI/global state is read, so the output can be tested and saved as normal text_style.
TextStyle composeTextEffects(const TextStyle& source, const QuickEffectOptions& options);
// Explicitly import common properties into a draft. Arbitrary custom layer stacks are simplified.
QuickEffectOptions effectComposerFromStyle(const TextStyle& style);

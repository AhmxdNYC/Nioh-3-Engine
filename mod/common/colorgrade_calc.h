// colorgrade_calc.h - [Look] color filter presets (human #194016, TASK #194017; was Nioh3EngineFix/src/colorgrade.h). Pure math owned
// by Color Filters (mod/colorfilters: its service hands it out, shared/abi/colorfilters_abi.h); here in mod/common because the
// shader-patch test (dxbcpatch_test) builds its fixtures from the same presets. Settings, preset table and the shader
// macros for the grade compiled into the game's LUT composite (gpu-shaders/post/src/ColorGrade.hlsli, mkgrade.py).
// Design and hook point: notes/colorfilter-194017.md. Default Filter = 0 (Off): the game's own shader stays bound.
//
// The preset numbers must equal mkgrade.py PRESETS (colorgrade_test.cpp checks the strings both produce).
#pragma once
#include <cstdio>
#include <cstring>

namespace colorgrade {

enum Filter : int { kOff = 0, kVivid = 1, kCinematic = 2, kWarm = 3, kCold = 4, kCustom = 5, kFilterCount = 6 };
inline const char* const kFilterNames[kFilterCount] = {"Off", "Vivid", "Cinematic", "Warm", "Cold", "Custom"};

// One grade setting. Neutral = {1, 1, 0, 0, 0, {0,0,0}, {0,0,0}}.
struct Grade {
    float sat = 1.0f, contrast = 1.0f, bright = 0.0f, warm = 0.0f, black = 0.0f;
    float shadow[3] = {0, 0, 0}, highlight[3] = {0, 0, 0};
};

inline Grade Preset(int f) {
    Grade g;
    switch (f) {
        case kVivid: g.sat = 1.25f; g.contrast = 1.08f; g.black = 0.01f; break;
        case kCinematic:
            g.sat = 0.92f; g.contrast = 1.12f; g.black = 0.02f;
            g.shadow[0] = -0.02f; g.shadow[1] = 0.005f; g.shadow[2] = 0.03f;
            g.highlight[0] = 0.03f; g.highlight[1] = 0.01f; g.highlight[2] = -0.025f;
            break;
        case kWarm: g.warm = 0.6f; g.sat = 1.05f; break;
        case kCold: g.warm = -0.6f; g.sat = 0.95f; break;
        default: break;  // Off / Custom start neutral
    }
    return g;
}

// Menu sliders (ints saved in the ini), applied on top of the preset: saturation and contrast in percent, brightness in
// hundredths, warmth in tenths. Custom = neutral + sliders; a preset + sliders = that preset, tuned.
struct Settings {
    int filter = kOff;
    int saturation = 0;  // -50..50 -> sat * (1 + s/100)
    int contrast = 0;    // -30..30 -> contrast * (1 + c/100)
    int brightness = 0;  // -10..10 -> bright + b/100
    int warmth = 0;      // -10..10 -> warm + w/10
    int sharpen = 0;     // 0..100 (TASK #194554): CAS-style sharpen strength in %, 0 = none
};

inline int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

inline Settings Sanitize(Settings s) {
    s.filter = Clamp(s.filter, 0, kFilterCount - 1);
    s.saturation = Clamp(s.saturation, -50, 50);
    s.contrast = Clamp(s.contrast, -30, 30);
    s.brightness = Clamp(s.brightness, -10, 10);
    s.warmth = Clamp(s.warmth, -10, 10);
    s.sharpen = Clamp(s.sharpen, 0, 100);
    return s;
}

// Off with every slider at 0 = no grade at all (stock shader bound). Sliders alone turn the filter on as Custom.
inline bool Active(const Settings& in) {
    const Settings s = Sanitize(in);
    return s.filter != kOff || s.saturation || s.contrast || s.brightness || s.warmth || s.sharpen;
}

inline Grade Resolve(const Settings& in) {
    const Settings s = Sanitize(in);
    Grade g = Preset(s.filter == kOff ? kCustom : s.filter);
    g.sat *= 1.0f + s.saturation / 100.0f;
    g.contrast *= 1.0f + s.contrast / 100.0f;
    g.bright += s.brightness / 100.0f;
    g.warm += s.warmth / 10.0f;
    return g;
}

// HLSL macro values for D3DCompile (and for the test: same text mkgrade.py writes). %.4g keeps them short and exact
// for the table values above.
struct Macros {
    char sat[24], contrast[24], bright[24], warm[24], black[24], shadow[64], highlight[64];
};
inline void ToMacros(const Grade& g, Macros& m) {
    snprintf(m.sat, sizeof m.sat, "%.4g", g.sat);
    snprintf(m.contrast, sizeof m.contrast, "%.4g", g.contrast);
    snprintf(m.bright, sizeof m.bright, "%.4g", g.bright);
    snprintf(m.warm, sizeof m.warm, "%.4g", g.warm);
    snprintf(m.black, sizeof m.black, "%.4g", g.black);
    snprintf(m.shadow, sizeof m.shadow, "float3(%.4g,%.4g,%.4g)", g.shadow[0], g.shadow[1], g.shadow[2]);
    snprintf(m.highlight, sizeof m.highlight, "float3(%.4g,%.4g,%.4g)", g.highlight[0], g.highlight[1], g.highlight[2]);
}

}  // namespace colorgrade

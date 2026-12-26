// vrs_config.h - the [Perf] Vrs* keys (names and shipped defaults) and the Handheld preset rule, read in one place (M5 F6).
// Raw ini values: each user applies the limits of vrs_limits.h. Include after <windows.h>.
#pragma once
#include "vrs_limits.h"
#include "extraperf.h"

namespace vrscfg {

struct Ini {
    int mode = 0;          // [Perf] VrsCeiling (0 off, 1 2x2, 2 4x4, 3 selective)
    int layouts = 7;       // [Perf] VrsLayouts
    int rate = 0;          // [Perf] VrsRate
    bool skip = true;      // [Perf] VrsSkipSkinned
    bool keep = true;      // [Perf] VrsKeepCharacters
    int wide = 0;          // [Perf] VrsWideExclude
    bool motion = false;   // [Perf] VrsGBufferMotion1x1
    bool light = true;    // [Perf] VrsLight
    bool report = false;   // [Perf] VrsReport (debug)
    int shadowBlur = 0;    // [Perf] VrsShadowBlur (0 off, 1 1x2, 2 2x2)
    int preset = 0;        // [ExtraPerf] Preset
};

inline Ini Read(const wchar_t* ini) {
    Ini r;
    r.mode = (int)GetPrivateProfileIntW(L"Perf", L"VrsCeiling", 0, ini);
    r.layouts = (int)GetPrivateProfileIntW(L"Perf", L"VrsLayouts", 7, ini);
    r.rate = (int)GetPrivateProfileIntW(L"Perf", L"VrsRate", 0, ini);
    r.skip = GetPrivateProfileIntW(L"Perf", L"VrsSkipSkinned", 1, ini) != 0;
    r.keep = GetPrivateProfileIntW(L"Perf", L"VrsKeepCharacters", 1, ini) != 0;
    r.wide = (int)GetPrivateProfileIntW(L"Perf", L"VrsWideExclude", 0, ini);
    r.motion = GetPrivateProfileIntW(L"Perf", L"VrsGBufferMotion1x1", 0, ini) != 0;
    r.light = GetPrivateProfileIntW(L"Perf", L"VrsLight", 1, ini) != 0;
    r.report = GetPrivateProfileIntW(L"Perf", L"VrsReport", 0, ini) != 0;
    r.shadowBlur = (int)GetPrivateProfileIntW(L"Perf", L"VrsShadowBlur", 0, ini);
    r.preset = (int)GetPrivateProfileIntW(L"ExtraPerf", L"Preset", 0, ini);
    return r;
}

// #150301: [ExtraPerf] Preset 6 (Handheld max fps) includes World shading (mode 1, wide exclude kHandheldVrsWide = every
// draw, #150469) when the ini leaves VRS off; an explicit VrsCeiling 1-3 wins. "Off" is the clamped mode (boot read).
inline bool PresetTurnsOn(const Ini& r) { return Mode(r.mode) == 0 && extraperf::PresetWantsWorldShading(r.preset); }
constexpr int kPresetMode = 1;
constexpr int kPresetWide = extraperf::kHandheldVrsWide;

}  // namespace vrscfg

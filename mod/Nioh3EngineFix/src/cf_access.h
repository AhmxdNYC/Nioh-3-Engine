// cf_access.h - EngineFix shim for Nioh3ColorFilters.dll (TASK #196173).
// Included instead of colorgrade.h. A missing DLL leaves the filter off (one log line from SetLog).
#pragma once
#include <windows.h>
#include "../../shared/cf_abi.h"
#include "../../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)

namespace colorgrade {

enum Filter : int { kOff = 0, kVivid = 1, kCinematic = 2, kWarm = 3, kCold = 4, kCustom = 5, kFilterCount = 6 };

struct Settings {
    int filter = kOff;
    int saturation = 0;
    int contrast = 0;
    int brightness = 0;
    int warmth = 0;
    int sharpen = 0;
};

struct Grade {
    float sat = 1.f, contrast = 1.f, bright = 0.f, warm = 0.f, black = 0.f;
    float shadow[3] = {}, highlight[3] = {};
};

inline const char* const kFilterNamesLocal[kFilterCount] = {"Off", "Vivid", "Cinematic", "Warm", "Cold", "Custom"};
inline const char* const* kFilterNames = kFilterNamesLocal;
inline ColorFiltersApi* g_cf_api = nullptr;
inline int g_cf_state = 0;  // 0 unknown, 1 bound, 2 missing or wrong version
inline void (*g_cf_log)(const char*) = nullptr;

inline void SetLog(void (*fn)(const char*)) { g_cf_log = fn; }

inline void Ensure() {
    if (g_cf_state) return;
    HMODULE h = GetModuleHandleW(L"Nioh3ColorFilters.dll");
    if (!h) h = N3ModA("Nioh3ColorFilters");
    using GetFn = ColorFiltersApi* (*)();
    auto get = h ? (GetFn)GetProcAddress(h, "Nioh3ColorFilters_GetApi") : nullptr;
    ColorFiltersApi* api = get ? get() : nullptr;
    if (!api || api->version != N3_COLORFILTERS_VERSION || !api->Active || !api->Sanitize || !api->Resolve) {
        g_cf_state = 2;
        if (g_cf_log)
            g_cf_log(api ? "COLOR FILTER: Nioh3ColorFilters.dll table version differs; the filter stays off"
                         : "COLOR FILTER: Nioh3ColorFilters.dll is not loaded; the filter stays off");
        return;
    }
    g_cf_api = api;
    if (api->filterNames) kFilterNames = api->filterNames;
    g_cf_state = 1;
}

inline bool Bound() { Ensure(); return g_cf_state == 1; }

inline CfSettings ToCf(const Settings& s) {
    CfSettings c{s.filter, s.saturation, s.contrast, s.brightness, s.warmth, s.sharpen};
    return c;
}
inline Settings FromCf(const CfSettings& c) {
    Settings s;
    s.filter = c.filter; s.saturation = c.saturation; s.contrast = c.contrast;
    s.brightness = c.brightness; s.warmth = c.warmth; s.sharpen = c.sharpen;
    return s;
}
inline int ClampI(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

inline Settings Sanitize(Settings s) {
    Ensure();
    if (g_cf_api) {
        CfSettings c = ToCf(s);
        g_cf_api->Sanitize(&c);
        return FromCf(c);
    }
    s.filter = ClampI(s.filter, 0, kFilterCount - 1);
    s.saturation = ClampI(s.saturation, -50, 50);
    s.contrast = ClampI(s.contrast, -30, 30);
    s.brightness = ClampI(s.brightness, -10, 10);
    s.warmth = ClampI(s.warmth, -10, 10);
    s.sharpen = ClampI(s.sharpen, 0, 100);
    return s;
}

inline bool Active(const Settings& in) {
    Ensure();
    if (!g_cf_api) return false;
    CfSettings c = ToCf(in);
    return g_cf_api->Active(&c) != 0;
}

inline Grade Resolve(const Settings& in) {
    Grade g;
    Ensure();
    if (!g_cf_api) return g;
    CfSettings c = ToCf(in);
    CfGrade o{};
    g_cf_api->Resolve(&c, &o);
    g.sat = o.sat; g.contrast = o.contrast; g.bright = o.bright; g.warm = o.warm; g.black = o.black;
    for (int i = 0; i < 3; ++i) { g.shadow[i] = o.shadow[i]; g.highlight[i] = o.highlight[i]; }
    return g;
}

}  // namespace colorgrade

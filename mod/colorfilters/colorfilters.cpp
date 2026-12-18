// Nioh3ColorFilters.dll (TASK #196173). Presets and slider math live here.
// The loader maps this before EngineFix, because EngineFix reads the table while it starts.
// The PSO hook and the shader patch stay in EngineFix. This DLL does not patch game code.
#include "../Nioh3EngineFix/src/colorgrade.h"
#include "../shared/cf_abi.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static CfSettings FromGrade(const colorgrade::Settings& s) {
    CfSettings c{s.filter, s.saturation, s.contrast, s.brightness, s.warmth, s.sharpen};
    return c;
}
static colorgrade::Settings ToGrade(const CfSettings& c) {
    colorgrade::Settings s;
    s.filter = c.filter; s.saturation = c.saturation; s.contrast = c.contrast;
    s.brightness = c.brightness; s.warmth = c.warmth; s.sharpen = c.sharpen;
    return s;
}

static int CfActive(const CfSettings* s) {
    return colorgrade::Active(s ? ToGrade(*s) : colorgrade::Settings{}) ? 1 : 0;
}
static void CfSanitize(CfSettings* s) {
    if (!s) return;
    *s = FromGrade(colorgrade::Sanitize(ToGrade(*s)));
}
static void CfResolve(const CfSettings* s, CfGrade* out) {
    if (!out) return;
    const colorgrade::Grade g = colorgrade::Resolve(s ? ToGrade(*s) : colorgrade::Settings{});
    out->sat = g.sat; out->contrast = g.contrast; out->bright = g.bright; out->warm = g.warm; out->black = g.black;
    for (int i = 0; i < 3; ++i) { out->shadow[i] = g.shadow[i]; out->highlight[i] = g.highlight[i]; }
}

static ColorFiltersApi g_api;

extern "C" __declspec(dllexport) ColorFiltersApi* Nioh3ColorFilters_GetApi(void) {
    g_api.version = N3_COLORFILTERS_VERSION;
    g_api.filterCount = colorgrade::kFilterCount;
    g_api.filterNames = colorgrade::kFilterNames;
    g_api.Active = CfActive;
    g_api.Sanitize = CfSanitize;
    g_api.Resolve = CfResolve;
    return &g_api;
}

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    (void)api;
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}

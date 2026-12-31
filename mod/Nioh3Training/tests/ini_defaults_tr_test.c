/* TASK #142228: Nioh3Training's shipped-defaults table against every release ini (mod/shared/tests/ini_defaults_test_body.h: what, build, run). */
#include "../../common/ini_defaults_gen.h"
#define MODNAME L"Nioh3Training"
#include "../../shared/tests/ini_defaults_test_body.h"

static void ModCase(const wchar_t* hist, const wchar_t* ini) {
    wchar_t src[MAX_PATH], v[512];
    _snwprintf(src, MAX_PATH, L"%ls\\v1.8.47\\Nioh3Training.ini", hist);
    assert(CopyFileW(src, ini, FALSE));
    Get(ini, L"StyleMeter", L"DisplacePts", v, 512); assert(!wcscmp(v, L"80"));
    IniDefaultsApply(ini, kIniDefaults, INI_DEFAULTS_N, INI_DEFAULTS_REV, L);
    Get(ini, L"StyleMeter", L"DisplacePts", v, 512); assert(!wcscmp(v, L"100"));
    Get(ini, L"StyleMeter", L"DecayLowPct", v, 512); assert(!wcscmp(v, L"78"));
    wprintf(L"v1.8.47 ini: DisplacePts 80 -> 100, DecayLowPct 60 -> 78\n");
}

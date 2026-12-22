/* TASK #142228: Nioh3BossRematch's shipped-defaults table against every release ini (mod/shared/tests/ini_defaults_test_body.h: what, build, run). */
#include "../../boss_rematch/common/ini_defaults_gen.h"
#define MODNAME L"Nioh3BossRematch"
#include "../../shared/tests/ini_defaults_test_body.h"

static void ModCase(const wchar_t* hist, const wchar_t* ini) {
    wchar_t src[MAX_PATH], v[512];
    /* the reported gap: an untouched v1.8.49 ini gets the v1.8.50 soul core settings */
    _snwprintf(src, MAX_PATH, L"%ls\\v1.8.49\\Nioh3BossRematch.ini", hist);
    assert(CopyFileW(src, ini, FALSE));
    Get(ini, L"Spirit", L"SealExitAfterShotMs", v, 512); assert(!wcscmp(v, L"700"));
    IniDefaultsApply(ini, kIniDefaults, INI_DEFAULTS_N, INI_DEFAULTS_REV, L);
    Get(ini, L"Spirit", L"SealExitAfterShotMs", v, 512); assert(!wcscmp(v, L"0"));
    Get(ini, L"Spirit", L"FormCoreSpeed", v, 512); assert(!wcscmp(v, Find(L"FormCoreSpeed")->now));
    Get(ini, L"Spirit", L"FormCoresMove", v, 512); assert(!wcscmp(v, Find(L"FormCoresMove")->now));
    wprintf(L"v1.8.49 ini: SealExitAfterShotMs 700 -> 0, FormCoreSpeed %ls, FormCoresMove %ls\n", Find(L"FormCoreSpeed")->now, Find(L"FormCoresMove")->now);
}

// Nioh3ModCombos.dll - Mod Combos: switches for the bonuses two mods give together (Combo= in their manifests), all at once or one by one.
//
// The list and the switches are Core's (service "combos", shared/abi/combos_abi.h): this mod shows them, saves the player's choices and sets
// them. No mod knows it and it knows no mod: without it, or while it is off, every combo is as its mods' own inis say. It reads and changes
// nothing in the game.
//
// Where a value is: "All" and "ModA+ModB" in this mod's ini. A combo with settings (the manifests' ForCombo= rows) has them, and its own switch if
// it has one, in the ini of the mod that declares them: that mod reads them there, with or without this one.
//
// Threads: the page sets a value at once (render thread). A thread of its own writes the changed keys to the inis and reads a file again
// when Mod Forge or a text editor changed it.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../shared/start_line.h"
#include "mc_calc.h"
#include "mc_pages.h"

#define MC_MOD "ModCombos"
#define MC_SECTION "Combos"
#define MC_LOG(...) g_core->log(MC_MOD, N3_LOG_INFO, __VA_ARGS__)

typedef struct McFile { const wchar_t* path; FILETIME time; DWORD size; int read; } McFile;
typedef struct McValue {
    McFile* file;
    wchar_t section[68], key[MC_KEY];
    int def, lo, hi;
    int val;
    int changed;  // the ini does not have it yet
    int old;      // the combo's switch was in this mod's ini before it was in its mod's: that line goes once the value is written
} McValue;

static const Nioh3CoreApi* g_core;
static const N3CombosApi* g_combos;
static wchar_t g_ini[MAX_PATH];
static HANDLE g_wake;
static SRWLOCK g_lock = SRWLOCK_INIT;  // the values and g_on
static McValue* g_val;                 // [0] = all combos, then the switches of Core's list, then its settings
static N3ComboSetting* g_set;          // the settings without the switches; g_set[k] is g_val[1 + g_n + k]
static int* g_sw;                      // for each combo: Core's index of its own switch, -1 = it has none
static int g_n, g_ns;                  // combos, settings
static McFile* g_file;
static int g_nf;
static int g_on = 1;                   // this mod's own switch on the Mods page

static void McApply(void) {  // under g_lock
    for (int i = 0; i < g_n; ++i) {
        N3ComboInfo c = {sizeof c};
        const int want = McWant(g_on, g_val[0].val, g_val[i + 1].val);
        if (g_combos->get(i, &c) && c.on != want) g_combos->set(c.mod, c.partner, want);
    }
}
static int McValueOf(int i) {
    AcquireSRWLockShared(&g_lock);
    const int v = g_val[i].val;
    ReleaseSRWLockShared(&g_lock);
    return v;
}
static void McPut(int i, int v) {
    AcquireSRWLockExclusive(&g_lock);
    g_val[i].val = v;
    g_val[i].changed = 1;
    McApply();
    ReleaseSRWLockExclusive(&g_lock);
    SetEvent(g_wake);
}
static int McAll(void) { return McValueOf(0); }
static int McOwn(int i) { return McValueOf(i + 1); }
static int McCount(void) { return g_n; }
static int McGet(int i, N3ComboInfo* out) { return g_combos->get(i, out); }
static void McSet(int i, int on) { McPut(i + 1, on); }
static int McSettingCount(void) { return g_ns; }
static const N3ComboSetting* McSetting(int k) { return &g_set[k]; }
static int McSettingValue(int k) { return McValueOf(1 + g_n + k); }
static void McSettingPut(int k, int v) { McPut(1 + g_n + k, v); }
static const char* McSwitchHelp(int i) {
    static N3ComboSetting s;  // under the kit's lock, as the only caller
    s.size = sizeof s;
    return g_sw[i] >= 0 && g_combos->setting(g_sw[i], &s) ? s.help : "";
}
static int McTotal(void) { return 1 + g_n + g_ns; }

static void McOldKey(int i, wchar_t out[MC_KEY]) {  // "ModA+ModB" of combo i
    N3ComboInfo c = {sizeof c};
    char key[MC_KEY] = "";
    if (g_combos->get(i, &c)) McKey(c.mod, c.partner, key);
    MultiByteToWideChar(CP_UTF8, 0, key, -1, out, MC_KEY);
}
static void McSave(void) {  // only what the player changed; a file somebody holds is tried again
    static int said;
    for (int i = 0; i < McTotal(); ++i) {
        McValue* const v = &g_val[i];
        wchar_t text[16];
        AcquireSRWLockExclusive(&g_lock);
        const int want = v->changed, val = v->val;
        v->changed = 0;
        ReleaseSRWLockExclusive(&g_lock);
        if (!want) continue;
        _snwprintf(text, 16, L"%d", val);
        if (WritePrivateProfileStringW(v->section, v->key, text, v->file->path)) {
            said = 0;
            MC_LOG("[%ls] %ls = %d", v->section, v->key, val);
            if (v->old) {
                wchar_t key[MC_KEY];
                McOldKey(i - 1, key);
                v->old = !WritePrivateProfileStringW(L"" MC_SECTION, key, NULL, g_ini);
            }
            continue;
        }
        if (!said++) MC_LOG("the ini with [%ls] %ls could not be written (error %lu), trying again", v->section, v->key, GetLastError());
        AcquireSRWLockExclusive(&g_lock);
        v->changed = 1;
        ReleaseSRWLockExclusive(&g_lock);
    }
}
static void McLoad(void) {
    int any = 0;
    for (int f = 0; f < g_nf; ++f) {
        McFile* const at = &g_file[f];
        WIN32_FILE_ATTRIBUTE_DATA a;
        memset(&a, 0, sizeof a);
        GetFileAttributesExW(at->path, GetFileExInfoStandard, &a);
        if (at->read && a.nFileSizeLow == at->size && !memcmp(&a.ftLastWriteTime, &at->time, sizeof at->time)) continue;
        any = at->read = 1; at->size = a.nFileSizeLow; at->time = a.ftLastWriteTime;  // taken first: a write in between is seen next time
        for (int i = 0; i < McTotal(); ++i) {
            McValue* const v = &g_val[i];
            if (v->file != at) continue;
            const int got = McFit((int)GetPrivateProfileIntW(v->section, v->key, v->def, at->path), v->lo, v->hi);
            AcquireSRWLockExclusive(&g_lock);
            if (!v->changed) v->val = got;
            ReleaseSRWLockExclusive(&g_lock);
        }
    }
    if (!any) return;
    AcquireSRWLockExclusive(&g_lock);
    McApply();
    ReleaseSRWLockExclusive(&g_lock);
}
// Once: a combo that was switched here before it had its own switch. Off stays off; the old line is not read again.
static void McCarryOver(void) {
    for (int i = 0; i < g_n; ++i) {
        wchar_t key[MC_KEY], was[8];
        if (g_sw[i] < 0) continue;
        McOldKey(i, key);
        if (!GetPrivateProfileStringW(L"" MC_SECTION, key, L"", was, 8, g_ini)) continue;
        if (was[0] != L'0') { WritePrivateProfileStringW(L"" MC_SECTION, key, NULL, g_ini); continue; }
        g_val[i + 1].val = 0;
        g_val[i + 1].changed = g_val[i + 1].old = 1;
    }
}
static McFile* McFileOf(const wchar_t* path) {
    for (int i = 0; i < g_nf; ++i) if (!_wcsicmp(g_file[i].path, path)) return &g_file[i];
    g_file[g_nf].path = path;
    return &g_file[g_nf++];
}
static void McInit(McValue* v, const wchar_t* path, const char* section, const char* key, int def, int lo, int hi) {
    v->file = McFileOf(path);
    MultiByteToWideChar(CP_UTF8, 0, section, -1, v->section, 68);
    MultiByteToWideChar(CP_UTF8, 0, key, -1, v->key, MC_KEY);
    v->val = v->def = def; v->lo = lo; v->hi = hi;
}
static int McBuild(void) {
    const N3CombosApi* const two = (const N3CombosApi*)N3SvcGet(g_core, N3_COMBOS_SVC, 2);  // NULL: a Core without settings
    const int n = g_combos->count(), all = two ? two->setting_count() : 0;
    McValue* const val = (McValue*)calloc((size_t)(1 + n + all), sizeof *val);
    g_set = (N3ComboSetting*)calloc((size_t)all + 1, sizeof *g_set);
    g_sw = (int*)calloc((size_t)n + 1, sizeof *g_sw);
    g_file = (McFile*)calloc((size_t)all + 1, sizeof *g_file);
    g_wake = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (!val || !g_set || !g_sw || !g_file || !g_wake) return 0;
    McInit(&val[0], g_ini, MC_SECTION, "All", 1, 0, 1);
    for (int i = 0; i < n; ++i) {
        N3ComboInfo c = {sizeof c};
        char key[MC_KEY] = "";
        g_sw[i] = -1;
        if (!g_combos->get(i, &c)) continue;
        McKey(c.mod, c.partner, key);
        McInit(&val[i + 1], g_ini, MC_SECTION, key, 1, 0, 1);
        for (int k = 0; k < all; ++k) {
            N3ComboSetting s = {sizeof s};
            if (!two->setting(k, &s) || McCmp(s.mod, c.mod) || McCmp(s.partner, c.partner)) continue;
            if (s.kind == N3COMBO_SET_SWITCH) {
                g_sw[i] = k;
                McInit(&val[i + 1], s.ini, s.section, s.key, s.def, 0, 1);
            } else {
                McInit(&val[1 + n + g_ns], s.ini, s.section, s.key, s.def, s.lo, s.hi);
                g_set[g_ns++] = s;
            }
        }
    }
    g_n = n;
    g_val = val;
    return 1;
}
// "Reset this page" (1): every row of the tab. "Reset this mod" (0): what is in this mod's own ini and no manifest row; the other rows count at the mod they belong to
static int McResets(int32_t page, int i) { return g_val[i].val != g_val[i].def && (page || (i && i <= g_n && g_sw[i - 1] < 0)); }
static int32_t McDiffer(int32_t page) {
    int k = 0;
    AcquireSRWLockShared(&g_lock);
    for (int i = 0; i <= g_n + g_ns; ++i) k += McResets(page, i);
    ReleaseSRWLockShared(&g_lock);
    return k;
}
static int32_t McReset(int32_t page) {
    for (int i = 0; i <= g_n + g_ns; ++i) if (McResets(page, i)) McPut(i, g_val[i].def);
    return 0;
}
static const N3ResetOwner kResetOwner = {sizeof kResetOwner, 0, MC_MOD, "Mod Combos", NULL, McDiffer, McReset, NULL};
static DWORD WINAPI McThread(LPVOID p) {
    (void)p;
    for (;;) {
        WaitForSingleObject(g_wake, 500);
        McSave();
        McLoad();
    }
}

// The switch on the Mods page, live: off = as without this mod. The choices stay.
__declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    if (!g_val) return;
    AcquireSRWLockExclusive(&g_lock);
    g_on = on != 0;
    McApply();
    ReleaseSRWLockExclusive(&g_lock);
}

__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    HMODULE self = NULL;
    N3_START_CORE(api);
    if (!NIOH3_CORE_HAS_V4(api)) return N3_CANNOT_WORK(api, "Core.dll is too old");
    g_core = api;
    g_combos = (const N3CombosApi*)N3SvcGet(api, N3_COMBOS_SVC, 1);
    if (!g_combos) return N3_CANNOT_WORK(api, "Core.dll has no list of mod combos");
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(const void*)&McThread, &self);
    GetModuleFileNameW(self, g_ini, MAX_PATH);
    { wchar_t* const e = wcsrchr(g_ini, L'\\'); _snwprintf(e ? e + 1 : g_ini, MAX_PATH - (e ? (size_t)(e + 1 - g_ini) : 0), L"%ls", L"Nioh3ModCombos.ini"); }
    { const volatile long* const on = api->mod_flag(MC_MOD); g_on = !on || *on; }
    if (!McBuild()) return N3_CANNOT_WORK(api, "out of memory");
    McCarryOver();
    McLoad();  // before the other mods start asking
    { int off = 0; for (int i = 1; i <= g_n; ++i) off += !g_val[i].val; MC_LOG("%d combos, all combos %s, %d of them switched off, %d settings", g_n, g_val[0].val ? "on" : "off", off, g_ns); }
    const HANDLE t = CreateThread(NULL, 0, McThread, NULL, 0, NULL);
    if (t) CloseHandle(t); else return N3_CANNOT_WORK(api, "its thread did not start");
    g_mcp = (McPageData){McCount, McGet, McOwn, McAll, McSet, McSwitchHelp, McSettingCount, McSetting, McSettingValue, McSettingPut};
    n3pk_init(&g_mcpKit, &kMcpDef);
    if (!N3ResetStart(&g_mcpKit.reset, api, &kResetOwner)) MC_LOG(N3_RESET_NONE);
    api->svc_publish("page.ModCombos", N3PAGES_VERSION, &McPages_provider, (uint32_t)sizeof McPages_provider, MC_MOD);
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}

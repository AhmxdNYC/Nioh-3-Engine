// Nioh3Weather.dll - standalone Weather & Time of Day module (split out of Nioh3Training).
// Owns the RenderFrameSettingsApply 0x39B67D -> 0x39BEA4 hook so Time of Day & Weather work
// independently even when Training & Practice Suite is disabled.
//
// Exports:
//   Nioh3Weather_Get(int what)                      what = 12 (TimeOfDay 0..48) or 13 (Weather 0..5)
//   Nioh3Weather_Set(int what, int value, int save) sets live value and persists to Nioh3Weather.ini
//   Nioh3Mod_Init(const void* api)                  Layout-2 module entrypoint (returns 7)
//
// Reads Nioh3Weather.ini in its own folder (Mods/Weather/Nioh3Weather.ini). Until [Weather] Migrated=1 is in it,
// the first boot takes any saved [Practice] TimeOfDayMin / Weather from Mods/Training/Nioh3Training.ini or root
// Nioh3Training.ini (Mod Forge may have written Nioh3Weather.ini with Stock defaults already), then deletes those
// keys from the Training ini so no stale sky stays behind. Training has no sky code of its own (#204526).
//
// Boot order (#204525 item 1): GrInit in DllMain (PE header only); the worker waits until the hook site's raw bytes
// show .text is decrypted (GrCodeReady never caches a lookup), then GrVerify fills the RVA table, and only then
// does any Grva() run. A Grva() before decryption on an unknown build (DLC2) would cache 0 for good.
// If the hook cannot be installed on this game version, Get/Set return -2: the menu shows it as off and saves nothing.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include "../common/gamerva.h"
#include "../shared/hookchain.h"
#include "../common/mod_base.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../shared/pattern_skip.h"
#include "../practice/practice_stats.h"

typedef void (*WxEnvFn)(uint64_t);

static volatile LONG g_wx_tod = 0;      // 0 = Stock, 1..48 = 0:00..23:30 (30-min steps)
static volatile LONG g_wx_preset = 0;   // 0 = Stock, 1 Clear, 2 Overcast, 3 Rain, 4 Storm, 5 Snow
static volatile LONG g_wx_hooked = 0;   // 0 = not tried, 1 = installed, 2 = failed
static volatile LONG g_wx_ready = 0;    // 1 once .text is decrypted and GrVerify ran: Grva() is safe from then on
static volatile LONG g_wx_logs = 0;
static volatile LONG g_wx_saving = 0;
static int g_wx_evOk = -1;
static uint64_t g_wx_S = 0;
static PstEnvField g_wx_fTod, g_wx_fWx[PS_EF_N];
static char g_wx_ini[MAX_PATH];
static ULONGLONG g_wx_iniStamp = 0;

static uint8_t* WxNearPage(void* site) {
    uint8_t* s = 0;
    for (uintptr_t a = ((uintptr_t)site - 0x70000000) & ~0xFFFFull;
         a < (uintptr_t)site + 0x70000000 && !s; a += 0x10000) {
        s = (uint8_t*)VirtualAlloc((void*)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    }
    return s;
}

static uint8_t* WxEmitMovRax(uint8_t* p, uint64_t v) {
    *p++ = 0x48; *p++ = 0xB8;
    memcpy(p, &v, 8);
    return p + 8;
}

static int WxPatchCall(uint8_t* site, uintptr_t expect, uint8_t* stub) {
    if (site[0] != 0xE8 || (uintptr_t)(site + 5) + *(int32_t*)(site + 1) != expect) {
        Log("WEATHER hook 39B67D at %llX: bytes differ, not hooked", (unsigned long long)((uintptr_t)site - B));
        PSkip_Off("Weather", "hook env 39B67D", "Weather");
        return 0;
    }
    int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(site + 5));
    DWORD old = 0;
    VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old);
    InterlockedExchange((volatile LONG*)(site + 1), rel);
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    return 1;
}

static __attribute__((noinline)) uint64_t WxEnvObj(void) {
    uint64_t g = 0, o = 0, S = 0;
    if (GrRd64(Grva(0x4751490), &g) && g && Rd64(g, &o) && o) Rd64(o + 0x28, &S);
    return S;
}

static __attribute__((noinline)) int WxEnvEvent(void) {
    __try {
        if (g_wx_evOk != 1) return 1;  // checked in WxHookInstall; unknown event state never allows an override
        return ((uint8_t (*)(void))(B + Grva(0xDA7C0)))() != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
}

static __attribute__((noinline)) void WxField1(uint64_t S, uint32_t off, PstEnvField* e, int on, float want, const char* name) {
    volatile float* p = (volatile float*)(S + off);
    __try {
        const float cur = *p;
        if (on) {
            if (!e->wrote && !PstEnvSane(cur)) return;
            const uint32_t first = !e->wrote;
            *p = PstEnvApply(e, cur, want);
            if (first && InterlockedIncrement(&g_wx_logs) <= 60)
                Log("WEATHER: %s S+%X %.4f -> %.4f (override on)", name, off, cur, want);
        } else if (e->wrote) {
            float o = 0;
            const float last = e->last;
            if (PstEnvRelease(e, cur, &o)) *p = o;
            if (InterlockedIncrement(&g_wx_logs) <= 60)
                Log("WEATHER: %s S+%X back to Stock (now %.4f, last %.4f)", name, off, cur, last);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        e->wrote = 0;
    }
}

static __attribute__((noinline)) void WxApplyAll(uint64_t S) {
    static const char* const nm[PS_EF_N] = {
        "Cloudy", "Temperature", "Humidity", "Precipitation", "Foggy", "Hazy",
        "SkyClearly", "RainDropPrecipitation", "FogKeyLightScatter",
        "GustPower", "GustIntervalPower", "Tree2WindScaler"
    };
    const int tod = (int)g_wx_tod;
    const int wx = (int)g_wx_preset;
    int any = g_wx_fTod.wrote;
    for (int f = 0; f < PS_EF_N && !any; ++f) any = g_wx_fWx[f].wrote;
    if (!any && !tod && !wx) return;
    const uint8_t* gs = GameState();
    if (!gs || gs[2] || !S || S != WxEnvObj()) return;
    const int scope = PstEnvScope(1, 0, 1, PlayerChar() != 0, WxEnvEvent());
    if (S != g_wx_S) {
        if (g_wx_S && InterlockedIncrement(&g_wx_logs) <= 60)
            Log("WEATHER: RenderConfig S %p -> %p", (void*)g_wx_S, (void*)S);
        g_wx_S = S;
        memset(&g_wx_fTod, 0, sizeof g_wx_fTod);
        memset(g_wx_fWx, 0, sizeof g_wx_fWx);
    }
    const int live = scope == 2;
    WxField1(S, 0xB0, &g_wx_fTod, live && tod > 0, PstTodFraction(tod), "SkylightDateTime");
    for (int f = 0; f < PS_EF_N; ++f) {
        float v = 0;
        const int on = live && PstWeatherValue(wx, f, &v);
        if (on || g_wx_fWx[f].wrote) WxField1(S, PstEnvFieldOff(f), &g_wx_fWx[f], on, v, nm[f]);
    }
}

static void WxEnvDetour(uint64_t S) {
    ((WxEnvFn)(B + Grva(0x39BEA4)))(S);
    __try { WxApplyAll(S); } __except (EXCEPTION_EXECUTE_HANDLER) { }
}

static void WxHookInstall(void) {
    if (!g_wx_ready) return;  // Grva() before decryption + GrVerify could cache 0 on an unknown build
    if (InterlockedCompareExchange(&g_wx_hooked, 2, 0) != 0) return;
    const uint32_t rSite = Grva(0x39B67D);
    const uint32_t rTarget = Grva(0x39BEA4);
    if (!rSite || !rTarget || !Grva(0x4751490)) {
        Log("WEATHER: RVA 39B67D/39BEA4/4751490 not found on this build, sky overrides off");
        PSkip_Off("Weather", "hook env 39B67D (RVA not found)", "Weather");
        return;
    }
    {   // the event-scene check (cutscenes keep their sky) must work, or nothing is ever applied: fail the hook up front
        const uint32_t er = Grva(0xDA7C0);
        const uint8_t* ep = er ? (const uint8_t*)(B + er) : 0;
        int ok = 0;
        __try { ok = ep && !memcmp(ep, "\x48\x8B\x0D", 3) && !memcmp(ep + 7, "\x48\x85\xC9\x0F\x85", 5); }
        __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
        g_wx_evOk = ok;
        if (!ok) {
            Log("WEATHER: event-scene signature DA7C0 differs; sky overrides off");
            PSkip_Off("Weather", "event-scene signature DA7C0", "Weather");
            return;
        }
    }
    uint8_t* site = (uint8_t*)(B + rSite);
    if (memcmp(site - 3, "\x48\x8B\xCE", 3) ||
        memcmp((void*)(B + rTarget), "\x48\x83\xEC\x28\x48\x8B\xD1\x48\x8B\x0D", 10)) {
        Log("WEATHER: hook env 39B67D bytes differ, sky overrides off");
        PSkip_Off("Weather", "hook env 39B67D", "Weather");
        return;
    }
    uint8_t* stub = WxNearPage(site);
    if (!stub) {
        Log("WEATHER: no near stub page for 39B67D");
        return;
    }
    uint8_t* p = WxEmitMovRax(stub, (uint64_t)WxEnvDetour);
    *p++ = 0xFF; *p++ = 0xE0;
    FlushInstructionCache(GetCurrentProcess(), stub, 16);
    if (WxPatchCall(site, B + rTarget, stub)) {
        InterlockedExchange(&g_wx_hooked, 1);
        Log("WEATHER: hook env 39B67D ON (TimeOfDayMin %d, Weather %s)",
            PstTodToIni((int)g_wx_tod), PstWeatherName((int)g_wx_preset));
    }
}

static ULONGLONG WxIniStamp(const char* path) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &d)) return 0;
    return ((ULONGLONG)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
}

static void WxWriteIni(void) {
    if (!g_wx_ini[0]) return;
    char buf[32];
    snprintf(buf, sizeof buf, "%d", (int)g_wx_preset);
    WritePrivateProfileStringA("Weather", "Weather", buf, g_wx_ini);
    snprintf(buf, sizeof buf, "%d", (int)g_wx_tod);
    WritePrivateProfileStringA("Weather", "TimeOfDaySlot", buf, g_wx_ini);
    snprintf(buf, sizeof buf, "%d", PstTodToIni((int)g_wx_tod));
    WritePrivateProfileStringA("Weather", "TimeOfDayMin", buf, g_wx_ini);
    WritePrivateProfileStringA(0, 0, 0, g_wx_ini);
    g_wx_iniStamp = WxIniStamp(g_wx_ini);
}

static DWORD WINAPI WxSaveThread(LPVOID p) {
    (void)p;
    WxWriteIni();
    InterlockedDecrement(&g_wx_saving);
    return 0;
}

static void WxLoadIni(int isPoll) {
    if (!g_wx_ini[0]) return;
    const int wx = PstClamp(PS_WEATHER, (int)GetPrivateProfileIntA("Weather", "Weather", 0, g_wx_ini));
    int tod = (int)GetPrivateProfileIntA("Weather", "TimeOfDaySlot", -999, g_wx_ini);
    if (tod == -999) {
        const int mins = (int)GetPrivateProfileIntA("Weather", "TimeOfDayMin", -1, g_wx_ini);
        tod = PstTodFromIni(mins);
    } else {
        tod = PstClamp(PS_TIME_OF_DAY, tod);
    }
    const LONG prevWx = InterlockedExchange(&g_wx_preset, wx);
    const LONG prevTod = InterlockedExchange(&g_wx_tod, tod);
    if (!isPoll || prevWx != wx || prevTod != tod) {
        Log("WEATHER: %s Weather=%s (%d), TimeOfDaySlot=%d (TimeOfDayMin=%d)",
            isPoll ? "ini updated" : "loaded", PstWeatherName(wx), wx, tod, PstTodToIni(tod));
        InterlockedExchange(&g_wx_logs, 0);
    }
}

// 1 when [section] key exists in ini (a value, even an empty one)
static int WxIniHas(const char* ini, const char* section, const char* key) {
    char b[8];
    GetPrivateProfileStringA(section, key, "\x01", b, sizeof b, ini);
    return b[0] != 1;
}

static void WxBootstrapIni(void) {
    snprintf(g_wx_ini, sizeof g_wx_ini, "%s\\Nioh3Weather.ini", g_dir);
    const int migrated = (int)GetPrivateProfileIntA("Weather", "Migrated", 0, g_wx_ini);
    WxLoadIni(0);  // Nioh3Weather.ini values (Stock when missing)
    // Legacy [Practice] TimeOfDayMin / Weather in the Training ini (Mods/Training first, then the root layout-1 file)
    char root[MAX_PATH];
    snprintf(root, sizeof root, "%s", g_dir);
    for (int i = 0; i < 2; ++i) {
        char* s = strrchr(root, '\\');
        if (s) *s = 0;
    }
    char tries[2][MAX_PATH];
    snprintf(tries[0], MAX_PATH, "%s\\Mods\\Training\\Nioh3Training.ini", root);
    snprintf(tries[1], MAX_PATH, "%s\\Nioh3Training.ini", root);
    int took = 0;
    for (int i = 0; i < 2; ++i) {
        const int hasTod = WxIniHas(tries[i], "Practice", "TimeOfDayMin"), hasWx = WxIniHas(tries[i], "Practice", "Weather");
        if (!hasTod && !hasWx) continue;
        if (!migrated && !took) {  // only the first boot takes the old sky; later the Weather ini is the truth
            const int tod = PstTodFromIni((int)GetPrivateProfileIntA("Practice", "TimeOfDayMin", -1, tries[i]));
            const int wx = PstClamp(PS_WEATHER, (int)GetPrivateProfileIntA("Practice", "Weather", 0, tries[i]));
            InterlockedExchange(&g_wx_tod, tod);
            InterlockedExchange(&g_wx_preset, wx);
            took = 1;
            Log("WEATHER: took Weather=%s, TimeOfDayMin=%d from %s", PstWeatherName(wx), PstTodToIni(tod), tries[i]);
        }
        // the keys are Weather's now: remove them so nothing can bring a stale sky back
        WritePrivateProfileStringA("Practice", "TimeOfDayMin", NULL, tries[i]);
        WritePrivateProfileStringA("Practice", "Weather", NULL, tries[i]);
        WritePrivateProfileStringA(0, 0, 0, tries[i]);
        Log("WEATHER: removed [Practice] TimeOfDayMin / Weather from %s", tries[i]);
    }
    if (!migrated || took) {
        WxWriteIni();
        WritePrivateProfileStringA("Weather", "Migrated", "1", g_wx_ini);
        WritePrivateProfileStringA(0, 0, 0, g_wx_ini);
        Log("WEATHER: Nioh3Weather.ini ready (Weather=%s, TimeOfDayMin=%d%s)",
            PstWeatherName((int)g_wx_preset), PstTodToIni((int)g_wx_tod), took ? ", from the Training ini" : "");
    }
    g_wx_iniStamp = WxIniStamp(g_wx_ini);
}

static DWORD WINAPI WxWorker(LPVOID p) {
    (void)p;
    WxBootstrapIni();
    // Wait for SteamStub to decrypt .text (never touch the stub): raw bytes only, nothing cached (GrCodeReady).
    // Max 60 s like EngineFix's DecryptWaitSeconds; on a build without these patterns GrVerify then reports them missing.
    static const uint32_t kSent[] = {0x39B67D, 0x39BEA4};
    const DWORD t0 = GetTickCount();
    int ready = 0;
    while (!(ready = GrCodeReady(kSent, 2)) && GetTickCount() - t0 < 60000) Sleep(250);
    Log("WEATHER: %s after %lu ms", ready ? "code decrypted" : "decrypt wait gave up (hook site pattern not found)",
        (unsigned long)(GetTickCount() - t0));
    GrVerify();  // fills the RVA table on an unknown build (DLC2); logs "game RVAs ..."
    InterlockedExchange(&g_wx_ready, 1);
    for (;;) {
        if ((g_wx_tod || g_wx_preset) && g_wx_hooked == 0) {
            WxHookInstall();
        }
        if (g_wx_saving == 0 && g_wx_ini[0]) {
            const ULONGLONG st = WxIniStamp(g_wx_ini);
            if (st && st != g_wx_iniStamp) {
                g_wx_iniStamp = st;
                WxLoadIni(1);
            }
        }
        Sleep(500);
    }
    return 0;
}

// -2 = the hook could not be installed on this game version: the menu must not show a sky that is not applied.
__declspec(dllexport) int Nioh3Weather_Get(int what) {
    if (what != PS_TIME_OF_DAY && what != PS_WEATHER) return -1;
    if (g_wx_hooked == 2) return -2;
    if (what == PS_TIME_OF_DAY) return (int)g_wx_tod;
    if (what == PS_WEATHER) return (int)g_wx_preset;
    return -1;
}

__declspec(dllexport) int Nioh3Weather_Set(int what, int value, int persist) {
    if (what != PS_TIME_OF_DAY && what != PS_WEATHER) return -1;
    if (g_wx_hooked == 2) return -2;
    const int v = PstClamp(what, value);
    volatile LONG* slot = what == PS_TIME_OF_DAY ? &g_wx_tod : &g_wx_preset;
    const LONG prev = InterlockedExchange(slot, v);
    InterlockedExchange(&g_wx_logs, 0);
    if ((g_wx_tod || g_wx_preset) && g_wx_hooked == 0) WxHookInstall();
    if (g_wx_hooked == 2) {  // could not hook this game version: keep the saved choice, apply and save nothing
        InterlockedExchange(slot, prev);
        Log("WEATHER: %s -> %d refused (hook failed on this game version)", what == PS_TIME_OF_DAY ? "TimeOfDay" : "Weather", v);
        return -2;
    }
    Log("WEATHER: %s -> %d%s", what == PS_TIME_OF_DAY ? "TimeOfDay" : "Weather", v, persist ? " (saved)" : "");
    if (persist) {
        InterlockedIncrement(&g_wx_saving);
        HANDLE t = CreateThread(0, 0, WxSaveThread, 0, 0, 0);
        if (t) CloseHandle(t);
        else InterlockedDecrement(&g_wx_saving);
    }
    return v;
}

__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    (void)api;
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        GetModuleFileNameA(h, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        Log("Nioh3Weather loaded, base %p", (void*)B);
        GrInit(B, Log);  // PE header only (.text may still be encrypted); Grva() waits for the worker's GrVerify
        g_gr_mod = "Weather";
        HANDLE t = CreateThread(0, 0, WxWorker, 0, 0, 0);
        if (t) CloseHandle(t);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}

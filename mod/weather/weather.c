// Nioh3Weather.dll - standalone Weather & Time of Day module (split out of Nioh3Training).
// Owns the RenderFrameSettingsApply 0x39B67D -> 0x39BEA4 hook so Time of Day & Weather work
// independently even when Training & Practice Suite is disabled.
//
// Exports:
//   Nioh3Weather_Get(int what)                      what = 12 (TimeOfDay 0..48) or 13 (Weather 0..5)
//   Nioh3Weather_Set(int what, int value, int save) sets live value and persists to Nioh3Weather.ini
//   Nioh3Mod_Init(const void* api)                  Layout-2 module entrypoint (returns 7)
//
// Service "weather" (shared/abi/weather_abi.h): another mod borrows the weather for a while (Boss Rush's "Random weather"); weather_hold_calc.h.
// A borrowed weather is only drawn: it is never the player's choice, never in Get, never in the ini.
//
// Reads Nioh3Weather.ini in its own folder (Mods/Weather/Nioh3Weather.ini); it is made with the stock sky when missing.
// Training has no sky code of its own (#204526).
//
// Boot order (#204525 item 1): GrInit in DllMain (PE header only); the worker waits until the hook site's raw bytes
// show .text is decrypted (GrWaitCode never caches a lookup), then GrVerify fills the RVA table, and only then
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
#include "../common/code_wait.h"
#include "../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3Weather"  // its own log, not the shared Nioh3Training.log name (2.0.28)
#include "../common/mod_base.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../common/scene_read.h"
#include "../shared/pattern_skip.h"
#include "../shared/pst_ids.h"  // PS_TIME_OF_DAY / PS_WEATHER (the PracticeStat ids it answers)
#include "../shared/livegate.h"  // [Mods] Weather, live
#include "../common/env_weather.h"  // time of day / weather presets, sky field writes (shared with Training)
#include "../shared/start_line.h"
#include "../shared/n3abort.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/weather_abi.h"
#include "weather_hold_calc.h"

typedef void (*WxEnvFn)(uint64_t);

static volatile LONG g_wx_tod = 0;      // 0 = Stock, 1..48 = 0:00..23:30 (30-min steps)
static volatile LONG g_wx_preset = 0;   // 0 = Stock, 1 Clear, 2 Overcast, 3 Rain, 4 Storm, 5 Snow
static volatile LONG g_wx_hooked = 0;   // 0 = not tried, 1 = installed, 2 = failed
static volatile LONG g_wx_ready = 0;    // 1 once .text is decrypted and GrVerify ran: Grva() is safe from then on
static volatile LONG g_wx_logs = 0;
static volatile LONG g_wx_saving = 0;
static int g_wx_evOk = -1;
static WxHold g_wx_hold;                // the weather another mod borrowed (service "weather")
static SRWLOCK g_wx_holdLock = SRWLOCK_INIT;  // its writers only; the game's thread just reads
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
    N3Page pg;
    if (!N3PageOpen(&pg, site, 5, PAGE_EXECUTE_READWRITE)) { Log("WEATHER hook 39B67D: page not writable, not hooked"); return 0; }
    InterlockedExchange((volatile LONG*)(site + 1), rel);
    N3PageClose(&pg);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    return 1;
}

static __attribute__((noinline)) uint64_t WxEnvObj(void) {
    uint64_t g = 0, o = 0, S = 0;
    if (GrRd64(Grva(0x4751490), &g) && g && Rd64(g, &o) && o) Rd64(o + 0x28, &S);
    return S;
}

static int WxEnvEvent(void) {
    if (g_wx_evOk != 1) return 1;  // checked in WxHookInstall; unknown event state never allows an override
    return N3EventScene();  // common/scene_read.h (fails closed)
}

// One read-only line per stage with the sky values of the game itself, before a choice of ours is written (user #22942; was Training's "PRACTICE env" line).
static __attribute__((noinline)) void WxLogSky(uint64_t S) {
    static const uint32_t off[16] = {0xB0, 0xAC, 0x7C, 0x80, 0x84, 0x88, 0x8C, 0x90, 0x98, 0x15C8, 0xB4, 0xB8, 0xC0, 0xC4, 0xCC, 0x174};
    float f[16] = {0}, storm = -1.0f;
    __try {
        for (int i = 0; i < 16; ++i) f[i] = *(volatile float*)(S + off[i]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("WEATHER: sky of this stage (S %p) not readable", (void*)S);
        return;
    }
    uint64_t w = 0, bits = 0;
    if (GrRd64(Grva(0x4757710), &w) && w && Rd64(w + 0x2C, &bits)) memcpy(&storm, &bits, 4);
    const int m = f[0] >= 0.0f && f[0] < 1.0f ? (int)(f[0] * 1440.0f + 0.5f) : -1;
    int32_t step = 0;
    memcpy(&step, &f[15], 4);
    Log("WEATHER: sky of this stage (read-only): S %p SkylightDateTime +B0 %.4f (%02d:%02d) MonthDay +AC %.2f | Cloudy %.3f Temp %.1f Humid %.3f Precip %.3f "
        "Fog %.3f Haze %.3f SkyClearly %.3f RainDrop %.3f | Lon %.3f Lat %.3f North %.1f MoonAge %.2f TimeSpanPerDay %g AutoStep %d | storm weight %.3f",
        (void*)S, f[0], m < 0 ? -1 : m / 60, m < 0 ? -1 : m % 60, f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8], f[9], f[10], f[11], f[12], f[13], f[14],
        step, storm);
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

// what the sky shows now: nothing of ours while the mod is turned off live (as Stock, so the values we wrote go back), a borrowed weather
// before the player's own
static void WxWanted(int* tod, int* wx) {
    const int on = lg_on();
    *tod = on ? (int)g_wx_tod : 0;
    *wx = on ? WxHoldShown(&g_wx_hold, (int)g_wx_preset, GetTickCount64()) : 0;
}

// live = 0: only take back what we wrote
static void WxWriteSky(uint64_t S, int live, int tod, int wx) {
    static const char* const nm[PS_EF_N] = {
        "Cloudy", "Temperature", "Humidity", "Precipitation", "Foggy", "Hazy",
        "SkyClearly", "RainDropPrecipitation", "FogKeyLightScatter",
        "GustPower", "GustIntervalPower", "Tree2WindScaler"
    };
    WxField1(S, 0xB0, &g_wx_fTod, live && tod > 0, PstTodFraction(tod), "SkylightDateTime");
    for (int f = 0; f < PS_EF_N; ++f) {
        float v = 0;
        const int on = live && PstWeatherValue(wx, f, &v);
        if (on || g_wx_fWx[f].wrote) WxField1(S, PstEnvFieldOff(f), &g_wx_fWx[f], on, v, nm[f]);
    }
}

static __attribute__((noinline)) void WxApplyAll(uint64_t S) {
    int tod, wx;
    WxWanted(&tod, &wx);
    int any = g_wx_fTod.wrote;
    for (int f = 0; f < PS_EF_N && !any; ++f) any = g_wx_fWx[f].wrote;
    if (!any && !tod && !wx) return;
    const uint8_t* gs = GameState();
    if (!gs || gs[2] || !S || S != WxEnvObj()) return;
    const int scope = PstEnvScope(1, 0, 1, PlayerChar() != 0, WxEnvEvent());
    if (S != g_wx_S) {
        if (g_wx_S && InterlockedIncrement(&g_wx_logs) <= 60)
            Log("WEATHER: RenderConfig S %p -> %p", (void*)g_wx_S, (void*)S);
        if (InterlockedIncrement(&g_wx_logs) <= 60) WxLogSky(S);
        g_wx_S = S;
        memset(&g_wx_fTod, 0, sizeof g_wx_fTod);
        memset(g_wx_fWx, 0, sizeof g_wx_fWx);
    }
    WxWriteSky(S, scope == 2, tod, wx);
}

static void WxEnvDetour(uint64_t S) {
    ((WxEnvFn)GrFn(0x39BEA4))(S);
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
        const int ok = N3EventSceneCheck() == 1;  // common/scene_read.h: DA7C0 head bytes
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
    const int wx = PstWxClamp((int)GetPrivateProfileIntA("Weather", "Weather", 0, g_wx_ini));
    int tod = (int)GetPrivateProfileIntA("Weather", "TimeOfDaySlot", -999, g_wx_ini);
    if (tod == -999) {
        const int mins = (int)GetPrivateProfileIntA("Weather", "TimeOfDayMin", -1, g_wx_ini);
        tod = PstTodFromIni(mins);
    } else {
        tod = PstTodClamp(tod);
    }
    const LONG prevWx = InterlockedExchange(&g_wx_preset, wx);
    const LONG prevTod = InterlockedExchange(&g_wx_tod, tod);
    if (!isPoll || prevWx != wx || prevTod != tod) {
        Log("WEATHER: %s Weather=%s (%d), TimeOfDaySlot=%d (TimeOfDayMin=%d)",
            isPoll ? "ini updated" : "loaded", PstWeatherName(wx), wx, tod, PstTodToIni(tod));
        InterlockedExchange(&g_wx_logs, 0);
    }
}

static void WxBootstrapIni(void) {
    snprintf(g_wx_ini, sizeof g_wx_ini, "%s\\Nioh3Weather.ini", g_dir);
    const int there = GetFileAttributesA(g_wx_ini) != INVALID_FILE_ATTRIBUTES;
    WxLoadIni(0);  // stock for a missing file or key
    if (!there) {
        WxWriteIni();
        WritePrivateProfileStringA(0, 0, 0, g_wx_ini);
        Log("WEATHER: Nioh3Weather.ini created (stock)");
    }
    g_wx_iniStamp = WxIniStamp(g_wx_ini);
}

static DWORD WINAPI WxWorker(LPVOID p) {
    (void)p;
    WxBootstrapIni();
    GrWaitCode("WEATHER");  // an address looked up while the game's code is still packed stays lost
    GrVerify();  // fills the RVA table on an unknown build (DLC2); logs "game RVAs ..."
    InterlockedExchange(&g_wx_ready, 1);
    for (;;) {
        if ((g_wx_tod || g_wx_preset || WxHoldNow(&g_wx_hold, GetTickCount64())) && g_wx_hooked == 0) {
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
    const int v = what == PS_TIME_OF_DAY ? PstTodClamp(value) : PstWxClamp(value);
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

// ---- the service "weather" (weather_abi.h). Any thread; the hook goes in on our worker. ----
_Static_assert(N3WEATHER_CLEAR == PS_WX_CLEAR && N3WEATHER_SNOW == PS_WX_SNOW && N3WEATHER_COUNT == PS_WX_N - 1, "the service's weathers are the presets");
static int32_t WxSvcState(void) {
    if (g_wx_hooked == 2) return N3WEATHER_UNAVAILABLE;
    return lg_on() ? N3WEATHER_READY : N3WEATHER_OFF;
}
static int32_t WxSvcRelease(const char* owner) {
    AcquireSRWLockExclusive(&g_wx_holdLock);
    const int was = WxHoldDrop(&g_wx_hold, owner, GetTickCount64());
    ReleaseSRWLockExclusive(&g_wx_holdLock);
    if (was) Log("WEATHER: %s gave the weather back, the player's own is %s", owner, PstWeatherName((int)g_wx_preset));
    return was;
}
static int32_t WxSvcRequest(const char* owner, int32_t weather) {
    if (WxSvcState() != N3WEATHER_READY) { WxSvcRelease(owner); return 0; }
    AcquireSRWLockExclusive(&g_wx_holdLock);
    const int rc = WxHoldTake(&g_wx_hold, owner, weather, GetTickCount64());
    ReleaseSRWLockExclusive(&g_wx_holdLock);
    if (rc == 2) Log("WEATHER: %s for %s; the player's own (%s) stays saved", PstWeatherName(weather), owner, PstWeatherName((int)g_wx_preset));
    return rc != 0;
}
static const char* WxSvcName(int32_t weather) { return PstWeatherName(weather); }
static const N3WeatherSvc g_wx_svc = {N3_SVC_HDR(N3WeatherSvc, N3_WEATHER_SVC_VERSION), WxSvcState, WxSvcRequest, WxSvcRelease, WxSvcName};

__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    const Nioh3CoreApi* const core = (const Nioh3CoreApi*)api;
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "Weather", Log);
    lg_bind(core, "Weather");
    if (NIOH3_CORE_HAS_V4(core) && !core->svc_publish(N3_WEATHER_SVC, N3_WEATHER_SVC_VERSION, &g_wx_svc, (uint32_t)sizeof g_wx_svc, "Weather"))
        Log("WEATHER: service \"%s\" refused (another owner holds the name)", N3_WEATHER_SVC);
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

// Nioh3Jumpscare.dll - "Jumpscare" side mod: now and then, at a low chance, a ring of random bosses appears around the player.
// On/off = the Mods page entry only ([Mods] Jumpscare in Nioh3Engine.ini, read live every second). Off by default: the old in-mod
// switch ([Jumpscare] Enabled, default 0) is moved onto the Mods page once (JsOnOffMove). While off it reads no game memory and hooks
// nothing. Needs no other mod: its boss roster is built in (jumpscare_roster_gen.h) and it reads the game's menu signal itself
// (js_menu_sig.h); EngineFix, when loaded, only adds the flash, the text and its menu gate.
//
// On: the worker waits for SteamStub to decrypt .text, resolves every game address by byte pattern (common/gamerva.h, any game
// version; a missing core address = the mod stays off with a log line and a Report line), then chains Common's per-frame call
// 56529C (common/site_hooks.h N3PumpChain, chain-correct next to Training / BossRematch). JumpscareTick runs there on the game thread.
// Logic: jumpscare_calc.h (pure, tests/jumpscare_calc_test.c). Game side: jumpscare_game.h. Every roll, trigger, spawn and despawn is
// logged with a JUMPSCARE prefix in Mods/Jumpscare/Nioh3Jumpscare.log (own name since 2.0.28; was the shared Nioh3Training.log).
//
// Exports: Nioh3Mod_Init (layout-2 module entry, returns 7).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include "../common/gamerva.h"
#include "../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3Jumpscare"  // its own log, not the shared Nioh3Training.log name (2.0.28)
#include "../common/mod_base.h"
#include "../common/ef_svc.h"  // EngineFix overlay / menustate services (batch D), export fallback
#include "../common/site_hooks.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../common/boss_spawn.h"
#include "../common/scene_read.h"
#include "../shared/n3modules.h"
#include "../shared/pattern_skip.h"
#include "jumpscare_game.h"
#include "jumpscare_roster_gen.h"

static char g_js_ini[MAX_PATH];
static char g_js_engIni[MAX_PATH];  // <game>\Nioh3Engine.ini: [Mods] Jumpscare = the Mods page switch
static ULONGLONG g_js_iniStamp, g_js_engStamp;

static ULONGLONG JsIniStamp(const char* path) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &d)) return 0;
    return ((ULONGLONG)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
}

// The boss roster: the built-in list (jumpscare_roster_gen.h, every boss character of the arena table), minus [Jumpscare] ExcludeChr.
static void JsLoadRoster(const char* excludeText) {
    static uint32_t roster[JS_ROSTER_MAX]; uint32_t excl[64]; int n = 0;
    const int nex = JsParseIds(excludeText, excl, 64);
    for (int i = 0; i < JS_ROSTER_BUILTIN_N; ++i) JsRosterAdd(roster, &n, JS_ROSTER_MAX, kJsRosterChr[i], excl, nex);
    AcquireSRWLockExclusive(&g_js_lock); memcpy(g_js_roster, roster, (size_t)n * sizeof roster[0]); InterlockedExchange(&g_js_nroster, n); ReleaseSRWLockExclusive(&g_js_lock);
    Log("JUMPSCARE roster: %d boss characters (built in: %d, %d excluded by ExcludeChr)", n, JS_ROSTER_BUILTIN_N, nex);
}
// [Mods] Jumpscare, -1 when absent
static int JsModsKey(void) { return (int)GetPrivateProfileIntA("Mods", "Jumpscare", -1, g_js_engIni); }
// One-time: the old "Turn on" key ([Jumpscare] Enabled) moves onto the Mods page, keeping what the player had (jumpscare_calc.h).
static void JsOnOffMove(void) {
    const int moved = GetPrivateProfileIntA("Jumpscare", "OnOffMoved", 0, g_js_ini) == 1;
    if (moved) return;
    const int en = (int)GetPrivateProfileIntA("Jumpscare", "Enabled", -1, g_js_ini);
    const int writeOff = JsOnOffMoveWritesOff(0, en);
    if (writeOff) WritePrivateProfileStringA("Mods", "Jumpscare", "0", g_js_engIni);
    WritePrivateProfileStringA("Jumpscare", "Enabled", NULL, g_js_ini);  // the old switch is gone
    WritePrivateProfileStringA("Jumpscare", "OnOffMoved", "1", g_js_ini);
    Log("JUMPSCARE on/off moved to the Mods page (old [Jumpscare] Enabled %d): %s", en,
        writeOff ? "[Mods] Jumpscare = 0 (off, as before; turn it on on the Mods page)" : "left on, as before");
}
static void JsLoadIni(int isPoll) {
    const char* S = "Jumpscare";
    JsCfg c; JsCfgDefaults(&c);
    c.enabled = JsModsOn(JsModsKey());
    c.chancePct = GetPrivateProfileIntA(S, "ChancePct", c.chancePct, g_js_ini);
    c.minSec = GetPrivateProfileIntA(S, "MinIntervalSec", c.minSec, g_js_ini);
    c.maxSec = GetPrivateProfileIntA(S, "MaxIntervalSec", c.maxSec, g_js_ini);
    c.count = GetPrivateProfileIntA(S, "Count", c.count, g_js_ini);
    c.despawnSec = GetPrivateProfileIntA(S, "DespawnSec", c.despawnSec, g_js_ini);
    c.ringM = GetPrivateProfileIntA(S, "RingMeters", c.ringM, g_js_ini);
    c.leaveM = GetPrivateProfileIntA(S, "LeaveMeters", c.leaveM, g_js_ini);
    c.settleMs = GetPrivateProfileIntA(S, "SettleMs", c.settleMs, g_js_ini);
    c.loadTimeoutMs = GetPrivateProfileIntA(S, "LoadTimeoutMs", c.loadTimeoutMs, g_js_ini);
    c.sting = GetPrivateProfileIntA(S, "Sting", c.sting, g_js_ini);
    c.stingMs = GetPrivateProfileIntA(S, "StingMs", c.stingMs, g_js_ini);
    c.debugKey = GetPrivateProfileIntA(S, "DebugKey", c.debugKey, g_js_ini);
    JsCfgSanitize(&c);
    char ex[512]; GetPrivateProfileStringA(S, "ExcludeChr", "", ex, sizeof ex, g_js_ini);
    JsCfg old; AcquireSRWLockExclusive(&g_js_lock); old = g_js_cfg; g_js_cfg = c; ReleaseSRWLockExclusive(&g_js_lock);
    if (!isPoll || memcmp(&old, &c, sizeof c))
        Log("JUMPSCARE settings%s: on (Mods page) %d, ChancePct %d, interval %d..%d s, Count %d, DespawnSec %d, RingMeters %d, LeaveMeters %d, SettleMs %d, LoadTimeoutMs %d, Sting %d (%d ms), DebugKey %d",
            isPoll ? " changed" : "", c.enabled, c.chancePct, c.minSec, c.maxSec, c.count, c.despawnSec, c.ringM, c.leaveM, c.settleMs, c.loadTimeoutMs, c.sting, c.stingMs, c.debugKey);
    if (c.enabled) JsLoadRoster(ex);
}

typedef uint64_t (*JsPumpFn)(uint64_t, uint64_t, uint64_t, uint64_t);
static JsPumpFn o_js_pump;
static uint64_t h_js_pump(uint64_t c, uint64_t d, uint64_t r8, uint64_t r9) {
    __try { JumpscareTick(); }
    __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&g_js_ok, 0); Log("JUMPSCARE tick exception %08lX: off for this session", GetExceptionCode()); }
    return o_js_pump(c, d, r8, r9);
}
static void JsPumpPublish(void* ctx, uintptr_t prev) { (void)ctx; o_js_pump = (JsPumpFn)prev; }

// Core addresses: without any one of them the mod stays off (never a call through address 0, never a half-working wave).
static const uint32_t kJsCore[] = {0x56529C, 0x1C0C5E0, 0x134314, 0x133440, 0x45B9E60, 0x3F9E58, 0x1C1DF80, 0x45B9E40, 0x2BF7E8,
                                   0x4745348, 0x4759910, 0x45B9E58, 0x45BA21C};
static int JsInstall(void) {
    char miss[160] = ""; int bad = 0;
    for (size_t i = 0; i < sizeof kJsCore / sizeof kJsCore[0]; ++i)
        if (!Grva(kJsCore[i])) { size_t l = strlen(miss); snprintf(miss + l, sizeof miss - l, " %X", kJsCore[i]); ++bad; }
    if (bad) {
        Log("JUMPSCARE: game address(es)%s not found on this build: the mod stays off", miss);
        PSkip_Off("Jumpscare", "Jumpscare (core address not found)", "Enabled");
        return 0;
    }
    if (!Grva(0x2BC5DC)) Log("JUMPSCARE: fade 2BC5DC not found: a dead boss is deleted after the delay without fading");
    if (N3EventSceneCheck() != 1) { Log("JUMPSCARE: cutscene check DA7C0 differs on this build: treated as 'always in a cutscene', no wave ever starts"); PSkip_Off("Jumpscare", "cutscene check DA7C0", "Enabled"); }
    if (N3OnlineCheck() != 1) { Log("JUMPSCARE: online check 85930 differs on this build: treated as online, no wave ever starts"); PSkip_Off("Jumpscare", "online check 85930", "Enabled"); }
    uintptr_t prev = 0; int siteByte = 0; uint8_t* stub = 0;
    const int r = N3PumpChain((void*)h_js_pump, JsPumpPublish, 0, &prev, &siteByte, &stub);
    if (r != HC_OK) {
        Log("JUMPSCARE: per-frame call 56529C not hooked (%s %d): the mod stays off", r == -1 ? "site byte" : r == -2 ? "no near stub" : "hookchain", r == -1 ? siteByte : r);
        PSkip_Off("Jumpscare", "pump 56529C", "Enabled");
        return 0;
    }
    Log("JUMPSCARE: per-frame call 56529C chained (previous target %p, %s)", (void*)prev, prev - B < 0x8000000 ? "game code" : "another module's thunk");
    JsMenuSigInit();
    JsWaveInit(&g_js_w, (uint32_t)GetTickCount() ^ (uint32_t)GetCurrentProcessId() * 2654435761u);
    InterlockedExchange(&g_js_ok, 1);
    return 1;
}

static DWORD WINAPI JsWorker(LPVOID p) {
    (void)p;
    JsOnOffMove();
    JsLoadIni(0);
    g_js_iniStamp = JsIniStamp(g_js_ini); g_js_engStamp = JsIniStamp(g_js_engIni);
    int installed = 0;
    for (;;) {
        const ULONGLONG st = JsIniStamp(g_js_ini), es = JsIniStamp(g_js_engIni);
        if (st != g_js_iniStamp || es != g_js_engStamp) { g_js_iniStamp = st; g_js_engStamp = es; JsLoadIni(1); }
        int on; AcquireSRWLockShared(&g_js_lock); on = g_js_cfg.enabled; ReleaseSRWLockShared(&g_js_lock);
        if (on && !installed) {
            installed = 1;  // one try per process: a refusal is logged once and the mod stays off
            static const uint32_t kSent[] = {0x56529C, 0x1C0C5E0};
            const DWORD t0 = GetTickCount(); int ready = 0;
            while (!(ready = GrCodeReady(kSent, 2)) && GetTickCount() - t0 < 60000) Sleep(250);
            Log("JUMPSCARE: %s after %lu ms", ready ? "code decrypted" : "decrypt wait gave up (pump site pattern not found)", (unsigned long)(GetTickCount() - t0));
            GrVerify();
            JsInstall();
        }
        Sleep(1000);
    }
    return 0;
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
        snprintf(g_js_ini, sizeof g_js_ini, "%s\\Nioh3Jumpscare.ini", g_dir);
        { char root[MAX_PATH]; DWORD n = GetModuleFileNameA(0, root, sizeof root); char* s = n && n < sizeof root ? strrchr(root, '\\') : 0;
          if (s) *s = 0; else root[0] = 0;
          snprintf(g_js_engIni, sizeof g_js_engIni, "%s\\Nioh3Engine.ini", root); }
        LogStart();
        Log("Nioh3Jumpscare loaded, base %p (on/off: the Mods page, [Mods] Jumpscare in %s)", (void*)B, g_js_engIni);
        GrInit(B, Log);  // PE header only; Grva() waits for the worker's GrVerify
        g_gr_mod = "Jumpscare";
        HANDLE t = CreateThread(0, 0, JsWorker, 0, 0, 0);
        if (t) CloseHandle(t);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}

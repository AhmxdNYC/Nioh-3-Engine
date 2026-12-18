// Nioh3TokoyamiWatch.dll (TASK #197465, human #197461): the Dark Realm (Tokoyami) enter / exit log as its own mod.
// Moved from Training's training_field.h (TASK #154562, human #154549). LOG ONLY: reads two bytes, never writes game memory.
// RE notes and the pure step: training/tokoyami_watch.h (tests/tokoyami_watch_test.c). The boss names come from Training
// (TkHost.BossSummary); without Training the lines say boss=none. [Summon] TokoyamiLog = 1 (default) in Nioh3Training.ini.
#define N3_TOKOYAMIWATCH_DLL
#define N3T_API static
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include "../common/gamerva.h"
#include "../shared/hookchain.h"
#include "../common/mod_base.h"
#include "../shared/tk_host.h"
#include "../training/tokoyami_watch.h"

static TkHost g_tk_host;
static int g_cfg_tklog = 1; static TkWatch g_tk; static volatile LONG g_tk_lines;

static char g_tk_ini[MAX_PATH];
static void TkLoadIni(const char* ini) {
    snprintf(g_tk_ini, sizeof g_tk_ini, "%s", ini);
    g_cfg_tklog = GetPrivateProfileIntA("Summon", "TokoyamiLog", 1, ini);
    Log("TokoyamiLog %d (#154562 Dark Realm enter/exit log, read only)", g_cfg_tklog);
}
static __attribute__((noinline)) void TokoyamiTick(void) {
    if (!g_cfg_tklog) return;
    uint64_t mgr = 0; uint8_t in = 0, x0d = 0; uint16_t realm = 0; int ok = 0;
    if (Grva(0x45BC1A8)) __try { mgr = *(volatile uint64_t*)(B + Grva(0x45BC1A8)); if (mgr) { in = *(volatile uint8_t*)mgr; x0d = *(volatile uint8_t*)(mgr + 0x0D); realm = *(volatile uint16_t*)(mgr + 2); ok = 1; } }
        __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    const DWORD now = GetTickCount();
    const uint32_t tEnter = g_tk.tEnter;
    const int ev = TkStep(&g_tk, ok, mgr, in, x0d, now);
    if (ev == TK_NONE || InterlockedIncrement(&g_tk_lines) > 500) return;
    char who[400] = "none";
    if (g_tk_host.BossSummary) { __try { g_tk_host.BossSummary(who, (int)sizeof who); } __except (EXCEPTION_EXECUTE_HANDLER) { snprintf(who, sizeof who, "none"); } }
    static const char* const kEv[] = {"", "first", "enter", "exit", "flag", "lost"};
    if (ev == TK_EXIT)
        Log("TOKOYAMI exit boss=%s after %lu ms (enter #%d, realm %u, byte0D %u)", who, (unsigned long)(now - tEnter), g_tk.nEnter, realm, x0d);
    else if (ev == TK_LOST)
        Log("TOKOYAMI lost: manager gone (map unload), boss=%s", who);
    else
        Log("TOKOYAMI %s boss=%s in %u realm %u byte0D %u (enter #%d, mgr %p)", kEv[ev], who, g_tk.in, realm, g_tk.x0d, g_tk.nEnter, (void*)mgr);
}

// Mods tab row writes [Summon] TokoyamiLog straight into Nioh3Training.ini (manifest.ini): re-read once a second.
static void TkTickApi(void) {
    static DWORD t;
    const DWORD now = GetTickCount();
    if (g_tk_ini[0] && now - t >= 1000) {
        t = now;
        const int on = GetPrivateProfileIntA("Summon", "TokoyamiLog", 1, g_tk_ini);
        if (on != g_cfg_tklog) { g_cfg_tklog = on; Log("TokoyamiLog %d (Mods tab)", on); }
    }
    TokoyamiTick();
}
static TokoyamiWatchApi g_tk_api;

__declspec(dllexport) TokoyamiWatchApi* Nioh3TokoyamiWatch_GetApi(void) {
    g_tk_api.version = N3_TK_VERSION;
    g_tk_api.LoadIni = TkLoadIni;
    g_tk_api.Tick = TkTickApi;
    return &g_tk_api;
}
__declspec(dllexport) void Nioh3TokoyamiWatch_Attach(const TkHost* h) {
    if (!h || h->version != N3_TK_HOST_VERSION) return;
    g_tk_host = *h;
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
        GetModuleFileNameA(0, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        GrInit(B, Log);
        Log("Nioh3TokoyamiWatch loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}

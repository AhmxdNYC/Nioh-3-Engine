// Nioh3ArtsProficiency.dll (TASK #197465, human #197461: Arts Proficiency Info is its own mod). Panel body: training/ap_panel_game.h.
// The common loader maps this before Training. Training keeps the AP tracker (the style meter reads it) and hands it over through
// ApHost; its pump calls LoadIni / Tick through ArtsProficiencyApi. Boss Rematch's Player row calls Nioh3ArtsProficiency_InfoGet/Set.
// Settings stay in Nioh3Training.ini [ArtsProficiency], so users keep theirs.
#define N3_ARTSPROFICIENCY_DLL
#define N3T_API static
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../common/gamerva.h"
#include "../shared/hookchain.h"
#include "../common/mod_base.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../shared/ap_host.h"
#include "../training/ap_track.h"

static ApHost g_ap_host;
static ApTrack g_ap_none;
static SRWLOCK g_ap_lock_none = SRWLOCK_INIT;
static volatile LONG g_ap_ver_none;
static int g_ap_ok_none = 0, g_ap_step_ms_none = AP_STEP_MS, g_ap_step_pct10_none = AP_STEP_PCT10;
#define g_ap (*(g_ap_host.ap ? (ApTrack*)g_ap_host.ap : &g_ap_none))
#define g_ap_lock (*(g_ap_host.lock ? g_ap_host.lock : &g_ap_lock_none))
#define g_ap_ver (*(g_ap_host.ver ? g_ap_host.ver : &g_ap_ver_none))
#define g_ap_ok (*(g_ap_host.ok ? g_ap_host.ok : &g_ap_ok_none))
#define g_cfg_ap_step_ms (*(g_ap_host.step_ms ? g_ap_host.step_ms : &g_ap_step_ms_none))
#define g_cfg_ap_step_pct10 (*(g_ap_host.step_pct10 ? g_ap_host.step_pct10 : &g_ap_step_pct10_none))
static int GateMenuOpen(void) { return g_ap_host.GateMenuOpen ? g_ap_host.GateMenuOpen() : 0; }

#include "../training/ap_panel_game.h"

// Mods tab row writes [ArtsProficiency] Info straight into Nioh3Training.ini (manifest.ini). Training only ticks the panel while it
// is on, so a 1 s poll thread picks the change up (one GetPrivateProfileInt per second).
static DWORD WINAPI ApIniPoll(LPVOID p) {
    (void)p;
    for (;;) {
        Sleep(1000);
        if (!g_ap_ini[0]) continue;
        const LONG on = GetPrivateProfileIntA("ArtsProficiency", "Info", 0, g_ap_ini) ? 1 : 0;
        if (on != g_ap_info) { InterlockedExchange(&g_ap_info, on); Log("ARTS PROFICIENCY: info panel %s (Mods tab)", on ? "on" : "off"); }
    }
}
static void ApLoadIniApi(const char* ini) {
    static volatile LONG started;
    ApPanelLoadIni(ini);
    if (InterlockedExchange(&started, 1) == 0) { HANDLE t = CreateThread(0, 0, ApIniPoll, 0, 0, 0); if (t) CloseHandle(t); }
}
static ArtsProficiencyApi g_ap_api;

__declspec(dllexport) ArtsProficiencyApi* Nioh3ArtsProficiency_GetApi(void) {
    g_ap_api.version = N3_AP_VERSION;
    g_ap_api.LoadIni = ApLoadIniApi;
    g_ap_api.Tick = ApPanelTick;
    g_ap_api.info = &g_ap_info;
    g_ap_api.wnd = &g_ap_wnd;
    return &g_ap_api;
}
__declspec(dllexport) void Nioh3ArtsProficiency_Attach(const ApHost* h) {
    if (!h || h->version != N3_AP_HOST_VERSION) return;
    g_ap_host = *h;
}
// Boss Rematch Player row (menu thread). Same contracts as the old Nioh3Training_ApInfoGet / _ApInfoSet.
__declspec(dllexport) int Nioh3ArtsProficiency_InfoGet(void) { return ApInfoGet(); }
__declspec(dllexport) int Nioh3ArtsProficiency_InfoSet(int on) { return ApInfoSet(on); }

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
        Log("Nioh3ArtsProficiency loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}

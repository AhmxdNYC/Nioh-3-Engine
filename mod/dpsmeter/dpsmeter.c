// Nioh3DpsMeter.dll (TASK #197455, human #197448). The DPS meter, split out of Training. Bodies stay in training/dps_meter_game.h.
// The common loader maps this after FrameMeter and before Training. Training resolves the table and feeds it the hits from its
// shared HP / Ki damage hooks (one hook each, no second copy). Settings stay in Nioh3Training.ini [DpsMeter] (users keep theirs).
#define N3_DPSMETER_DLL
#define N3T_API static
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
#include "../common/game_readers.h"
#include "../shared/dps_abi.h"

static DpsHost g_dps_host;
static volatile LONG g_dps_on_local;  // until Training attaches
#define g_dps_on (*(g_dps_host.dps_on ? g_dps_host.dps_on : &g_dps_on_local))
static volatile LONG g_zero;
#define g_pst_atk_ok (*(g_dps_host.pst_atk_ok ? g_dps_host.pst_atk_ok : &g_zero))
#define g_pst_ki_hooked (*(g_dps_host.pst_ki_hooked ? g_dps_host.pst_ki_hooked : &g_zero))
#define g_hpdmg_hooked (*(g_dps_host.hpdmg_hooked ? g_dps_host.hpdmg_hooked : &g_zero))
static int HpDmgHookInstall(const char* who) { return g_dps_host.HpDmgHookInstall ? g_dps_host.HpDmgHookInstall(who) : 0; }
static void PstKiHookInstall(void) { if (g_dps_host.PstKiHookInstall) g_dps_host.PstKiHookInstall(); }
static int ActorDeadNow(uint64_t a, int* d, uint64_t* c, uint64_t* m) { *d = 0; return g_dps_host.ActorDeadNow ? g_dps_host.ActorDeadNow(a, d, c, m) : 0; }
static int GateMenuOpen(void) { return g_dps_host.GateMenuOpen ? g_dps_host.GateMenuOpen() : 0; }

#include "../training/dps_meter_game.h"

static DpsMeterApi g_dps_api;

__declspec(dllexport) DpsMeterApi* Nioh3DpsMeter_GetApi(void) {
    g_dps_api.version = N3_DPSMETER_VERSION;
    g_dps_api.LoadIni = DpsLoadIni;
    g_dps_api.IniPoll = DpsIniPoll;
    g_dps_api.Tick = DpsTick;
    g_dps_api.HpEvent = DpsHpEvent;
    g_dps_api.KiEvent = DpsKiEvent;
    g_dps_api.Get = Nioh3Training_DpsGet;
    g_dps_api.Set = Nioh3Training_DpsSet;
    g_dps_api.TimerGet = Nioh3Training_DpsTimerGet;
    g_dps_api.TimerSet = Nioh3Training_DpsTimerSet;
    return &g_dps_api;
}

__declspec(dllexport) void Nioh3DpsMeter_Attach(const DpsHost* h) {
    if (!h || h->version != N3_DPSMETER_HOST_VERSION) return;
    g_dps_host = *h;
}

__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    (void)api;
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)h; (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        GetModuleFileNameA(0, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        GrInit(B, Log);
        Log("Nioh3DpsMeter loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}

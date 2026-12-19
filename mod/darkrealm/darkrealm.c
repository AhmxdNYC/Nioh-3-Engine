// Nioh3DarkRealm.dll (step 4c, TASK #195675).
// Bodies from dark_realm.h and the DarkRealm half of training_crossworld.h.
// The common loader loads this before Training. Training resolves the table; it does not link us.
#define N3_DARKREALM_DLL
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "../common/gamerva.h"
#include "../shared/hookchain.h"
#include "../common/mod_base.h"
#include "../common/game_readers.h"
#include "../shared/pattern_skip.h"
#include "../common/site_hooks.h"
#include "../training/dr_api.h"
#include "dr_objs.h"

static DrHost g_host;
typedef struct { int active; } DrTrView;
typedef struct { volatile LONG want; int active; } DrRhView;

#define Warp g_host.Warp
#define BossModeEnd g_host.BossModeEnd
#define CharMgr g_host.CharMgr
#define EntryLs g_host.EntryLs
#define FadeWant g_host.FadeWant
#define FightNowEntry g_host.FightNowEntry
#define FindRow g_host.FindRow
#define LoadGates g_host.LoadGates
#define DbgTimeScale g_host.DbgTimeScale
#define PsFarTick g_host.PsFarTick
#define PoolAdd g_host.PoolAdd
#define ResEntry g_host.ResEntry
#define NativeMissionRow g_host.NativeMissionRow
#define StageLog g_host.StageLog
#define AreaObjPending g_host.AreaObjPending
#define g_dbg_frozen (*g_host.dbg_frozen)
#define g_cfg_enable (*g_host.cfg_enable)
#define g_cfg_fn_summon (*g_host.cfg_fn_summon)
#define g_native_roster (*g_host.native_roster)
#define g_pick (*g_host.pick)
#define g_rows (g_host.rows)
#define g_nrows (*g_host.nrows)
#define g_tr (*(DrTrView*)g_host.tr)
#define g_rh (*(DrRhView*)g_host.rh)

static void HomeCapture(int world, const float* pos, const char* why) {
    if (g_host.HomeCapture) g_host.HomeCapture(world, pos, why);
}

#define N3_DR_AREA
#include "../training/dark_realm.h"
#undef N3_DR_AREA

// Load::Character request (common/boss_spawn.h ResRequest; that header is not included here because ResEntry is the host's, above)
static void ResRequest(uint32_t chr) { ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x3F9E58))(chr, 2, 0); }
#include "../training/training_crossworld.h"

#define N3_DR_TICKREG
#include "../training/dark_realm.h"
#undef N3_DR_TICKREG
#define N3_DR_INI
#include "../training/dark_realm.h"
#undef N3_DR_INI
#define N3_DR_AOR
#include "../training/dark_realm.h"
#undef N3_DR_AOR

__declspec(dllexport) DarkRealmApi* Nioh3DarkRealm_GetApi(void) { return &g_dr_api; }

__declspec(dllexport) DrStateView* Nioh3DarkRealm_State(void) {
    static DrStateView v;
    v.xw = &g_xw; v.xr = &g_xr; v.xs = &g_xs; v.ps = &g_ps;
    v.ps_row = &g_ps_row; v.ps_far = &g_ps_far; v.xw_busy = &g_xw_busy;
    v.cfg_xearly = &g_cfg_xearly; v.cfg_xcells = &g_cfg_xcells;
    v.cfg_xaoskip = &g_cfg_xaoskip; v.cfg_xforce = &g_cfg_xforce;
    v.api = &g_dr_api;
    return &v;
}

__declspec(dllexport) int Nioh3DarkRealm_CellCapSet(int n) { return CellCapSet(n); }
__declspec(dllexport) int Nioh3DarkRealm_CellStats(uint64_t* n, uint64_t* ready, uint64_t* loading, uint64_t* relq, uint64_t* m) {
    return CellStats(n, ready, loading, relq, m);
}
__declspec(dllexport) void Nioh3DarkRealm_AreaObjDetail(const char* why) { AreaObjDetail(why); }

__declspec(dllexport) void Nioh3DarkRealm_Attach(const DrHost* h) {
    if (!h) return;
    g_host = *h;
    g_dr_api.HomeCapture = g_host.HomeCapture;
    if (g_host.TickRegister) {
        g_host.TickRegister(N3_TICK_XS, DrTickXs);
        g_host.TickRegister(N3_TICK_XW, DrTickXw);
        g_host.TickRegister(N3_TICK_XW, DrTickFar);
    }
}

__declspec(dllexport) void Nioh3DarkRealm_LoadIni(const char* ini) {
    if (!ini) return;
    WkCrossWorldIni((char*)ini);
    WkAreaObjHook();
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
        Log("Nioh3DarkRealm loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}

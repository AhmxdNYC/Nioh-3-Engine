// Nioh3DpsMeter.dll (TASK #197455, human #197448; tools batch B). The DPS meter. Bodies stay in dpsmeter/dps_meter_game.h.
// A pure user of the tools (user rules 3 / 12 / 13): it needs nothing but Core and the Combat tool, and hosts nobody.
//  - hits: the Combat tool ("combat", shared/abi/combat_abi.h): HP observe (raw damage, the number the game shows) and Ki observe
//    of the hits that really took Ki (N3CB_HIT_KI_TAKEN, the game's own amount); the attacker getter.
//  - its own Core tick: the game clock, the fight end, the settings poll.
//  - settings: its own Mods\DpsMeter\Nioh3DpsMeter.ini (common/own_ini.h; [DpsMeter] taken over once from Nioh3Training.ini).
//  - on / off: [Mods] DpsMeter (Mods page / Mod Forge) only; Core's live flag.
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
#define N3_LOG_NAME "Nioh3DpsMeter"  // its own log, not the shared Nioh3Training.log name (2.0.28)
#include "../common/mod_base.h"
#include "../common/game_readers.h"
#include "../shared/n3modules.h"
#include "../shared/meter_onoff.h"
#include "../common/own_ini.h"        // its own Nioh3DpsMeter.ini next to the DLL, [DpsMeter] taken over once from Nioh3Training.ini
static char g_dps_own[MAX_PATH];
static BOOL CALLBACK DpsOwnOnce(PINIT_ONCE o, PVOID p, PVOID* c) {
    (void)o; (void)p; (void)c;
    OwnIniPath((const void*)DpsOwnOnce, "Nioh3DpsMeter.ini", g_dps_own);
    static const OwnIniKey keys[] = {{"DpsMeter", 0, 0}};
    OwnIniMigrate(g_dps_own, keys, 1, "DPS METER");
    return TRUE;
}
static void DpsIniPathOwn(char ini[MAX_PATH]) {
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    InitOnceExecuteOnce(&once, DpsOwnOnce, 0, 0);
    snprintf(ini, MAX_PATH, "%s", g_dps_own);
}
#include "../shared/livegate.h"       // v3 Core live on/off flag ([Mods] DpsMeter)
#include "../shared/meter_onoff_abi.h"  // Nioh3DpsMeter_SetOn (Mods page)
#include "../shared/abi/n3svc.h"
#include "../shared/abi/combat_abi.h"
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "../common/boss_spawn.h"     // ActorDeadNow (read only)
#pragma clang diagnostic pop

static const Nioh3CoreApi* g_core;
static const N3CombatApi* g_cb;
static volatile LONG g_dps_on;  // the meter is on this session (meter_onoff.h latch; Core's flag gates the tick and the hits too)

// ---- hits: the Combat tool (hooks go in lazily through hooks_want) ----
static volatile LONG g_hpdmg_hooked, g_pst_ki_hooked;  // 0 not asked, 1 in, 2 not on this game version / no Combat tool
static volatile LONG g_pst_atk_ok;                      // the attacker getter (325F40) resolved
static uint32_t DpsCbWant(uint32_t cap, const char* why) {
    if (!g_cb || !g_cb->hooks_want) return 0;
    const uint32_t c = g_cb->hooks_want(cap | N3CB_CAP_ATTACKER, why);
    InterlockedExchange(&g_pst_atk_ok, (c & N3CB_CAP_ATTACKER) ? 1 : 0);
    return c;
}
static int HpDmgHookInstall(const char* who) {
    if (g_hpdmg_hooked) return g_hpdmg_hooked == 1;
    const uint32_t c = DpsCbWant(N3CB_CAP_HP, who);
    InterlockedExchange(&g_hpdmg_hooked, (c & N3CB_CAP_HP) ? 1 : 2);
    if (!g_cb) Log("DPS METER: the Combat tool is not loaded: no hits will count");
    return g_hpdmg_hooked == 1;
}
static void PstKiHookInstall(void) {
    if (g_pst_ki_hooked) return;
    const uint32_t c = DpsCbWant(N3CB_CAP_KI, "DPS meter Ki damage");
    InterlockedExchange(&g_pst_ki_hooked, (c & N3CB_CAP_KI) ? 1 : 2);
}
static uint64_t DpsAttacker(uint64_t hit) { return g_cb && g_cb->attacker && hit ? g_cb->attacker(hit) : 0; }
static int GateMenuOpen(void) { return 0; }  // Training's gate menu: not ours

#include "dps_meter_game.h"

static void DpsHpObs(void* ctx, N3CbHpHit* h) { (void)ctx; DpsHpEvent(h->hp, h->raw, h->hit); }
static void DpsKiObs(void* ctx, N3CbKiHit* h) { (void)ctx; if (h->flags & N3CB_HIT_KI_TAKEN) DpsKiEvent(h->K, h->raw, h->hit); }  // only a hit that really took Ki
static void DpsNeedUpdate(void) {  // hold "combat" while the meter is on
    const int on = lg_on() && g_dps_on;
    static int last = -1;
    if (on == last) return;
    last = on;
    if (NIOH3_CORE_HAS_V4(g_core) && g_cb) { if (on) g_core->svc_acquire(N3_COMBAT_SVC, "DpsMeter"); else g_core->svc_release(N3_COMBAT_SVC, "DpsMeter"); }
}
static void DpsCoreTick(void* ctx) {  // Core tick (game thread, every frame)
    (void)ctx;
    DpsIniPoll();
    DpsNeedUpdate();
    if (!g_dps_on) return;
    __try { DpsTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("DPS METER: tick exception %08lX - off for this session", GetExceptionCode()); InterlockedExchange(&g_dps_on, 0); }
}

// ---- exports: Boss Rematch's Player page rows and Training's old Nioh3Training_Dps* names forward here ----
__declspec(dllexport) int Nioh3DpsMeter_Get(void) { return Nioh3Training_DpsGet(); }
__declspec(dllexport) int Nioh3DpsMeter_Set(int on) { const int v = Nioh3Training_DpsSet(on); DpsNeedUpdate(); return v; }
__declspec(dllexport) int Nioh3DpsMeter_TimerGet(void) { return Nioh3Training_DpsTimerGet(); }
__declspec(dllexport) int Nioh3DpsMeter_TimerSet(int sec) { return Nioh3Training_DpsTimerSet(sec); }

// Live on/off (v3 Core): [Mods] DpsMeter is the one switch; the stamp is written once Core's flag decides (see stylemeter.c).
static void DpsStampFromCore(void) {
    char ini[MAX_PATH]; DpsIniPathOwn(ini);
    if (GetPrivateProfileIntA("DpsMeter", "OnFromModsV", 0, ini) > 0) return;
    WritePrivateProfileStringA("DpsMeter", "On", "1", ini);
    WritePrivateProfileStringA("DpsMeter", "OnFromModsV", "1", ini);
    Log("METER ON/OFF: [DpsMeter] OnFromModsV=1 written ([Mods] DpsMeter decides, Core live flag)");
}
__declspec(dllexport) int Nioh3DpsMeter_SetOn(int want) { const int v = DpsSetOn(want); DpsNeedUpdate(); return v; }
__declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    DpsStampFromCore();
    DpsSetOn(on ? 1 : 0);
    DpsNeedUpdate();
}
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    g_core = api;
    const int bound = lg_bind(api, "DpsMeter");
    g_cb = (const N3CombatApi*)N3SvcGet(api, N3_COMBAT_SVC, 1);
    char ini[MAX_PATH]; DpsIniPathOwn(ini);
    DpsLoadIni(ini);
    Log("DPS METER: settings %s; combat %s, Core tick %s", ini, g_cb ? "bound" : "MISSING (needs the Combat tool: no hits)", NIOH3_CORE_HAS_V4(api) ? "v4" : "MISSING (needs Core v4)");
    if (g_cb && g_cb->hp_add) g_cb->hp_add(N3CB_OBSERVE, 200, DpsHpObs, 0, lg_flag(), "DpsMeter");
    if (g_cb && g_cb->ki_add) g_cb->ki_add(N3CB_OBSERVE, 200, DpsKiObs, 0, lg_flag(), "DpsMeter");
    if (NIOH3_CORE_HAS_V4(api) && api->tick_add) api->tick_add(120, DpsCoreTick, 0, lg_flag(), "DpsMeter");
    if (bound && !lg_on()) {  // loaded dormant ([Mods] DpsMeter=0)
        DpsStampFromCore();
        DpsSetOn(0);
        Log("DPS METER: loaded dormant ([Mods] DpsMeter=0), idle until turned on in the Mods page");
    }
    DpsNeedUpdate();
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
        Log("Nioh3DpsMeter loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}

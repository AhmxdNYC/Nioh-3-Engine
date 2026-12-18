// Training side of the DPS Meter split (TASK #197455, human #197448). Included once from training_debug.h, where
// dps_meter_game.h used to be. The meter lives in Nioh3DpsMeter.dll; Training keeps only what it already owns:
// the shared HP / Ki damage hooks (they call DpsHpEvent / DpsKiEvent, one hook each), the pump tick and g_dps_on
// (the Ki hook reads it). The Nioh3Training_Dps* exports stay for Boss Rematch's Player page and forward to the DLL.
// A missing DLL logs once; the meter stays off and Nioh3Training_DpsGet / DpsTimerGet return -1 (the rows hide).
#ifndef N3_DPS_ACCESS_H
#define N3_DPS_ACCESS_H
#include "../shared/dps_abi.h"
#include "../shared/n3modules.h"  // N3ModA: module .dll first, then the layout-1 root .asi (TASK #197037)

static DpsMeterApi* g_dps_api;
static int g_dps_miss;

static void DpsEnsure(void) {
    if (g_dps_api || g_dps_miss) return;
    HMODULE m = GetModuleHandleW(L"Nioh3DpsMeter.dll");
    if (!m) m = N3ModA("Nioh3DpsMeter");
    DpsMeterApi* (*getApi)(void) = m ? (DpsMeterApi* (*)(void))GetProcAddress(m, "Nioh3DpsMeter_GetApi") : 0;
    void (*attach)(const DpsHost*) = m ? (void (*)(const DpsHost*))GetProcAddress(m, "Nioh3DpsMeter_Attach") : 0;
    if (!getApi || !attach) {
        g_dps_miss = 1;
        Log("DPS METER: Nioh3DpsMeter.dll is not loaded; the DPS meter stays off");
        return;
    }
    DpsHost h;
    memset(&h, 0, sizeof h);
    h.version = N3_DPSMETER_HOST_VERSION;
    h.dps_on = &g_dps_on;
    h.pst_atk_ok = &g_pst_atk_ok;
    h.pst_ki_hooked = &g_pst_ki_hooked;
    h.hpdmg_hooked = &g_hpdmg_hooked;
    h.HpDmgHookInstall = HpDmgHookInstall;
    h.PstKiHookInstall = PstKiHookInstall;
    h.ActorDeadNow = ActorDeadNow;
    h.GateMenuOpen = GateMenuOpen;
    attach(&h);
    DpsMeterApi* api = getApi();
    if (!api || api->version != N3_DPSMETER_VERSION) {
        g_dps_miss = 1;
        Log("DPS METER: Nioh3DpsMeter.dll table version differs; the DPS meter stays off");
        return;
    }
    g_dps_api = api;
}

__attribute__((noinline)) static void DpsLoadIni(const char* ini) { DpsEnsure(); if (g_dps_api && g_dps_api->LoadIni) g_dps_api->LoadIni(ini); }
__attribute__((noinline)) static void DpsIniPoll(void) { if (g_dps_api && g_dps_api->IniPoll) g_dps_api->IniPoll(); }
__attribute__((noinline)) static void DpsTick(void) { if (g_dps_api && g_dps_api->Tick) g_dps_api->Tick(); }
__attribute__((noinline)) static void DpsHpEvent(uint64_t hp, int raw, uint64_t hit) { if (g_dps_on && g_dps_api && g_dps_api->HpEvent) g_dps_api->HpEvent(hp, raw, hit); }
__attribute__((noinline)) static void DpsKiEvent(uint64_t K, float amt, uint64_t hit) { if (g_dps_on && g_dps_api && g_dps_api->KiEvent) g_dps_api->KiEvent(K, amt, hit); }

__attribute__((noinline)) N3T_API int Nioh3Training_DpsGet(void) { DpsEnsure(); return g_dps_api && g_dps_api->Get ? g_dps_api->Get() : -1; }
__attribute__((noinline)) N3T_API int Nioh3Training_DpsSet(int on) { DpsEnsure(); return g_dps_api && g_dps_api->Set ? g_dps_api->Set(on) : -1; }
__attribute__((noinline)) N3T_API int Nioh3Training_DpsTimerGet(void) { DpsEnsure(); return g_dps_api && g_dps_api->TimerGet ? g_dps_api->TimerGet() : -1; }
__attribute__((noinline)) N3T_API int Nioh3Training_DpsTimerSet(int sec) { DpsEnsure(); return g_dps_api && g_dps_api->TimerSet ? g_dps_api->TimerSet(sec) : -1; }
#endif

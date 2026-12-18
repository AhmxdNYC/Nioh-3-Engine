// Training side of the crouch cancel move into Nioh3SoulCores.dll (TASK #197465, human #197460).
// Included once from training_debug.h, where crouch_cancel_game.h used to be (after fm_access.h / sm_access.h: g_fp, g_tmc).
// Training keeps g_cc_on (training_entry_cover.h: the frame-probe gates read it) and feeds each probe step to Soul Cores.
// No Soul Cores DLL: one log line, the trainer stays off.
#ifndef N3_CC_ACCESS_H
#define N3_CC_ACCESS_H
#include "../shared/cc_host.h"
#include "../shared/n3modules.h"

static CcApi* g_cc_api;
static int g_cc_miss;

static void CcEnsure(void) {
    if (g_cc_api || g_cc_miss) return;
    HMODULE m = GetModuleHandleW(L"Nioh3SoulCores.dll");
    if (!m) m = N3ModA("Nioh3SoulCores");
    CcApi* (*getApi)(void) = m ? (CcApi* (*)(void))GetProcAddress(m, "Nioh3SoulCores_CcGetApi") : 0;
    void (*attach)(const CcHost*) = m ? (void (*)(const CcHost*))GetProcAddress(m, "Nioh3SoulCores_CcAttach") : 0;
    if (!getApi || !attach) {
        g_cc_miss = 1;
        InterlockedExchange(&g_cc_on, 0);
        Log("CROUCH CANCEL: Nioh3SoulCores.dll has no crouch cancel trainer; it stays off");
        return;
    }
    CcHost h;
    memset(&h, 0, sizeof h);
    h.version = N3_CC_HOST_VERSION;
    h.cc_on = &g_cc_on;
    h.GateMenuOpen = GateMenuOpen;
    h.Log = Log;
    attach(&h);
    CcApi* api = getApi();
    if (!api || api->version != N3_CC_VERSION) {
        g_cc_miss = 1;
        InterlockedExchange(&g_cc_on, 0);
        Log("CROUCH CANCEL: Nioh3SoulCores.dll trainer table version differs; it stays off");
        return;
    }
    g_cc_api = api;
}
__attribute__((noinline)) static void CcLoadIni(const char* ini) {
    CcEnsure();
    if (g_cc_api && g_cc_api->LoadIni) g_cc_api->LoadIni(ini);
}
static void CcFeed(void) {  // FpTick (Nioh3FrameMeter.dll through FmHost.CcFeed), FpLock held
    if (!g_cc_on || !g_cc_api || !g_cc_api->Feed) return;
    SmTmtmCfg cfg = g_tmc; if (!cfg.nThr || !cfg.nCrouch) SmTmtmCfgDefaults(&cfg);
    const int pl = g_fp[FP_PL].valid;
    const uint32_t act = pl && g_fp[FP_PL].run.act != 0xFFFFFFFFu ? g_fp[FP_PL].run.act : 0;
    g_cc_api->Feed(&cfg, g_fp_gms, act, pl && g_fp[FP_PL].run.hits > 0);
}
#endif

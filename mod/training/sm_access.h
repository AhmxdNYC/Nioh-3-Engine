// Training side of the Style Meter split (TASK #196044).
// Included once from training_debug.h, where style_meter_game.h used to be.
// Call sites keep SmCapture / SmFeed / SmIniPoll / SmLoadIni / SmHpEvent / SmWeaponSlot / SmKiEvent.
// A missing DLL logs once and those calls do nothing.
#ifndef N3_SM_ACCESS_H
#define N3_SM_ACCESS_H
#include "../shared/sm_host.h"
#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)

static StyleMeterApi* g_sm_api;
static int g_sm_miss;
static SmTmtmCfg g_tmc;

static void SmFill(SmHost* h) {
    FmEnsure();  // frame-meter buffers are the ones the style meter reads (TASK #196146)
    memset(h, 0, sizeof *h);
    h->version = N3_SM_HOST_VERSION;
    h->fp = g_fp;
    h->fpw = g_fpw;
    h->fp_gms = &g_fp_gms;
    h->fp_frame = &g_fp_frame;
    h->slot_act = g_slot_act;
    h->slot_chr = g_slot_chr;
    h->pst_live = &g_pst_live;
    h->pst_atk_ok = &g_pst_atk_ok;
    h->pst_ki_hooked = &g_pst_ki_hooked;
    h->hpdmg_hooked = &g_hpdmg_hooked;
    h->soul_uses = &g_soul_uses;
    h->grapple_ev = &g_sm_grappleEv;
    h->cfg_sm = &g_cfg_sm;
    h->sm_wnd = &g_sm_wnd;
    h->cfg_padfast = &g_cfg_sm_padfast;
    h->tmc = &g_tmc;
    h->dbg_frozen = &g_dbg_frozen;
    h->menu_frozen = &g_menu_frozen;
    h->fd_wnd = &g_fd_wnd;
    h->fm_wnd = &g_fm_wnd;
    h->ap_wnd = &g_ap_wnd;
    h->fz_over = &g_fz_over;
    h->fm_ki_quiet = &g_fm_ki_quiet;
    h->fm_pl_stamp = &g_fm_pl_stamp;
    h->fm_pl_ifr = &g_fm_pl_ifr;
    h->fm_pl_ki = &g_fm_pl_ki;
    h->fm_pl_kiperf = &g_fm_pl_kiperf;
    h->kp_flag = &g_kp_flag;
    h->kp_flag_hooked = &g_kp_flag_hooked;
    h->cfg_fm_unfocused = &g_cfg_fm_unfocused;
    h->ap = &g_ap;
    h->ActorTeam = ActorTeam;
    h->ActorDeadNow = ActorDeadNow;
    h->BvActor = BvActor;
    h->KbCollect = KbCollect;
    h->FmHumanBoss = FmHumanBoss;
    h->FmPlayerIfrBits = (int (*)(void*))FmPlayerIfrBits;
    h->FmPlayerKiOpen = FmPlayerKiOpen;
    h->FmPlayerKiLanded = FmPlayerKiLanded;
    h->FmPadRB = FmPadRB;
    h->HpDmgHookInstall = HpDmgHookInstall;
    h->PstKiHookInstall = PstKiHookInstall;
    h->ApNewRun = ApNewRun;
    h->ApPctNow = ApPctNow;
    h->NkmRead = NkmRead;
    h->BossName = Nioh3Training_BossName;
    h->GateMenuOpen = GateMenuOpen;
    h->OvGameMenuHide = OvGameMenuHide;
    h->ControllerFeaturesOn = ControllerFeaturesOn;
}

static void SmEnsure(void) {
    if (g_sm_api || g_sm_miss) return;
    HMODULE m = GetModuleHandleW(L"Nioh3StyleMeter.dll");
    if (!m) m = N3ModA("Nioh3StyleMeter");
    StyleMeterApi* (*getApi)(void) = m ? (StyleMeterApi* (*)(void))GetProcAddress(m, "Nioh3StyleMeter_GetApi") : 0;
    void (*attach)(const SmHost*) = m ? (void (*)(const SmHost*))GetProcAddress(m, "Nioh3StyleMeter_Attach") : 0;
    if (!getApi || !attach) {
        g_sm_miss = 1;
        Log("STYLE METER: Nioh3StyleMeter.dll is not loaded; scoring stays off");
        return;
    }
    SmHost h;
    SmFill(&h);
    attach(&h);
    StyleMeterApi* api = getApi();
    if (!api || api->version != N3_STYLEMETER_VERSION) {
        g_sm_miss = 1;
        Log("STYLE METER: Nioh3StyleMeter.dll table version differs; scoring stays off");
        return;
    }
    g_sm_api = api;
}

__attribute__((noinline)) static void SmLoadIni(const char* ini) { SmEnsure(); if (g_sm_api && g_sm_api->LoadIni) g_sm_api->LoadIni(ini); }
__attribute__((noinline)) static void SmIniPoll(void) { SmEnsure(); if (g_sm_api && g_sm_api->IniPoll) g_sm_api->IniPoll(); }
__attribute__((noinline)) static void SmCapture(void) { if (g_sm_api && g_sm_api->Capture) g_sm_api->Capture(); }
__attribute__((noinline)) static void SmFeed(double gdt) { if (g_sm_api && g_sm_api->Feed) g_sm_api->Feed(gdt); }
__attribute__((noinline)) static void SmHpEvent(uint64_t hp, int raw, uint64_t hit) { if (g_sm_api && g_sm_api->HpEvent) g_sm_api->HpEvent(hp, raw, hit); }
__attribute__((noinline)) static void SmKiEvent(uint64_t K, float amt, uint64_t hit) { if (g_sm_api && g_sm_api->KiEvent) g_sm_api->KiEvent(K, amt, hit); }
__attribute__((noinline)) static int SmWeaponSlot(void) { return g_sm_api && g_sm_api->WeaponSlot ? g_sm_api->WeaponSlot() : -1; }

__attribute__((noinline)) N3T_API int Nioh3Training_StyleKeys(void) {
    SmEnsure();
    return g_sm_api && g_sm_api->StyleKeys ? g_sm_api->StyleKeys() : 0;
}
__attribute__((noinline)) N3T_API int Nioh3Training_StyleGet(int what) {
    SmEnsure();
    return g_sm_api && g_sm_api->StyleGet ? g_sm_api->StyleGet(what) : -1;
}
__attribute__((noinline)) N3T_API int Nioh3Training_StyleSet(int what, int value) {
    SmEnsure();
    return g_sm_api && g_sm_api->StyleSet ? g_sm_api->StyleSet(what, value) : -1;
}
#endif

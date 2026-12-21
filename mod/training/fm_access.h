// Training side of the Frame Meter split (TASK #196146).
// Included once from training_debug.h, where frame_probe_game.h and frame_meter_game.h used to be.
// Call sites keep FpTick / FpInstall / FmLoadIni / NkmLoadIni / NkmTick / FmIfHpLog.
// A missing DLL logs once. The probe and both meters stay off. Training keeps running.
#ifndef N3_FM_ACCESS_H
#define N3_FM_ACCESS_H
#include "../shared/fm_host.h"
#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)

static FrameMeterApi* g_fm_api;
static int g_fm_miss;
static FmSlot g_fp_off[N3T_SLOTS + 1];
static FmWin g_fpw_off[FP_WIN];
static double g_fp_gms_off;
static volatile uint32_t g_fp_frame_off;
static int g_cfg_fp_off;
static HWND g_fm_wnd_off;
static int g_fm_ki_quiet_off;
static uint32_t g_fm_pl_stamp_off = 0xFFFFFFFFu;
static int g_fm_pl_ifr_off, g_fm_pl_ki_off, g_fm_pl_kiperf_off;
typedef struct { volatile uint32_t seq; } FmKpView;
static FmKpView g_kp_off;
static int g_kp_hook_off, g_cfg_fm_unfocused_off;
static volatile LONG g_fp_hooked_off;
static double g_fm_clock_off;
static HWND g_nkm_wnd_off;
static volatile LONG g_fz_over;

#ifndef FP_PL
#define FP_PL N3T_SLOTS
#endif
#define g_fp (g_fm_api && g_fm_api->fp ? g_fm_api->fp : g_fp_off)
#define g_fpw (g_fm_api && g_fm_api->fpw ? g_fm_api->fpw : g_fpw_off)
#define g_fp_gms (*(g_fm_api && g_fm_api->fp_gms ? g_fm_api->fp_gms : &g_fp_gms_off))
#define g_fp_frame (*(g_fm_api && g_fm_api->fp_frame ? g_fm_api->fp_frame : &g_fp_frame_off))
#define g_cfg_fp (*(g_fm_api && g_fm_api->cfg_fp ? g_fm_api->cfg_fp : &g_cfg_fp_off))
#define g_fm_wnd (*(g_fm_api && g_fm_api->fm_wnd ? g_fm_api->fm_wnd : &g_fm_wnd_off))
#define g_fm_ki_quiet (*(g_fm_api && g_fm_api->fm_ki_quiet ? g_fm_api->fm_ki_quiet : &g_fm_ki_quiet_off))
#define g_fm_pl_stamp (*(g_fm_api && g_fm_api->fm_pl_stamp ? g_fm_api->fm_pl_stamp : &g_fm_pl_stamp_off))
#define g_fm_pl_ifr (*(g_fm_api && g_fm_api->fm_pl_ifr ? g_fm_api->fm_pl_ifr : &g_fm_pl_ifr_off))
#define g_fm_pl_ki (*(g_fm_api && g_fm_api->fm_pl_ki ? g_fm_api->fm_pl_ki : &g_fm_pl_ki_off))
#define g_fm_pl_kiperf (*(g_fm_api && g_fm_api->fm_pl_kiperf ? g_fm_api->fm_pl_kiperf : &g_fm_pl_kiperf_off))
#define g_kp_flag (*(FmKpView*)(g_fm_api && g_fm_api->kp_flag ? g_fm_api->kp_flag : (void*)&g_kp_off))
#define g_kp_flag_hooked (*(g_fm_api && g_fm_api->kp_flag_hooked ? g_fm_api->kp_flag_hooked : &g_kp_hook_off))
#define g_cfg_fm_unfocused (*(g_fm_api && g_fm_api->cfg_fm_unfocused ? g_fm_api->cfg_fm_unfocused : &g_cfg_fm_unfocused_off))
#define g_fp_hooked (*(g_fm_api && g_fm_api->fp_hooked ? g_fm_api->fp_hooked : &g_fp_hooked_off))
#define g_fm_clock (*(g_fm_api && g_fm_api->fm_clock ? g_fm_api->fm_clock : &g_fm_clock_off))
#define g_nkm_wnd (*(g_fm_api && g_fm_api->nkm_wnd ? g_fm_api->nkm_wnd : &g_nkm_wnd_off))

static void SmCapture(void);
static void SmFeed(double gdt);
static void SmIniPoll(void);
static void CcFeed(void);
static void BifFeed(void);
static void KptFeed(void);  // ki_pulse_game.h
// human 2026-12-20 Attack names overlay (attack_overlay_game.h): the host's Ki Pulse slot carries both trainers - gate = Ki Pulse
// trainer ON or the overlay ON, feed = both feeds (each checks its own switch). Nioh3FrameMeter.dll and its host version stay as they are.
// meterhost.c (the meter DLLs' own host without Training) compiles this header too: there the slot stays the plain Ki Pulse one.
#ifndef N3_METERHOST_TU
static volatile LONG g_ao_on, g_fm_kpt_gate;
static void FmKptGateFeed(void);
static void AoGateSync(void);
#define N3_FM_KPT_GATE (&g_fm_kpt_gate)
#define N3_FM_KPT_FEED FmKptGateFeed
#else
#define N3_FM_KPT_GATE (&g_kpt_on)
#define N3_FM_KPT_FEED KptFeed
#endif
static int FmHumanBoss(uint64_t actor, uint32_t chr);

static void FmFill(FmHost* h) {
    memset(h, 0, sizeof *h);
    h->version = N3_FRAMEMETER_HOST_VERSION;
    h->pst = &g_pst;
    h->pst_live = &g_pst_live;
    h->cfg_sm = &g_cfg_sm;
    h->cc_on = &g_cc_on;
    h->bif_on = &g_bif_on;
    h->slot_chr = g_slot_chr;
    h->rows = g_rows;
    h->nrows = &g_nrows;
    h->menu_frozen = &g_menu_frozen;
    h->dbg_frozen = &g_dbg_frozen;
    h->fz_over = &g_fz_over;
    h->ap_wnd = &g_ap_wnd;
    h->fd_wnd = &g_fd_wnd;
    h->sm_wnd = &g_sm_wnd;
    h->BvActor = BvActor;
    h->GateMenuOpen = GateMenuOpen;
    h->OvGameMenuHide = OvGameMenuHide;
    h->FmHumanBoss = FmHumanBoss;
    h->ControllerFeaturesOn = ControllerFeaturesOn;
    h->KfStock = KfStock;
    h->KfEffective = KfEffective;
    h->SmCapture = SmCapture;
    h->SmFeed = SmFeed;
    h->SmIniPoll = SmIniPoll;
    h->CcFeed = CcFeed;
    h->BifFeed = BifFeed;
    h->kpt_on = N3_FM_KPT_GATE;  // human 2026-12-20: Ki Pulse trainer or Attack names overlay (Training)
    h->KptFeed = N3_FM_KPT_FEED;
}

static void FmEnsure(void) {
    if (g_fm_api || g_fm_miss) return;
    HMODULE m = GetModuleHandleW(L"Nioh3FrameMeter.dll");
    if (!m) m = N3ModA("Nioh3FrameMeter");
    FrameMeterApi* (*getApi)(void) = m ? (FrameMeterApi* (*)(void))GetProcAddress(m, "Nioh3FrameMeter_GetApi") : 0;
    void (*attach)(const FmHost*) = m ? (void (*)(const FmHost*))GetProcAddress(m, "Nioh3FrameMeter_Attach") : 0;
    if (!getApi || !attach) {
        g_fm_miss = 1;
        Log("FRAME METER: Nioh3FrameMeter.dll is not loaded; the meter stays off");
        return;
    }
    FmHost h;
    FmFill(&h);
    attach(&h);
    FrameMeterApi* api = getApi();
    if (!api || api->version != N3_FRAMEMETER_VERSION) {
        g_fm_miss = 1;
        Log("FRAME METER: Nioh3FrameMeter.dll table version %u, this Training needs %u (mixed install: modules from different versions); the meter stays off",
            api ? (unsigned)api->version : 0u, (unsigned)N3_FRAMEMETER_VERSION);
        return;
    }
    g_fm_api = api;
}

__attribute__((noinline)) static void FpTick(void) { FmEnsure(); if (g_fm_api && g_fm_api->Tick) g_fm_api->Tick(); }
__attribute__((noinline)) static void FpInstall(void) { FmEnsure(); if (g_fm_api && g_fm_api->Install) g_fm_api->Install(); }
__attribute__((noinline)) static void FpUnlock(void) { if (g_fm_api && g_fm_api->Unlock) g_fm_api->Unlock(); }
__attribute__((noinline)) static void FmLoadIni(const char* ini) { FmEnsure(); if (g_fm_api && g_fm_api->LoadIni) g_fm_api->LoadIni(ini); }
__attribute__((noinline)) static void NkmLoadIni(const char* ini) { FmEnsure(); if (g_fm_api && g_fm_api->NkmLoadIni) g_fm_api->NkmLoadIni(ini); }
__attribute__((noinline)) static void NkmTick(int live) { FmEnsure(); if (g_fm_api && g_fm_api->NkmTick) g_fm_api->NkmTick(live); }
__attribute__((noinline)) static void FmIfHpLog(uint64_t hp, int raw, int scaled, int applied, uint64_t hit) {
    FmEnsure();
    if (g_fm_api && g_fm_api->IfHpLog) g_fm_api->IfHpLog(hp, raw, scaled, applied, hit);
}
__attribute__((noinline)) static int NkmRead(uint64_t a, float* cur, float* mx, float* k60, int* dead) {
    FmEnsure();
    return g_fm_api && g_fm_api->NkmRead ? g_fm_api->NkmRead(a, cur, mx, k60, dead) : 0;
}
__attribute__((noinline)) static int FmPlayerIfrBits(void* s) {
    FmEnsure();
    return g_fm_api && g_fm_api->PlayerIfrBits ? g_fm_api->PlayerIfrBits(s) : 0;
}
__attribute__((noinline)) static int FmPlayerKiOpen(uint64_t actor) {
    FmEnsure();
    return g_fm_api && g_fm_api->PlayerKiOpen ? g_fm_api->PlayerKiOpen(actor) : 0;
}
__attribute__((noinline)) static int FmPlayerKiLanded(uint64_t actor, float* kt, float* ki, float* t74) {
    FmEnsure();
    return g_fm_api && g_fm_api->PlayerKiLanded ? g_fm_api->PlayerKiLanded(actor, kt, ki, t74) : 0;
}
__attribute__((noinline)) static int FmPadRB(void) {
    FmEnsure();
    return g_fm_api && g_fm_api->PadRB ? g_fm_api->PadRB() : 0;
}
#endif

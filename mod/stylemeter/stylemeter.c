// Nioh3StyleMeter.dll (TASK #196044). Bodies stay in style_meter_game.h.
// The common loader maps this after EnemyAI and before Training. Training resolves the table.
// A missing BossRematch export keeps scoring and skips the result card (one log line).
#define N3_STYLEMETER_DLL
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
#include "../shared/pattern_skip.h"
#include "../frame_meter/frame_probe.h"
#include "../negki_meter/negki_meter.h"
#include "../training/ap_track.h"
#include "../shared/bm_api.h"
#include "../shared/sm_host.h"
#include "../shared/livegate.h"       // v3 Core live on/off flag ([Mods] StyleMeter)
#include "../shared/meter_onoff_abi.h"  // Nioh3StyleMeter_SetOn (Mods page)
#include "../shared/fresh_round.h"  // user 2026-12-22: Training FreshRound serial
void N3MhStart(void);  // mod/meterhost/meterhost.c: the standalone host (hosts the meters when Training is not loaded)

#define N3T_SLOTS 26
#define FP_PL N3T_SLOTS
#define FP_WIN 128
#define KB_MAX 4
#define FMF_NODMG 1

typedef struct { uint64_t a, ai, ctrl; uint32_t chr; int valid, pulse, pulseUb, pulseGrab, nodmg; FpRun run, runW; double stopMs; } SmFp;
typedef struct { uint64_t obj, H; int pid, slot, idx, used, great, grab; double t, t0, gt, gt0; uint32_t f, act; } SmFpw;
typedef struct { volatile uint32_t seq; } SmKp;
typedef struct { uint32_t mask, r18, s48; uint64_t a8, ae0, ea0, eb0, s2dc8, rec, q0; uint16_t next, recAct; uint8_t abc0, adb1; int ok, called; } FmiState;

static SmHost g_sm_host;

#define ActorTeam g_sm_host.ActorTeam
#define ActorDeadNow g_sm_host.ActorDeadNow
#define BvActor g_sm_host.BvActor
#define KbCollect g_sm_host.KbCollect
#define FmHumanBoss g_sm_host.FmHumanBoss
#define FmPlayerIfrBits ((int (*)(FmiState*))g_sm_host.FmPlayerIfrBits)
#define FmPlayerKiOpen g_sm_host.FmPlayerKiOpen
#define FmPlayerKiLanded g_sm_host.FmPlayerKiLanded
#define FmPadRB g_sm_host.FmPadRB
#define HpDmgHookInstall g_sm_host.HpDmgHookInstall
#define PstKiHookInstall g_sm_host.PstKiHookInstall
#define ApNewRun g_sm_host.ApNewRun
#define ApPctNow g_sm_host.ApPctNow
#define NkmRead g_sm_host.NkmRead
#define Nioh3Training_BossName g_sm_host.BossName
#define GateMenuOpen g_sm_host.GateMenuOpen
#define OvGameMenuHide g_sm_host.OvGameMenuHide
#define ControllerFeaturesOn g_sm_host.ControllerFeaturesOn
#define g_fp ((SmFp*)g_sm_host.fp)
#define g_fpw ((SmFpw*)g_sm_host.fpw)
#define g_fp_gms (*g_sm_host.fp_gms)
#define g_fp_frame (*g_sm_host.fp_frame)
#define g_slot_act (g_sm_host.slot_act)
#define g_slot_chr (g_sm_host.slot_chr)
#define g_pst_live (*g_sm_host.pst_live)
#define g_pst_atk_ok (*g_sm_host.pst_atk_ok)
#define g_pst_ki_hooked (*g_sm_host.pst_ki_hooked)
#define g_hpdmg_hooked (*g_sm_host.hpdmg_hooked)
#define g_soul_uses (*g_sm_host.soul_uses)
#define g_sm_grappleEv (*g_sm_host.grapple_ev)
#define g_cfg_sm (*g_sm_host.cfg_sm)
#define g_sm_wnd (*g_sm_host.sm_wnd)
#define g_cfg_sm_padfast (*g_sm_host.cfg_padfast)
#define g_tmc (*g_sm_host.tmc)
#define g_dbg_frozen (*g_sm_host.dbg_frozen)
#define g_menu_frozen (*g_sm_host.menu_frozen)
#define g_fd_wnd (*g_sm_host.fd_wnd)
#define g_fm_wnd (*g_sm_host.fm_wnd)
#define g_ap_wnd (*g_sm_host.ap_wnd)
#define g_fz_over (*g_sm_host.fz_over)
#define g_fm_ki_quiet (*g_sm_host.fm_ki_quiet)
#define g_fm_pl_stamp (*g_sm_host.fm_pl_stamp)
#define g_fm_pl_ifr (*g_sm_host.fm_pl_ifr)
#define g_fm_pl_ki (*g_sm_host.fm_pl_ki)
#define g_fm_pl_kiperf (*g_sm_host.fm_pl_kiperf)
#define g_kp_flag (*(SmKp*)g_sm_host.kp_flag)
#define g_kp_flag_hooked (*g_sm_host.kp_flag_hooked)
#define g_cfg_fm_unfocused (*g_sm_host.cfg_fm_unfocused)
#define g_ap (*(ApTrack*)g_sm_host.ap)

static inline int FmKiPerfect(float kt74) { return kt74 == kt74 && kt74 > 0.05f && kt74 <= 4.f; }
static inline int FmKiPressPerfect(int open, int r1Edge, float kt74) { return open && r1Edge && FmKiPerfect(kt74); }
static int ActorInTable(uint64_t x) { uint64_t cur[1024]; int n = Actors(cur, 1024); for (int i = 0; i < n; ++i) if (cur[i] == x) return 1; return 0; }
static int SlotOf(uint64_t a) { for (int s = 0; a && s < N3T_SLOTS; ++s) if (g_slot_act[s] == a) return s; return -1; }

#include "../training/stone_penance_read.h"  // human 2026-12-18: Stone of Penance card label (read only)
#include "../style_meter/style_meter_game.h"

// Local storage behind every SmHost data pointer until a host attaches (Nioh3StyleMeter_SetOn / StyleGet / StyleSet may run first:
// the Mods page, Core's SetEnabled, Init for a dormant load). Attach replaces the whole table with the host's own objects.
static SmFp g_shf_fp[N3T_SLOTS + 1]; static SmFpw g_shf_fpw[FP_WIN]; static double g_shf_gms; static volatile uint32_t g_shf_frame;
static uint64_t g_shf_slot_act[N3T_SLOTS]; static uint32_t g_shf_slot_chr[N3T_SLOTS];
static volatile LONG g_shf_pst_live, g_shf_atk_ok, g_shf_ki_hooked, g_shf_hp_hooked, g_shf_soul, g_shf_grap, g_shf_dbg, g_shf_menu, g_shf_fz;
static int g_shf_cfg_sm, g_shf_padfast, g_shf_ki_quiet, g_shf_pl_ifr, g_shf_pl_ki, g_shf_pl_kiperf, g_shf_kp_hooked, g_shf_unfocused;
static uint32_t g_shf_pl_stamp = 0xFFFFFFFFu; static SmKp g_shf_kp; static SmTmtmCfg g_shf_tmc; static ApTrack g_shf_ap;
static HWND g_shf_sm_wnd, g_shf_fd_wnd, g_shf_fm_wnd, g_shf_ap_wnd;
static void SmHostFallback(void) {
    SmHost* h = &g_sm_host;
    h->version = N3_SM_HOST_VERSION;
    h->fp = g_shf_fp; h->fpw = g_shf_fpw; h->fp_gms = &g_shf_gms; h->fp_frame = &g_shf_frame;
    h->slot_act = g_shf_slot_act; h->slot_chr = g_shf_slot_chr;
    h->pst_live = &g_shf_pst_live; h->pst_atk_ok = &g_shf_atk_ok; h->pst_ki_hooked = &g_shf_ki_hooked; h->hpdmg_hooked = &g_shf_hp_hooked;
    h->soul_uses = &g_shf_soul; h->grapple_ev = &g_shf_grap; h->cfg_sm = &g_shf_cfg_sm; h->sm_wnd = &g_shf_sm_wnd; h->cfg_padfast = &g_shf_padfast;
    h->tmc = &g_shf_tmc; h->dbg_frozen = &g_shf_dbg; h->menu_frozen = &g_shf_menu; h->fd_wnd = &g_shf_fd_wnd; h->fm_wnd = &g_shf_fm_wnd;
    h->ap_wnd = &g_shf_ap_wnd; h->fz_over = &g_shf_fz; h->fm_ki_quiet = &g_shf_ki_quiet; h->fm_pl_stamp = &g_shf_pl_stamp;
    h->fm_pl_ifr = &g_shf_pl_ifr; h->fm_pl_ki = &g_shf_pl_ki; h->fm_pl_kiperf = &g_shf_pl_kiperf; h->kp_flag = &g_shf_kp;
    h->kp_flag_hooked = &g_shf_kp_hooked; h->cfg_fm_unfocused = &g_shf_unfocused; h->ap = &g_shf_ap;
}

static StyleMeterApi g_sm_api;

__declspec(dllexport) StyleMeterApi* Nioh3StyleMeter_GetApi(void) {
    g_sm_api.version = N3_STYLEMETER_VERSION;
    g_sm_api.LoadIni = SmLoadIni;
    g_sm_api.IniPoll = SmIniPoll;
    g_sm_api.Capture = SmCapture;
    g_sm_api.Feed = SmFeed;
    g_sm_api.HpEvent = SmHpEvent;
    g_sm_api.KiEvent = SmKiEvent;
    g_sm_api.WeaponSlot = SmWeaponSlot;
    g_sm_api.ScoreBosses = Nioh3Training_ScoreBosses;
    g_sm_api.ScoreBoss = Nioh3Training_ScoreBoss;
    g_sm_api.ScoreText = Nioh3Training_ScoreText;
    g_sm_api.ScoreShowCard = Nioh3Training_ScoreShowCard;
    g_sm_api.ScoreDelete = Nioh3Training_ScoreDelete;
    g_sm_api.StyleKeys = Nioh3Training_StyleKeys;
    g_sm_api.StyleGet = Nioh3Training_StyleGet;
    g_sm_api.StyleSet = Nioh3Training_StyleSet;
    return &g_sm_api;
}

__declspec(dllexport) void Nioh3StyleMeter_Attach(const SmHost* h) {
    if (!h) return;
    g_sm_host = *h;
}

// Live on/off (v3 Core): [Mods] StyleMeter is the one switch. The stamp key is written once Core's flag decides (a dormant start or a
// live flip), so the one-time inner-key migration (shared/meter_onoff.h) never undoes the user's Mods-page choice on a later start.
static void SmStampFromCore(void) {
    char ini[MAX_PATH]; N3MeterIniPath(ini);
    if (GetPrivateProfileIntA("StyleMeter", "OnFromModsV", 0, ini) > 0) return;
    WritePrivateProfileStringA("StyleMeter", "StyleMeter", "1", ini);  // older builds read it as their switch; [Mods] decides now
    WritePrivateProfileStringA("StyleMeter", "OnFromModsV", "1", ini);
    Log("METER ON/OFF: [StyleMeter] OnFromModsV=1 written ([Mods] StyleMeter decides, Core live flag)");
}
__declspec(dllexport) int Nioh3StyleMeter_SetOn(int want) { return SmSetOn(want); }
__declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    SmStampFromCore();
    SmSetOn(on ? 1 : 0);
}
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    if (lg_bind(api, "StyleMeter") && !lg_on()) {  // loaded dormant ([Mods] StyleMeter=0): idle until the Mods page turns it on
        SmStampFromCore();
        SmSetOn(0);
        Log("STYLE METER: loaded dormant ([Mods] StyleMeter=0), idle until turned on in the Mods page");
    }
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
        Log("Nioh3StyleMeter loaded, base %p", (void*)B);
        SmHostFallback();  // no host pointer is ever null, even before Training / the standalone host attaches
        N3MhStart();
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}

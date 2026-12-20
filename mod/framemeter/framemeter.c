// Nioh3FrameMeter.dll (TASK #196146). Probe, frame meter and negative Ki meter live here.
// The common loader maps this after StyleMeter and before Training. Training resolves the table.
// A missing DLL leaves Training running; the meters stay off (one log line from the shim).
#define N3_FRAMEMETER_DLL
#define N3T_API static
#define N3T_SLOTS 26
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
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../shared/pattern_skip.h"
#include "../shared/fm_host.h"
#include "../shared/meter_onoff.h"  // N3MeterIniPath
#include "../shared/livegate.h"       // v3 Core live on/off flag ([Mods] FrameMeter)
#include "../shared/meter_onoff_abi.h"  // Nioh3FrameMeter_SetOn (Mods page)
void N3MhStart(void);         // mod/meterhost/meterhost.c: the standalone host (hosts the meters when Training is not loaded)
int N3MhFrameSetOn(int want);  // mod/meterhost/meterhost.c: master on/off ([Practice] FrameMeter in Training's g_pst, or the host's)

static FmHost g_fm_host;

#define g_pst (*g_fm_host.pst)
#define g_pst_live (*g_fm_host.pst_live)
#define g_cfg_sm (*g_fm_host.cfg_sm)
#define g_cc_on (*g_fm_host.cc_on)
#define g_bif_on (g_fm_host.bif_on ? *g_fm_host.bif_on : 0)
#define g_kpt_on (g_fm_host.kpt_on ? *g_fm_host.kpt_on : 0)
#define g_slot_chr (g_fm_host.slot_chr)
#define g_rows (g_fm_host.rows)
#define g_nrows (*g_fm_host.nrows)
#define g_menu_frozen (*g_fm_host.menu_frozen)
#define g_dbg_frozen (*g_fm_host.dbg_frozen)
#define g_fz_over (*g_fm_host.fz_over)
#define g_ap_wnd (*g_fm_host.ap_wnd)
#define g_fd_wnd (*g_fm_host.fd_wnd)
#define g_sm_wnd (*g_fm_host.sm_wnd)

static void SmCapture(void) { if (g_fm_host.SmCapture) g_fm_host.SmCapture(); }
static void SmFeed(double gdt) { if (g_fm_host.SmFeed) g_fm_host.SmFeed(gdt); }
static void SmIniPoll(void) { if (g_fm_host.SmIniPoll) g_fm_host.SmIniPoll(); }
static void CcFeed(void) { if (g_fm_host.CcFeed) g_fm_host.CcFeed(); }
static void BifFeed(void) { if (g_fm_host.BifFeed) g_fm_host.BifFeed(); }
static void KptFeed(void) { if (g_fm_host.KptFeed) g_fm_host.KptFeed(); }
static int FmHumanBoss(uint64_t actor, uint32_t chr) { return g_fm_host.FmHumanBoss ? g_fm_host.FmHumanBoss(actor, chr) : 0; }
static int ControllerFeaturesOn(void) { return g_fm_host.ControllerFeaturesOn ? g_fm_host.ControllerFeaturesOn() : 1; }
static float KfStock(void) { return g_fm_host.KfStock ? g_fm_host.KfStock() : 0.f; }
static float KfEffective(uint64_t K, float stock) { return g_fm_host.KfEffective ? g_fm_host.KfEffective(K, stock) : stock; }
static uint64_t BvActor(int s) { return g_fm_host.BvActor ? g_fm_host.BvActor(s) : 0; }
static int GateMenuOpen(void) { return g_fm_host.GateMenuOpen ? g_fm_host.GateMenuOpen() : 0; }
static int OvGameMenuHide(void) { return g_fm_host.OvGameMenuHide ? g_fm_host.OvGameMenuHide() : 0; }

#include "../frame_meter/frame_probe_game.h"
#include "../frame_meter/frame_meter_game.h"
#include "../negki_meter/negki_meter_game.h"

static FrameMeterApi g_fm_api;

static int g_fm_refused;  // GH #328: Attach got a host of another version, so g_fm_host is empty: hand out no table

__declspec(dllexport) FrameMeterApi* Nioh3FrameMeter_GetApi(void) {
    if (g_fm_refused) return 0;  // Training treats a missing table as "the meter stays off" (fm_access.h FmEnsure)
    g_fm_api.version = N3_FRAMEMETER_VERSION;
    g_fm_api.fp = g_fp;
    g_fm_api.fpw = g_fpw;
    g_fm_api.fp_gms = &g_fp_gms;
    g_fm_api.fp_frame = &g_fp_frame;
    g_fm_api.cfg_fp = &g_cfg_fp;
    g_fm_api.fm_wnd = &g_fm_wnd;
    g_fm_api.fm_ki_quiet = &g_fm_ki_quiet;
    g_fm_api.fm_pl_stamp = &g_fm_pl_stamp;
    g_fm_api.fm_pl_ifr = &g_fm_pl_ifr;
    g_fm_api.fm_pl_ki = &g_fm_pl_ki;
    g_fm_api.fm_pl_kiperf = &g_fm_pl_kiperf;
    g_fm_api.kp_flag = &g_kp_flag;
    g_fm_api.kp_flag_hooked = &g_kp_flag_hooked;
    g_fm_api.cfg_fm_unfocused = &g_cfg_fm_unfocused;
    g_fm_api.fp_hooked = &g_fp_hooked;
    g_fm_api.fm_clock = &g_fm_clock;
    g_fm_api.nkm_wnd = &g_nkm_wnd;
    g_fm_api.Tick = FpTick;
    g_fm_api.Install = FpInstall;
    g_fm_api.Unlock = FpUnlock;
    g_fm_api.LoadIni = FmLoadIni;
    g_fm_api.NkmLoadIni = NkmLoadIni;
    g_fm_api.NkmTick = NkmTick;
    g_fm_api.IfHpLog = FmIfHpLog;
    g_fm_api.NkmRead = NkmRead;
    g_fm_api.PlayerIfrBits = (int (*)(void*))FmPlayerIfrBits;
    g_fm_api.PlayerKiOpen = FmPlayerKiOpen;
    g_fm_api.PlayerKiLanded = FmPlayerKiLanded;
    g_fm_api.PadRB = FmPadRB;
    return &g_fm_api;
}

__declspec(dllexport) void Nioh3FrameMeter_Attach(const FmHost* h) {
    if (!h || h->version != N3_FRAMEMETER_HOST_VERSION) {
        if (!g_fm_refused) Log("FRAME METER: Training's host version %u, this Nioh3FrameMeter.dll needs %u (mixed install: modules from different versions); the meter stays off",
                               h ? (unsigned)h->version : 0u, (unsigned)N3_FRAMEMETER_HOST_VERSION);
        g_fm_refused = 1;
        return;
    }
    g_fm_refused = 0;
    g_fm_host = *h;
}

// Live on/off (v3 Core): [Mods] FrameMeter is the one switch; the stamp is written once Core's flag decides (see stylemeter.c).
static void FmStampFromCore(void) {
    char ini[MAX_PATH]; N3MeterIniPath(ini);
    if (GetPrivateProfileIntA("Practice", "FrameMeterOnFromModsV", 0, ini) > 0) return;
    WritePrivateProfileStringA("Practice", "FrameMeter", "1", ini);
    WritePrivateProfileStringA("Practice", "FrameMeterOnFromModsV", "1", ini);
    Log("METER ON/OFF: [Practice] FrameMeterOnFromModsV=1 written ([Mods] FrameMeter decides, Core live flag)");
}
__declspec(dllexport) int Nioh3FrameMeter_SetOn(int want) { return N3MhFrameSetOn(want); }
__declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    FmStampFromCore();
    N3MhFrameSetOn(on ? 1 : 0);
}
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    if (lg_bind(api, "FrameMeter") && !lg_on()) {  // loaded dormant ([Mods] FrameMeter=0)
        FmStampFromCore();
        N3MhFrameSetOn(0);
        Log("FRAME METER: loaded dormant ([Mods] FrameMeter=0), idle until turned on in the Mods page");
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
        Log("Nioh3FrameMeter loaded, base %p", (void*)B);
        N3MhStart();
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}

// Nioh3FrameMeter.dll (TASK #196146; tools batch B). The frame meter, the player row, the Ki window and the negative Ki meter.
// A pure user of the tools (user rules 3 / 12 / 13): nobody hosts it and it hosts nobody.
//  - frame data: the Frames tool ("frames", shared/abi/frames_abi.h): its feed runs FmFeed once per game frame under the probe lock.
//  - boss slots: the Frames tool's letters (from the Bosses tool); live = a boss is listed.
//  - its own Core tick (20 Hz): the negative Ki meter, the settings file poll.
//  - settings: its own file Mods\FrameMeter\Nioh3FrameMeter.ini [FrameMeter] (frame_meter/fm_settings_calc.h), moved once from
//    Training's Nioh3Training.ini [Practice]. EngineFix's Frame Meter rows read and write them through Nioh3FrameMeter_SettingGet /
//    SettingSet (the same ids as before); Training's Nioh3Training_PracticeStatGet / Set forward the Frame Meter ids here.
//  - on / off: [Mods] FrameMeter (Mods page / Mod Forge) only; Core's live flag.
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
#define N3_LOG_NAME "Nioh3FrameMeter"  // its own log, not the shared Nioh3Training.log name (2.0.28)
#include "../common/mod_base.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../shared/pattern_skip.h"
#include "../shared/n3modules.h"
#include "../controller_features.h"   // ControllerFeaturesOn: EngineFix's ef.cfg.controller_features ctx key (audit #10)
#include "../frame_meter/fm_settings_calc.h"
#include "../common/frame_probe.h"
#include "../shared/meter_onoff.h"     // N3MeterOnLoad / MeterOnLive (loaded = on; [Mods] FrameMeter decides)
#include "../shared/livegate.h"        // v3 Core live on/off flag ([Mods] FrameMeter)
#include "../shared/meter_onoff_abi.h" // Nioh3FrameMeter_SetOn (Mods page)
#include "../shared/abi/n3svc.h"
#include "../common/ef_svc.h"  // EngineFix menustate service (HideOverlaysInGameMenus), export fallback
#include "../shared/fight_ctx_keys.h"  // Training's freezes / human bosses (Fight Context; 0 without Training)
#include "../shared/abi/frames_abi.h"
#include "../shared/abi/combat_abi.h"
#include "../shared/abi/bosses_abi.h"  // v2 name(): the followed boss's label

static const Nioh3CoreApi* g_core;
static const N3FramesApi* g_fr;
static const N3CombatApi* g_cb;

// ---- the Frames tool's probe state (fallback: empty local copies, the meter shows nothing) ----
#define FP_PL N3FR_PLAYER
#define FP_WIN N3FR_WIN
static FmSlot g_fp_off[N3T_SLOTS + 1]; static FmWin g_fpw_off[FP_WIN]; static double g_fp_gms_off __attribute__((unused)); static uint32_t g_fp_frame_off __attribute__((unused));
static N3FrKiFlag g_kp_flag_off; static uint64_t g_slot_act_off[N3T_SLOTS]; static uint32_t g_slot_chr_off[N3T_SLOTS] __attribute__((unused));
#define g_fp ((FmSlot*)(g_fr ? g_fr->fp : (void*)g_fp_off))
#define g_fpw ((FmWin*)(g_fr ? g_fr->fpw : (void*)g_fpw_off))
#define g_fp_gms (*(g_fr ? g_fr->gms : (const volatile double*)&g_fp_gms_off))
#define g_fp_frame (*(g_fr ? g_fr->frame : (const volatile uint32_t*)&g_fp_frame_off))
#define g_kp_flag (*(const N3FrKiFlag*)(g_fr && g_fr->ki_flag ? (const void*)g_fr->ki_flag : (const void*)&g_kp_flag_off))
#define g_slot_act (g_fr ? g_fr->slot_actor : g_slot_act_off)
#define g_slot_chr (g_fr ? g_fr->slot_chr : g_slot_chr_off)
static uint64_t BvActor(int s) { return s >= 0 && s < N3T_SLOTS ? g_slot_act[s] : 0; }

// ---- settings (own file) ----
static PstCfg g_pst;
static volatile LONG g_pst_live;  // a boss is listed (was: a Training Practice session)
static int g_fm_sess = -1;        // [Mods] FrameMeter session latch (meter_onoff.h)
static char g_fm_ini[MAX_PATH];
static ULONGLONG g_fm_iniStamp;
static SRWLOCK g_fms_lock = SRWLOCK_INIT;

// ---- what Training used to host; with the tools these are the meter's own (or simply absent) ----
// boss names: the Bosses tool's catalogue (bosses v2 name(), the full row name as Training's arena table gave it); "Boss A" without it
static const N3BossesApi* g_fm_bs;
static int FmBossName(uint32_t chr, char* out, int cap) {
    const N3BossesApi* b = g_fm_bs;
    if (out && cap > 0) out[0] = 0;
    return b && N3_SVC_HAS(b, N3BossesApi, name) && b->name ? b->name(chr, N3_BOSSES_NAME_FULL, out, cap) : 0;
}
static HWND g_ap_wnd, g_fd_wnd, g_sm_wnd;     // other mods' overlay windows: FmFind skips windows by size and process anyway
// Training's Practice freeze / F9 freeze / frame step and its human bosses: Fight Context keys Training writes; 0 without it
#define g_menu_frozen ((LONG)N3CtxGet(g_core, N3CTX_TR_FROZEN))
#define g_dbg_frozen 0
#define g_fz_over ((LONG)N3CtxGet(g_core, N3CTX_TR_STEP))
static int FmHumanBoss(uint64_t actor, uint32_t chr) { (void)chr; return N3CtxHumanBoss(g_core, actor); }  // Training's automatic binding (0 without it)
static int GateMenuOpen(void) { return 0; }  // Training's gate menu
static int OvGameMenuHide(void) {  // EngineFix's HideOverlaysInGameMenus via its menustate service (common/ef_svc.h; export fallback). No EngineFix = never hidden
    const N3EfFns* ef = N3Ef();
    return ef->overlay_hide ? ef->overlay_hide() : 0;
}
// The game's own Ki floor (KiFloor 2F89C8, byte-checked); Training's floor-depth setting is Training's: the meter shows the stock floor.
static int g_kf_fnOk = -1;
static __attribute__((noinline)) int KfFnOk(void) {
    if (g_kf_fnOk < 0) { __try { g_kf_fnOk = !memcmp((void*)(B + Grva(0x2F89C8)), "\x48\x83\xEC\x28\x48\x8B\x0D", 7) && !memcmp((void*)(B + Grva(0x2F89D3)), "\xBA\x3D\x7E\x00\x00\x48\x8B\x89\x30\x02\x00\x00\xE8", 13); } __except (EXCEPTION_EXECUTE_HANDLER) { g_kf_fnOk = 0; } }
    return g_kf_fnOk;
}
static __attribute__((noinline)) float KfStock(void) { float f = 0.0f; if (!KfFnOk()) return 0.0f; __try { f = ((float (*)(void))GrFn(0x2F89C8))(); } __except (EXCEPTION_EXECUTE_HANDLER) { f = 0.0f; } return f; }
static float KfEffective(uint64_t K, float stock) { return N3CtxKiFloor(g_core, K, stock); }  // Training's Practice KiFloorDepth (Fight Context), else stock
static void FmKiFlagWant(void);

#include "../frame_meter/frame_meter_game.h"
#include "../negki_meter/negki_meter_game.h"

// ---- needs: what the Frames tool tracks for us ----
static volatile LONG g_fm_kiflag;
static void FmNeedUpdate(void) {
    if (!g_fr || !g_fr->need) return;
    uint32_t f = 0;
    if (lg_on()) {
        if (g_pst.v[PS_FRAME_METER]) f |= N3FR_NEED_BOSSES;
        if (g_pst.v[PS_PLAYER_METER] || g_pst.v[PS_KI_WINDOW] || g_cfg_ifp || g_cfg_ifbyte || g_cfg_kipress) f |= N3FR_NEED_PLAYER;
        if (g_pst.v[PS_NEG_KI_METER]) f |= N3FR_NEED_BOSSES;
        if (g_fm_kiflag) f |= N3FR_NEED_KIFLAG;
    }
    static uint32_t last = 0xFFFFFFFFu;
    if (f == last) return;
    last = f;
    g_fr->need("FrameMeter", f);
    if (NIOH3_CORE_HAS_V4(g_core)) { if (f) g_core->svc_acquire(N3_FRAMES_SVC, "FrameMeter"); else g_core->svc_release(N3_FRAMES_SVC, "FrameMeter"); }
}
static void FmKiFlagWant(void) { if (!g_fm_kiflag) { InterlockedExchange(&g_fm_kiflag, 1); FmNeedUpdate(); } }

// ---- settings file: Mods\FrameMeter\Nioh3FrameMeter.ini (next to this DLL) ----
static void FmIniPath(char out[MAX_PATH]) {
    HMODULE self = 0; char p[MAX_PATH]; p[0] = 0;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(const void*)&FmIniPath, &self))
        GetModuleFileNameA(self, p, sizeof p);
    char* s = strrchr(p, '\\');
    if (s) { s[1] = 0; snprintf(out, MAX_PATH, "%sNioh3FrameMeter.ini", p); } else snprintf(out, MAX_PATH, "%s\\Nioh3FrameMeter.ini", g_dir);
}
static ULONGLONG FmIniStamp(const char* ini) { WIN32_FILE_ATTRIBUTE_DATA d; if (!GetFileAttributesExA(ini, GetFileExInfoStandard, &d)) return 0; return ((ULONGLONG)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime; }
// One time: copy the keys the meter used to read from Training's Nioh3Training.ini ([Practice], [Debug]) into its own file.
static void FmMoveFromTraining(const char* ini) {
    if (GetPrivateProfileIntA(FMS_STAMP_SEC, FMS_STAMP_KEY, 0, ini) > 0) return;
    char old[MAX_PATH]; N3MeterIniPath(old);  // Training's file, wherever it is (Mods\Training\ or the game folder)
    int present[FMS_MOVES], write[FMS_MOVES]; char val[FMS_MOVES][32];
    for (int i = 0; i < FMS_MOVES; ++i) {
        GetPrivateProfileStringA(kFmsMove[i].oldSec, kFmsMove[i].oldKey, "\x01", val[i], sizeof val[i], old);
        present[i] = val[i][0] != '\x01';
    }
    FmsMovePlan(0, present, write);
    int n = 0;
    for (int i = 0; i < FMS_MOVES; ++i) if (write[i]) { WritePrivateProfileStringA(kFmsMove[i].newSec, kFmsMove[i].newKey, val[i], ini); ++n; }
    WritePrivateProfileStringA(FMS_STAMP_SEC, FMS_STAMP_KEY, "1", ini);
    // [Practice] keys leave Training's file (one place per setting; Training forwards these ids here and never writes them). The
    // [Debug] switches are copies: other test switches share them.
    int gone = 0;
    for (int i = 0; i < FMS_MOVES; ++i) if (present[i] && !strcmp(kFmsMove[i].oldSec, "Practice") && WritePrivateProfileStringA("Practice", kFmsMove[i].oldKey, 0, old)) ++gone;
    Log("FRAME METER: settings moved from %s ([Practice] / [Debug], %d key(s), %d removed there) to %s [FrameMeter]; Training's file is no longer read", old, n, gone, ini);
}
static void FmLoadOwn(const char* ini, int first) {
    PstCfg c; FmsDefaults(&c);
    for (int i = 0; i < FMS_KEYS; ++i) c.v[kFmsSpec[i].id] = FmsClamp(kFmsSpec[i].id, (int)GetPrivateProfileIntA("FrameMeter", kFmsSpec[i].key, kFmsSpec[i].def, ini));
    const int old = c.v[PS_FRAME_METER] || c.v[PS_PLAYER_METER] || c.v[PS_KI_WINDOW];  // the old inner switch, for the one-time loaded-is-on decision
    c.v[PS_FRAME_METER] = N3MeterOnLoad(&g_fm_sess, ini, "FrameMeter", "FrameMeter", old, "OnFromModsV", "FrameMeter");
    if (!lg_on()) c.v[PS_FRAME_METER] = 0;
    AcquireSRWLockExclusive(&g_fms_lock); g_pst = c; ReleaseSRWLockExclusive(&g_fms_lock);
    if (first) { FmLoadIni(ini); NkmLoadIni(ini); if (g_fr && g_fr->log_set) g_fr->log_set((int)GetPrivateProfileIntA("Debug", "FrameProbe", 0, ini) != 0); }
}
static void FmIniPoll(void) {  // twice a second: a Mod Forge / hand edit of the file applies at once (the master stays the Mods page's)
    static DWORD last; const DWORD now = GetTickCount();
    if (!g_fm_ini[0] || now - last < 500) return;
    last = now;
    const ULONGLONG st = FmIniStamp(g_fm_ini);
    if (!st || st == g_fm_iniStamp) return;
    g_fm_iniStamp = st;
    FmLoadOwn(g_fm_ini, 0);
    FmNeedUpdate();
    Log("FRAME METER: %s changed on disk, settings re-read", g_fm_ini);
}
// EngineFix's Frame Meter rows (the ids of fm_settings_calc.h; -1 = not a Frame Meter setting)
__declspec(dllexport) int Nioh3FrameMeter_SettingIs(int what) { return FmsIsKey(what); }  // 1 = a Frame Meter id (Training forwards these)
__declspec(dllexport) int Nioh3FrameMeter_SettingGet(int what) {
    if (!FmsIsKey(what)) return -1;
    return g_pst.v[what];
}
__declspec(dllexport) int Nioh3FrameMeter_SettingSet(int what, int value, int persist) {
    if (!FmsIsKey(what)) return -1;
    int t[4];
    AcquireSRWLockExclusive(&g_fms_lock);
    const int v = FmsApply(&g_pst, what, value, t);
    ReleaseSRWLockExclusive(&g_fms_lock);
    if (what == PS_FRAME_METER) MeterOnLive(&g_fm_sess, v);
    Log("FRAME METER: %s -> %d%s", FmsSpecOf(what)->key, v, persist ? " (saved)" : "");
    if (persist && what != PS_FRAME_METER && g_fm_ini[0]) {  // the master is the Mods page ([Mods] FrameMeter), never a file write
        char b[16];
        for (int i = 0; i < 4; ++i) if (t[i] >= 0) { snprintf(b, sizeof b, "%d", g_pst.v[t[i]]); WritePrivateProfileStringA("FrameMeter", FmsSpecOf(t[i])->key, b, g_fm_ini); }
        g_fm_iniStamp = FmIniStamp(g_fm_ini);  // our own write: the poll does not echo it back
    }
    FmNeedUpdate();
    return v;
}
// ---- its own settings page (tools batch B, user rule 2): "page.FrameMeter", HUD & Meters > Frame Meter ----
#include "../frame_meter/fm_pages.h"
static int FmPageGet(int id) { return Nioh3FrameMeter_SettingGet(id); }
static int FmPageSet(int id, int v) { return Nioh3FrameMeter_SettingSet(id, v, 1); }
static void FmPageLog(const char* fmt, ...) { char m[400]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("%s", m); }
static int FmSetOn(int want) {  // Nioh3FrameMeter_SetOn / Nioh3Mod_SetEnabled: want 1 / 0 / -1 flip / -2 query
    const int cur = g_pst.v[PS_FRAME_METER];
    if (want == -2) return cur;
    return Nioh3FrameMeter_SettingSet(PS_FRAME_METER, want == -1 ? !cur : want ? 1 : 0, 0);
}

// ---- feeds and ticks ----
static void FmFeedCb(void* ctx, double gdt) { (void)ctx; FmFeed(gdt); }
static void FmTick(void* ctx) {  // Core tick: 20 Hz part of the old PstTick (negative Ki meter) + the settings poll
    (void)ctx;
    static DWORD t; const DWORD now = GetTickCount();
    if (now - t < 50) return;
    t = now;
    FmIniPoll();
    const uint8_t* gs = GameState();
    if (gs && gs[2]) { NkmTick(0); return; }  // loading: no stale negative Ki meter over a load
    int live = 0;
    for (int s = 0; s < N3T_SLOTS && !live; ++s) if (BvActor(s)) live = 1;
    if (live != g_pst_live) InterlockedExchange(&g_pst_live, live);
    NkmTick(live);
}
// #35391 IFrameProbe: HP damage lines (Combat's observe stage, read only; only with [Debug] IFrameProbe 1)
static void FmHpObs(void* ctx, N3CbHpHit* h) { (void)ctx; if (g_cfg_ifp) FmIfHpLog(h->hp, h->raw, h->scaled, h->dmg, h->hit); }

// Live on/off (v3 Core): [Mods] FrameMeter is the one switch; the stamp is written once Core's flag decides.
static void FmStampFromCore(void) {
    if (!g_fm_ini[0] || GetPrivateProfileIntA("FrameMeter", "OnFromModsV", 0, g_fm_ini) > 0) return;
    WritePrivateProfileStringA("FrameMeter", "FrameMeter", "1", g_fm_ini);
    WritePrivateProfileStringA("FrameMeter", "OnFromModsV", "1", g_fm_ini);
    Log("METER ON/OFF: [FrameMeter] OnFromModsV=1 written ([Mods] FrameMeter decides, Core live flag)");
}
__declspec(dllexport) int Nioh3FrameMeter_SetOn(int want) { return FmSetOn(want); }
__declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    FmStampFromCore();
    FmSetOn(on ? 1 : 0);
}
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    g_core = api;
    const int bound = lg_bind(api, "FrameMeter");
    FmIniPath(g_fm_ini);
    FmMoveFromTraining(g_fm_ini);
    g_fr = (const N3FramesApi*)N3SvcGet(api, N3_FRAMES_SVC, 1);
    if (g_fr && g_fr->fp_stride != sizeof(FmSlot)) { Log("FRAME METER: the Frames tool's probe layout differs (%u, needs %u): mixed install, the meter stays empty", g_fr->fp_stride, (unsigned)sizeof(FmSlot)); g_fr = 0; }
    g_cb = (const N3CombatApi*)N3SvcGet(api, N3_COMBAT_SVC, 1);
    g_fm_bs = (const N3BossesApi*)N3SvcGet(api, N3_BOSSES_SVC, 1);
    { const FmPagesData d = {FmPageGet, FmPageSet, FmPageLog}; Log("FRAME METER: settings page %s", FmPagesPublish(api, &d) ? "published (page.FrameMeter)" : "not published (no Core v4)"); }
    FmLoadOwn(g_fm_ini, 1);
    g_fm_iniStamp = FmIniStamp(g_fm_ini);
    Log("FRAME METER: settings %s; frames %s, combat %s, Core tick %s", g_fm_ini, g_fr ? "bound" : "MISSING (needs the Frames tool)", g_cb ? "bound" : "absent",
        NIOH3_CORE_HAS_V4(api) ? "v4" : "MISSING (needs Core v4)");
    if (g_fr && g_fr->feed_add) g_fr->feed_add(20, FmFeedCb, 0, lg_flag(), "FrameMeter");
    if (NIOH3_CORE_HAS_V4(api) && api->tick_add) api->tick_add(100, FmTick, 0, lg_flag(), "FrameMeter");
    if (g_cb && g_cb->hp_add && g_cfg_ifp) { g_cb->hp_add(N3CB_OBSERVE, 900, FmHpObs, 0, lg_flag(), "FrameMeter"); if (g_cb->hooks_want) g_cb->hooks_want(N3CB_CAP_HP, "Frame Meter IFrameProbe (debug)"); }
    if (bound && !lg_on()) {  // loaded dormant ([Mods] FrameMeter=0): idle until the Mods page turns it on
        FmStampFromCore();
        FmSetOn(0);
        Log("FRAME METER: loaded dormant ([Mods] FrameMeter=0), idle until turned on in the Mods page");
    }
    FmNeedUpdate();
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
        FmsDefaults(&g_pst);
        Log("Nioh3FrameMeter loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}

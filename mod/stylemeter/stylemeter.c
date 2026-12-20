// Nioh3StyleMeter.dll (TASK #196044; tools batch B). Bodies stay in style_meter_game.h.
// A pure user of the tools (user rules 3 / 12 / 13): nobody hosts it and it hosts nobody.
//  - frame data: the Frames tool ("frames", shared/abi/frames_abi.h): SmCapture (feed order 10) and SmFeed (order 30) run once per
//    game frame under the probe lock; the boss slots are the Frames tool's letters (from the Bosses tool).
//  - hits: the Combat tool ("combat", shared/abi/combat_abi.h): HP observe -> SmHpEvent, Ki pre -> SmKiEvent, the attacker getter.
//  - its own Core tick: the Ki-break grapple watch, the soul core use counter, the Arts Proficiency tracker, the settings poll.
//  - player readers: common/player_read.h (the same code the Frame Meter compiles; neither needs the other).
//  - settings: its own Mods\StyleMeter\Nioh3StyleMeter.ini (common/own_ini.h; taken over once from Nioh3Training.ini).
//  - on / off: [Mods] StyleMeter (Mods page / Mod Forge) only; Core's live flag.
// A missing BossRematch export keeps scoring and skips the result card (one log line).
#define N3_STYLEMETER_DLL
#define N3T_API static
#define N3T_SLOTS 26
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../common/gamerva.h"
#include "../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3StyleMeter"  // its own log, not the shared Nioh3Training.log name (2.0.28)
#include "../common/mod_base.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../shared/pattern_skip.h"
#include "../shared/n3modules.h"
#include "../controller_features.h"   // ControllerFeaturesOn: EngineFix's ef.cfg.controller_features ctx key (audit #10)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "../common/boss_spawn.h"     // ActorInTable, ActorHp, ActorDeadNow, ActorTeam (read only here)
#pragma clang diagnostic pop
#include "../common/frame_probe.h"
#include "../common/negki_meter.h"
#include "../common/ap_track_calc.h"
#include "../shared/bm_api.h"
#include "../shared/sm_abi.h"         // StyleMeterApi / SmTmtmCfg (Training's by-name forwarders)
#include "../shared/meter_onoff.h"
#include "../common/own_ini.h"        // its own Nioh3StyleMeter.ini next to the DLL, taken over once from Nioh3Training.ini
// Own settings file (tools batch B, user rule 2): Mods\StyleMeter\Nioh3StyleMeter.ini. The first start moves the player's [StyleMeter]
// keys out of Nioh3Training.ini; [ArtsProficiency] StepPct / StepSec (the AP points multiplier, also the AP Info panel's), the
// crouch cancel ids (Tmtm* / CrouchIds: the Style Meter's scoring copy; the trainer and its ids are Soul Cores', which takes them from
// the same place), PadPollFast (Training's pad gate) and [Debug] FrameMeterUnfocused (also the Frame Meter's) are copied, not moved.
// Nobody else reads this file.
static char g_sm_own[MAX_PATH];
static int SmSharedKey(const char* k) { return !_strnicmp(k, "Tmtm", 4) || !_stricmp(k, "CrouchIds") || !_stricmp(k, "PadPollFast"); }
static BOOL CALLBACK SmOwnOnce(PINIT_ONCE o, PVOID p, PVOID* c) {
    (void)o; (void)p; (void)c;
    OwnIniPath((const void*)SmOwnOnce, "Nioh3StyleMeter.ini", g_sm_own);
    static char names[160][64]; static OwnIniKey keys[168]; int n = 0;
    char old[MAX_PATH]; N3MeterIniPath(old);
    static char sec[16384]; const DWORD m = GetPrivateProfileSectionA("StyleMeter", sec, sizeof sec, old);
    for (const char* q = sec; m && *q && n < 160; q += strlen(q) + 1) {
        const char* eq = strchr(q, '='); size_t l = eq ? (size_t)(eq - q) : strlen(q);
        while (l && (q[l - 1] == ' ' || q[l - 1] == '\t')) --l;
        if (!l || l >= 64 || q[0] == ';') continue;
        memcpy(names[n], q, l); names[n][l] = 0;
        keys[n] = (OwnIniKey){"StyleMeter", names[n], SmSharedKey(names[n])}; ++n;
    }
    keys[n++] = (OwnIniKey){"ArtsProficiency", "StepPct", 1};  // copies: Training's AP Info panel keeps its own
    keys[n++] = (OwnIniKey){"ArtsProficiency", "StepSec", 1};
    keys[n++] = (OwnIniKey){"Debug", "FrameMeterUnfocused", 1};
    OwnIniMigrate(g_sm_own, keys, n, "STYLE METER");
    return TRUE;
}
static void SmIniPathOwn(char ini[MAX_PATH]) {
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    InitOnceExecuteOnce(&once, SmOwnOnce, 0, 0);
    snprintf(ini, MAX_PATH, "%s", g_sm_own);
}
#include "../shared/livegate.h"       // v3 Core live on/off flag ([Mods] StyleMeter)
#include "../shared/abi/n3svc.h"
#include "../common/ef_svc.h"  // EngineFix overlay service (batch D), export fallback
#include "../style_meter/sm_pages.h"   // "page.StyleMeter": Best scores in the Style Meter's own tab (Page Provider)
#include "../shared/meter_onoff_abi.h"  // Nioh3StyleMeter_SetOn (Mods page)
#include "../shared/abi/n3svc.h"
#include "../shared/fight_ctx_keys.h"  // Training's freezes / human bosses (Fight Context; 0 without Training)
#include "../shared/abi/frames_abi.h"
#include "../shared/abi/combat_abi.h"
#include "../shared/abi/bosses_abi.h"  // v2 name(): the result card's boss names

#define FP_PL N3FR_PLAYER
#define FP_WIN N3FR_WIN
#define KB_MAX 4

static const Nioh3CoreApi* g_core;
static const N3FramesApi* g_fr;
static const N3CombatApi* g_cb;

// ---- the Frames tool's probe state (fallback: empty local copies, the meter scores nothing from frame data) ----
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
static int SlotOf(uint64_t a) { for (int s = 0; a && s < N3T_SLOTS; ++s) if (g_slot_act[s] == a) return s; return -1; }
// Boss HP bar actors: every boss the Frames tool lists (the Bosses tool's slots include the native HUD boss rows).
static int KbCollect(uint64_t* out, int max, uint32_t* who) {
    int n = 0;
    for (int s = 0; s < N3T_SLOTS && n < max; ++s) { const uint64_t a = g_slot_act[s]; if (!a) continue; if (who) who[n] = g_slot_chr[s]; out[n++] = a; }
    return n;
}
// Ki pulse flag hook state as the purify detector reads it: 1 in, 2 not on this game version / no Frames tool, 0 not decided yet
static volatile LONG g_sm_kiflag_frames;  // feeds seen since the need was set
static int SmKpHooked(void) {
    if (!g_fr) return 2;
    if (g_fr->caps_now && (g_fr->caps_now() & N3FR_CAP_KIFLAG)) return 1;
    return g_sm_kiflag_frames > 120 ? 2 : 0;
}
#define g_kp_flag_hooked SmKpHooked()

// ---- hits: the Combat tool (hooks go in lazily through hooks_want) ----
static volatile LONG g_hpdmg_hooked, g_pst_ki_hooked;  // 0 not asked, 1 in, 2 not on this game version / no Combat tool
static volatile LONG g_pst_atk_ok;                      // the attacker getter (325F40) resolved
static uint32_t SmCbWant(uint32_t cap, const char* why) {
    if (!g_cb || !g_cb->hooks_want) return 0;
    const uint32_t c = g_cb->hooks_want(cap | N3CB_CAP_ATTACKER, why);
    InterlockedExchange(&g_pst_atk_ok, (c & N3CB_CAP_ATTACKER) ? 1 : 0);
    return c;
}
static int HpDmgHookInstall(const char* who) {
    if (g_hpdmg_hooked) return g_hpdmg_hooked == 1;
    const uint32_t c = SmCbWant(N3CB_CAP_HP, who);
    InterlockedExchange(&g_hpdmg_hooked, (c & N3CB_CAP_HP) ? 1 : 2);
    if (g_hpdmg_hooked != 1) Log("STYLE METER: no HP damage hits (%s): HP-drop fallback", g_cb ? "not on this game version" : "Combat tool not loaded");
    return g_hpdmg_hooked == 1;
}
static void PstKiHookInstall(void) {
    if (g_pst_ki_hooked) return;
    const uint32_t c = SmCbWant(N3CB_CAP_KI, "style meter blocked hits / Block Counter");
    InterlockedExchange(&g_pst_ki_hooked, (c & N3CB_CAP_KI) ? 1 : 2);
}
static uint64_t SmAttacker(uint64_t hit) { return g_cb && g_cb->attacker && hit ? g_cb->attacker(hit) : 0; }

// ---- what Training used to host; with the tools these are the meter's own (or simply absent) ----
static int g_cfg_sm;
static HWND g_sm_wnd;  // the meter's own window (the finders skip click-through windows)
static volatile LONG g_pst_live;           // a boss is listed (was: a Training Practice session)
static volatile LONG g_sm_grappleEv;
static int g_cfg_fm_unfocused;             // [Debug] FrameMeterUnfocused (draw with the game unfocused; testing)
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
// The result card's boss names: the Bosses tool's catalogue (bosses v2 name(): the boss's own name, Training's old rule); 'Boss <id>' without it
static const N3BossesApi* g_sm_bs;
static int Nioh3Training_BossName(uint32_t chr, char* out, int cap) {
    const N3BossesApi* b = g_sm_bs;
    if (out && cap > 0) out[0] = 0;
    return b && N3_SVC_HAS(b, N3BossesApi, name) && b->name ? b->name(chr, 0, out, cap) : 0;
}
// The fight's boss slot (the Bosses tool's slot id of the first live boss: a spawned / registered one before a native HUD boss),
// -1 = none / no Bosses tool. Never Boss Rematch's or Training's own slot numbers (their pages moved out; BossMatch.bossSlot is -1).
static int SmBossSlotNow(void) {
    const N3BossesApi* b = g_sm_bs;
    N3BossInfo r[32];
    if (!b || !b->slots) return -1;
    for (int i = 0; i < 32; ++i) { memset(&r[i], 0, sizeof r[i]); r[i].size = (uint32_t)sizeof r[i]; }
    const int n = b->slots(r, 32);
    int nat = -1;
    for (int i = 0; i < n; ++i) {
        if (r[i].state != N3_BS_ALIVE) continue;
        if (r[i].kind != N3_BK_NATIVE) return r[i].slot;
        if (nat < 0) nat = r[i].slot;
    }
    return nat;
}
#include "../common/xinput_raw.h"
#include "../common/player_read.h"  // FmPlayerKiOpen / FmPlayerKiLanded / FmPlayerIfrBits / FmPadRB / NkmRead

// ---- soul core uses (common/soul_use_game.h, read only: PstPlayerSoul(0) counts, writes nothing) ----
static volatile LONG g_pst_logs;
static void PstLog(const char* fmt, ...) { if (InterlockedIncrement(&g_pst_logs) > 200) return; char m[400]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("%s", m); }
static const char* ScnLogName(unsigned itemId) { (void)itemId; return ""; }  // soul core names live in Nioh3SoulCores (log text only)
static __attribute__((noinline)) uint32_t ActIdOf(uint64_t ctrl) { uint64_t p = 0; if (!ctrl || !Rd64(ctrl + 0xE8, &p)) return 0xFFFFFFFFu; if (!p) return 0xFFFF; __try { return *(volatile uint32_t*)p; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0xFFFFFFFFu; } }
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "../common/soul_use_game.h"
#pragma clang diagnostic pop

// ---- Arts Proficiency tracker (common/ap_tracker.h, one per DLL; the style meter's AP multiplier). The Info panel is Nioh3ArtsProficiency.dll's own. ----
#include "../common/ap_tracker.h"

#include "../common/stone_penance_read.h"  // human 2026-12-18: Stone of Penance card label (read only)
#include "../style_meter/style_meter_game.h"

// ---- Ki-break grapple (+GrapplePts): the KiBreakTick rule (training_ki_break.h) on every listed boss ----
static int KbState(uint64_t ai, uint32_t id) { return ((uint8_t (*)(uint64_t, uint32_t))GrFn(0x4893B8))(ai, id) ? 1 : 0; }
#include "../common/kb_grapple_calc.h"
static void SmGrappleTick(void) {
    static struct { uint64_t a; KbGrState g; DWORD seen; } k[4];
    uint64_t act[4]; const int n = KbCollect(act, 4, 0); const DWORD now = GetTickCount();
    for (int i = 0; i < n; ++i) {
        uint64_t a = act[i], st = 0, ai = 0, hc = 0, hm = 0; int s = -1;
        if (!Rd64(a + 0x3A0, &st) || !st || !Rd64(a + 0x3B0, &ai) || !ai || !ActorHp(a, &hc, &hm) || !hm) continue;
        for (int j = 0; j < 4 && s < 0; ++j) if (k[j].a == a) s = j;
        for (int j = 0; j < 4 && s < 0; ++j) if (!k[j].a || now - k[j].seen > 10000) { s = j; memset(&k[j], 0, sizeof k[j]); k[j].a = a; }
        if (s < 0) continue;
        k[s].seen = now;
        int broken = 0, fin = 0;
        __try {
            const float x5c = *(float*)(st + 0x98 + 0x5C), x74 = *(float*)(st + 0x98 + 0x74), x7c = *(float*)(st + 0x98 + 0x7C); const uint8_t x83 = *(uint8_t*)(st + 0x98 + 0x83);
            if (*(int32_t*)(st + 0x48) == 1) continue;
            broken = KbState(ai, 0x23) || x5c > 0 || x74 > 0 || x7c > 0 || x83;
            fin = KbState(ai, 0x35) | (KbState(ai, 0xB0) << 1) | (KbState(ai, 0x2C) << 2);
        } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        if (KbGrappleStep(&k[s].g, broken, fin, hc, now)) InterlockedIncrement(&g_sm_grappleEv);
    }
}

// ---- needs: what the Frames tool tracks for us, and the Combat hooks ----
static void SmNeedUpdate(void) {
    const int on = lg_on() && g_cfg_sm;
    static int last = -1;
    if (on == last) return;
    last = on;
    if (g_fr && g_fr->need) g_fr->need("StyleMeter", on ? (N3FR_NEED_BOSSES | N3FR_NEED_PLAYER | N3FR_NEED_KIFLAG) : 0);
    if (NIOH3_CORE_HAS_V4(g_core)) {
        if (on) { if (g_fr) g_core->svc_acquire(N3_FRAMES_SVC, "StyleMeter"); if (g_cb) g_core->svc_acquire(N3_COMBAT_SVC, "StyleMeter"); }
        else { if (g_fr) g_core->svc_release(N3_FRAMES_SVC, "StyleMeter"); if (g_cb) g_core->svc_release(N3_COMBAT_SVC, "StyleMeter"); }
    }
    if (on) InterlockedExchange(&g_sm_kiflag_frames, 0);
}

// ---- feeds and ticks ----
static void SmCaptureCb(void* ctx, double gdt) { (void)ctx; (void)gdt; SmCapture(); }
static void SmFeedCb(void* ctx, double gdt) {
    (void)ctx;
    if (g_sm_kiflag_frames <= 120) InterlockedIncrement(&g_sm_kiflag_frames);
    SmFeed(gdt);
}
static void SmHpObs(void* ctx, N3CbHpHit* h) { (void)ctx; SmHpEvent(h->hp, h->raw, h->hit); }
static void SmKiPre(void* ctx, N3CbKiHit* h) { (void)ctx; SmKiEvent(h->K, h->raw, h->hit); }
static DWORD g_sm_pst_t;
static void SmCoreTick(void* ctx) {  // Core tick (game thread, every frame): what the old meter host / Training pump ran for this meter
    (void)ctx;
    SmIniPoll();
    SmNeedUpdate();
    if (!g_cfg_sm) { memset(g_soul_have, 0, sizeof g_soul_have); return; }
    __try { SmGrappleTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    __try { ApTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_ap_ok = 0; }
    const DWORD now = GetTickCount();
    if (now - g_sm_pst_t < 50) return;  // 20 Hz part (the old PstTick's meter part)
    g_sm_pst_t = now;
    const uint8_t* gs = GameState();
    if (gs && gs[2]) return;
    int live = 0;
    for (int s = 0; s < N3T_SLOTS && !live; ++s) if (BvActor(s)) live = 1;
    if (live != g_pst_live) InterlockedExchange(&g_pst_live, live);
    __try { PstPlayerSoul(0); } __except (EXCEPTION_EXECUTE_HANDLER) { }  // read only: counts uses, writes nothing
}

// ---- exports ----
// Training's Nioh3Training_Style* / Score* forwarders and Boss Rematch's Player page resolve this table by name (shared/sm_abi.h).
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
__declspec(dllexport) int Nioh3StyleMeter_StyleKeys(void) { return Nioh3Training_StyleKeys(); }
__declspec(dllexport) int Nioh3StyleMeter_StyleGet(int what) { return Nioh3Training_StyleGet(what); }
__declspec(dllexport) int Nioh3StyleMeter_StyleSet(int what, int value) { return Nioh3Training_StyleSet(what, value); }
__declspec(dllexport) int Nioh3StyleMeter_WeaponSlot(void) { return SmWeaponSlot(); }  // Training's player log (-1 = unknown)

// Live on/off (v3 Core): [Mods] StyleMeter is the one switch. The stamp key is written once Core's flag decides (a dormant start or a
// live flip), so the one-time inner-key migration (shared/meter_onoff.h) never undoes the user's Mods-page choice on a later start.
static void SmStampFromCore(void) {
    char ini[MAX_PATH]; SmIniPathOwn(ini);
    if (GetPrivateProfileIntA("StyleMeter", "OnFromModsV", 0, ini) > 0) return;
    WritePrivateProfileStringA("StyleMeter", "StyleMeter", "1", ini);  // older builds read it as their switch; [Mods] decides now
    WritePrivateProfileStringA("StyleMeter", "OnFromModsV", "1", ini);
    Log("METER ON/OFF: [StyleMeter] OnFromModsV=1 written ([Mods] StyleMeter decides, Core live flag)");
}
__declspec(dllexport) int Nioh3StyleMeter_SetOn(int want) { const int v = SmSetOn(want); SmNeedUpdate(); return v; }
// recent boss fight grades (shared/sm_fight_log_abi.h): Boss Rush's end card reads the run's fights here, Training on or off
__declspec(dllexport) int Nioh3StyleMeter_FightLog(uint32_t afterSeq, N3SmFightLog* out) { return SmFightLogGet(afterSeq, out); }
__declspec(dllexport) int Nioh3StyleMeter_GradeRun(const N3SmRunGradeIn* in, N3SmRunGradeOut* out) { return SmGradeRun(in, out); }  // the run's rank, the card's rules
__declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    SmStampFromCore();
    SmSetOn(on ? 1 : 0);
    SmNeedUpdate();
}
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    g_core = api;
    {
        const SmPagesData d = {Nioh3Training_ScoreBosses, Nioh3Training_ScoreBoss, Nioh3Training_ScoreText, Nioh3Training_ScoreShowCard,
                               Nioh3Training_ScoreDelete, Log};
        Log("STYLE METER: Best scores page %s", SmPagesPublish(api, &d) ? "published (page.StyleMeter)" : "not published (no Core v4)");
    }
    const int bound = lg_bind(api, "StyleMeter");
    g_fr = (const N3FramesApi*)N3SvcGet(api, N3_FRAMES_SVC, 1);
    if (g_fr && g_fr->fp_stride != sizeof(FmSlot)) { Log("STYLE METER: the Frames tool's probe layout differs (%u, needs %u): mixed install, no frame data", g_fr->fp_stride, (unsigned)sizeof(FmSlot)); g_fr = 0; }
    g_cb = (const N3CombatApi*)N3SvcGet(api, N3_COMBAT_SVC, 1);
    g_sm_bs = (const N3BossesApi*)N3SvcGet(api, N3_BOSSES_SVC, 1);
    char ini[MAX_PATH]; SmIniPathOwn(ini);
    g_cfg_fm_unfocused = GetPrivateProfileIntA("Debug", "FrameMeterUnfocused", 0, ini) != 0;
    SmLoadIni(ini);
    ApLoadIni(ini);
    Log("STYLE METER: settings %s; frames %s, combat %s, Core tick %s", ini, g_fr ? "bound" : "MISSING (needs the Frames tool)",
        g_cb ? "bound" : "MISSING (needs the Combat tool: HP-drop fallback)", NIOH3_CORE_HAS_V4(api) ? "v4" : "MISSING (needs Core v4)");
    if (g_fr && g_fr->feed_add) { g_fr->feed_add(10, SmCaptureCb, 0, lg_flag(), "StyleMeter"); g_fr->feed_add(30, SmFeedCb, 0, lg_flag(), "StyleMeter"); }
    if (g_cb && g_cb->hp_add) g_cb->hp_add(N3CB_OBSERVE, 100, SmHpObs, 0, lg_flag(), "StyleMeter");
    if (g_cb && g_cb->ki_add) g_cb->ki_add(N3CB_PRE, 100, SmKiPre, 0, lg_flag(), "StyleMeter");
    if (NIOH3_CORE_HAS_V4(api) && api->tick_add) api->tick_add(110, SmCoreTick, 0, lg_flag(), "StyleMeter");
    if (bound && !lg_on()) {  // loaded dormant ([Mods] StyleMeter=0): idle until the Mods page turns it on
        SmStampFromCore();
        SmSetOn(0);
        Log("STYLE METER: loaded dormant ([Mods] StyleMeter=0), idle until turned on in the Mods page");
    }
    SmNeedUpdate();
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
        Log("Nioh3StyleMeter loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}

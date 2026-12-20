// meterhost.c - standalone host for the Style / DPS / Frame meters (human 2026-12-19: "Style meter shouldn't need the training").
// Linked as a second translation unit into Nioh3StyleMeter.dll, Nioh3DpsMeter.dll and Nioh3FrameMeter.dll (-DN3_MH_STYLE / _DPS / _FRAME).
//
// One owner, fan-out, never two:
//   - Training loaded: Training is the host, exactly as before (training/sm_access.h, fm_access.h, dps_access.h). This file does nothing
//     except forward the Frame Meter's live on/off and settings to Training's PracticeStat exports.
//   - Training not loaded: ONE meter DLL hosts (the first loaded of FrameMeter, StyleMeter, DpsMeter; a named mutex double-checks). Its
//     copy of this file compiles the very same access headers Training uses and fills the same SmHost / FmHost / DpsHost with its own
//     objects: the game-thread pump (56529C chain), the HP damage call (329890) and Ki damage call (329E9D) as read-only chained calls,
//     the native HUD boss slots (training/native_slots_game.h, unchanged), the [Practice] frame meter keys (practice/practice_stats_ini.h),
//     the soul core use counter (practice/soul_use_game.h) and the Arts Proficiency tracker (training/ap_info_game.h).
//   - Training's own features (Practice sessions, spawned bosses, freeze, gates, trainers) do not exist then: their host values are 0.
// The decision waits until the game state object exists (well after the loader thread mapped every module, Training included).
#define N3_METERHOST_TU
#pragma clang diagnostic ignored "-Wunused-function"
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
#include "../common/mod_base.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../shared/pattern_skip.h"
#include "../shared/n3modules.h"
#include "../controller_features.h"
#include "../common/boss_spawn.h"  // ActorInTable, ActorDeadNow, ActorTeam (same bodies Training uses)
#include "../shared/fm_host.h"     // + fm_abi.h, practice_stats.h, dr_api.h (ArenaRow)
#include "../shared/sm_host.h"
#include "../shared/dps_abi.h"
#include "../shared/meter_onoff.h"
#include "../common/site_hooks.h"  // N3PumpChain (56529C, chain-correct)

// ---- the host's objects, under the names Training uses (the access headers below read them) ----
static PstCfg g_pst;
static volatile LONG g_pst_live, g_pst_atk_ok, g_pst_ki_hooked, g_hpdmg_hooked;
static volatile LONG g_dbg_frozen, g_menu_frozen;  // Training's F9 / menu freeze: none without Training
static volatile LONG g_cc_on, g_bif_on, g_kpt_on;  // Training's trainers: none without Training
static volatile LONG g_dps_on;
static volatile LONG g_sm_grappleEv;
static int g_cfg_sm, g_cfg_sm_padfast;
static HWND g_sm_wnd, g_fd_wnd;
static ArenaRow g_rows[1]; static int g_nrows;    // Training's arena table: not loaded
static volatile LONG g_pst_logs;
static void PstLog(const char* fmt, ...) { if (InterlockedIncrement(&g_pst_logs) > 200) return; char m[400]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("%s", m); }

// boss slots: only borrowed native HUD bosses (Training's own spawns do not exist without Training)
static uint64_t g_slot_act[N3T_SLOTS]; static uint32_t g_slot_chr[N3T_SLOTS], g_slot_native[N3T_SLOTS], g_slot_mission[N3T_SLOTS];
static int g_slot_ih[N3T_SLOTS], g_slot_sp_ok[N3T_SLOTS];
static volatile LONG g_slot_fight[N3T_SLOTS], g_slot_aggro[N3T_SLOTS], g_slot_rehold[N3T_SLOTS], g_bv_req[N3T_SLOTS];
static DWORD g_bv_kiWait[N3T_SLOTS];
static struct { int phase; } g_sph[N3T_SLOTS];
static struct { volatile int live; } g_bv_live[N3T_SLOTS];
static int g_bv[N3T_SLOTS];
#define BvInit() ((void)0)
#define BvDefaults(p) ((void)(p))
static struct { int active; } g_tr;
static volatile LONG g_bm_gen;
static int g_nsp; static uint64_t g_sp_actor[1];
static int InSp(uint64_t a) { (void)a; return 0; }
static int NativeSlotAlive(int s);
#define N3_SLOT_OF_HERE
#define N3_SLOT_ALIVE_HERE
#include "../common/slot_read.h"
#include "../common/boss_hud_read.h"
static int SlotFree(void) { for (int s = 0; s < N3T_SLOTS; ++s) if (!SlotAlive(s)) return s; return -1; }  // training_actors.h
static int KbCollect(uint64_t* out, int max, uint32_t* who) { return KbCollectHud(out, max, who); }  // no Boss Match boss without Training
#include "../training/native_slots_game.h"
static uint64_t BvActor(int s) {  // boss_vitals_game.h
    if (s < 0 || s >= N3T_SLOTS) return 0;
    const uint64_t a = g_slot_act[s];
    return a && SlotAlive(s) && ActorInTable(a) ? a : 0;
}

// ---- small game readers Training owns (same bodies) ----
static __attribute__((noinline)) uint32_t ActIdOf(uint64_t ctrl) { uint64_t p = 0; if (!ctrl || !Rd64(ctrl + 0xE8, &p)) return 0xFFFFFFFFu; if (!p) return 0xFFFF; __try { return *(volatile uint32_t*)p; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0xFFFFFFFFu; } }  // training_nofinisher.h
static const char* ScnLogName(unsigned itemId) { (void)itemId; return ""; }  // soul core names live in Nioh3SoulCores (log text only)
static int g_kf_fnOk = -1;
static __attribute__((noinline)) int KfFnOk(void) {  // practice_stats_game.h
    if (g_kf_fnOk < 0) { __try { g_kf_fnOk = !memcmp((void*)(B + Grva(0x2F89C8)), "\x48\x83\xEC\x28\x48\x8B\x0D", 7) && !memcmp((void*)(B + Grva(0x2F89D3)), "\xBA\x3D\x7E\x00\x00\x48\x8B\x89\x30\x02\x00\x00\xE8", 13); } __except (EXCEPTION_EXECUTE_HANDLER) { g_kf_fnOk = 0; } }
    return g_kf_fnOk;
}
static __attribute__((noinline)) float KfStock(void) { float f = 0.0f; if (!KfFnOk()) return 0.0f; __try { f = ((float (*)(void))GrFn(0x2F89C8))(); } __except (EXCEPTION_EXECUTE_HANDLER) { f = 0.0f; } return f; }
static float KfEffective(uint64_t K, float stock) { (void)K; return stock; }  // Training's Ki floor depth: not there
static int GateMenuOpen(void) { return 0; }  // Training's gate menu
static int OvGameMenuHide(void) {  // training_gate.h: EngineFix's HideOverlaysInGameMenus
    static int (*oh)(void); static int tried; if (!oh && !tried) { tried = 1; HMODULE ef = N3ModA("Nioh3EngineFix"); oh = ef ? (int (*)(void))GetProcAddress(ef, "Nioh3EngineFix_OverlayHide") : 0; }
    return oh ? oh() : 0;
}
static int FmHumanBoss(uint64_t actor, uint32_t chr) { (void)actor; (void)chr; return 0; }  // Training's action-file binding (autobind)
static int Nioh3Training_BossName(uint32_t chr, char* out, int cap) { (void)chr; if (out && cap > 0) out[0] = 0; return 0; }  // card title 'Boss <id>'
static void CcFeed(void) { }
static void BifFeed(void) { }
static void KptFeed(void) { }
static int HpDmgHookInstall(const char* who);
static void PstKiHookInstall(void);

#include "../practice/practice_stats_ini.h"   // [Practice] keys: PstLoadIni / PstIniPoll (frame meter settings)
#include "../practice/soul_use_game.h"         // g_soul_uses (style meter soul core bonus), read only here
#include "../training/ap_info_game.h"          // g_ap, ApTick / ApNewRun / ApPctNow
#include "../training/fm_access.h"
#include "../training/sm_access.h"
#include "../training/dps_access.h"

// ---- host state ----
enum { MH_WAIT = 0, MH_TRAINING = 1, MH_OTHER = 2, MH_SELF = 3 };
static volatile LONG g_mh_mode;
static volatile LONG g_mh_fm_want = -9;  // a Frame Meter on/off asked for before the decision (-9 = none)
#if defined(N3_MH_FRAME)
static const wchar_t* const kMhMe = L"Nioh3FrameMeter";
#elif defined(N3_MH_STYLE)
static const wchar_t* const kMhMe = L"Nioh3StyleMeter";
#else
static const wchar_t* const kMhMe = L"Nioh3DpsMeter";
#endif
static HMODULE MhMod(const char* base) { char n[64]; snprintf(n, sizeof n, "%s.dll", base); HMODULE m = GetModuleHandleA(n); return m ? m : N3ModA(base); }

// ---- HP damage 787268 at 329890 and Ki damage 844604 at 329E9D: read-only chained calls (same sites and byte checks as Training) ----
typedef uint64_t (*MhHpFn)(uint64_t, int, uint8_t, uint8_t);
typedef uint8_t (*MhKiFn)(uint64_t, float);
static volatile MhHpFn o_mh_hp; static volatile MhKiFn o_mh_ki;
static void MhHpPublish(void* c, uintptr_t prev) { (void)c; o_mh_hp = (MhHpFn)prev; }
static void MhKiPublish(void* c, uintptr_t prev) { (void)c; o_mh_ki = (MhKiFn)prev; }
static __attribute__((noinline)) uint64_t MhHpDamage(uint64_t hp, int dmg, uint8_t keep, uint64_t hit) {
    if (g_mh_mode == MH_SELF) {
        __try { FmIfHpLog(hp, dmg, dmg, dmg, hit); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        __try { SmHpEvent(hp, dmg, hit); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        __try { DpsHpEvent(hp, dmg, hit); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    }
    return o_mh_hp(hp, dmg, keep, 0);  // 329890 does xor r9d, r9d before the call; the stub put the hit in r9
}
static __attribute__((noinline)) uint8_t MhKiDamage(uint64_t K, float amt, uint64_t hit) {
    const int on = g_mh_mode == MH_SELF; float d0 = 0.0f, d1 = 0.0f; const int dps = on && g_dps_on;
    if (on) { __try { SmKiEvent(K, amt, hit); } __except (EXCEPTION_EXECUTE_HANDLER) { } }
    if (dps) { __try { d0 = *(volatile float*)(K + 0x14); } __except (EXCEPTION_EXECUTE_HANDLER) { } }
    const uint8_t r = o_mh_ki(K, amt);
    if (dps) { __try { d1 = *(volatile float*)(K + 0x14); if (d1 != d0) DpsKiEvent(K, amt, hit); } __except (EXCEPTION_EXECUTE_HANDLER) { } }  // only a hit that really took Ki
    return r;
}
static uint8_t* MhNear(void* site) {
    uint8_t* s = 0;
    for (uintptr_t a = ((uintptr_t)site - 0x70000000) & ~0xFFFFull; a < (uintptr_t)site + 0x70000000 && !s; a += 0x10000) s = (uint8_t*)VirtualAlloc((void*)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    return s;
}
static int MhChain(uint8_t* site, uint8_t r13reg, void* detour, HcPublishCall pub, const char* what) {
    uint8_t* s = MhNear(site); if (!s) { Log("METER HOST: %s: no stub page, off", what); return 0; }
    uint8_t* p = s; *p++ = 0x4D; *p++ = 0x8B; *p++ = r13reg;  // mov r9, r13 / mov r8, r13 (the hit)
    *p++ = 0x48; *p++ = 0xB8; memcpy(p, &detour, 8); p += 8; *p++ = 0xFF; *p++ = 0xE0; FlushInstructionCache(GetCurrentProcess(), s, 16);
    uintptr_t prev = 0; const int r = HcChainCall(site, (uintptr_t)s, pub, 0, &prev);
    if (r != HC_OK) { Log("METER HOST: %s not hooked (hookchain %d)", what, r); return 0; }
    Log("METER HOST: %s chained (read only), previous target %p", what, (void*)prev);
    return 1;
}
static int HpDmgHookInstall(const char* who) {
    if (g_hpdmg_hooked) return g_hpdmg_hooked == 1;
    g_hpdmg_hooked = 2;
    uint8_t* site = (uint8_t*)(B + Grva(0x329890));
    if (!g_pst_atk_ok) g_pst_atk_ok = !memcmp((void*)(B + Grva(0x325F40)), "\x48\x8B\x89\x98\x01\x00\x00\xE9\x00\x00\x00\x00", 12);  // attacker of a hit
    if (Grva(0x329890) && !memcmp(site - 22, "\x45\x8A\x85\x8D\x02\x00\x00\x45\x33\xC9\xF3\x41\x0F\x2C\xD7", 15) &&
        (!memcmp(site - 7, "\x49\x8B\xCC", 3) || !memcmp(site - 7, "\x48\x8B\xCE", 3)) && !memcmp(site - 4, "\x44\x0F\x28\xD8", 4) && site[0] == 0xE8) {
        if (MhChain(site, 0xCD, (void*)MhHpDamage, MhHpPublish, "HP damage 329890")) { g_hpdmg_hooked = 1; Log("METER HOST: HP damage hits on for %s", who); }
    } else { Log("METER HOST: HP damage 329890: bytes differ, meters get no hits (%s)", who); PSkip_Off("Meters", "hook HP damage 329890", NULL); }
    return g_hpdmg_hooked == 1;
}
static void PstKiHookInstall(void) {
    if (g_pst_ki_hooked) return;
    g_pst_ki_hooked = 2;
    if (!g_pst_atk_ok) g_pst_atk_ok = !memcmp((void*)(B + Grva(0x325F40)), "\x48\x8B\x89\x98\x01\x00\x00\xE9\x00\x00\x00\x00", 12);
    const uint32_t rva = Grva(0x329E9D); uint8_t* site = (uint8_t*)(B + rva);
    const int ok = rva && site[0] == 0xE8 && (!memcmp(site - 20, "\x41\xBE\x98\x00\x00\x00\x41\x0F\x28\xCD\x48\x8B\x88\xA0\x03\x00\x00\x49\x03\xCE", 20) ||
                                              !memcmp(site - 19, "\xBF\x98\x00\x00\x00\x41\x0F\x28\xCD\x48\x8B\x88\xA0\x03\x00\x00\x48\x03\xCF", 19));
    if (!g_pst_atk_ok || !ok) { Log("METER HOST: Ki damage 329E9D: bytes differ (attacker getter ok %d), no blocked / Ki hits", (int)g_pst_atk_ok); PSkip_Off("Meters", "hook Ki damage 329E9D", NULL); return; }
    if (MhChain(site, 0xC5, (void*)MhKiDamage, MhKiPublish, "Ki damage 329E9D")) g_pst_ki_hooked = 1;
}

// ---- Ki-break grapple (style meter +GrapplePts): the KiBreakTick rule (training_ki_break.h), HUD bosses only ----
static int KbState(uint64_t ai, uint32_t id) { return ((uint8_t (*)(uint64_t, uint32_t))GrFn(0x4893B8))(ai, id) ? 1 : 0; }
#include "../common/kb_grapple_calc.h"
static void MhGrappleTick(void) {
    static struct { uint64_t a; KbGrState g; DWORD seen; } k[4];
    if (!g_cfg_sm) return;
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

// ---- pump (56529C chain) ----
typedef uint64_t (*MhPumpFn)(uint64_t, uint64_t, uint64_t, uint64_t);
static volatile MhPumpFn o_mh_pump;
static void MhPumpPublish(void* c, uintptr_t prev) { (void)c; o_mh_pump = (MhPumpFn)prev; }
static DWORD g_mh_pst_t;
static void MhPstTick(void) {  // PstTick's meter part (20 Hz)
    const DWORD now = GetTickCount();
    if (now - g_mh_pst_t < 50) return;
    g_mh_pst_t = now;
    if (GameState() && GameState()[2]) { __try { NkmTick(0); } __except (EXCEPTION_EXECUTE_HANDLER) { } return; }
    PstIniPoll();
    int live = 0;
    for (int s = 0; s < N3T_SLOTS && !live; ++s) if (BvActor(s)) live = 1;
    if (live != g_pst_live) InterlockedExchange(&g_pst_live, live);
    __try { NkmTick(live); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    if (g_cfg_sm) { __try { PstPlayerSoul(0); } __except (EXCEPTION_EXECUTE_HANDLER) { } }  // read only: counts uses, writes nothing
    else memset(g_soul_have, 0, sizeof g_soul_have);
}
static __attribute__((noinline)) uint64_t MhPump(uint64_t c, uint64_t d, uint64_t r8, uint64_t r9) {
    if (g_mh_mode == MH_SELF) {
        static volatile LONG first; if (InterlockedIncrement(&first) == 1) Log("METER HOST: first game-thread tick (thread %lu)", GetCurrentThreadId());
        __try { NativeSlotsTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        __try { MhGrappleTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        __try { FpTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { FpUnlock(); }
        __try { MhPstTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        __try { if (g_cfg_sm) ApTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_ap_ok = 0; }
        __try { DpsIniPoll(); if (g_dps_on) DpsTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("METER HOST: DPS tick exception %08lX - off for this session", GetExceptionCode()); InterlockedExchange(&g_dps_on, 0); }
    }
    return o_mh_pump(c, d, r8, r9);
}

// ---- frame meter master on/off (the Mods page) and its settings, for Nioh3FrameMeter.dll ----
static int (*MhTrPsGet(void))(int) { HMODULE t = MhMod("Nioh3Training"); return t ? (int (*)(int))GetProcAddress(t, "Nioh3Training_PracticeStatGet") : 0; }
static int (*MhTrPsSet(void))(int, int, int) { HMODULE t = MhMod("Nioh3Training"); return t ? (int (*)(int, int, int))GetProcAddress(t, "Nioh3Training_PracticeStatSet") : 0; }
static int MhPsSetLocal(int what, int value, int persist) {  // = Nioh3Training_PracticeStatSet for the frame meter keys; writes only the keys it changed
    if (what < 0 || what >= PS_N || PstSkyKey(what)) return -1;
    if (PstIsToggle(what) && value < 0) value = !g_pst.v[what];
    const int v = g_pst.v[what] = PstClamp(what, value);
    int touched[4] = {what, -1, -1, -1};
    if (what == PS_FRAME_METER) {  // human #45946: the master hides the whole meter
        g_pst.v[PS_PLAYER_METER] = v; g_pst.v[PS_FRAME_IFR] = v; touched[1] = PS_PLAYER_METER; touched[2] = PS_FRAME_IFR;
        if (!v) { g_pst.v[PS_KI_WINDOW] = 0; touched[3] = PS_KI_WINDOW; }
        MeterOnLive(&g_pst_fm_sess, v);
        if (v && !g_fp_hooked) FpInstall();
    }
    if ((what == PS_PLAYER_METER || what == PS_KI_WINDOW) && v && !g_fp_hooked) FpInstall();
    Log("METER HOST: %s -> %d%s", PstKey(what), v, persist ? " (saved)" : "");
    if (persist && what != PS_FRAME_METER) {  // the master is the Mods page ([Mods] FrameMeter), never a [Practice] write
        char ini[MAX_PATH], b[16]; PstIniFile(ini);
        for (int i = 0; i < 4; ++i) if (touched[i] >= 0) { snprintf(b, sizeof b, "%d", PstToIni(touched[i], g_pst.v[touched[i]])); WritePrivateProfileStringA("Practice", PstKey(touched[i]), b, ini); }
        g_pst_iniStamp = PstIniStamp(ini);  // our own write: PstIniPoll does not echo it back
    }
    return v;
}
static void MhFrameApply(int want);
int N3MhFrameSetOn(int want) {  // Nioh3FrameMeter_SetOn / Nioh3Mod_SetEnabled; want 1 / 0 / -1 flip / -2 query
    const LONG m = g_mh_mode;
    if (m == MH_WAIT) {
        if (want == -2) return g_mh_fm_want >= 0 ? (int)g_mh_fm_want : 1;
        const LONG cur = g_mh_fm_want >= 0 ? g_mh_fm_want : 1;
        InterlockedExchange(&g_mh_fm_want, want == -1 ? !cur : want ? 1 : 0);
        return (int)g_mh_fm_want;
    }
    if (m == MH_TRAINING) {
        int (*get)(int) = MhTrPsGet(); int (*set)(int, int, int) = MhTrPsSet();
        if (!get || !set) return -1;
        const int cur = get(PS_FRAME_METER);
        if (want == -2) return cur;
        return set(PS_FRAME_METER, want == -1 ? !cur : want ? 1 : 0, 0);
    }
    if (m == MH_SELF) {
        const int cur = g_pst.v[PS_FRAME_METER];
        if (want == -2) return cur;
        return MhPsSetLocal(PS_FRAME_METER, want == -1 ? !cur : want ? 1 : 0, 0);
    }
    return -1;
}
static void MhFrameApply(int want) { if (want >= 0) { Log("METER HOST: Frame Meter %s (asked before the host was ready)", want ? "on" : "off"); N3MhFrameSetOn(want); } }
#if defined(N3_MH_FRAME)
// The Frame Meter's own settings (EngineFix Frame meter rows): the PracticeStat ids and values Training uses, with or without Training.
__declspec(dllexport) int Nioh3FrameMeter_SettingGet(int what) {
    if (g_mh_mode == MH_TRAINING) { int (*get)(int) = MhTrPsGet(); return get ? get(what) : -1; }
    if (g_mh_mode != MH_SELF || what < 0 || what >= PS_N || PstSkyKey(what)) return -1;
    return g_pst.v[what];
}
__declspec(dllexport) int Nioh3FrameMeter_SettingSet(int what, int value, int persist) {
    if (g_mh_mode == MH_TRAINING) { int (*set)(int, int, int) = MhTrPsSet(); return set ? set(what, value, persist) : -1; }
    if (g_mh_mode != MH_SELF) return -1;
    return MhPsSetLocal(what, value, persist);
}
#endif

// ---- the decision ----
static DWORD WINAPI MhThread(LPVOID p) {
    (void)p;
    const DWORD t0 = GetTickCount();
    while (!GameState() || GetTickCount() - t0 < 3000) Sleep(250);
    if (MhMod("Nioh3Training")) {
        InterlockedExchange(&g_mh_mode, MH_TRAINING);
        Log("METER HOST (%ls): Nioh3Training is loaded: Training hosts the meters", kMhMe);
        const LONG w = InterlockedExchange(&g_mh_fm_want, -9);
        if (w >= 0) { for (int i = 0; i < 120 && MhTrPsGet() && MhTrPsGet()(PS_FRAME_METER) < 0; ++i) Sleep(250); MhFrameApply((int)w); }
        return 0;
    }
    static const wchar_t* const order[] = {L"Nioh3FrameMeter", L"Nioh3StyleMeter", L"Nioh3DpsMeter"};
    const wchar_t* host = 0;
    for (int i = 0; i < 3 && !host; ++i) { char n[32]; snprintf(n, sizeof n, "%ls", order[i]); if (MhMod(n)) host = order[i]; }
    wchar_t mx[96]; swprintf(mx, 96, L"Local\\Nioh3MeterHost.%lu", GetCurrentProcessId());
    HANDLE mtx = host && !wcscmp(host, kMhMe) ? CreateMutexW(0, FALSE, mx) : 0;
    if (!mtx || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (mtx) CloseHandle(mtx);
        InterlockedExchange(&g_mh_mode, MH_OTHER);
        Log("METER HOST (%ls): no Training; %ls hosts the meters", kMhMe, host ? host : L"(none)");
        return 0;
    }
    Log("METER HOST (%ls): Nioh3Training is not loaded: this module hosts the meters (pump, HP / Ki hits read only, HUD boss slots)", kMhMe);
    char ini[MAX_PATH]; N3MeterIniPath(ini);
    snprintf(g_pst_ini_file, sizeof g_pst_ini_file, "%s", ini);
    Log("METER HOST: settings file %s", ini);
    PstLoadIni(ini);
    g_pst_iniStamp = PstIniStamp(ini);
    ApLoadIni(ini);
    FmLoadIni(ini);
    SmLoadIni(ini);
    DpsLoadIni(ini);
    NkmLoadIni(ini);
    InterlockedExchange(&g_mh_mode, MH_SELF);
    { const LONG w = InterlockedExchange(&g_mh_fm_want, -9); if (w >= 0) MhFrameApply((int)w); }
    if (g_pst.v[PS_FRAME_METER] || g_pst.v[PS_PLAYER_METER] || g_pst.v[PS_KI_WINDOW]) FpInstall();
    uintptr_t prev = 0; int siteByte = 0; uint8_t* stub = 0;
    const int r = N3PumpChain((void*)MhPump, MhPumpPublish, 0, &prev, &siteByte, &stub);
    if (r != HC_OK) { Log("METER HOST: pump 56529C not hooked (%d, site byte %02X): the meters stay off", r, siteByte); PSkip_Off("Meters", "pump hook 56529C", NULL); InterlockedExchange(&g_mh_mode, MH_OTHER); }
    else Log("METER HOST: pump chained at 56529C, previous target %p", (void*)prev);
    return 0;
}

void N3MhStart(void) {
    // this translation unit has its own mod_base statics (B, g_dir, the log queue)
    InitializeCriticalSection(&g_logcs);
    B = (uintptr_t)GetModuleHandleA(0);
    GetModuleFileNameA(0, g_dir, sizeof g_dir);
    { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
    LogStart();
    GrInit(B, Log);
    HANDLE t = CreateThread(0, 0, MhThread, 0, 0, 0);
    if (t) CloseHandle(t);
}

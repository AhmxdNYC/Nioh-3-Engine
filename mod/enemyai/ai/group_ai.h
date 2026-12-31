// group_ai.h - [GroupAI]: attack slots and attack rate for every AI enemy (regular enemies and human bosses).
//
// Stock game (Groupthink, archive_05 script + brain natives; addresses v2.02):
//   - roles by distance: brain +0x1AA4 = 1 nearest, 2 next, 3 rest (0 = not grouped)
//   - per-brain attack countdown 0x2757A8(brain, float dt): role 1 counts down fastest; at 0 the brain "wants to attack" in the same frame
//   - veto 0xA83D4(brain, bool): the only body of script native IsTargetOtherCharacterAttacked. True when another live
//     character with the same target is in its attacking state. True cancels the want and reloads the countdown, so stock never lets two enemies attack together
//     (open field, 3 melee + 2 ranged bandits: ~89% of the attack wants refused).
//
// This module answers the veto itself (only the bool=1 form; bool=0 stays native) with the attack slots of slots.h: 3 enemies at once, 4 in a big fight, every start at least
// GapMs apart. It counts everybody who swings or has permission, wherever he comes from; forced moves of ours ask too (RxForce). The countdown hook is where a waiting enemy is
// called (countdown = 0), where LiftRoles lifts role 2/3 to 1, and where the attack rate is scaled.
// Before 2026-12-23: a cap of 4 that counted only within 7 m, did not apply beyond 8 m, let grabs-capable humans through and never saw a forced move
// (21 Dec 22:13: 71 % of the decisions were outside it, up to 17 enemies within 5 m).
// Fails closed: a prologue mismatch installs nothing and logs why.
//
// Enemy types (2026-12-03, DESIGN 8.6 / rules 52, TODO 3.16 / 3.17). The tick fills a small table (GaTypeTick, every 200 ms):
// for each live enemy near the player its move file (reactions.h RxFileOf, from one live action row), its exclusion class and
// whether it has a boss health bar right now (AiBossBars). The hooks only read that table (one packed qword per enemy, so a
// reader never sees half an entry). With it:
//   - LeaveAlone 1: never-touch yokai (Scampuss, Sudama, Kodama, Nurikabe) and yokai field / story bosses IN their boss fight
//     go straight to the native code in both hooks (no slots, no role lift, no speed-up). Their regular placements (no boss bar) are normal enemies.
//   - Per-type aggression: the countdown dt of a listed type is scaled by its percent (200 = counts down twice as fast).
//     AggressionYasha (Yasha's two AI files) and Aggression = KEY:PCT,... (8-hex AI file keys, as in the reactions files).
//     Boss-bar instances of these types (side-mission bosses) are included and keep their boss status.
//   - General attack rate (2026-12-04): AggressionAll / AggressionHuman / AggressionYokai (percent, 100 = stock) scale the same countdown for
//     every enemy (all), every human, every non-human; they multiply with the per-type percent (total clamped 25..500). An enemy the table does
//     not know yet gets AggressionAll only. Boss-bar instances are scaled too (they are not LeaveAlone unless in their fight).
// An enemy the table does not know yet (not in the list, no live row) is a regular enemy: exactly the behaviour before.
#pragma once
#include <stdint.h>
#include "slots.h"
#include "iframe.h"
#include "stun.h"
#include "squad_rules_data_gen.h"   // type flags (SQF_HUMAN, SQF_NOCAP)
#include "roles.h"
#include "reactions.h"   // link data (RX_NFILES, RxFileByKey), exclusions (RxExcl); game side: RxFileOf, RxList ...

// ---- enemy type table (pure part, unit-tested) ----------------------------------------------------------------------------
// info (16 bits): bits 0-9 = move file index + 1 (0 = unknown), bits 10-11 = class, bit 12 = has a boss bar now
enum { GA_C_REG = 0, GA_C_NEVER = 1, GA_C_BOSSFIGHT = 2, GA_C_ALLY = 3 };   // ALLY: your companion or a neutral, native AI whatever the settings say
enum { GA_I_FILE = 0x3FF, GA_I_CSHIFT = 10, GA_I_BAR = 0x1000, GA_TT_N = 64, GA_PCT_LO = 25, GA_PCT_HI = 500, GA_YBOSS = 300 /* AggressionYokaiBoss as shipped: a third of the wait */ };
static int GaClassFor(int excl, int bossBar) {   // mirrors RxSkipFor without the Bosses switch: boss-bar dual types stay in
    if (excl == RX_EX_NEVER) return GA_C_NEVER;
    if (excl == RX_EX_BOSS && bossBar) return GA_C_BOSSFIGHT;
    return GA_C_REG;
}
static uint16_t GaInfo(int file, int cls, int bossBar) {
    const int f = file >= 0 && file < RX_NFILES ? file + 1 : 0;
    return (uint16_t)(f | (cls << GA_I_CSHIFT) | (bossBar ? GA_I_BAR : 0));
}
static int GaInfoFile(int info) { return info < 0 ? -1 : (info & GA_I_FILE) - 1; }
static int GaInfoClass(int info) { return info < 0 ? GA_C_REG : (info >> GA_I_CSHIFT) & 3; }
static int64_t GaPack(uint64_t p, uint16_t info) { return p >> 48 ? 0 : (int64_t)(p | ((uint64_t)info << 48)); }
static volatile LONG64 g_ga_tb[GA_TT_N], g_ga_tc[GA_TT_N];   // by brain (countdown + veto hooks), by character (counting)
static volatile LONG g_ga_tt_n;
static int GaLookup(volatile LONG64* t, uint64_t p) {   // info, -1 = not in the table
    if (!p) return -1;
    for (int i = 0; i < GA_TT_N; ++i) {   // filled front to back, never a gap: the first empty slot ends the list
        const uint64_t e = (uint64_t)t[i]; if (!e) break;
        if ((e & 0xFFFFFFFFFFFFull) == p) return (int)(e >> 48);
    }
    return -1;
}
// per-type countdown speed (percent of stock), 0 = not listed (100)
static uint16_t g_ga_pct[RX_NFILES];
static int g_ga_nboost;
static const uint32_t kGaYashaKeys[] = {0x30B3D498u, 0x284A4AFDu};   // CE_YASHA_00 (both AI files)
static int GaClampPct(int v) { return v < GA_PCT_LO ? GA_PCT_LO : v > GA_PCT_HI ? GA_PCT_HI : v; }
static void GaSetPct(int f, int pct) {
    if (f < 0 || f >= RX_NFILES) return;
    pct = pct == 100 ? 0 : GaClampPct(pct);
    if (!g_ga_pct[f] != !pct) g_ga_nboost += pct ? 1 : -1;
    g_ga_pct[f] = (uint16_t)pct;
}
static int GaPctOfFile(int f) { return f >= 0 && f < RX_NFILES && g_ga_pct[f] ? g_ga_pct[f] : 100; }
// General attack rate: effective countdown percent = all x class x type / 10^4 (each 100 = stock), clamped. Pure, unit tested.
static int g_ga_all = 100, g_ga_hum = 100, g_ga_yok = 100;
static int g_ga_yboss = GA_YBOSS;   // [GroupAI] AggressionYokaiBoss (user 2026-12-22): attack countdown speed of a yokai boss in his own fight. The ONLY thing the mod does to him: no forced move, no turn cap, no heat
static int g_ga_hboss = 180;   // [GroupAI] AggressionHumanBoss (user 2026-12-23: a master "didn't feel as aggressive as elites"): on top of Human x, for a human with a boss bar
static int GaEffPct(int all, int cls, int type) {
    long long v = (long long)all * cls * type / 10000;
    return v < GA_PCT_LO ? GA_PCT_LO : v > GA_PCT_HI ? GA_PCT_HI : (int)v;
}
static int GaAnyClassPct(void) { return g_ga_all != 100 || g_ga_hum != 100 || g_ga_yok != 100; }
// "KEY:PCT,KEY:PCT" (8-hex AI file key, percent; spaces ignored). Returns how many entries were applied (unknown keys skipped).
static int GaParseAggr(const char* s) {
    int got = 0;
    while (s && *s) {
        while (*s == ' ' || *s == ',' || *s == '\t') ++s;
        if (!*s) break;
        char* e; const unsigned long key = strtoul(s, &e, 16);
        if (e != s && *e == ':') {
            const long pct = strtol(e + 1, &e, 10);
            const int f = RxFileByKey((uint32_t)key);
            if (f >= 0) { GaSetPct(f, (int)pct); ++got; }
        }
        s = strchr(e, ','); 
    }
    return got;
}
static int g_ga_yasha = 100;
static void GaSetYasha(int pct) {
    g_ga_yasha = pct == 100 ? 100 : GaClampPct(pct);
    for (size_t i = 0; i < sizeof kGaYashaKeys / sizeof kGaYashaKeys[0]; ++i) GaSetPct(RxFileByKey(kGaYashaKeys[i]), g_ga_yasha);
}

static int g_ga_enable = 0, g_ga_lift = 0, g_ga_log = 0, g_ga_leave = 1;
static SlCfg g_ga_sl = {3, 8, 4, 300, 800, 1500, 2600, 200, 400, 3};   // the slots' numbers (GaLoadIni)
static volatile LONG g_ga_hooked = 0;  // 0 not tried, 1 installed, -1 refused
static volatile LONG g_ga_ready = 0;   // set by GaLoadIni (runs after the game code is decrypted): no hook before that
static volatile LONG g_ga_n_check, g_ga_n_cap, g_ga_n_stag, g_ga_n_far, g_ga_n_allow, g_ga_n_outer, g_ga_n_shot, g_ga_n_cast, g_ga_n_call, g_ga_n_force_ok, g_ga_n_force_no, g_ga_n_late, g_ga_n_lift, g_ga_n_fault;
// the slot table: written by the tick (slots_tick.h) and by the game's AI through the two hooks. A short spin lock; whoever does not get it is told to wait
static SlTab g_ga_tab; static volatile LONG g_ga_lk;
static int GaLock(void) { for (int i = 0; i < 4000; ++i) { if (!InterlockedCompareExchange(&g_ga_lk, 1, 0)) return 1; YieldProcessor(); } return 0; }
static void GaUnlock(void) { InterlockedExchange(&g_ga_lk, 0); }
static volatile LONG g_ga_n_pass, g_ga_n_fast;   // veto calls left to the game (LeaveAlone), countdown ticks sped up (per-type)
// ---- on top of the slots (user 2026-12-06/07, 2026-12-23) -------------------------------------------------------------------
// Shots: an enemy whose AI file shoots (SQF_NOCAP) is never held back while he is farther than ShotCm; closer than that he fights like anybody else and needs a slot.
// Mages and alchemists have their own AI: nobody tells them to wait (stock refuses them whenever somebody else attacks, so they stood around in a busy fight).
// Grabs: the one grab at a time (GrabCap) is a forced one (squad rules 17 / 20 / 24 / 49), those need no slot. A native grab is picked after the permission, like any swing.
static int (*g_ga_grab_active)(void);   // squad_rules.h: how many enemies are in a grab right now (GRAB CAP, 2026-12-07)
static int g_ga_grabcap = 1;            // [GroupAI] GrabCap: most enemies grabbing at once, 0 = no limit
static int g_ga_shot_cm = 450, g_ga_range_cm = 1500;   // [GroupAI] ShotCm; RangeCm: farther away an enemy only gets ready to come, no slot needed

// ---- HOLD lever (squad_rules.h, DESIGN 10.1): keep chosen enemies from STARTING an attack for a while -------------------------
// The tick sets {brain, until}; the hooks read it. Held: the veto answers "someone else is attacking" (the game then cancels the
// want and reloads the timer itself), and the countdown hook runs the native tick with dt 0 and clears the want the same way the
// native CancelCharacterWantToAttack 914424 does (want +0x3B5 = 0, +0x50B = 1, timer +0xF9C = cancel reload +0x14C; skipped when
// the TargetSelector slot [[brain+0x10]+0x2D0] is 7, as native). An attack already running is never touched.
enum { GA_HOLD_N = 32 };
static volatile LONG64 g_ga_hold_b[GA_HOLD_N], g_ga_hold_t[GA_HOLD_N];   // brain, until (GetTickCount64 ms)
static volatile LONG g_ga_hold_on, g_ga_n_held;
static int GaHeld(uint64_t brain, uint64_t now) {
    if (!g_ga_hold_on || !brain) return 0;
    for (int i = 0; i < GA_HOLD_N; ++i) if ((uint64_t)g_ga_hold_b[i] == brain && (uint64_t)g_ga_hold_t[i] > now) return 1;
    return 0;
}
static void GaHoldSet(uint64_t brain, uint64_t until, uint64_t now) {   // game thread only (single writer)
    if (!brain) return;
    int slot = -1, old = 0;
    for (int i = 0; i < GA_HOLD_N; ++i) {
        if ((uint64_t)g_ga_hold_b[i] == brain) { slot = i; break; }
        if (slot < 0 && (uint64_t)g_ga_hold_t[i] <= now) slot = i;
        if ((uint64_t)g_ga_hold_t[i] < (uint64_t)g_ga_hold_t[old]) old = i;
    }
    if (slot < 0) slot = old;
    if ((uint64_t)g_ga_hold_b[slot] == brain) { if (until > (uint64_t)g_ga_hold_t[slot]) InterlockedExchange64(&g_ga_hold_t[slot], (LONG64)until); return; }
    InterlockedExchange64(&g_ga_hold_b[slot], 0); InterlockedExchange64(&g_ga_hold_t[slot], (LONG64)until); InterlockedExchange64(&g_ga_hold_b[slot], (LONG64)brain);
}
static __attribute__((noinline)) void GaCancelWant(uint64_t brain) {
    __try {
        const uint64_t ts = *(volatile uint64_t*)(brain + 0x10);
        if (ts && *(volatile int32_t*)(ts + 0x2D0) == 7) return;
        *(volatile uint8_t*)(brain + OFF_WANT) = 0; *(volatile uint8_t*)(brain + OFF_WANT2) = 1;
        *(volatile float*)(brain + OFF_TIMER) = *(volatile float*)(brain + 0x14C);
    } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_ga_n_fault); }
}
// LeaveAlone on and this enemy is a never-touch yokai or a yokai boss in its boss fight -> the native code decides
static int g_ga_pr_on;                       // combo pressure (pressure.h) wants the countdown hook
static int (*g_ga_pr_stag)(void);             // combo pressure heat extra: percent of StaggerMs left this moment (100 = none), set by pressure.h
static int (*g_ga_pr_pct)(uint64_t chr);
static int (*g_ga_rage_pct)(uint64_t chr);   // second wind: aggression percent for an enemy in its rage state (secondwind.h)      // per-enemy countdown percent from combo pressure (100 = none); set by pressure.h
static int GaLeftAlone(int info) { const int c = GaInfoClass(info); if (c == GA_C_ALLY) return 1; return g_ga_leave && (c == GA_C_NEVER || c == GA_C_BOSSFIGHT); }

static uint8_t (*o_ga_veto)(uint64_t brain, uint8_t attacking);
static uint64_t (*o_ga_tick)(uint64_t brain, float dt);

static float GaDist2(uint64_t a, uint64_t b) {
    const float* p = (const float*)(a + 0x110); const float* q = (const float*)(b + 0x110);
    float dx = p[0] - q[0], dy = p[1] - q[1], dz = p[2] - q[2];
    return dx * dx + dy * dy + dz * dz;
}

static uint64_t GaSelf(uint64_t brain) { return ((uint64_t (*)(uint64_t, int))GrFn(0x2081D8))(brain, 1); }   // brain -> own character
static uint64_t GaTarget(uint64_t c) { return ((uint64_t (*)(uint64_t))GrFn(0xA8520))(c); }                  // character -> current target
// An enemy who fights somebody else than you (your companion): how many others swing at the same target. Same walk as 0xA83D4, it counts instead of stopping at the first
static __attribute__((noinline)) int GaCountOthers(uint64_t self, uint64_t tgt) {
    uint8_t (*state)(uint64_t, int) = (uint8_t (*)(uint64_t, int))GrFn(0x4893B8);
    uint8_t (*excl)(uint64_t) = (uint8_t (*)(uint64_t))GrFn(0xA6BB0);
    uint64_t list = *(uint64_t*)((uint64_t (*)(void))GrFn(0x8C8C00))();
    int n = 0, guard = 0;
    for (uint64_t node = *(uint64_t*)list; node != list && guard < 4096; node = *(uint64_t*)node, ++guard) {
        uint64_t c = *(uint64_t*)(node + 0x10);
        if (!c || c == self || *(int32_t*)(c + OFF_ENEMYFLAG) != -1 || GaTarget(c) != tgt) continue;
        if (g_ga_leave && GaInfoClass(GaLookup(g_ga_tc, c)) == GA_C_NEVER) continue;   // friendly / scripted yokai: not a fighter
        uint64_t comp = *(uint64_t*)(c + 0x3B0);
        if (comp && (!state(comp, 0x11) || state(comp, 0x42) || excl(comp))) continue;   // native: no component counts as attacking
        ++n;
    }
    return n;
}
static int GaGap(void) {   // ms between two attack starts; a hot fight ([Pressure] StaggerCutPerHeat) shortens it down to StaggerMinPct
    int g = g_ga_sl.gapMs; if (g_ga_pr_stag && g > 0) { const int sp = g_ga_pr_stag(); if (sp < 100) g = g * (sp < 10 ? 10 : sp) / 100; } return g;
}
// A soldier with a bow: his file has swords and spears too and no SQF_NOCAP, so his arrows needed a turn like a swing, and with all turns taken his wish was cancelled and his countdown began again (2026-12-31: "too slow").
// Who draws a bow right now is known by the bow behaviour itself (archer.h sets this); closer than ShotCm he is one like all others, as ever
static int (*g_ga_bow)(uint64_t brain);
static int GaBowShot(uint64_t brain, int d) { return g_ga_bow && d > g_ga_shot_cm && g_ga_bow(brain); }
static int GaShoots(int f, int d) { return f >= 0 && f < RX_NFILES && (kSqFlags[f] & SQF_NOCAP) && d > g_ga_shot_cm; }

static void (*g_ga_on_slot)(uint64_t brain);   // [Flank]: whoever may attack is not sent to a spot any more
static __attribute__((noinline)) int GaAnswer(uint64_t brain, int info) {   // 1 = wait, 0 = go, -1 = the game's own answer
    const uint64_t self = GaSelf(brain); if (!self) return -1;
    const uint64_t tgt = GaTarget(self), pl = PlayerChar(); if (!tgt) return -1;
    if (tgt != pl) return GaCountOthers(self, tgt) >= g_ga_sl.cap;
    const float d2 = GaDist2(self, pl); const int d = d2 < 1e10f ? (int)sqrtf(d2) : 100000, f = GaInfoFile(info);
    InterlockedIncrement(&g_ga_n_check);
    if (g_if_safe) { InterlockedIncrement(&g_if_n); return 1; }   // iframe.h: you cannot be hit right now
    if (d > g_ga_range_cm) { InterlockedIncrement(&g_ga_n_outer); return 0; }
    const int shot = GaShoots(f, d) || GaBowShot(brain, d); if (shot) InterlockedIncrement(&g_ga_n_shot);
    const int wish = *(volatile uint8_t*)(brain + OFF_WANT) != 0;   // his script also asks while he does not want to attack: answered, not booked
    if (!GaLock()) return 1;
    const int v = SlAsk(&g_ga_tab, &g_ga_sl, self, d, shot, wish, GaGap(), GetTickCount64());
    GaUnlock();
    if (v == SL_ALLOW && wish && !shot && g_ga_on_slot) g_ga_on_slot(brain);
    InterlockedIncrement(v == SL_FULL ? &g_ga_n_cap : v == SL_GAP ? &g_ga_n_stag : v == SL_FAR ? &g_ga_n_far : &g_ga_n_allow);
    return v != SL_ALLOW;
}
static __attribute__((noinline)) int GaAtPlayer(uint64_t brain) { __try { const uint64_t self = GaSelf(brain), pl = PlayerChar(); return self && pl && GaTarget(self) == pl; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static uint8_t h_ga_veto(uint64_t brain, uint8_t attacking) {
    if (!attacking || !g_ga_enable) return o_ga_veto(brain, attacking);
    const int info = GaLookup(g_ga_tb, brain);
    if (g_su_on && GaInfoClass(info) != GA_C_ALLY) { InterlockedIncrement(&g_su_n); return 1; }   // stun.h: in a run nobody starts at a stunned player, whoever he is
    if (GaLeftAlone(info)) {
        if (GaInfoClass(info) == GA_C_NEVER && RxHandsOffFile(GaInfoFile(info))) {   // a mage / alchemist: his own countdown decides, nobody else's swing. Only while nothing can hit you he waits like everybody else (iframe.h)
            if (g_if_hold && GaAtPlayer(brain)) { InterlockedIncrement(&g_if_n); return 1; }
            InterlockedIncrement(&g_ga_n_cast); return 0; }
        InterlockedIncrement(&g_ga_n_pass); return o_ga_veto(brain, attacking);
    }
    if (GaHeld(brain, GetTickCount64())) { InterlockedIncrement(&g_ga_n_held); return 1; }   // squad rule HOLD
    int r; __try { r = GaAnswer(brain, info); } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_ga_n_fault); r = -1; }   // the locked part reads only our own table
    return r < 0 ? o_ga_veto(brain, attacking) : (uint8_t)r;
}

// dt is in 60 Hz frames; a percent > 100 makes the attack countdown run faster for that enemy type (rule 52)
#ifdef RX_PURE_ONLY
static int GaOwns(uint64_t c, uint64_t brain) { (void)c; (void)brain; return 1; }
#else
static int GaOwns(uint64_t c, uint64_t brain) { return RxBrain(c) == brain; }   // the two tables are written one after the other: never pair a brain with somebody else
#endif
static uint64_t GaChrOf(uint64_t brain) { for (int i = 0; i < GA_TT_N; ++i) { const uint64_t e = (uint64_t)g_ga_tb[i]; if (!e) break; if ((e & 0xFFFFFFFFFFFFull) == brain) { const uint64_t c = (uint64_t)g_ga_tc[i] & 0xFFFFFFFFFFFFull; return c && GaOwns(c, brain) ? c : 0; } } return 0; }
static volatile LONG64 g_ga_call_c, g_ga_call_t;   // the enemy the tick calls, and when (slots_tick.h)
static int GaIsCalled(uint64_t c) { return c && (uint64_t)g_ga_call_c == c && GetTickCount64() - (uint64_t)g_ga_call_t < 250; }
// an enemy that wants to attack without a slot asks again, else his wish is taken back like the game's own refusal does
static __attribute__((noinline)) void GaWish(uint64_t brain, int info) {
    __try {
        if (info < 0 || !*(volatile uint8_t*)(brain + OFF_WANT)) return;
        const uint64_t c = GaChrOf(brain), pl = PlayerChar(); if (!c || !pl || GaTarget(c) != pl) return; if (g_if_safe) { GaCancelWant(brain); InterlockedIncrement(&g_if_n); return; } if (!GaLock()) return;
        const int ok = SlWish(&g_ga_tab, &g_ga_sl, c, g_ga_range_cm, GaGap(), GetTickCount64()); const SlE* e = SlFind(&g_ga_tab, c); const int has = e && SlHolds(e, &g_ga_sl, GetTickCount64()); GaUnlock();
        if (has && g_ga_on_slot) g_ga_on_slot(brain);
        if (!ok) { GaCancelWant(brain); InterlockedIncrement(&g_ga_n_late); }
    } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_ga_n_fault); }
}
static float GaScaleDt(float dt, int pct) { return pct == 100 ? dt : dt * (float)pct * 0.01f; }
// The countdown cuts its step to a whole number (cvttss2si in 2757A8), so 1.0 x 130 % was 1 again and AggressionYokaiBoss did nothing. A yokai boss in his own fight gets the missing part in whole units: what the game would
// count (the whole part of its own step) x (percent - 100) is added up per enemy, in hundredths of a unit, and handed over as soon as it makes a whole one: at 130 % the steps are 1, 1, 1, 2, 1, 1, 2 ... So the time is right on the
// average at every frame rate, and nothing is counted twice. (Frame Pacing's AiStepReal, off by default, puts its own number into that place: then no percent of ours counts, as before)
enum { GA_CY_N = 16, GA_CY_MS = 1000 };
typedef struct { volatile LONG64 brain, t; LONG64 chr; int pct, acc; } GaCarry;   // acc 0..99
static GaCarry g_ga_cy[GA_CY_N]; static volatile LONG g_ga_cy_era;   // era: goes up when the overhaul is switched (ai_master.h): nobody keeps a rest from before
static float GaCarryDt(uint64_t brain, uint64_t chr, float dt, int pct, uint64_t now) {
    if (pct == 100 || !brain || !(dt >= 1.0f) || dt > 1000.0f) return dt;
    GaCarry* s = 0; for (int i = 0; i < GA_CY_N && !s; ++i) if ((uint64_t)g_ga_cy[i].brain == brain) s = &g_ga_cy[i];
    for (int i = 0; i < GA_CY_N && !s; ++i) { const LONG64 b = g_ga_cy[i].brain; if ((!b || now - (uint64_t)g_ga_cy[i].t > GA_CY_MS) && InterlockedCompareExchange64(&g_ga_cy[i].brain, (LONG64)brain, b) == b) { s = &g_ga_cy[i]; s->chr = 0; } }
    if (!s) return dt;
    if (s->chr != (LONG64)chr || s->pct != (pct | g_ga_cy_era << 10) || now - (uint64_t)s->t > GA_CY_MS) { s->chr = (LONG64)chr; s->pct = pct | g_ga_cy_era << 10; s->acc = 0; }   // another enemy at that address, another setting, a new fight
    s->t = (LONG64)now; int v = s->acc + (int)dt * (pct - 100), w = v / 100; if (v < w * 100) --w; s->acc = v - w * 100;   // rounded down, also below 100 %
    return dt + (float)w;
}
static uint64_t h_ga_tick(uint64_t brain, float dt) {
    if (g_ga_enable) {
        const int info = GaLookup(g_ga_tb, brain);
        if (GaLeftAlone(info)) return o_ga_tick(brain, GaInfoClass(info) == GA_C_BOSSFIGHT ? GaCarryDt(brain, GaChrOf(brain), dt, g_ga_yboss, GetTickCount64()) : dt);
        if (GaHeld(brain, GetTickCount64())) {   // squad rule HOLD: the countdown stands still and any want is cancelled
            const uint64_t r = o_ga_tick(brain, 0.0f); GaCancelWant(brain); InterlockedIncrement(&g_ga_n_held); return r;
        }
        if (g_ga_lift) {
            __try {
                int32_t* role = (int32_t*)(brain + OFF_ROLE);
                if (*role >= 2) { *role = 1; InterlockedIncrement(&g_ga_n_lift); }
            } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_ga_n_fault); }
        }
        GaWish(brain, info);
        const int fi = GaInfoFile(info);
        int pct = GaPctOfFile(fi);
        if (GaAnyClassPct()) {   // general attack rate: all x (human | yokai) x per-type
            const int hum = fi >= 0 && fi < RX_NFILES ? (kSqFlags[fi] & SQF_HUMAN) != 0 : -1;   // -1 = file unknown: AggressionAll only
            pct = GaEffPct(g_ga_all, hum < 0 ? 100 : hum ? g_ga_hum : g_ga_yok, pct);
        }
        if (info >= 0 && (info & GA_I_BAR) && fi >= 0 && fi < RX_NFILES && (kSqFlags[fi] & SQF_HUMAN)) pct = GaEffPct(pct, g_ga_hboss, 100);
        if ((g_ga_pr_on && g_ga_pr_pct) || g_ga_rage_pct) {   // combo pressure / second-wind rage: this enemy only (the character that owns this brain)
            const uint64_t chr = GaChrOf(brain);
            if (g_ga_pr_on && g_ga_pr_pct) { const int pp = chr ? g_ga_pr_pct(chr) : 100; if (pp != 100) pct = (int)((int64_t)pct * pp / 100); }
            if (g_ga_rage_pct && chr) { const int rp = g_ga_rage_pct(chr); if (rp != 100) pct = (int)((int64_t)pct * rp / 100); }
        }
        if (info >= 0 && GaIsCalled(GaChrOf(brain))) { __try { *(volatile int32_t*)(brain + OFF_TIMER) = 0; InterlockedIncrement(&g_ga_n_call); if (g_ga_on_slot) g_ga_on_slot(brain); } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_ga_n_fault); } }   // his turn: he wants to attack in this frame
        if (pct != 100) { dt = GaScaleDt(dt, pct > GA_PCT_HI * 2 ? GA_PCT_HI * 2 : pct); InterlockedIncrement(&g_ga_n_fast); }
    }
    return o_ga_tick(brain, dt);
}

static int GaClampI(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void GaLoadIni(const char* ini) {
    g_ga_enable = GetPrivateProfileIntA("GroupAI", "Enable", 0, ini) != 0;
    g_ga_sl.cap = GaClampI((int)GetPrivateProfileIntA("GroupAI", "MaxAttackers", 3, ini), 1, 8);
    g_ga_sl.bigN = GaClampI((int)GetPrivateProfileIntA("GroupAI", "BigFight", 8, ini), 0, 64);
    g_ga_sl.bigCap = GaClampI((int)GetPrivateProfileIntA("GroupAI", "MaxAttackersBig", 4, ini), 1, 8);
    g_ga_sl.gapMs = GaClampI((int)GetPrivateProfileIntA("GroupAI", "GapMs", 300, ini), 0, 5000);
    g_ga_sl.approachMs = GaClampI((int)GetPrivateProfileIntA("GroupAI", "ApproachMs", 1500, ini), 300, 10000);
    g_ga_sl.approachFarMs = GaClampI((int)GetPrivateProfileIntA("GroupAI", "ApproachFarMs", 2600, ini), g_ga_sl.approachMs, 15000);
    g_ga_sl.linkMs = GaClampI((int)GetPrivateProfileIntA("GroupAI", "LinkMs", 200, ini), 0, 2000);
    g_ga_sl.pressMs = GaClampI((int)GetPrivateProfileIntA("GroupAI", "PressMs", 400, ini), 100, 10000);
    g_ga_range_cm = GaClampI((int)GetPrivateProfileIntA("GroupAI", "RangeCm", 1500, ini), 500, 5000);
    g_ga_shot_cm = GaClampI((int)GetPrivateProfileIntA("GroupAI", "ShotCm", 450, ini), 100, 5000);
    g_ga_grabcap = GaClampI((int)GetPrivateProfileIntA("GroupAI", "GrabCap", 1, ini), 0, 4);
    g_ga_lift = GetPrivateProfileIntA("GroupAI", "LiftRoles", 0, ini) != 0;
    g_ga_log = GetPrivateProfileIntA("GroupAI", "Log", 0, ini) != 0;
    g_ga_leave = GetPrivateProfileIntA("GroupAI", "LeaveAlone", 1, ini) != 0;
    g_if_on = GetPrivateProfileIntA("GroupAI", "RespectIFrames", 1, ini) != 0; g_if_min = GaClampI((int)GetPrivateProfileIntA("GroupAI", "IFrameMs", 250, ini), 50, 3000);
    RxExclInit();   // the exclusion classes (reactions.h); idempotent, RxLoadIni runs it again
    memset(g_ga_pct, 0, sizeof g_ga_pct); g_ga_nboost = 0;
    char list[1024] = ""; GetPrivateProfileStringA("GroupAI", "Aggression", "", list, sizeof list, ini);
    const int nl = GaParseAggr(list);
    GaSetYasha((int)GetPrivateProfileIntA("GroupAI", "AggressionYasha", 100, ini));   // after the list: the Yasha key wins
    g_ga_all = GaClampPct((int)GetPrivateProfileIntA("GroupAI", "AggressionAll", 100, ini));
    g_ga_hum = GaClampPct((int)GetPrivateProfileIntA("GroupAI", "AggressionHuman", 100, ini));
    g_ga_yok = GaClampPct((int)GetPrivateProfileIntA("GroupAI", "AggressionYokai", 100, ini));
    g_ga_hboss = GaClampPct((int)GetPrivateProfileIntA("GroupAI", "AggressionHumanBoss", 180, ini));
    g_ga_yboss = GaClampPct((int)GetPrivateProfileIntA("GroupAI", "AggressionYokaiBoss", GA_YBOSS, ini)); Log("GROUPAI yokai bosses in their own fight: attack countdown %d%%, nothing else is touched; human bosses with a health bar: x%d%% on top", g_ga_yboss, g_ga_hboss);
    InterlockedExchange(&g_ga_ready, 1);
    Log("GROUPAI ini: Enable %d, attackers at once %d (%d in a fight of %d+), %d ms between two starts, a slot waits %d / %d ms for its attacker, link %d ms, calls somebody after %d ms of too few attackers, range %d cm, shots free beyond %d cm, grab cap %d, LiftRoles %d, Log %d, LeaveAlone %d, AggressionYasha %d%%, All/Human/Yokai %d/%d/%d%%, Aggression list %d entries; %d AI files sped up",
        g_ga_enable, g_ga_sl.cap, g_ga_sl.bigCap, g_ga_sl.bigN, g_ga_sl.gapMs, g_ga_sl.approachMs, g_ga_sl.approachFarMs, g_ga_sl.linkMs, g_ga_sl.pressMs, g_ga_range_cm, g_ga_shot_cm, g_ga_grabcap, g_ga_lift, g_ga_log, g_ga_leave, g_ga_yasha, g_ga_all, g_ga_hum, g_ga_yok, nl, g_ga_nboost);
}

// Both hooks are installed once Enable is on (the countdown hook calls the next attacker).
// Turning a setting off later leaves the hook in place and passes everything to the native code.
static volatile LONG g_ga_tick_hooked = 0;
static void GaInstallTick(void) {
    if (g_ga_tick_hooked || !g_ga_ready) return;
    static const uint8_t tickp[15] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xEC,0x20};
    const uint32_t st = Grva(0x2757A8);  // attack countdown tick
    const int ok = AI_NEED("[GroupAI] attack countdown", AO_ROLE, AO_TIMER, AO_WANT, AO_WANT2) && AI_HOOK(o_ga_tick, st ? B + st : 0, tickp, 5, h_ga_tick, "GROUPAI attack countdown (2757A8)");
    InterlockedExchange(&g_ga_tick_hooked, ok ? 1 : -1);
    if (!ok) Log("GROUPAI: role lift, holds and per-type aggression unavailable (the slots still hold, nobody is called)");
}
static void GaInstall(void) {
    if (!g_ga_enable || g_ga_hooked || !g_ga_ready) return;
    static const uint8_t vetop[15] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x6C,0x24,0x10,0x48,0x89,0x74,0x24,0x18};
    const uint32_t sv = Grva(0xA83D4);   // veto: IsTargetOtherCharacterAttacked body
    if (!sv || !Grva(0x2081D8) || !Grva(0xA8520) || !Grva(0x8C8C00) || !Grva(0x4893B8) || !Grva(0xA6BB0) || !Grva(0x4745348)) {
        Log("GROUPAI: an address was not found on this game version, group turns stay stock"); InterlockedExchange(&g_ga_hooked, -1); return;
    }
    const int ok = AI_HOOK(o_ga_veto, B + sv, vetop, 5, h_ga_veto, "GROUPAI attack turns (A83D4)");
    InterlockedExchange(&g_ga_hooked, ok ? 1 : -1);
    if (ok) GaInstallTick();
}

#ifndef RX_PURE_ONLY
// ---- type table fill: game thread, from the Enemy AI tick (ai_run.h) ---------------------------------------------
// Every 200 ms while GroupAI is on and something needs types: live enemies within GA_TT_CM of the player -> move file (from
// one live row, cached per character by reactions.h), exclusion class, boss bar now. Written in place, front to back, one
// packed qword per entry; slots past the new count are cleared. An enemy that turns up between refreshes is "unknown" =
// a regular enemy until the next refresh.
enum { GA_TT_CM = 5000, GA_TT_MS = 200 };
static DWORD g_ga_tt_last;
static int GaExclOf(uint64_t c, int f) { const int e = RxExclOf(c, f); return e != RX_EX_BOSS && RxHandsOffFile(f) ? RX_EX_NEVER : e; }
static void GaTypeTick(void) {
    if (!g_ga_enable || !g_ga_ready || !g_rx_ready) return;
    const DWORD now = GetTickCount();
    if (now - g_ga_tt_last < GA_TT_MS) return;
    g_ga_tt_last = now;
    const uint64_t pl = PlayerChar(); if (!pl) return;
    uint64_t bar[8]; int nbar = 0;
    __try { nbar = AiBossBars(bar, 8); } __except (EXCEPTION_EXECUTE_HANDLER) { nbar = 0; }
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    int k = 0;
    for (int i = 0; i < n && k < GA_TT_N; ++i) {
        const uint64_t c = list[i]; const int team = ActorTeam(c), ally = team == 0 || team == 2; if (c == pl || (!ally && !RxAliveEnemy(c, pl))) continue;
        const int d = RxDist(c, pl); if (d < 0 || d > GA_TT_CM) continue;
        const uint64_t brain = RxBrain(c); if (!brain) continue;
        if (ally) {   // 2026-12-22: a companion was "unknown = regular enemy": our slots held him back, his swings started the gap for the enemies, his role was lifted
            const uint16_t ai = GaInfo(-1, GA_C_ALLY, 0); const int64_t b = GaPack(brain, ai), a = GaPack(c, ai); if (!b || !a) continue;
            InterlockedExchange64(&g_ga_tb[k], b); InterlockedExchange64(&g_ga_tc[k], a); ++k; continue;
        }
        int hasBar = 0; for (int j = 0; j < nbar; ++j) if (bar[j] == c) hasBar = 1;
        const int f = RxFileOf(c, RxRow(RxCtrl(c)), now);
        const uint16_t info = GaInfo(f, GaClassFor(GaExclOf(c, f), hasBar), hasBar)   /* mages / alchemists: their own AI, no slots / hold / speed-up */;
        const int64_t eb = GaPack(brain, info), ec = GaPack(c, info);
        if (!eb || !ec) continue;
        InterlockedExchange64(&g_ga_tb[k], eb); InterlockedExchange64(&g_ga_tc[k], ec); ++k;
    }
    for (int i = k; i < GA_TT_N && (g_ga_tb[i] || g_ga_tc[i]); ++i) { InterlockedExchange64(&g_ga_tb[i], 0); InterlockedExchange64(&g_ga_tc[i], 0); }
    InterlockedExchange(&g_ga_tt_n, k);
}
#endif  // RX_PURE_ONLY

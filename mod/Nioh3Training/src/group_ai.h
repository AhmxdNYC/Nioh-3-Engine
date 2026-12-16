// group_ai.h - [GroupAI]: capped + staggered group attack turns for every AI enemy (regular enemies and bosses).
//
// Stock game (Groupthink, archive_05 script + brain natives; addresses v2.02):
//   - roles by distance: brain +0x1AA4 = 1 nearest, 2 next, 3 rest (0 = not grouped)
//   - per-brain attack countdown 0x2757A8(brain, float dt): role 1 counts down fastest; at 0 the brain "wants to attack"
//   - veto 0xA83D4(brain, bool): the only body of script native IsTargetOtherCharacterAttacked. True when another live
//     character with the same target is in its attacking state (0x4893B8(comp,0x11) && !0x4893B8(comp,0x42) && !0xA6BB0(comp)).
//     True cancels the want and reloads the countdown, so stock never lets two enemies start an attack together.
//   Measured live (open field, 3 melee + 2 ranged bandits): stock vetoes ~89% of attack wants.
//
// This module replaces the veto answer (only for the bool=1 form; bool=0 stays native):
//   - an enemy further than OuterRingCm from the player is never vetoed (outer ring / ranged pressure)
//   - otherwise count the OTHER attackers on the same target that are within MeleeRingCm of the player
//   - count >= MaxMeleeAttackers          -> veto (cap full)
//   - a different enemy was allowed to start less than StaggerMs ago -> veto (stagger: attacks arrive one after another)
//   - else allow, and stamp the time
// Optional LiftRoles hooks the countdown (0x2757A8) and lifts role 2/3 to 1 so every grouped enemy counts down at role-1 speed.
// Proven live with the Cheat Engine prototype Nioh3_Group_Cap_v3.ct (cap 2, ring 700, outer 800, stagger 400 = these defaults).
// Fails closed: a prologue mismatch installs nothing and logs why.
//
// Enemy types (2026-12-03, DESIGN 8.6 / rules 52, TODO 3.16 / 3.17). The pump fills a small table (GaTypeTick, every 200 ms):
// for each live enemy near the player its move file (reactions.h RxFileOf, from one live action row), its exclusion class and
// whether it has a boss health bar right now (KbCollect). The hooks only read that table (one packed qword per enemy, so a
// reader never sees half an entry). With it:
//   - LeaveAlone 1: never-touch yokai (Scampuss, Sudama, Kodama, Nurikabe) and yokai field / story bosses IN their boss fight
//     go straight to the native code in both hooks (no cap, no stagger, no role lift, no speed-up), and never-touch yokai do
//     not count as attackers. Their regular placements (no boss bar) are normal enemies.
//   - Per-type aggression: the countdown dt of a listed type is scaled by its percent (200 = counts down twice as fast).
//     AggressionYasha (Yasha's two AI files) and Aggression = KEY:PCT,... (8-hex AI file keys, as in the reactions files).
//     Boss-bar instances of these types (side-mission bosses) are included and keep their boss status.
//   - General attack rate (2026-12-04): AggressionAll / AggressionHuman / AggressionYokai (percent, 100 = stock) scale the same countdown for
//     every enemy (all), every human, every non-human; they multiply with the per-type percent (total clamped 25..500). An enemy the table does
//     not know yet gets AggressionAll only. Boss-bar instances are scaled too (they are not LeaveAlone unless in their fight).
// An enemy the table does not know yet (not in the list, no live row) is a regular enemy: exactly the behaviour before.
#pragma once
#include <stdint.h>
#include "squad_rules_data_gen.h"   // type flags (SQF_HUMAN) for the human cap
#include "roles.h"       // lanes: swarmers share a cap slot (RoPrimary)
#include "reactions.h"   // link data (RX_NFILES, RxFileByKey), exclusions (RxExcl); game side: RxFileOf, RxList ...

enum { GA_ALLOW = 0, GA_VETO_CAP = 1, GA_VETO_STAGGER = 2 };

// Pure decision (unit-tested in tests/group_ai_test.c).
// others  = attackers on the same target within the melee ring, not counting self
// now/lastT in ms; lastChr = character allowed last; stagMs 0 = no stagger
static int GaVerdict(int others, int cap, uint64_t now, uint64_t lastT, uint64_t self, uint64_t lastChr, int stagMs) {
    if (others >= cap) return GA_VETO_CAP;
    if (stagMs > 0 && self != lastChr && lastT && now - lastT < (uint64_t)stagMs) return GA_VETO_STAGGER;
    return GA_ALLOW;
}

// Human cap (user 2026-12-03): a group of humans (bandits, samurai ...) may attack with a higher cap than yokai. cap for an asking enemy:
// humCap 0 = same as the general cap; otherwise a human enemy uses max(cap, humCap). Yokai and the anti-turtle delta are unaffected.
static int GaCapFor(int selfHuman, int cap, int humCap) { return selfHuman && humCap > cap ? humCap : cap; }

// Swarmer pairs (DESIGN 7.2, [GroupAI] SwarmerPairs): two swarmers share ONE cap slot, and never more than 2 swarmers attack at once.
// n = other attackers counted, sw = how many of them are swarmers, selfSwarm = the asking enemy is one. Returns the head count to compare with
// the cap, or -1 = veto (a third swarmer). A swarmer that joins a half-filled swarmer slot costs nothing extra.
static int GaSwarmOthers(int n, int sw, int selfSwarm) {
    if (sw < 0) sw = 0; if (sw > n) sw = n;
    if (selfSwarm && sw >= 2) return -1;
    const int slots = (n - sw) + (sw + 1) / 2;
    return selfSwarm && (sw & 1) ? slots - 1 : slots;
}

// ---- enemy type table (pure part, unit-tested) ----------------------------------------------------------------------------
// info (16 bits): bits 0-9 = move file index + 1 (0 = unknown), bits 10-11 = class, bit 12 = has a boss bar now
enum { GA_C_REG = 0, GA_C_NEVER = 1, GA_C_BOSSFIGHT = 2 };
enum { GA_I_FILE = 0x3FF, GA_I_CSHIFT = 10, GA_I_BAR = 0x1000, GA_TT_N = 64, GA_PCT_LO = 25, GA_PCT_HI = 500 };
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

static int g_ga_swarm = 0, g_ga_max_hum = 0;   // [GroupAI] SwarmerPairs, MaxMeleeAttackersHuman   // [GroupAI] SwarmerPairs
static int g_ga_enable = 0, g_ga_max = 2, g_ga_stag_ms = 400, g_ga_lift = 0, g_ga_log = 0, g_ga_leave = 1;
static float g_ga_ring = 700.0f, g_ga_outer = 800.0f;
static volatile LONG g_ga_hooked = 0;  // 0 not tried, 1 installed, -1 refused
static volatile LONG g_ga_ready = 0;   // set by GaLoadIni (runs after the game code is decrypted): no hook before that
static volatile LONG g_ga_n_check, g_ga_n_stock, g_ga_n_cap, g_ga_n_stag, g_ga_n_allow, g_ga_n_outer, g_ga_n_lift, g_ga_n_fault;
#include "veto_wait.h"
static VwState g_vw; static int g_ga_maxwait = 0;   // [GroupAI] MaxVetoWaitMs (user 2026-12-15): stagger-vetoed this long = let through (0 = off); g_vw also records every enemy's wait for the GAWAIT log
static volatile LONG g_ga_n_pass, g_ga_n_fast;   // veto calls left to the game (LeaveAlone), countdown ticks sped up (per-type)
// ---- cap exceptions (user 2026-12-06/07): grabs and ranged support should never be held back by the melee cap -------------------
// RangedExemptFromCap: an asking enemy whose AI file is SQF_RANGEDROLE (flying bolt, kappa, umbrella-type skirmishers, same flag
//   GroupAI/SquadRules already use for that role) is let straight through, cap AND stagger both, regardless of ring distance - this
//   is the same enemy class, just never gated by the cap even when well inside the melee ring.
// GrabExemptFromCap: the veto hook fires BEFORE the native AI has chosen a specific move (confirmed: the whole game only ever
//   calls the native veto 0xA83D4 from ONE call site - a shared script-native dispatch slot used for every "may I attack" check,
//   with no move id anywhere nearby), so we can never know for certain the blocked attempt would have been a grab. Approximation
//   used instead, only when the cap itself is what's blocking (n >= cap): if the asking enemy is human, has any grab move in its
//   kit at all (kSqGRAB via the same tables squad_rules.h's SqHas() reads), and is within GrabExemptRangeCm of its target (250 cm
//   default, matching squad_rules.h's own "nothing learned: grab <= 250 cm" fallback), let it through instead of a blanket veto.
//   This can occasionally let a regular swing slip through uncapped too (the trade-off of not knowing the move in advance) - flagged
//   here rather than silently assumed to be exact; GrabExemptFromCap can be turned off if that trade-off turns out to feel wrong.
static int g_ga_rangedexempt = 1, g_ga_grabexempt = 1, g_ga_grab_cm = 250;
static int (*g_ga_grab_active)(void);   // squad_rules.h: how many enemies are in a grab right now (GRAB CAP, 2026-12-07)
static int g_ga_grabcap = 1;            // [GroupAI] GrabCap: most enemies grabbing at once, 0 = no limit
static volatile LONG g_ga_n_rangedfree, g_ga_n_grabfree;
static int GaHasGrab(int f) { return f >= 0 && f < RX_NFILES && kSqGRABOff[f + 1] > kSqGRABOff[f]; }
// ---- HOLD lever (squad_rules.h, DESIGN 10.1): keep chosen enemies from STARTING an attack for a while -------------------------
// The pump sets {brain, until}; the hooks read it. Held: the veto answers "someone else is attacking" (the game then cancels the
// want and reloads the timer itself), and the countdown hook runs the native tick with dt 0 and clears the want the same way the
// native CancelCharacterWantToAttack 914424 does (want +0x3B5 = 0, +0x50B = 1, timer +0xF9C = cancel reload +0x14C; skipped when
// the TargetSelector slot [[brain+0x10]+0x2D0] is 7, as native). An attack already running is never touched.
enum { GA_HOLD_N = 32 };
static volatile LONG64 g_ga_hold_b[GA_HOLD_N], g_ga_hold_t[GA_HOLD_N];   // brain, until (GetTickCount64 ms)
static volatile LONG g_ga_hold_on, g_ga_cap_delta, g_ga_n_held;
static volatile LONG g_ga_heat_cap;   // 2026-12-07 pressure.h: +N melee attackers while the fight is hot (0 = none)
static int GaHeld(uint64_t brain, uint64_t now) {
    if (!g_ga_hold_on || !brain) return 0;
    for (int i = 0; i < GA_HOLD_N; ++i) if ((uint64_t)g_ga_hold_b[i] == brain && (uint64_t)g_ga_hold_t[i] > now) return 1;
    return 0;
}
static void GaHoldSet(uint64_t brain, uint64_t until, uint64_t now) {   // pump thread only (single writer)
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
static int GaLeftAlone(int info) { const int c = GaInfoClass(info); return g_ga_leave && (c == GA_C_NEVER || c == GA_C_BOSSFIGHT); }
static volatile LONG64 g_ga_last_t, g_ga_last_chr, g_ga_last_log;

static uint8_t (*o_ga_veto)(uint64_t brain, uint8_t attacking);
static uint64_t (*o_ga_tick)(uint64_t brain, float dt);

static float GaDist2(uint64_t a, uint64_t b) {
    const float* p = (const float*)(a + 0x110); const float* q = (const float*)(b + 0x110);
    float dx = p[0] - q[0], dy = p[1] - q[1], dz = p[2] - q[2];
    return dx * dx + dy * dy + dz * dz;
}

// Same walk as 0xA83D4, but it counts instead of stopping at the first attacker. Returns -1 when the native answer is wanted.
// d2Out (optional, pass 0 to skip): self-to-target distance^2 (cm^2) - target is usually the player, so this doubles as the
// "is this enemy in grab range" distance for GrabExemptFromCap without a second native call.
static __attribute__((noinline)) int GaCountOthers(uint64_t brain, uint64_t* selfOut, int* outerFree, int* swarmOut, int* selfSwarm, float* d2Out) {
    *outerFree = 0; *swarmOut = 0; *selfSwarm = 0; if (d2Out) *d2Out = -1.0f;
    uint64_t self = ((uint64_t (*)(uint64_t, int))(B + Grva(0x2081D8)))(brain, 1);  // brain -> own character
    if (!self) return -1;
    uint64_t (*tgtOf)(uint64_t) = (uint64_t (*)(uint64_t))(B + Grva(0xA8520));     // character -> current target
    uint64_t tgt = tgtOf(self);
    if (!tgt) return -1;
    *selfOut = self;
    if (g_ga_swarm) *selfSwarm = RoPrimary(GaInfoFile(GaLookup(g_ga_tc, self))) == RO_SWARM;
    uint64_t pl = PlayerChar();
    float ring2 = g_ga_ring * g_ga_ring, outer2 = g_ga_outer * g_ga_outer;
    if (d2Out) *d2Out = GaDist2(self, tgt);   // self-to-TARGET distance (almost always the player) - unchanged from here on: the
                                               // outer-ring check below still uses self-to-PLAYER exactly as before
    if (pl && GaDist2(self, pl) > outer2) { *outerFree = 1; return 0; }
    uint8_t (*state)(uint64_t, int) = (uint8_t (*)(uint64_t, int))(B + Grva(0x4893B8));
    uint8_t (*excl)(uint64_t) = (uint8_t (*)(uint64_t))(B + Grva(0xA6BB0));
    uint64_t list = *(uint64_t*)((uint64_t (*)(void))(B + Grva(0x8C8C00)))();
    int n = 0, guard = 0;
    for (uint64_t node = *(uint64_t*)list; node != list && guard < 4096; node = *(uint64_t*)node, ++guard) {
        uint64_t c = *(uint64_t*)(node + 0x10);
        if (!c || c == self || *(int32_t*)(c + OFF_ENEMYFLAG) != -1) continue;
        if (tgtOf(c) != tgt) continue;
        if (pl && GaDist2(c, pl) > ring2) continue;
        if (g_ga_leave && GaInfoClass(GaLookup(g_ga_tc, c)) == GA_C_NEVER) continue;   // friendly / scripted yokai: not a fighter
        uint64_t comp = *(uint64_t*)(c + 0x3B0);
        if (comp) {  // native: no component counts as attacking
            if (!state(comp, 0x11) || state(comp, 0x42) || excl(comp)) continue;
        }
        ++n; if (g_ga_swarm && RoPrimary(GaInfoFile(GaLookup(g_ga_tc, c))) == RO_SWARM) ++*swarmOut;
    }
    return n;
}

static void GaMaybeLog(uint64_t now) {
    if (!g_ga_log || now - (uint64_t)g_ga_last_log < 10000) return;
    InterlockedExchange64(&g_ga_last_log, (LONG64)now);
    Log("GROUPAI checks %ld | stock would veto %ld | veto cap %ld, stagger %ld | allowed (stock would veto) %ld | outer ring free %ld | role lifts %ld | left alone %ld | sped-up ticks %ld | typed enemies %ld | faults %ld | ranged-exempt free %ld | grab-exempt free %ld",
        g_ga_n_check, g_ga_n_stock, g_ga_n_cap, g_ga_n_stag, g_ga_n_allow, g_ga_n_outer, g_ga_n_lift, g_ga_n_pass, g_ga_n_fast, g_ga_tt_n, g_ga_n_fault, g_ga_n_rangedfree, g_ga_n_grabfree);
    if (g_vw.cnt > 0) { Log("GAWAIT last 10 s: %ld waits (veto start -> allowed), mean %ld ms, max %ld ms | <300 ms %ld, <600 %ld, <1000 %ld, <2000 %ld, >=2000 %ld | let through by the max-wait rule (%d ms, 0 = off) %ld",
        g_vw.cnt, g_vw.sum / g_vw.cnt, g_vw.max, g_vw.b[0], g_vw.b[1], g_vw.b[2], g_vw.b[3], g_vw.b[4], g_ga_maxwait, g_vw.bypass); g_vw.cnt = g_vw.sum = g_vw.max = g_vw.bypass = 0; memset(g_vw.b, 0, sizeof g_vw.b); }
}

static uint8_t h_ga_veto(uint64_t brain, uint8_t attacking) {
    if (!attacking || !g_ga_enable) return o_ga_veto(brain, attacking);
    if (GaLeftAlone(GaLookup(g_ga_tb, brain))) { InterlockedIncrement(&g_ga_n_pass); return o_ga_veto(brain, attacking); }
    if (GaHeld(brain, GetTickCount64())) { InterlockedIncrement(&g_ga_n_held); return 1; }   // squad rule HOLD
    uint64_t self = 0; int outer = 0, n, sw = 0, selfSw = 0; float d2 = -1.0f;
    __try { n = GaCountOthers(brain, &self, &outer, &sw, &selfSw, &d2); }
    __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_ga_n_fault); n = -1; }
    if (n < 0) return o_ga_veto(brain, attacking);
    InterlockedIncrement(&g_ga_n_check);
    uint64_t now = GetTickCount64();
    GaMaybeLog(now);
    if (outer) { InterlockedIncrement(&g_ga_n_outer); return 0; }
    if (n > 0) InterlockedIncrement(&g_ga_n_stock);
    int cap = g_ga_max + g_ga_cap_delta + (int)g_ga_heat_cap < 1 ? 1 : g_ga_max + g_ga_cap_delta + (int)g_ga_heat_cap;
    int sf = GaInfoFile(GaLookup(g_ga_tc, self));
    if (sf >= 0 && sf < RX_NFILES) cap = GaCapFor((kSqFlags[sf] & SQF_HUMAN) != 0, cap, g_ga_max_hum);   // anti-turtle may lower it (squad rule 17)
    // cap exceptions (user 2026-12-06/07): ranged support is never gated by the cap at all; a grab-capable human within grab
    // range is let through specifically when the cap itself is what's blocking it (n >= cap) - see the comment on the globals above.
    if (g_ga_rangedexempt && sf >= 0 && sf < RX_NFILES && (kSqFlags[sf] & SQF_RANGEDROLE)) { InterlockedIncrement(&g_ga_n_rangedfree); return 0; }
    if (g_ga_grabexempt && n >= cap && sf >= 0 && sf < RX_NFILES && (kSqFlags[sf] & SQF_HUMAN) && GaHasGrab(sf) && !(g_ga_grabcap > 0 && g_ga_grab_active && g_ga_grab_active() >= g_ga_grabcap) && d2 >= 0.0f && d2 <= (float)g_ga_grab_cm * (float)g_ga_grab_cm) { InterlockedIncrement(&g_ga_n_grabfree); return 0; }
    if (g_ga_swarm && n > 0) { const int e = GaSwarmOthers(n, sw, selfSw); if (e < 0) { InterlockedIncrement(&g_ga_n_cap); return 1; } n = e; }   // lane: swarmer pairs
    int stag = g_ga_stag_ms; if (g_ga_pr_stag && stag > 0) { const int sp = g_ga_pr_stag(); if (sp < 100) stag = stag * (sp < 10 ? 10 : sp) / 100; }   // shorter stagger while the fight is hot
    int v = GaVerdict(n, cap, now, (uint64_t)g_ga_last_t, self, (uint64_t)g_ga_last_chr, stag);
    if (v == GA_VETO_CAP) { VwVeto(&g_vw, self, now, 600, 0, 0); InterlockedIncrement(&g_ga_n_cap); return 1; }
    if (v == GA_VETO_STAGGER) { if (VwVeto(&g_vw, self, now, 600, g_ga_maxwait, 1)) v = GA_ALLOW; else { InterlockedIncrement(&g_ga_n_stag); return 1; } }
    else VwAllow(&g_vw, self, now, 600);
    InterlockedExchange64(&g_ga_last_t, (LONG64)now);
    InterlockedExchange64(&g_ga_last_chr, (LONG64)self);
    if (n > 0) InterlockedIncrement(&g_ga_n_allow);
    return 0;
}

// dt is in 60 Hz frames; a percent > 100 makes the attack countdown run faster for that enemy type (rule 52)
static float GaScaleDt(float dt, int pct) { return pct == 100 ? dt : dt * (float)pct * 0.01f; }
static uint64_t h_ga_tick(uint64_t brain, float dt) {
    if (g_ga_enable) {
        const int info = GaLookup(g_ga_tb, brain);
        if (GaLeftAlone(info)) return o_ga_tick(brain, dt);
        if (GaHeld(brain, GetTickCount64())) {   // squad rule HOLD: the countdown stands still and any want is cancelled
            const uint64_t r = o_ga_tick(brain, 0.0f); GaCancelWant(brain); InterlockedIncrement(&g_ga_n_held); return r;
        }
        if (g_ga_lift) {
            __try {
                int32_t* role = (int32_t*)(brain + OFF_ROLE);
                if (*role >= 2) { *role = 1; InterlockedIncrement(&g_ga_n_lift); }
            } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_ga_n_fault); }
        }
        const int fi = GaInfoFile(info);
        int pct = GaPctOfFile(fi);
        if (GaAnyClassPct()) {   // general attack rate: all x (human | yokai) x per-type
            const int hum = fi >= 0 && fi < RX_NFILES ? (kSqFlags[fi] & SQF_HUMAN) != 0 : -1;   // -1 = file unknown: AggressionAll only
            pct = GaEffPct(g_ga_all, hum < 0 ? 100 : hum ? g_ga_hum : g_ga_yok, pct);
        }
        if ((g_ga_pr_on && g_ga_pr_pct) || g_ga_rage_pct) {   // combo pressure / second-wind rage: this enemy only (the character that owns this brain)
            uint64_t chr = 0;
            for (int i = 0; i < GA_TT_N; ++i) { const uint64_t e = (uint64_t)g_ga_tb[i]; if (!e) break; if ((e & 0xFFFFFFFFFFFFull) == brain) { chr = (uint64_t)g_ga_tc[i] & 0xFFFFFFFFFFFFull; break; } }
            if (g_ga_pr_on && g_ga_pr_pct) { const int pp = chr ? g_ga_pr_pct(chr) : 100; if (pp != 100) pct = (int)((int64_t)pct * pp / 100); }
            if (g_ga_rage_pct && chr) { const int rp = g_ga_rage_pct(chr); if (rp != 100) pct = (int)((int64_t)pct * rp / 100); }
        }
        if (pct != 100) { dt = GaScaleDt(dt, pct > GA_PCT_HI * 2 ? GA_PCT_HI * 2 : pct); InterlockedIncrement(&g_ga_n_fast); }
    }
    return o_ga_tick(brain, dt);
}

static int GaClampI(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void GaLoadIni(const char* ini) {
    g_ga_enable = GetPrivateProfileIntA("GroupAI", "Enable", 0, ini) != 0;
    g_ga_max = GaClampI((int)GetPrivateProfileIntA("GroupAI", "MaxMeleeAttackers", 2, ini), 1, 8);
    g_ga_ring = (float)GaClampI((int)GetPrivateProfileIntA("GroupAI", "MeleeRingCm", 700, ini), 100, 100000);
    g_ga_outer = (float)GaClampI((int)GetPrivateProfileIntA("GroupAI", "OuterRingCm", 800, ini), 100, 100000);
    g_ga_stag_ms = GaClampI((int)GetPrivateProfileIntA("GroupAI", "StaggerMs", 400, ini), 0, 5000);
    g_ga_maxwait = GaClampI((int)GetPrivateProfileIntA("GroupAI", "MaxVetoWaitMs", 0, ini), 0, 10000);
    g_ga_lift = GetPrivateProfileIntA("GroupAI", "LiftRoles", 0, ini) != 0;
    g_ga_log = GetPrivateProfileIntA("GroupAI", "Log", 0, ini) != 0;
    g_ga_leave = GetPrivateProfileIntA("GroupAI", "LeaveAlone", 1, ini) != 0;
    g_ga_swarm = GetPrivateProfileIntA("GroupAI", "SwarmerPairs", 0, ini) != 0;
    g_ga_max_hum = GaClampI((int)GetPrivateProfileIntA("GroupAI", "MaxMeleeAttackersHuman", 0, ini), 0, 8);
    g_ga_rangedexempt = GetPrivateProfileIntA("GroupAI", "RangedExemptFromCap", 1, ini) != 0;
    g_ga_grabexempt = GetPrivateProfileIntA("GroupAI", "GrabExemptFromCap", 1, ini) != 0; g_ga_grabcap = (int)GetPrivateProfileIntA("GroupAI", "GrabCap", 1, ini); if (g_ga_grabcap < 0) g_ga_grabcap = 0; if (g_ga_grabcap > 4) g_ga_grabcap = 4;
    g_ga_grab_cm = GaClampI((int)GetPrivateProfileIntA("GroupAI", "GrabExemptRangeCm", 250, ini), 50, 2000);
    RxExclInit();   // the exclusion classes (reactions.h); idempotent, RxLoadIni runs it again
    memset(g_ga_pct, 0, sizeof g_ga_pct); g_ga_nboost = 0;
    char list[1024] = ""; GetPrivateProfileStringA("GroupAI", "Aggression", "", list, sizeof list, ini);
    const int nl = GaParseAggr(list);
    GaSetYasha((int)GetPrivateProfileIntA("GroupAI", "AggressionYasha", 100, ini));   // after the list: the Yasha key wins
    g_ga_all = GaClampPct((int)GetPrivateProfileIntA("GroupAI", "AggressionAll", 100, ini));
    g_ga_hum = GaClampPct((int)GetPrivateProfileIntA("GroupAI", "AggressionHuman", 100, ini));
    g_ga_yok = GaClampPct((int)GetPrivateProfileIntA("GroupAI", "AggressionYokai", 100, ini));
    InterlockedExchange(&g_ga_ready, 1);
    Log("GROUPAI ini: Enable %d, MaxMeleeAttackers %d, MeleeRingCm %d, OuterRingCm %d, StaggerMs %d, LiftRoles %d, Log %d, LeaveAlone %d, SwarmerPairs %d, MaxMeleeAttackersHuman %d, RangedExemptFromCap %d, GrabExemptFromCap %d, GrabExemptRangeCm %d, AggressionYasha %d%%, All/Human/Yokai %d/%d/%d%%, Aggression list %d entries; %d AI files sped up",
        g_ga_enable, g_ga_max, (int)g_ga_ring, (int)g_ga_outer, g_ga_stag_ms, g_ga_lift, g_ga_log, g_ga_leave, g_ga_swarm, g_ga_max_hum, g_ga_rangedexempt, g_ga_grabexempt, g_ga_grab_cm, g_ga_yasha, g_ga_all, g_ga_hum, g_ga_yok, nl, g_ga_nboost);
}

// The veto hook is installed once Enable is on (at start or from the menu); the countdown hook once LiftRoles is on or a type
// is sped up (GaNeedTick).
// Turning a setting off later leaves the hook in place and passes everything to the native code.
static volatile LONG g_ga_tick_hooked = 0;
static int GaNeedTick(void) { return g_ga_lift || g_ga_nboost > 0 || g_ga_hold_on || GaAnyClassPct() || g_ga_pr_on; }
static void GaInstallTick(void) {
    if (g_ga_tick_hooked || !g_ga_ready) return;
    static const uint8_t tickp[15] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xEC,0x20};
    const uint8_t* st = (const uint8_t*)(B + Grva(0x2757A8));  // attack countdown tick
    if (st != (const uint8_t*)B && !memcmp(st, tickp, 15)) {
        HOOK_SET(o_ga_tick, (uintptr_t)st - B, 15, h_ga_tick); InterlockedExchange(&g_ga_tick_hooked, 1);
        Log("GROUPAI: countdown hook installed (2757A8: role lift / per-type aggression)");
    } else { InterlockedExchange(&g_ga_tick_hooked, -1); Log("GROUPAI: 2757A8 prologue mismatch, role lift and per-type aggression unavailable (cap + stagger still on)"); }
}
static void GaInstall(void) {
    if (!g_ga_enable || g_ga_hooked || !g_ga_ready) return;
    static const uint8_t vetop[15] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x6C,0x24,0x10,0x48,0x89,0x74,0x24,0x18};
    const uint8_t* sv = (const uint8_t*)(B + Grva(0xA83D4));   // veto: IsTargetOtherCharacterAttacked body
    // Grva() returns 0 for an address it cannot find on this build: B + 0 = the image base, never a valid site
    if (sv == (const uint8_t*)B || !Grva(0x2081D8) || !Grva(0xA8520) || !Grva(0x8C8C00) || !Grva(0x4893B8) || !Grva(0xA6BB0) || !Grva(0x4745348)) {
        Log("GROUPAI: an address was not found on this game build, group AI stays stock"); InterlockedExchange(&g_ga_hooked, -1); return;
    }
    if (memcmp(sv, vetop, 15)) {
        Log("GROUPAI: A83D4 prologue mismatch (hooked by something else?), group AI stays stock"); InterlockedExchange(&g_ga_hooked, -1); return;
    }
    HOOK_SET(o_ga_veto, (uintptr_t)sv - B, 15, h_ga_veto);
    Log("GROUPAI: veto hook installed (A83D4)");
    InterlockedExchange(&g_ga_hooked, 1);
    if (GaNeedTick()) GaInstallTick();
}

// --- Mod menu (EngineFix "AI Behaviour" tab) -------------------------------------------------------------------------
// what: 0 Enable, 1 MaxMeleeAttackers, 2 MeleeRingCm, 3 OuterRingCm, 4 StaggerMs, 5 LiftRoles, 6 Log, 7 LeaveAlone,
//       8 AggressionYasha (percent, 100 = stock), 9 SwarmerPairs (0/1), 10 MaxMeleeAttackersHuman (0 = off, 1-8)   (settings, append-only)
//       11 AggressionAll, 12 AggressionHuman, 13 AggressionYokai (percent, 100 = stock; general attack rate)
//       20 hook status (1 on, 0 not installed, -1 refused), 21 checks, 22 stock would veto, 23 veto cap, 24 veto stagger,
//       25 allowed that stock would veto, 26 outer ring free, 27 role lifts, 28 left alone (veto calls passed to the game),
//       29 sped-up countdown ticks, 30 typed enemies (last table refresh), 31 AI files sped up,
//       32 countdown hook status (1 on, 0 not installed, -1 refused), 33 held (veto + countdown calls answered by a squad HOLD),
//       34 cap change now (squad rule 17)                                                                 (read-only)
enum { GA_W_ENABLE, GA_W_MAX, GA_W_RING, GA_W_OUTER, GA_W_STAGGER, GA_W_LIFT, GA_W_LOG, GA_W_LEAVE, GA_W_YASHA, GA_W_SWARM, GA_W_MAXH, GA_W_AGGALL, GA_W_AGGHUM, GA_W_AGGYOK, GA_W_N };
static const char* const kGaKey[GA_W_N] = {"Enable", "MaxMeleeAttackers", "MeleeRingCm", "OuterRingCm", "StaggerMs", "LiftRoles", "Log",
                                           "LeaveAlone", "AggressionYasha", "SwarmerPairs", "MaxMeleeAttackersHuman", "AggressionAll", "AggressionHuman", "AggressionYokai"};
static const int kGaLo[GA_W_N] = {0, 1, 100, 100, 0, 0, 0, 0, GA_PCT_LO, 0, 0, GA_PCT_LO, GA_PCT_LO, GA_PCT_LO};
static const int kGaHi[GA_W_N] = {1, 8, 100000, 100000, 5000, 1, 1, 1, GA_PCT_HI, 1, 8, GA_PCT_HI, GA_PCT_HI, GA_PCT_HI};
static int GaGetW(int what) {
    switch (what) {
        case GA_W_ENABLE: return g_ga_enable; case GA_W_MAX: return g_ga_max; case GA_W_RING: return (int)g_ga_ring;
        case GA_W_OUTER: return (int)g_ga_outer; case GA_W_STAGGER: return g_ga_stag_ms; case GA_W_LIFT: return g_ga_lift;
        case GA_W_LOG: return g_ga_log; case GA_W_LEAVE: return g_ga_leave; case GA_W_YASHA: return g_ga_yasha;
        case GA_W_SWARM: return g_ga_swarm; case GA_W_MAXH: return g_ga_max_hum;
        case GA_W_AGGALL: return g_ga_all; case GA_W_AGGHUM: return g_ga_hum; case GA_W_AGGYOK: return g_ga_yok;
        case 20: return (int)g_ga_hooked; case 21: return (int)g_ga_n_check; case 22: return (int)g_ga_n_stock;
        case 23: return (int)g_ga_n_cap; case 24: return (int)g_ga_n_stag; case 25: return (int)g_ga_n_allow;
        case 26: return (int)g_ga_n_outer; case 27: return (int)g_ga_n_lift; case 28: return (int)g_ga_n_pass;
        case 29: return (int)g_ga_n_fast; case 30: return (int)g_ga_tt_n; case 31: return g_ga_nboost; case 32: return (int)g_ga_tick_hooked;
        case 33: return (int)g_ga_n_held; case 34: return (int)g_ga_cap_delta;
    }
    return -1;
}
N3T_API int Nioh3Training_GroupAiGet(int what) { return GaGetW(what); }
// value -1 on a switch (Enable / LiftRoles / Log) flips it. persist 1 writes Nioh3Training.ini [GroupAI]. Returns the new value, -1 = bad what.
N3T_API int Nioh3Training_GroupAiSet(int what, int value, int persist) {
    if (what < 0 || what >= GA_W_N) {
        if (what == 21 && value == 0) {  // 21 / 0: reset the live counters
            g_ga_n_check = g_ga_n_stock = g_ga_n_cap = g_ga_n_stag = g_ga_n_allow = g_ga_n_outer = g_ga_n_lift = 0;
            g_ga_n_pass = g_ga_n_fast = g_ga_n_held = 0; return 0;
        }
        return -1;
    }
    const int flip = what == GA_W_ENABLE || what == GA_W_LIFT || what == GA_W_LOG || what == GA_W_LEAVE || what == GA_W_SWARM;
    if (value == -1 && flip) value = !GaGetW(what);
    value = GaClampI(value, kGaLo[what], kGaHi[what]);
    switch (what) {
        case GA_W_ENABLE: g_ga_enable = value; if (value) GaInstall(); break;
        case GA_W_MAX: g_ga_max = value; break;
        case GA_W_RING: g_ga_ring = (float)value; break;
        case GA_W_OUTER: g_ga_outer = (float)value; break;
        case GA_W_STAGGER: g_ga_stag_ms = value; break;
        case GA_W_LIFT: g_ga_lift = value; if (value && g_ga_enable) GaInstallTick(); break;
        case GA_W_LOG: g_ga_log = value; break;
        case GA_W_LEAVE: g_ga_leave = value; break;
        case GA_W_SWARM: g_ga_swarm = value; break;
        case GA_W_MAXH: g_ga_max_hum = value; break;
        case GA_W_AGGALL: g_ga_all = value; if (g_ga_enable && GaNeedTick()) GaInstallTick(); break;
        case GA_W_AGGHUM: g_ga_hum = value; if (g_ga_enable && GaNeedTick()) GaInstallTick(); break;
        case GA_W_AGGYOK: g_ga_yok = value; if (g_ga_enable && GaNeedTick()) GaInstallTick(); break;
        case GA_W_YASHA: GaSetYasha(value); value = g_ga_yasha; if (g_ga_enable && GaNeedTick()) GaInstallTick(); break;
    }
    if (persist) {
        char ini[MAX_PATH], v[16];
        snprintf(ini, sizeof ini, "%s\\Nioh3Training.ini", g_dir); snprintf(v, sizeof v, "%d", value);
        if (!WritePrivateProfileStringA("GroupAI", kGaKey[what], v, ini)) Log("GROUPAI menu: saving %s FAILED (error %lu)", kGaKey[what], GetLastError());
    }
    Log("GROUPAI menu: %s = %d%s", kGaKey[what], value, persist ? " (saved)" : "");
    return value;
}

#ifndef RX_PURE_ONLY
// ---- type table fill: game thread, from the Training pump (training.c h_pump) ---------------------------------------------
// Every 200 ms while GroupAI is on and something needs types: live enemies within GA_TT_CM of the player -> move file (from
// one live row, cached per character by reactions.h), exclusion class, boss bar now. Written in place, front to back, one
// packed qword per entry; slots past the new count are cleared. An enemy that turns up between refreshes is "unknown" =
// a regular enemy until the next refresh.
enum { GA_TT_CM = 5000, GA_TT_MS = 200 };
static DWORD g_ga_tt_last;
static void GaTypeTick(void) {
    if (!g_ga_enable || !g_ga_ready || !g_rx_ready || !(g_ga_leave || g_ga_nboost || GaAnyClassPct())) return;
    const DWORD now = GetTickCount();
    if (now - g_ga_tt_last < GA_TT_MS) return;
    g_ga_tt_last = now;
    const uint64_t pl = PlayerChar(); if (!pl) return;
    uint64_t bar[8]; int nbar = 0;
    __try { nbar = KbCollect(bar, 8, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { nbar = 0; }
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    int k = 0;
    for (int i = 0; i < n && k < GA_TT_N; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, pl)) continue;
        const int d = RxDist(c, pl); if (d < 0 || d > GA_TT_CM) continue;
        const uint64_t brain = RxBrain(c); if (!brain) continue;
        int hasBar = 0; for (int j = 0; j < nbar; ++j) if (bar[j] == c) hasBar = 1;
        const int f = RxFileOf(c, RxRow(RxCtrl(c)), now);
        const uint16_t info = GaInfo(f, GaClassFor(RxExcl(f), hasBar), hasBar);
        const int64_t eb = GaPack(brain, info), ec = GaPack(c, info);
        if (!eb || !ec) continue;
        InterlockedExchange64(&g_ga_tb[k], eb); InterlockedExchange64(&g_ga_tc[k], ec); ++k;
    }
    for (int i = k; i < GA_TT_N && (g_ga_tb[i] || g_ga_tc[i]); ++i) { InterlockedExchange64(&g_ga_tb[i], 0); InterlockedExchange64(&g_ga_tc[i], 0); }
    InterlockedExchange(&g_ga_tt_n, k);
}
#endif  // RX_PURE_ONLY

// rush_speed.h - Boss Rush speed events, the pure timer Training runs (no game access; tests/rush_speed_test.c and
// Nioh3BossRematch/tests/boss_rush_test.cpp). Model and limits: shared/rush_abi.h. Game glue: rush_speed_game.h.
#ifndef N3_RUSH_SPEED_H
#define N3_RUSH_SPEED_H
#include <stdint.h>
#include "../shared/rush_abi.h"

typedef struct N3RushState {
    int kind, pct, last;                            // last = the previous event's kind (never twice in a row)
    uint64_t next, until, tempoAt, odCoolUntil;     // next check, event end, tempo fast part start, overdrive cooldown end
    uint32_t rng;
    int inited;
} N3RushState;

// True when the config changes nothing about speed (the hook is then not needed).
static inline int N3RushSpeedStock(const N3RushCfg* c) {
    return c->basePct == 100 && (c->chancePct == 0 && (c->enrageHpPct == 0 || c->enrageAddPct == 0));
}
static inline uint32_t N3RushRand(N3RushState* s) {  // xorshift32
    uint32_t x = s->rng ? s->rng : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return s->rng = x;
}
static inline int N3RushRange(N3RushState* s, int lo, int hi) { return hi <= lo ? lo : lo + (int)(N3RushRand(s) % (uint32_t)(hi - lo + 1)); }
static inline void N3RushReset(N3RushState* s, uint32_t seed) {
    s->kind = N3R_NONE; s->last = N3R_NONE; s->pct = 100; s->next = s->until = s->tempoAt = s->odCoolUntil = 0; s->rng = seed ? seed : 0x9E3779B9u; s->inited = 0;
}
// Chance of the next check (enrage included). hpPct < 0 = boss HP unknown (no enrage).
static inline int N3RushChance(const N3RushCfg* c, int hpPct) {
    int ch = c->chancePct;
    if (c->enrageHpPct > 0 && c->enrageAddPct > 0 && hpPct >= 0 && hpPct < c->enrageHpPct) ch += c->enrageAddPct;
    return N3RushClampI(ch, 0, 100);
}
// Event kind for a roll r in [0, total weight); overdrive skipped while it cools down. N3R_NONE when every weight is 0.
static inline int N3RushPick(const N3RushCfg* c, uint32_t r, int odReady) {
    const int w[4] = {c->fastW, c->slowW, odReady ? c->odW : 0, c->tempoW};
    int total = 0;
    for (int i = 0; i < 4; ++i) total += w[i];
    if (total <= 0) return N3R_NONE;
    int x = (int)(r % (uint32_t)total);
    for (int i = 0; i < 4; ++i) { if (x < w[i]) return i + 1; x -= w[i]; }
    return N3R_NONE;
}
// 2.0.16-test10 rhythm (user 01:39 'random rhythm ... not full randomness'): no per-check dice. A normal-speed window, then an event,
// then a normal window, ... Each normal window is the tier's beat (the mean wait the old per-check roll had: the mean check gap x
// 100 / chance, enrage included) with +-N3RUSH_BEAT_JITTER %, so events never come back to back (>= 70 % of the beat at normal speed)
// and never go missing for long (<= 130 %). The kind is picked by weight but never the same as the previous event.
// 2.0.16-test11 (user 02:04 'it doesn't feel like rhythm'): test10 Nightmare Yoritomo (491 s, log 01:55-02:03): 67 events, 8.2 a minute,
// 22 colour changes a minute; tempo shifts 1.25 s (23 of 67), faster 1.6-3.0 s (median 2.25), normal windows 2.4-5.9 s (median 4.1,
// inside the beat; the beat never restarts on attacks: no attack input here). Now held events of 3-5 s (Boss Rematch BuildRushCfg) and a
// longer beat (3500 ms x 100 / chance) so the time above / below the base speed stays the same (sim: Nightmare 36.6 % / 7.6 % -> 36.6 % / 9.0 %).
#define N3RUSH_BEAT_JITTER 30
#define N3RUSH_PHASE_MIN_MS 6000   /* test11 (user 02:11 'were fast for a bit / were slower for a bit'): held phases 6 .. 12 s */
#define N3RUSH_PHASE_MAX_MS 12000
#ifndef N3RUSH_BEAT_BASE_MS
#define N3RUSH_BEAT_BASE_MS 3000  /* beat at chance 100 % (test10: 2500 = the old mean check gap; test11: 3000, clamped to a 6-12 s phase) */
#endif
static inline int N3RushBeatMs(const N3RushCfg* c, int hpPct) {
    const int ch = N3RushChance(c, hpPct);
    if (ch <= 0) return 0;
    const int b = N3RUSH_BEAT_BASE_MS * 100 / ch;
    return b < N3RUSH_CHECK_MIN_MS ? N3RUSH_CHECK_MIN_MS : b;
}
static inline uint64_t N3RushNormalMs(const N3RushCfg* c, N3RushState* s, int hpPct) {
    const int b = N3RushBeatMs(c, hpPct);
    if (!b) return (uint64_t)N3RUSH_CHECK_MAX_MS;  // chance 0: look again later, no event
    int lo = b * (100 - N3RUSH_BEAT_JITTER) / 100, hi = b * (100 + N3RUSH_BEAT_JITTER) / 100;
    if (lo < N3RUSH_PHASE_MIN_MS) lo = N3RUSH_PHASE_MIN_MS;  // test11 phases: a normal stretch is a held phase too (6 .. 12 s)
    if (hi > N3RUSH_PHASE_MAX_MS) hi = N3RUSH_PHASE_MAX_MS;
    if (hi < lo) hi = lo;
    return (uint64_t)N3RushRange(s, lo, hi);
}
// N3RushPick without the previous kind (unless it is the only one with a weight)
static inline int N3RushPickNot(const N3RushCfg* c, uint32_t r, int odReady, int last) {
    N3RushCfg x = *c;
    if (last == N3R_FAST) x.fastW = 0; else if (last == N3R_SLOW) x.slowW = 0; else if (last == N3R_OD) x.odW = 0; else if (last == N3R_TEMPO) x.tempoW = 0;
    const int k = N3RushPick(&x, r, odReady);
    return k != N3R_NONE ? k : N3RushPick(c, r, odReady);
}
// Speed of an event (relative to normal speed), then scaled by basePct and clamped.
static inline int N3RushScaled(const N3RushCfg* c, int evPct) { return N3RushClampSpeed((int)((long long)c->basePct * evPct / 100)); }
// One step (game thread, ~20 Hz). Returns the boss speed % to apply now. c must be sanitized; hpPct = lowest live rush boss HP % or -1.
static inline int N3RushStep(const N3RushCfg* c, N3RushState* s, uint64_t now, int hpPct) {
    if (!s->inited) { s->inited = 1; s->kind = N3R_NONE; s->last = N3R_NONE; s->next = now + N3RushNormalMs(c, s, hpPct); }
    if (s->kind != N3R_NONE && now >= s->until) {  // the event is over: a normal-speed window of one jittered beat
        if (s->kind == N3R_OD) s->odCoolUntil = now + (uint64_t)c->odCoolMs;
        s->last = s->kind; s->kind = N3R_NONE;
        s->next = now + N3RushNormalMs(c, s, hpPct);
    }
    if (s->kind == N3R_NONE && now >= s->next) {
        const int k = N3RushChance(c, hpPct) > 0 ? N3RushPickNot(c, N3RushRand(s), now >= s->odCoolUntil, s->last) : N3R_NONE;
        int ms = 0;
        if (k == N3R_FAST) ms = N3RushRange(s, c->fastMinMs, c->fastMaxMs);
        else if (k == N3R_SLOW) ms = N3RushRange(s, c->slowMinMs, c->slowMaxMs);
        else if (k == N3R_OD) ms = N3RushRange(s, c->odMinMs, c->odMaxMs);
        else if (k == N3R_TEMPO) { ms = c->tempoSlowMs + c->tempoFastMs; s->tempoAt = now + (uint64_t)c->tempoSlowMs; }
        if (k != N3R_NONE) { s->kind = k; s->until = now + (uint64_t)ms; }
        else s->next = now + N3RushNormalMs(c, s, hpPct);
    }
    int ev = 100;
    if (s->kind == N3R_FAST) ev = c->fastPct;
    else if (s->kind == N3R_SLOW) ev = c->slowPct;
    else if (s->kind == N3R_OD) ev = c->odPct;
    else if (s->kind == N3R_TEMPO) ev = now < s->tempoAt ? c->tempoSlowPct : c->tempoFastPct;
    return s->pct = N3RushScaled(c, ev);
}
// The event clock: real time that stands still while the game is paused (the mod menu's pause, the F9 freeze, the game's own pause),
// so no event starts, ends or runs down while nothing moves. A long gap (a hitch) counts as at most 1 s.
typedef struct N3RushClock { uint64_t real, virt; } N3RushClock;
static inline uint64_t N3RushClockStep(N3RushClock* k, uint64_t now, int paused) {
    const uint64_t dt = k->real && now > k->real ? now - k->real : 0;
    k->real = now;
    if (!paused) k->virt += dt > 1000 ? 1000 : dt;
    return k->virt;
}
// Damage scales (Training's HP damage hook). Player -> rush boss: x 100 / hpPct (health), rush boss -> player: x dmgPct / 100.
// 2.0.16-test8 no stacking: a hit the rush covers (player -> rush boss, rush boss -> player) takes the rush's % alone; the Practice
// 'Damage I deal' / 'Damage boss deals' % (incoming pct, live whenever a Training boss is alive: g_pst_live) is not multiplied on top.
static inline int N3RushHitPct(int pct, int rushPair, int rushPct) { return rushPair ? rushPct : pct; }
static inline int N3RushDmgToBossPct(const N3RushCfg* c) { return (int)(10000 / (c->hpPct > 0 ? c->hpPct : 100)); }
// 2.0.16-test11 boss health as REAL max HP (user 02:09 'only very lightly go up ... from base game'). A boss spawned in an arena gets that
// arena's level: Yamagata had 13515 max HP in his own mission (R1CBC, 19:52:09 / 21:15:10, journey 1) but 39165 in Ibaraki Doji's arena
// REA75 (22:08:43 and every rush since): x2.90. The rush sets each boss's max HP to its base-game value (homeMax: learned in its own
// mission, 0 = not known yet -> the spawned value) x hpPct. The player's hits are never scaled (user 02:24: player damage 100 % on every
// tier, no hit multiplier at all): if the game undoes the max-HP write, the boss keeps the game's HP and the log says so.
static inline uint64_t N3RushHpTarget(uint64_t spawnMax, uint64_t homeMax, int hpPct) {
    const uint64_t base = homeMax ? homeMax : spawnMax;
    const uint64_t t = base * (uint64_t)(hpPct > 0 ? hpPct : 100) / 100;
    return t ? t : 1;
}
// test12 (user 02:43 'let them change mid fight'): health % changed during a fight rescales the live boss's max HP and keeps its HP
// fraction (60 % of the old max -> 60 % of the new max). A living boss stays at >= 1 HP; never above the new max.
static inline uint64_t N3RushHpRescale(uint64_t cur, uint64_t oldMax, uint64_t newMax) {
    if (!newMax) return cur;
    if (!oldMax || cur >= oldMax) return newMax;
    if (!cur) return 0;
    const uint64_t v = (cur * newMax + oldMax / 2) / oldMax;
    return v < 1 ? 1 : v > newMax ? newMax : v;
}
// test13 arena level compensation (user 3:14 AM: the HP fix, never a cut to the player): the game puts the spawned max HP back at the first
// hit (test11 02:38:41.590 -> 02:38:43.619), so the boss takes proportionally more damage instead: its effective HP = base-game max x
// hpPct. pct = spawnMax / (homeMax x hpPct) in %, rounded; 100 when the base-game HP is not known; never below 100 (no player cut), at
// most 1000. Yamagata 39165 in REA75 vs 13515 at home: 290 % at health 100 %, 273 % at 106 %.
static inline int N3RushArenaCompPct(uint64_t spawnMax, uint64_t homeMax, int hpPct) {
    if (!homeMax || !spawnMax) return 100;
    const uint64_t want = N3RushHpTarget(spawnMax, homeMax, hpPct);
    const uint64_t c = (spawnMax * 100 + want / 2) / want;
    return c < 100 ? 100 : c > 1000 ? 1000 : (int)c;
}
// test14 (test13's log said Yoritomo 45692 -> 517120 HP at level 77 -> 91, 03:21:58.864; that was a log format bug, the game had 51712:
// rush_reallevel_calc.h, which is now the real fix; this prediction is its sanity check and the fallback compensation). The base-game HP
// is predicted from the game's level curve (LevelCurve 0x31428C, the HP formula's only level-dependent term): base = spawned max x
// curve(own mission level) / curve(this arena's level). 0 = no prediction: a curve value missing, or the base outside 0.1x .. 1.0x of the
// spawned max (it may only lower the effective HP, at most 10x).
static inline uint64_t N3RushBaseFromCurve(uint64_t spawnMax, uint64_t curveHome, uint64_t curveArena) {
    if (!spawnMax || !curveHome || !curveArena || curveHome > curveArena) return 0;
    const uint64_t b = (uint64_t)((double)spawnMax * (double)curveHome / (double)curveArena + 0.5);
    return b * 10 < spawnMax || b > spawnMax ? 0 : b;
}
// the curve prediction against a base-game HP learned in the boss's own mission: within 10 % = the mapping holds
static inline int N3RushCurveMatches(uint64_t predicted, uint64_t learned) {
    if (!predicted || !learned) return 0;
    const uint64_t d = predicted > learned ? predicted - learned : learned - predicted;
    return d * 10 <= learned;
}
// home max HP seen in the boss's own mission: learn only a fresh boss (full HP) outside a rush, in its own world
static inline int N3RushHomeLearnOk(int rushSession, int bossWorld, int curWorld, uint64_t cur, uint64_t max) {
    return !rushSession && bossWorld && bossWorld == curWorld && max && cur == max;
}
#endif

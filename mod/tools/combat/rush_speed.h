// rush_speed.h - Boss Rush speed events, the pure timer Training runs (no game access; tests/rush_speed_test.c and
// tests/rush_step_seam.c for Boss Rush's rush_phases_test.cpp). Model and limits: shared/rush_abi.h. Game glue: rush_speed_game.h.
#ifndef N3_RUSH_SPEED_H
#define N3_RUSH_SPEED_H
#include <stdint.h>
#include "../../shared/rush_abi.h"

typedef struct N3RushState {
    int kind, pct, last;                            // last = the previous event's kind (never twice in a row)
    uint64_t next, until, tempoAt, odCoolUntil;     // next check, event end, tempo fast part start, overdrive cooldown end
    uint32_t rng;
    int inited;
    int bag[5];                                     // rhythm2: events left in this round's bag, by kind (N3R_FAST .. N3R_TEMPO)
    uint64_t start;                                 // ramp: the event's start
    int rampMs, target;                             // ramp: in / out length (inside the phase), the event's held speed %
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
    for (int i = 0; i < 5; ++i) s->bag[i] = 0;
    s->start = 0; s->rampMs = 0; s->target = 100;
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
// 2.0.16-test10 rhythm (random, but not fully random): no per-check dice. A normal-speed window, then an event,
// then a normal window, ... Each normal window is the tier's beat (the mean wait the old per-check roll had: the mean check gap x
// 100 / chance, enrage included) with +-N3RUSH_BEAT_JITTER %, so events never come back to back (>= 70 % of the beat at normal speed)
// and never go missing for long (<= 130 %). The kind is picked by weight but never the same as the previous event.
// 2.0.16-test11 (test10 did not feel like a rhythm): test10 Nightmare Yoritomo (491 s): 67 events, 8.2 a minute,
// 22 colour changes a minute; tempo shifts 1.25 s (23 of 67), faster 1.6-3.0 s (median 2.25), normal windows 2.4-5.9 s (median 4.1,
// inside the beat; the beat never restarts on attacks: no attack input here). Now held events of 3-5 s (Boss Rematch BuildRushCfg) and a
// longer beat (3500 ms x 100 / chance) so the time above / below the base speed stays the same (sim: Nightmare 36.6 % / 7.6 % -> 36.6 % / 9.0 %).
// rhythm2 (faster phases came too often; from a Nightmare log):
// normal windows sat at 6.0-7.1 s (the beat 3000 x 100 / 55 = 5.45 s +-30 % was cut at the 6 s floor; flat 6.0 s under enrage) and
// faster took every other slot (weight 62 / 85 with no repeats). Now: beat 3300 x 100 / chance +-40 %, normal 4.5 .. 10 s, and 1 in 6
// normal windows is an 11 .. 13 s breather; the kind comes from a 7-event bag (N3RushBagFill) drawn without back-to-back repeats.
#define N3RUSH_BEAT_JITTER 40
#define N3RUSH_PHASE_MIN_MS 6000   /* test11 (fast for a while, then slower for a while): held phases 6 .. 12 s */
#define N3RUSH_PHASE_MAX_MS 12000
#define N3RUSH_NORMAL_MIN_MS 4500  /* rhythm2: a normal window 4.5 .. 10 s */
#define N3RUSH_NORMAL_MAX_MS 10000
#define N3RUSH_BREATHER_ONE_IN 6   /* rhythm2: 1 normal window in 6 is a breather of 11 .. 13 s */
#define N3RUSH_BREATHER_MIN_MS 11000
#define N3RUSH_BREATHER_MAX_MS 13000
#define N3RUSH_BAG 7               /* rhythm2: events per bag; no kind more than N3RUSH_BAG / 2 (3), every weighted kind at least once */
#ifndef N3RUSH_BEAT_BASE_MS
#define N3RUSH_BEAT_BASE_MS 3300  /* beat at chance 100 % (test10: 2500; test11: 3000; rhythm2: 3300, normal 4.5-10 s) */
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
    if (N3RushRand(s) % N3RUSH_BREATHER_ONE_IN == 0) return (uint64_t)N3RushRange(s, N3RUSH_BREATHER_MIN_MS, N3RUSH_BREATHER_MAX_MS);
    int lo = b * (100 - N3RUSH_BEAT_JITTER) / 100, hi = b * (100 + N3RUSH_BEAT_JITTER) / 100;
    if (lo < N3RUSH_NORMAL_MIN_MS) lo = N3RUSH_NORMAL_MIN_MS;
    if (hi > N3RUSH_NORMAL_MAX_MS) hi = N3RUSH_NORMAL_MAX_MS;
    if (lo > hi - 1500) lo = hi - 1500 < N3RUSH_NORMAL_MIN_MS ? N3RUSH_NORMAL_MIN_MS : hi - 1500;  // always some spread
    if (hi < lo) hi = lo;
    return (uint64_t)N3RushRange(s, lo, hi);
}
// rhythm2 bag: N3RUSH_BAG events split by weight (largest remainder), every kind with a weight at least once, none above N3RUSH_BAG / 2
// (so a draw without back-to-back repeats always fits). A capped kind's surplus goes to the others by their weights: Nightmare 62 / 12 / 11 -> fast 3, slow 2, overdrive 2; Demon 62 / 18 / 9 -> 3 / 3 / 1.
static inline void N3RushBagCounts(const N3RushCfg* c, int out[5]) {
    const int w[5] = {0, c->fastW, c->slowW, c->odW, c->tempoW};
    int n = 0;
    const int cap = N3RUSH_BAG / 2;
    for (int k = 0; k <= 4; ++k) { out[k] = 0; if (k && w[k] > 0) ++n; }
    if (!n) return;
    if (n == 1) { for (int k = 1; k <= 4; ++k) if (w[k] > 0) out[k] = 1; return; }
    int left = N3RUSH_BAG;
    for (int k = 1; k <= 4; ++k) if (w[k] > 0) { out[k] = 1; --left; }
    while (left > 0) {  // one at a time to the kind furthest below its share; a capped kind's surplus is split among the rest by weight
        int eligW = 0, eligSlots = N3RUSH_BAG;
        for (int k = 1; k <= 4; ++k) if (w[k] > 0) { if (out[k] < cap) eligW += w[k]; else eligSlots -= out[k]; }
        int best = 0; double bestGap = -1e18;
        for (int k = 1; k <= 4; ++k) {
            if (w[k] <= 0 || out[k] >= cap) continue;
            const double gap = (double)eligSlots * w[k] / eligW - out[k];
            if (gap > bestGap) { bestGap = gap; best = k; }
        }
        if (!best) break;
        ++out[best]; --left;
    }
}
// draw one kind from the bag: never the previous kind, overdrive not while it cools down; an empty (or only-blocked) bag refills
static inline int N3RushBagDraw(const N3RushCfg* c, N3RushState* s, int odReady, int last) {
    for (int pass = 0; pass < 2; ++pass) {
        int total = 0, ok[5] = {0, 0, 0, 0, 0};
        for (int k = 1; k <= 4; ++k) { ok[k] = s->bag[k] > 0 && k != last && (k != N3R_OD || odReady); total += ok[k] ? s->bag[k] : 0; }
        if (total > 0) {
            int x = (int)(N3RushRand(s) % (uint32_t)total);
            for (int k = 1; k <= 4; ++k) { if (!ok[k]) continue; if (x < s->bag[k]) { --s->bag[k]; return k; } x -= s->bag[k]; }
        }
        int add[5]; N3RushBagCounts(c, add);  // refill: the new round's events join what is left
        for (int k = 1; k <= 4; ++k) s->bag[k] += add[k];
    }
    return N3R_NONE;
}
// N3RushPick without the previous kind (unless it is the only one with a weight)
static inline int N3RushPickNot(const N3RushCfg* c, uint32_t r, int odReady, int last) {
    N3RushCfg x = *c;
    if (last == N3R_FAST) x.fastW = 0; else if (last == N3R_SLOW) x.slowW = 0; else if (last == N3R_OD) x.odW = 0; else if (last == N3R_TEMPO) x.tempoW = 0;
    const int k = N3RushPick(&x, r, odReady);
    return k != N3R_NONE ? k : N3RushPick(c, r, odReady);
}
// ramp (speed changes must not snap): every faster / slower / overdrive phase eases in from normal speed and back out to
// it INSIDE its own length (the phase durations stay): 600 .. 1000 ms each way, overdrive 400 ms (still sudden), at most half the phase.
// Ease-in-out = smoothstep (3x^2 - 2x^3): monotonic, ends exactly on the target, never past it. The tempo shift keeps its instant flip.
#define N3RUSH_RAMP_MIN_MS 600
#define N3RUSH_RAMP_MAX_MS 1000
#define N3RUSH_RAMP_OD_MS 400
// smoothstep from a to b at x / len (x clamped to 0 .. len); integer, rounded; always between a and b
static inline int N3RushEase(int a, int b, int64_t x, int64_t len) {
    if (len <= 0 || x >= len) return b;
    if (x <= 0) return a;
    const int64_t P = 1000000;                       // fixed point
    const int64_t u = x * P / len;                   // 0 .. P
    const int64_t e = u * u / P * (3 * P - 2 * u) / P;  // smoothstep, 0 .. P
    const int64_t v = (int64_t)a * P + (int64_t)(b - a) * e;
    const int r = (int)((v >= 0 ? v + P / 2 : v - P / 2) / P);
    const int lo = a < b ? a : b, hi = a < b ? b : a;
    return r < lo ? lo : r > hi ? hi : r;
}
// the ramp length for an event of ms: overdrive 400, else 600 .. 1000 (rand), at most ms / 2
static inline int N3RushRampLen(int kind, int ms, uint32_t r) {
    int len = kind == N3R_OD ? N3RUSH_RAMP_OD_MS : N3RUSH_RAMP_MIN_MS + (int)(r % (uint32_t)(N3RUSH_RAMP_MAX_MS - N3RUSH_RAMP_MIN_MS + 1));
    if (kind == N3R_TEMPO || ms <= 0) return 0;
    return len > ms / 2 ? ms / 2 : len;
}
// speed at time now inside an event [start, until) that holds target, from / back to normal (all already scaled and clamped)
static inline int N3RushRampPct(int normal, int target, uint64_t start, uint64_t until, int rampMs, uint64_t now) {
    if (rampMs <= 0 || now >= until || now < start) return now >= until ? normal : target;
    if (now < start + (uint64_t)rampMs) return N3RushEase(normal, target, (int64_t)(now - start), rampMs);
    if (now + (uint64_t)rampMs > until) return N3RushEase(normal, target, (int64_t)(until - now), rampMs);
    return target;
}
// the kind the Ki bar / HUD show: the event from the start of its ramp in, normal from the start of its ramp out
static inline int N3RushShownKind(const N3RushState* s, uint64_t now) {
    if (s->kind == N3R_NONE || s->rampMs <= 0) return s->kind;
    return now + (uint64_t)s->rampMs > s->until ? N3R_NONE : s->kind;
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
        int k = N3RushChance(c, hpPct) > 0 ? N3RushBagDraw(c, s, now >= s->odCoolUntil, s->last) : N3R_NONE;
        if (k == N3R_NONE && N3RushChance(c, hpPct) > 0) k = N3RushPickNot(c, N3RushRand(s), now >= s->odCoolUntil, s->last);  // one kind only
        int ms = 0;
        if (k == N3R_FAST) ms = N3RushRange(s, c->fastMinMs, c->fastMaxMs);
        else if (k == N3R_SLOW) ms = N3RushRange(s, c->slowMinMs, c->slowMaxMs);
        else if (k == N3R_OD) ms = N3RushRange(s, c->odMinMs, c->odMaxMs);
        else if (k == N3R_TEMPO) { ms = c->tempoSlowMs + c->tempoFastMs; s->tempoAt = now + (uint64_t)c->tempoSlowMs; }
        if (k != N3R_NONE) { s->kind = k; s->until = now + (uint64_t)ms; s->start = now; s->rampMs = N3RushRampLen(k, ms, N3RushRand(s)); }
        else s->next = now + N3RushNormalMs(c, s, hpPct);
    }
    int ev = 100;
    if (s->kind == N3R_FAST) ev = c->fastPct;
    else if (s->kind == N3R_SLOW) ev = c->slowPct;
    else if (s->kind == N3R_OD) ev = c->odPct;
    else if (s->kind == N3R_TEMPO) ev = now < s->tempoAt ? c->tempoSlowPct : c->tempoFastPct;
    s->target = N3RushScaled(c, ev);
    if (s->kind == N3R_NONE || s->kind == N3R_TEMPO) return s->pct = s->target;
    return s->pct = N3RushRampPct(N3RushScaled(c, 100), s->target, s->start, s->until, s->rampMs, now);
}
// The boss's Ki (N3RushCfg.kiPct): what it got back by itself since the last look, once more by the % above 100. last / cur / max as the
// game has them, ceil = the most it may have now. Returns the Ki to write, -1 = nothing to do. A big jump (a refill, a new boss) is not regen.
// Only so much of it: with the hits divided by 250 % as well, his Ki coming back 2.5 times as fast would make it more than three times as tough as at 150 % (27 December: at 150 % he got back about 0.54 % of it in a second,
// 66 breaks in 56 minutes), so above 150 % only the hits count less.
#define N3RUSH_KI_GIVE_MAX 150
static inline float N3RushKiGive(float last, float cur, float max, float ceil, int pct) {
    if (pct <= 100 || !(cur > 0.0f) || !(max > 0.0f) || max > 100000.0f || !(cur > last) || cur - last > max * 0.05f) return -1.0f;
    if (pct > N3RUSH_KI_GIVE_MAX) pct = N3RUSH_KI_GIVE_MAX;
    float v = cur + (cur - last) * (float)(pct - 100) / 100.0f;
    if (v > ceil) v = ceil;
    return v > cur ? v : -1.0f;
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
// 2.0.16-test11 boss health as REAL max HP (only a little above the base game). A boss spawned in an arena gets that
// arena's level: Yamagata had 13515 max HP in his own mission (R1CBC, 19:52:09 / 21:15:10, journey 1) but 39165 in Ibaraki Doji's arena
// REA75 (22:08:43 and every rush since): x2.90. The rush sets each boss's max HP to its base-game value (homeMax: learned in its own
// mission, 0 = not known yet -> the spawned value) x hpPct. The player's hits are never scaled (player damage 100 % on every
// tier, no hit multiplier at all): if the game undoes the max-HP write, the boss keeps the game's HP and the log says so.
static inline uint64_t N3RushHpTarget(uint64_t spawnMax, uint64_t homeMax, int hpPct) {
    const uint64_t base = homeMax ? homeMax : spawnMax;
    const uint64_t t = base * (uint64_t)(hpPct > 0 ? hpPct : 100) / 100;
    return t ? t : 1;
}
// test12 (may change during a fight): health % changed during a fight rescales the live boss's max HP and keeps its HP
// fraction (60 % of the old max -> 60 % of the new max). A living boss stays at >= 1 HP; never above the new max.
static inline uint64_t N3RushHpRescale(uint64_t cur, uint64_t oldMax, uint64_t newMax) {
    if (!newMax) return cur;
    if (!oldMax || cur >= oldMax) return newMax;
    if (!cur) return 0;
    const uint64_t v = (cur * newMax + oldMax / 2) / oldMax;
    return v < 1 ? 1 : v > newMax ? newMax : v;
}
// test13 arena level compensation (the HP fix, never a cut to the player): the game puts the spawned max HP back at the first
// hit (test11 02:38:41.590 -> 02:38:43.619), so the boss takes proportionally more damage instead: its effective HP = base-game max x
// hpPct. pct = spawnMax / (homeMax x hpPct) in %, rounded; with the base-game HP not known the spawned HP is the base. Below
// 100, a cut of the player's hits, only when hpPct itself is over 100: a player set that in Custom, every named difficulty is at 100 or under. At most 1000. Yamagata 39165 in REA75 vs 13515 at home: 290 % at health 100 %, 273 % at 106 %.
static inline int N3RushArenaCompPct(uint64_t spawnMax, uint64_t homeMax, int hpPct) {
    const int own = hpPct > 0 ? (10000 + hpPct / 2) / hpPct : 100, least = hpPct > 100 ? own : 100;
    if (!spawnMax) return 100;
    if (!homeMax) return own;
    const uint64_t want = N3RushHpTarget(spawnMax, homeMax, hpPct);
    const uint64_t c = (spawnMax * 100 + want / 2) / want;
    return c < (uint64_t)least ? least : c > 1000 ? 1000 : (int)c;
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

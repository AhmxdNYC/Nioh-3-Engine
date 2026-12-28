// user #14320 / #14323 / #14324: per-boss HP and Ki controls in Training (one page per boss: Boss A, Boss B, ...).
// Pure decisions, no game access (tests/boss_vitals_test.c). Game glue (actor lookup, native writes, exports): boss_vitals_game.h.
// Per slot (session only, every game start = defaults OFF / 100 %):
//   infHp  'Boss infinite health': HP never stays below the HP level (hpPct of max; 100 % = always full).
//                                  #127382: refilled only after BossRefillDelayMs without a drop (BvRefillDue below); never dies meanwhile.
//   infKi  'Boss infinite Ki'    : Ki never stays below the Ki level (kiPct of max). OPTIONAL (default OFF) so Ki breaks still happen;
//                                  even when ON a boss that is already Ki broken is left alone until the break is over.
//   hpPct  'Set boss HP %'       : one-shot set to that % of max (also the infinite-health level). 1..100 (0 would kill).
//   kiPct  'Set boss Ki %'       : one-shot set to that % of max (also the infinite-Ki level). 0..100; 0 % = Ki 0.5, one hit
//                                  from a break (a plain Ki 0 write is the 'bare' break KiBreakBareFix cancels back to 0.5).
//   'Refill boss'                : both levels back to 100 % and both set at once.
#pragma once
#define BV_SLOTS 26  // user #14309: boss letters A..Z the API accepts (Training N3T_SLOTS; the menu shows the live ones)
enum { BV_INF_HP = 0, BV_INF_KI = 1, BV_HP_PCT = 2, BV_KI_PCT = 3, BV_REFILL = 4 };
enum { BV_REQ_HP = 1, BV_REQ_KI = 2, BV_REQ_HP1 = 4 };  // HP1: human 2026-12-17 hotkey 'boss to 1 HP'
typedef struct { int infHp, infKi, hpPct, kiPct; } BvCfg;
static inline void BvDefaults(BvCfg* c) { c->infHp = 0; c->infKi = 0; c->hpPct = 100; c->kiPct = 100; }
// human #122116 / 2026-12-23: a boss Training puts there is a dummy (starts idle, infinite health): in a Practice session and when added without one.
// Not in a Boss Match or Boss Rush: a session that is not Practice, or a match that runs as its own mission (session.match_held).
static inline int BvDummy(int active, int practice, int match) { return active ? practice : !match; }
// This replaces the 2026-11-29 rule "no session = its own health" (then: "spawned bosses heal or get revived"); the choice is one row on its page and is
// kept ([Summon] BossInfiniteHealth). Infinite Ki stays with Practice sessions: without one a boss keeps its own Ki.
static inline int BvClampPct(int v, int lo) { return v < lo ? lo : v > 100 ? 100 : v; }
// Left / Right steps: 0 (Ki only), 1, 5, 10, 20, ... 100 (A on the menu row re-applies the shown value).
static inline int BvStepPct(int v, int dir, int lo) {
    static const int st[] = {0, 1, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
    const int n = (int)(sizeof st / sizeof st[0]);
    v = BvClampPct(v, lo);
    if (dir > 0) { for (int i = 0; i < n; ++i) if (st[i] > v) return st[i]; return 100; }
    if (dir < 0) { for (int i = n - 1; i >= 0; --i) if (st[i] < v && st[i] >= lo) return st[i]; return lo; }
    return v;
}
static inline uint64_t BvHpTarget(uint64_t m, int pct) {
    if (!m) return 0;
    uint64_t t = m / 100 * (uint64_t)BvClampPct(pct, 1) + m % 100 * (uint64_t)BvClampPct(pct, 1) / 100;
    return t < 1 ? 1 : t > m ? m : t;
}
static inline float BvKiTarget(float m, int pct) {
    if (!(m > 0)) return 0;
    const int p = BvClampPct(pct, 0);
    const float t = m * (float)p / 100.0f;
    return t < 0.5f ? 0.5f : t;
}
// Infinite health: 1 = write *out this tick. Not on a dead boss (no revive) or in the KiBreakNoFinisher HP-0 window (it owns HP there).
static inline int BvHpHold(const BvCfg* c, int dead, int window, uint64_t cur, uint64_t max, uint64_t* out) {
    if (!c->infHp || dead || window || !max) return 0;
    const uint64_t t = BvHpTarget(max, c->hpPct);
    if (cur >= t) return 0;
    *out = t; return 1;
}
// Infinite Ki: never on a Ki-broken / exhausted boss (the break plays out as normal) or a dead boss / HP-0 window.
static inline int BvKiHold(const BvCfg* c, int dead, int window, int broken, float cur, float max, float* out) {
    if (!c->infKi || dead || window || broken || !(max > 0)) return 0;
    const float t = BvKiTarget(max, c->kiPct);
    if (cur >= t - 0.01f) return 0;
    *out = t; return 1;
}
// Ki ceiling loss (Ki object +0x88): KiSetCur and the native regen stop at max - loss. 1 = clear it before writing v (v above that ceiling,
// loss sane). Without it a refill to 100 % reads back max - loss ('WRITE DID NOT STICK', #22592).
static inline int BvKiCeilClear(float v, float max, float loss) { return loss > 0.0f && loss <= max && v > max - loss + 0.25f; }
// One-shot Ki set (Set boss Ki % / Refill) while the boss is Ki broken: waits for the break to end, at most this long, then dropped.
#define BV_KI_WAIT_MS 8000
// HP write with the KiBreakNoFinisher hidden reserve (#9319: real HP = shown + off): keep the reserve when it fits under max, else drop it.
// Returns the raw value to write; *keepOff = 1 when the reserve stays.
static inline uint64_t BvHpRaw(uint64_t target, uint64_t max, int64_t off, int* keepOff) {
    if (off > 0 && target + (uint64_t)off <= max) { *keepOff = 1; return target + (uint64_t)off; }
    *keepOff = 0; return target;
}
// human #127382 '[Training] BossRefillDelayMs' (default 2000): with Infinite boss health / Ki ON the bar goes down as the player hits, so the damage
// done is visible; once the value has not dropped for the delay it is refilled to the Set HP % / Ki % level at once. 0 = the old instant refill.
// 'Being hit' = the value read this tick is below the one read last tick (runtime values, no input). HP and Ki each have their own timer.
// The boss never dies meanwhile: BvHpFloorDmg (HP damage hook) cuts a hit so the HP the bar shows stays >= BvHpLowest. Ki: BvKiFloorAmt (Ki damage hook)
// keeps the old break rule: a hit big enough to break the boss AT its Ki level still breaks it (as with the instant refill); smaller hits,
// however many land before the refill, stop at Ki 0.5 instead of breaking it.
typedef struct { int valid, hit; uint32_t at; double last; } BvTimer;
static inline void BvTimerReset(BvTimer* t) { t->valid = 0; t->hit = 0; t->at = 0; t->last = 0; }
// Feed this tick's value (every tick, ON or OFF). eps: smallest drop that counts as a hit (HP 0.5, Ki 0.01). 1 = the refill may run now.
static inline int BvRefillDue(BvTimer* t, double cur, uint32_t now, int delayMs, double eps) {
    if (t->valid && cur < t->last - eps) { t->hit = 1; t->at = now; }
    t->last = cur; t->valid = 1;
    if (delayMs <= 0) { t->hit = 0; return 1; }
    if (t->hit && now - t->at < (uint32_t)delayMs) return 0;
    t->hit = 0; return 1;
}
// Lowest HP a hit may leave with infinite health: 5 % of the maximum, or half of a lower Set HP % level. Not 1: at 1 HP the boss drops into its
// death-blow state, which looks like dying (Jakotsu-baba, 2026-12-23 23:47:58).
static inline uint64_t BvHpLowest(uint64_t max, int pct) {
    const uint64_t f = max / 20, half = BvHpTarget(max, pct) / 2, v = half < f ? half : f;
    return v < 1 ? 1 : v;
}
static inline int BvFloorOn(int inf, int delayMs) { return inf && delayMs > 0; }
// HP damage cut: cur = real HP, floor = lowest real HP allowed (1 + the NOFIN hidden reserve). Returns the damage to apply.
static inline int BvHpFloorDmg(int on, uint64_t cur, uint64_t floor, int dmg) {
    if (!on || dmg <= 0) return dmg;
    if (cur <= floor) return 0;
    const uint64_t room = cur - floor;
    return (uint64_t)dmg > room ? (int)room : dmg;
}
// Ki damage cut: level = the infinite-Ki level (BvKiTarget). A hit >= level breaks as before; a smaller one stops at Ki 0.5.
static inline float BvKiFloorAmt(int on, float cur, float level, float amt) {
    if (!on || !(amt > 0.0f) || !(cur > 0.0f) || amt >= level) return amt;  // Ki 0 / broken: the break is the game's
    if (cur - amt >= 0.5f) return amt;
    return cur > 0.5f ? cur - 0.5f : 0.0f;
}
// ---- the boss of a run or a match with infinite health (Fight options). The game looks at a hit before it takes the health and lets it kill (the Combat tool's N3CB_JUDGE):
// a boss who is cut to a floor only after that has his health but falls into his death all the same, and waits for a final blow that never kills. So he never gets low at all: a hit
// that would take him under half of his health finds him full again. *fill = write this health first, 0 = nothing. Returns the damage to go on with.
// At 1 health or less he is waiting for his final blow already (switched on too late): he dies as he would have.
static inline int BvRunHit(uint64_t cur, uint64_t max, int dmg, uint64_t* fill) {
    const uint64_t half = max / 2; *fill = 0;
    if (dmg <= 0 || !half || cur <= 1) return dmg;
    if (cur > half && (uint64_t)dmg <= cur - half) return dmg;
    *fill = max;
    return (uint64_t)dmg > max - half ? (int)(max - half) : dmg;
}
// Each tick: may his health be filled up now? due = no hit for a while. What is not a hit (poison) never waits for that under half.
static inline int BvRunFill(uint64_t cur, uint64_t max, int due) { return cur > 1 && cur < max && (due || cur < max / 2); }

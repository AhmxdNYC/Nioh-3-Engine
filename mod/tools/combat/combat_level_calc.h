// combat_level_calc.h - the endless run's numbers, pure rules (no game access; tests/combat_level_test.c). Game side: combat_level.h. Elite rules:
// combat_elite_calc.h. ABI: N3RunAsk / N3RunPlan (abi/combat_abi.h).
//
// ONE level per room, for enemies, boss and found gear. What the level does in the game (decoded level table, 1302 rows, and the code that reads it):
//   level        1    10    20    30    50    77   100   120   200  1000
//   health    x0.90  1.09  1.30  1.51  1.93  2.61  3.16  3.48  5.00 11.09   (times the enemy's own base health: grunts 400..2000, bosses 7000..21000)
//   attack       65   145   225   305   465   677   854  1014  1567  4096   (weapon numbers grow alike, so the found gear must have the same level)
// So the level rises fast at first, slower and slower, and never passes N3RN_CAP: health then has grown to 3.5 times the first room's, not to 11 times.
// What goes on growing after that is not health: damage to the player (by the logarithm of the loop, it never stops but gets slow), elite rules, how many
// come at once, their speed and the boss's rhythm. Everything has a ceiling a person can still read.
#ifndef COMBAT_LEVEL_CALC_H
#define COMBAT_LEVEL_CALC_H
#include <stdint.h>
#include <string.h>
#include "../../shared/abi/combat_abi.h"
#include "combat_elite_calc.h"

#define N3RN_START 5       // the first room; ask.start 0
#define N3RN_CAP 120       // never reached, only approached
#define N3RN_HALF 45       // half of the way to the cap after so many rooms (of a loop of 7)
#define N3RN_LOOP_ROOMS 7  // a loop counts as this many rooms however many it has
#define N3RN_LOOP_MAX 100000

static inline int N3RnClamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
// loop from 1, room from 0
static inline int N3RnLevel(int start, int loop, int room, int rooms) {
    const int s = start > 0 ? N3RnClamp(start, 1, N3RN_CAP - 1) : N3RN_START, n = N3RnClamp(rooms, 1, 100);
    const int64_t x = ((int64_t)(N3RnClamp(loop, 1, N3RN_LOOP_MAX) - 1) * n + N3RnClamp(room, 0, n - 1)) * N3RN_LOOP_ROOMS * 100 / n;  // hundredths of a room
    return s + (int)((N3RN_CAP - s) * x / (x + N3RN_HALF * 100));
}
// 100 x log2(loop), straight between the powers of two
static inline int N3RnLog2(int loop) {
    int k = 0; const int v = N3RnClamp(loop, 1, N3RN_LOOP_MAX);
    while ((v >> (k + 1)) > 0) ++k;
    return 100 * k + (int)(100 * (int64_t)(v - (1 << k)) / (1 << k));
}
// Damage to the player: +12 points each time the loops double, at most 250 %. The level's own attack comes on top and the gear's defence against it.
static inline int N3RnDamage(int loop, int tier) { return N3RnClamp(100 + 12 * N3RnLog2(loop) / 100 + 5 * tier, 100, 250); }
// Normal enemies and elites: stock in the first loop, towards +18 %. A boss's speed is the Boss Rush rhythm's, not this.
static inline int N3RnSpeed(int loop, int tier) { const int l = N3RnClamp(loop, 1, N3RN_LOOP_MAX) - 1; return 100 + (int)(18 * (int64_t)l / (l + 5)) + tier; }

static inline int N3RnPlan(const N3RunAsk* q, N3RunPlan* out) {
    if (!q || !out || q->size < (uint32_t)sizeof *q || out->size < 8 || q->kind < N3RK_NORMAL || q->kind > N3RK_BOSS || q->loop < 1 || q->room < 0) return 0;
    const int tier = N3RnClamp(q->tier, 0, 3), loop = N3RnClamp(q->loop, 1, N3RN_LOOP_MAX), e = loop + tier;  // a harder tier = the later loops' rules sooner
    N3RunPlan p; memset(&p, 0, sizeof p);
    p.size = out->size < sizeof p ? out->size : (uint32_t)sizeof p;
    p.level = N3RnLevel(q->start, loop, q->room, q->rooms);
    p.dmgPct = N3RnDamage(loop, tier); p.speedPct = q->kind == N3RK_BOSS ? 100 : N3RnSpeed(loop, tier);
    p.bossTier = N3RnClamp(tier + (loop - 1) / 2, 0, 3);
    p.alive = e < 2 ? 3 : 4; p.nextAt = e < 4 ? 1 : 2; p.heavyPct = N3RnClamp(10 * e, 10, 60);
    if (q->kind == N3RK_NORMAL) {
        p.groups = e < 2 ? 2 : 3; p.groupSize = e < 2 ? 2 : e < 6 ? 3 : 4;
        p.ruled = e < 3 ? 0 : e < 7 ? 1 : 2;
        if (p.ruled) p.rules = N3ElNormal(q->seed, loop, q->room);
    } else if (q->kind == N3RK_ELITE) {
        p.rules = N3ElPick(q->seed, q->elite, e);
        p.elites = p.rules & N3ER_PARTNER ? 2 : 1; p.ruled = p.elites;
        if (p.rules & N3ER_LEADER) { p.groups = 1; p.groupSize = e < 5 ? 2 : 3; }  // whom it leads
    }
    memcpy(out, &p, p.size);
    return 1;
}

// ---- time to kill, only ever downwards: an enemy whose own base health is above what its room is made for takes more damage; the player's hits are
// never cut. Base health = max health / the level's health factor (the table's value / 1000).
#define N3RN_BASE_NORMAL 2000
#define N3RN_BASE_ELITE 7000
#define N3RN_BASE_PARTNER 4200  // each of two
#define N3RN_BASE_BOSS 18000
#define N3RN_TAKE_MAX 400
static inline int N3RnTake(int kind, uint32_t rules, uint64_t maxHp, uint64_t curve) {
    const uint64_t top = kind == N3RK_BOSS ? N3RN_BASE_BOSS : kind == N3RK_ELITE ? rules & N3ER_PARTNER ? N3RN_BASE_PARTNER : N3RN_BASE_ELITE : N3RN_BASE_NORMAL;
    if (!maxHp || !curve || maxHp > 1000000000ull) return 100;
    const uint64_t base = maxHp * 1000 / curve;
    if (base <= top) return 100;
    return base * 100 / top > N3RN_TAKE_MAX ? N3RN_TAKE_MAX : (int)(base * 100 / top);
}

// ---- after the game's own re-level: kept when the level reads back and the health is full and about where the table puts it (records may add a fixed
// part of their own, so 25 %, not Boss Rush's 10 %)
enum { N3RV_OK = 0, N3RV_LEVEL, N3RV_HEALTH, N3RV_CURVE };
static inline int N3RnCheck(uint32_t want, uint32_t got, uint64_t oldMax, uint64_t curveOld, uint64_t curveNew, uint64_t mx, uint64_t cur) {
    if (got != want) return N3RV_LEVEL;
    if (!mx || cur != mx) return N3RV_HEALTH;
    if (!curveOld || !curveNew || !oldMax) return N3RV_CURVE;
    const double pred = (double)oldMax * (double)curveNew / (double)curveOld;
    return (double)mx >= pred * 0.75 && (double)mx <= pred * 1.25 ? N3RV_OK : N3RV_CURVE;
}
// the same share of the new full health, never dead from it
static inline uint64_t N3RnShare(uint64_t cur, uint64_t oldMax, uint64_t mx) {
    if (!oldMax || cur >= oldMax) return mx;
    const uint64_t v = (uint64_t)((double)mx * (double)cur / (double)oldMax);
    return v < 1 ? 1 : v;
}
static inline int N3RnMul(int a, int b) { const int64_t v = (int64_t)a * b / 100; return v < 1 ? 1 : v > 10000 ? 10000 : (int)v; }

static inline int N3RnRoomOk(const N3RunRoom* r) {
    if (r->level < 1 || r->level > 999 || r->n < 0 || r->n > N3RN_FOES || r->speedPct < 50 || r->speedPct > 200 || r->dmgPct < 10 || r->dmgPct > 1000) return 0;
    for (int i = 0; i < r->n; ++i) {
        if (!r->foe[i].handle || r->foe[i].kind < N3RK_NORMAL || r->foe[i].kind > N3RK_BOSS) return 0;
        for (int k = 0; k < i; ++k) if (r->foe[k].handle == r->foe[i].handle) return 0;
    }
    return 1;
}
#endif

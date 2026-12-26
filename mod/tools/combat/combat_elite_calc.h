// combat_elite_calc.h - what an elite does that others do not: one to three rules a player can see and use, no extra health. Pure (no game access;
// tests/combat_level_test.c). Game side: combat_level.h. Every rule has an answer:
//   PARTNER  two of them. When one falls the other is faster until the end           -> hurt both, or leave the slow one for last
//   SECOND   at half health its Ki is full again and it is fast for 8 seconds, once  -> save your own Ki for that moment
//   TWICE    after an attack it attacks again at once, then it rests as usual        -> wait for the second one
//   LEADER   while it lives the others are faster; when it falls they are slow       -> kill it first
//   RISES    below a third it gets up once more after 5 seconds, cursed            -> save your best attack for the last third (Hennadiy1, PR #359)
//   RECKLESS hits half as hard again and takes half as much again                    -> short, dangerous
#ifndef COMBAT_ELITE_CALC_H
#define COMBAT_ELITE_CALC_H
#include <stdint.h>
#include <string.h>
#include "../../shared/abi/combat_abi.h"

#define N3EL_FAST 125        // PARTNER, SECOND
#define N3EL_LED 112         // the others while a leader lives
#define N3EL_SHAKEN 85       // and after it fell
#define N3EL_SPEED_MAX 140   // with the room's own speed: above this an attack cannot be read any more
#define N3EL_SECOND_MS 8000
#define N3EL_SHAKEN_MS 6000
#define N3EL_AGAIN_MS 1500   // TWICE: the second attack must come within this
#define N3EL_RECKLESS 150
#define N3EL_RISE_PCT 35     // RISES
#define N3EL_RISE_MS 5000
#define N3EL_RISEN 125       // its damage after that

static inline const char* N3ElName(uint32_t r) { return r == N3ER_PARTNER ? "Partners" : r == N3ER_SECOND ? "Second wind" : r == N3ER_TWICE ? "Strikes twice" : r == N3ER_LEADER ? "Leader" : r == N3ER_RECKLESS ? "Reckless" : r == N3ER_RISES ? "Rises again" : ""; }
static inline const char* N3ElText(uint32_t r) {
    return r == N3ER_PARTNER ? "There are two. When one falls, the other gets faster." : r == N3ER_SECOND ? "At half health its Ki is full again and it is fast for 8 seconds." :
           r == N3ER_TWICE ? "After an attack it attacks once more at once." : r == N3ER_LEADER ? "The others are faster while it lives and slow once it falls." :
           r == N3ER_RECKLESS ? "It hits harder and takes more damage." :
           r == N3ER_RISES ? "Below a third of its health: kill it within 5 seconds or it rises cursed, with full health." : "";
}
static inline uint32_t N3ElRand(uint32_t* s) { uint32_t x = *s ? *s : 0x9E3779B9u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return *s = x; }
static inline uint32_t N3ElSeed(uint32_t seed, uint32_t a, uint32_t b) { uint32_t s = (seed ^ (a + 1) * 2654435761u ^ (b + 1) * 2246822519u) | 1u; N3ElRand(&s); N3ElRand(&s); return s; }
static inline int N3ElCount(uint32_t rules) { int n = 0; for (; rules; rules &= rules - 1) ++n; return n; }

// The elite number `elite` of the run (0 = the first): how many rules, and the first one never the same twice in a row. Two of them at once and one
// with followers wait until the second loop. e = the loop plus the tier.
static inline uint32_t N3ElPick(uint32_t seed, int elite, int e) {
    uint32_t all[N3ER_COUNT], order[N3ER_COUNT], first = 0, rules = 0; int n = 0, want = e < 4 ? 1 : e < 9 ? 2 : 3;
    for (uint32_t r = 1; r < 1u << N3ER_COUNT; r <<= 1) if (e >= 2 || !(r & (N3ER_PARTNER | N3ER_LEADER))) all[n++] = r;
    const int k = elite < 0 ? 0 : elite > 4096 ? 4096 : elite;
    for (int i = k > 64 ? k - 64 : 0; i <= k; ++i) {  // from a fixed place, so the answer is the same however it is asked
        uint32_t s = N3ElSeed(seed, (uint32_t)i, 77);
        memcpy(order, all, sizeof order);
        for (int j = n - 1; j > 0; --j) { const int o = (int)(N3ElRand(&s) % (uint32_t)(j + 1)); const uint32_t t = order[j]; order[j] = order[o]; order[o] = t; }
        if (order[0] == first) { order[0] = order[1]; order[1] = first; }
        first = order[0];
    }
    for (int j = 0; j < n && want; ++j) {
        if (((rules | order[j]) & (N3ER_PARTNER | N3ER_LEADER)) == (N3ER_PARTNER | N3ER_LEADER)) continue;  // one story at a time
        rules |= order[j]; --want;
    }
    return rules;
}
// the one rule some normal enemies of a later room carry
static inline uint32_t N3ElNormal(uint32_t seed, int loop, int room) {
    static const uint32_t k[4] = {N3ER_TWICE, N3ER_LEADER, N3ER_RECKLESS, N3ER_SECOND};
    return k[N3ElSeed(seed, (uint32_t)loop, (uint32_t)room + 1000) % 4];
}

// ---- one enemy, step by step (20 times a second; dt 0 while the game is paused)
typedef struct { int dt, hpPct, down, attack, react, mateDead, led, shaken; } N3ElIn;  // down = its Ki is broken; led = a living leader is here; shaken = one just fell
typedef struct { int second, fastMs, was, again, isSecond, shakenMs, rise, riseMs; } N3ElState;  // rise: 0 = not yet, 1 = the 5 seconds run, 2 = it got up
typedef struct { int speed, deal, take, fillKi, attackNow, fillHp, cursed; uint32_t now; } N3ElOut;  // now = the rules at work this moment
static inline N3ElOut N3ElStep(N3ElState* s, uint32_t rules, const N3ElIn* in) {
    N3ElOut o = {100, 100, 100, 0, 0, 0, 0, 0};
    if (s->fastMs > 0) s->fastMs -= in->dt;
    if (s->shakenMs > 0) s->shakenMs -= in->dt;
    if (s->again > 0) s->again -= in->dt;
    if (rules & N3ER_SECOND) {
        if (!s->second && in->hpPct <= 50) s->second = 1;
        if (s->second == 1 && !in->down && !in->react) { s->second = 2; s->fastMs = N3EL_SECOND_MS; o.fillKi = 1; }  // a break the player earned is played out first
        if (s->fastMs > 0) { o.speed = N3EL_FAST; o.now |= N3ER_SECOND; }
    }
    if (rules & N3ER_RISES) {
        if (!s->rise && in->hpPct < N3EL_RISE_PCT) { s->rise = 1; s->riseMs = N3EL_RISE_MS; }
        else if (s->rise == 1 && (s->riseMs -= in->dt) <= 0) { s->rise = 2; o.fillHp = o.fillKi = 1; }
        if (s->rise == 2) { o.speed = N3EL_FAST; o.deal = N3EL_RISEN; o.cursed = 1; o.now |= N3ER_RISES; }
    }
    if ((rules & N3ER_PARTNER) && in->mateDead) { o.speed = N3EL_FAST; o.now |= N3ER_PARTNER; }
    if (rules & N3ER_TWICE) {
        if (in->react || in->down) { s->again = 0; s->isSecond = 0; }
        else if (in->attack && !s->was) { s->isSecond = s->again > 0; s->again = 0; }
        else if (!in->attack && s->was) { if (!s->isSecond) s->again = N3EL_AGAIN_MS; s->isSecond = 0; }
        if (s->again > 0) { o.attackNow = 1; o.now |= N3ER_TWICE; }
    }
    s->was = in->attack && !in->react && !in->down;
    if (rules & N3ER_RECKLESS) { o.deal = o.deal * N3EL_RECKLESS / 100; o.take = N3EL_RECKLESS; o.now |= N3ER_RECKLESS; }
    if (rules & N3ER_LEADER) o.now |= N3ER_LEADER;
    else {
        if (in->led && o.speed < N3EL_LED) o.speed = N3EL_LED;
        if (in->shaken) s->shakenMs = N3EL_SHAKEN_MS;
        if (s->shakenMs > 0 && !in->led) o.speed = N3EL_SHAKEN;
    }
    return o;
}
static inline int N3ElSpeed(int room, int own) { const int v = room * own / 100; return v > N3EL_SPEED_MAX ? N3EL_SPEED_MAX : v < 50 ? 50 : v; }
#endif

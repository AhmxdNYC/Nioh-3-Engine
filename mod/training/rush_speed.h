// rush_speed.h - Boss Rush speed events, the pure timer Training runs (no game access; tests/rush_speed_test.c and
// Nioh3BossRematch/tests/boss_rush_test.cpp). Model and limits: shared/rush_abi.h. Game glue: rush_speed_game.h.
#ifndef N3_RUSH_SPEED_H
#define N3_RUSH_SPEED_H
#include <stdint.h>
#include "../shared/rush_abi.h"

typedef struct N3RushState {
    int kind, pct;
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
    s->kind = N3R_NONE; s->pct = 100; s->next = s->until = s->tempoAt = s->odCoolUntil = 0; s->rng = seed ? seed : 0x9E3779B9u; s->inited = 0;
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
// Speed of an event (relative to normal speed), then scaled by basePct and clamped.
static inline int N3RushScaled(const N3RushCfg* c, int evPct) { return N3RushClampSpeed((int)((long long)c->basePct * evPct / 100)); }
// One step (game thread, ~20 Hz). Returns the boss speed % to apply now. c must be sanitized; hpPct = lowest live rush boss HP % or -1.
static inline int N3RushStep(const N3RushCfg* c, N3RushState* s, uint64_t now, int hpPct) {
    if (!s->inited) { s->inited = 1; s->kind = N3R_NONE; s->next = now + (uint64_t)N3RushRange(s, N3RUSH_CHECK_MIN_MS, N3RUSH_CHECK_MAX_MS); }
    if (s->kind != N3R_NONE && now >= s->until) {  // the event is over: normal speed, the next check after a fresh gap
        if (s->kind == N3R_OD) s->odCoolUntil = now + (uint64_t)c->odCoolMs;
        s->kind = N3R_NONE;
        s->next = now + (uint64_t)N3RushRange(s, N3RUSH_CHECK_MIN_MS, N3RUSH_CHECK_MAX_MS);
    }
    if (s->kind == N3R_NONE && now >= s->next) {
        s->next = now + (uint64_t)N3RushRange(s, N3RUSH_CHECK_MIN_MS, N3RUSH_CHECK_MAX_MS);
        if ((int)(N3RushRand(s) % 100u) < N3RushChance(c, hpPct)) {
            const int k = N3RushPick(c, N3RushRand(s), now >= s->odCoolUntil);
            int ms = 0;
            if (k == N3R_FAST) ms = N3RushRange(s, c->fastMinMs, c->fastMaxMs);
            else if (k == N3R_SLOW) ms = N3RushRange(s, c->slowMinMs, c->slowMaxMs);
            else if (k == N3R_OD) ms = N3RushRange(s, c->odMinMs, c->odMaxMs);
            else if (k == N3R_TEMPO) { ms = c->tempoSlowMs + c->tempoFastMs; s->tempoAt = now + (uint64_t)c->tempoSlowMs; }
            if (k != N3R_NONE) { s->kind = k; s->until = now + (uint64_t)ms; }
        }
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
#endif

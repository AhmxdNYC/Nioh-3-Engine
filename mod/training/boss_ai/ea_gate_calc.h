// ea_gate_calc.h - Boss Rush move-cancel lockout for the decide-frame hook (boss_ai_cd.h EaDecide). Pure C, no game access:
// Nioh3Training/tests/boss_ai_cd_test.c. Per boss (actor), each new attack row rolls once whether it may use the early (scaled) decide
// frame (chance %); after an early one, that boss keeps the stock decide frame for cdMs, counted from when the early frame is reached
// (the cancel itself). Chance 100 and cooldown 0 = off: every row may (what AttackRecoveryPct alone does), no table is touched.
// Two rows per boss are remembered: the decide sites read the main and the sub row of the same frame, which must not count as new attacks.
#ifndef N3_EA_GATE_CALC_H
#define N3_EA_GATE_CALC_H
#include <stdint.h>
#include <string.h>

#define EA_GATE_MAX 8          /* bosses tracked at once (a rush fight has 1..4) */
#define EA_GATE_FRAME_MS 16.667 /* decide frames are 60 fps frames */

typedef struct EaGateSlot {
    uint64_t actor, row[2];
    int allow[2], next;   // next = the row entry a new row replaces
    uint64_t cdUntil;     // stock decide frame until then (ms)
    uint32_t chr;
    char name[32];
    int attacks, early, rolledNo, held;  // new attack rows, early ones, refused by the roll, refused by the cooldown
} EaGateSlot;
typedef struct EaGate {
    int chance, cdMs;     // per attack chance %, cooldown ms after a cancel
    uint32_t rnd;
    EaGateSlot s[EA_GATE_MAX];
} EaGate;

static inline int EaGateOff(int chance, int cdMs) { return chance >= 100 && cdMs <= 0; }
static inline uint32_t EaGateRand(uint32_t* x) {
    uint32_t v = *x ? *x : 0x9E3779B9u;
    v ^= v << 13; v ^= v >> 17; v ^= v << 5;
    return *x = v;
}
static inline void EaGateClear(EaGate* g) { memset(g->s, 0, sizeof g->s); }
static inline EaGateSlot* EaGateSlotFor(EaGate* g, uint64_t actor) {
    EaGateSlot* free_ = 0;
    for (int i = 0; i < EA_GATE_MAX; ++i) {
        if (g->s[i].actor == actor) return &g->s[i];
        if (!g->s[i].actor && !free_) free_ = &g->s[i];
    }
    if (free_) { memset(free_, 0, sizeof *free_); free_->actor = actor; }
    return free_;
}
// 1 = this row may use the early decide frame `frame` (60 fps frames after the row starts). A full table = stock (0).
static inline int EaGateStep(EaGate* g, uint64_t actor, uint64_t row, int frame, uint64_t nowMs, EaGateSlot** out) {
    if (out) *out = 0;
    if (EaGateOff(g->chance, g->cdMs)) return 1;
    if (!actor || !row) return 0;
    EaGateSlot* s = EaGateSlotFor(g, actor);
    if (!s) return 0;
    if (out) *out = s;
    for (int i = 0; i < 2; ++i) if (s->row[i] == row) return s->allow[i];
    const int k = s->next; s->next ^= 1;
    s->row[k] = row; ++s->attacks;
    int allow;
    if (nowMs < s->cdUntil) { allow = 0; ++s->held; }
    else if ((int)(EaGateRand(&g->rnd) % 100u) < g->chance) {
        allow = 1; ++s->early;
        s->cdUntil = nowMs + (uint64_t)(frame > 0 ? frame * EA_GATE_FRAME_MS : 0) + (uint64_t)(g->cdMs > 0 ? g->cdMs : 0);
    } else { allow = 0; ++s->rolledNo; }
    s->allow[k] = allow;
    return allow;
}
#endif

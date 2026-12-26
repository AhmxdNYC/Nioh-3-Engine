// combat_foe_calc.h - what a mod says about single enemies (combat_abi.h v9): is he a human boss, which Ki floor does he have. Pure:
// tests/combat_foe_test.c. The caller locks.
#pragma once
#include <stdint.h>
#define FOE_HUMANS 64  // Training can bind 58 actors
#define FOE_FLOORS 32
typedef struct { uint64_t human[FOE_HUMANS]; uint64_t k[FOE_FLOORS]; float floor[FOE_FLOORS]; int n; } FoeState;
static int FoeHuman(const FoeState* s, uint64_t actor) {
    if (actor) for (int i = 0; i < FOE_HUMANS; ++i) if (s->human[i] == actor) return 1;
    return 0;
}
static int FoeHumanSet(FoeState* s, uint64_t actor, int on) {  // 1 = kept
    int at = -1;
    if (!actor) return 0;
    for (int i = 0; i < FOE_HUMANS; ++i) { if (s->human[i] == actor) { if (!on) s->human[i] = 0; return 1; } if (!s->human[i] && at < 0) at = i; }
    if (!on) return 1;
    if (at < 0) return 0;
    s->human[at] = actor;
    return 1;
}
static int FoeFloorsSet(FoeState* s, const uint64_t* ki, const float* floor, int n) {  // the whole list; returns how many are kept
    if (!ki || !floor || n < 0) n = 0;
    if (n > FOE_FLOORS) n = FOE_FLOORS;
    for (int i = 0; i < n; ++i) { s->k[i] = ki[i]; s->floor[i] = floor[i]; }
    return s->n = n;
}
static float FoeFloor(const FoeState* s, uint64_t ki, float stock) {
    if (ki) for (int i = 0; i < s->n; ++i) if (s->k[i] == ki) return s->floor[i];
    return stock;
}

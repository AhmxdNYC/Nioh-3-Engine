// solo.h - a weak enemy who stands all alone is a trap (user 2026-12-24 12:41, 12:55: "a player who knows the spawns turns out expecting one gaki .. but there's nothing there. Then they get closer and it's an
// ambush"; "I like both bait and empty spot"; "make sure that the enemies we select as bait are excluded from our other add system"). [Spawns] AmbushSoloPct, AmbushEmptyPct.
// After every rest AmbushSoloPct of the places in solo_spots_gen.h are chosen, before the other ambushes:
//   BAIT   he stands there as always. Attack him, let him notice you or walk up to him, and the ambush is around you.
//   EMPTY  he is gone before you can see him, or the map has nobody there at the moment. Walk to where he always stands, and it comes. Never a Kappa: what he carries would be gone with him.
// Nothing is added to a group within 50 m of a chosen place, no other ambush is within 80 m of it. Whether the ground does is tested round an empty spot while you are still far away (an empty spot without ground becomes bait), and round you when it starts.
// Pure part: tests/ai/solo_test.c. Game side: solo_tick.h.
#pragma once
#include "solo_spots_gen.h"
enum { SO_NONE = 0, SO_BAIT = 1, SO_EMPTY = 2, SO_SPENT = 3 };
#define SO_NOADD 5000.0f    // cm: a group this near to a chosen place gets nobody added
#define SO_APART 8000.0f    // to the next ambush, of either kind
#define SO_CLEAR 2500.0f    // nobody else may live this near when it starts (the table: nobody stands there)
static int SoKeep(uint32_t key) { static const uint32_t k[] = {553568u, 757531u}; for (unsigned i = 0; i < sizeof k / sizeof k[0]; ++i) if (k[i] == key) return 1; return 0; }
static float SoD2(int i, float x, float z) { const float a = (float)kSoSpot[i].x - x, b = (float)kSoSpot[i].z - z; return a * a + b * b; }
// st[SO_NS] is rewritten: the places of this map in random order, pct % of them, empty % of those EMPTY. How many
static int SoChoose(int world, int pct, int empty, uint32_t (*rnd)(void*), void* ctx, uint8_t* st) {
    int ord[SO_NS], n = 0, got = 0; memset(st, 0, SO_NS); for (int i = 0; i < SO_NS; ++i) if (kSoSpot[i].map == world) ord[n++] = i;
    for (int i = n - 1; i > 0; --i) { const int j = (int)(rnd(ctx) % (uint32_t)(i + 1)), t = ord[i]; ord[i] = ord[j]; ord[j] = t; }
    for (int i = 0; i < n; ++i) { const int s = ord[i], hit = (int)(rnd(ctx) % 100u) < pct, e = (int)(rnd(ctx) % 100u) < empty; if (!hit) continue; int ok = 1; for (int k = 0; k < SO_NS && ok; ++k) ok = !st[k] || SoD2(k, (float)kSoSpot[s].x, (float)kSoSpot[s].z) >= SO_APART * SO_APART; if (!ok) continue;
        st[s] = e && !SoKeep(kSoSpot[s].key) ? SO_EMPTY : SO_BAIT; ++got; }
    return got; }
static int SoNear(int world, const uint8_t* st, float x, float z, float r, int spent) {   // the nearest chosen place within r, -1 = none. spent: the ones that are over count too
    int b = -1; float bd = r * r; for (int i = 0; i < SO_NS; ++i) { if (!st[i] || (!spent && st[i] == SO_SPENT) || kSoSpot[i].map != world) continue; const float d = SoD2(i, x, z); if (d < bd) { bd = d; b = i; } } return b; }
// is the trap sprung? d: you to the place (alive: to him), up: you above it, hurt: he has lost HP or is dead
static int SoSprung(int mode, int alive, int aware, int hurt, float d, float up) {
    if (fabsf(up) > 400.0f) return 0; if (mode == SO_EMPTY) return d <= 1200.0f; if (mode != SO_BAIT) return 0; if (!alive) return d <= 1500.0f; return d <= 700.0f || ((aware || hurt) && d <= 1200.0f); }
// may he vanish now? Never before your eyes
static int SoMayGo(float d, int seen) { return d >= 7000.0f || (d >= 3500.0f && !seen); }
// the game has built him this very moment and he fades in, 45 m away or more: he may be taken away again, nobody has seen him yet
static int SoFresh(uint64_t ms, float d) { return ms < 500 && d >= 4500.0f; }

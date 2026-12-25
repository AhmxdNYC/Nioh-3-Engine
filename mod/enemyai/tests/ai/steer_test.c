// steer_test.c - [Flank] jobs and spots (ai/steer.h), no game: who does what, nobody idle, spots apart, no flapping, never through you, a simulated fight.
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../../ai/flank.h"
#include "../../ai/steer.h"
static StE E[ST_N];
static void Mk(int i, float a, int d, int cls, int able, int slot) { memset(&E[i], 0, sizeof E[i]); E[i].c = (uint64_t)(i + 1); E[i].a = a; E[i].d = d; E[i].cls = (uint8_t)cls; E[i].able = (uint8_t)able; E[i].slot = (uint8_t)slot; E[i].spot = -1; }
static int Jobs(int n, int j) { int k = 0; for (int i = 0; i < n; ++i) k += E[i].job == j; return k; }
static float Rnd(void) { return (float)(rand() % 10000) / 10000.0f; }
int main(void) {
    // one enemy: his own business. Two: one attacks, the other goes round
    Mk(0, 0, 300, ST_C_FRONT, 1, 0); StPlan(E, 1, 0, 0, 0); assert(E[0].job == ST_J_NONE);
    Mk(0, 0, 200, ST_C_FRONT, 1, 1); Mk(1, 10, 500, ST_C_FRONT, 1, 0); StPlan(E, 2, 0, 0, 0); assert(E[0].job == ST_J_NONE && E[1].job == ST_J_FLANK);
    // five: quick ones flank, soldiers press, shooters are left alone, the attacker too
    Mk(0, 0, 200, ST_C_FRONT, 1, 1); Mk(1, 5, 500, ST_C_QUICK, 1, 0); Mk(2, 355, 600, ST_C_QUICK, 1, 0); Mk(3, 350, 500, ST_C_FRONT, 1, 0); Mk(4, 0, 1200, ST_C_NATIVE, 1, 0); StPlan(E, 5, 0, 0, 0);
    assert(E[1].job == ST_J_FLANK && E[2].job == ST_J_FLANK && E[3].job == ST_J_PRESS && !E[4].job && !E[0].job); assert(kStSpot[E[1].spot].rel > 0 && kStSpot[E[2].spot].rel < 0);   // one on each side
    // nobody without a job, all spots different, about half of them round you - any number up to 18
    srand(3); for (int t = 0; t < 4000; ++t) { const int n = 2 + rand() % 24; int m = 0; for (int i = 0; i < n; ++i) { Mk(i, 360 * Rnd(), 200 + rand() % 1500, rand() % 5 ? ST_C_FRONT : rand() % 2 ? ST_C_QUICK : ST_C_NATIVE, rand() % 12 != 0, rand() % 6 == 0); m += E[i].able && !E[i].slot && E[i].cls; }
        const float fr = 360 * Rnd(), rd = 360 * Rnd(); const int run = rand() % 3 == 0; StPlan(E, n, fr, run, rd); uint32_t seen = 0; int jobs = 0;
        for (int i = 0; i < n; ++i) { if (!E[i].job) continue; ++jobs; assert(E[i].able && !E[i].slot && E[i].cls && E[i].spot >= 0 && E[i].spot < ST_SPOTS + 3); assert(!(seen >> E[i].spot & 1)); seen |= 1u << E[i].spot; float a, r; StGoal(&E[i], fr, rd, 0, 0, &a, &r); assert(a >= 0 && a < 360.01f && r >= 300 && r <= 800); }
        if (m <= 11) assert(jobs >= m - (m > 9 ? 2 : 0) || n < 2); if (!run && m >= 2 && m < 10) { const int f = Jobs(n, ST_J_FLANK); assert(f == (m + 1) / 2); }
        // the same picture again: the same spots
        StE b[ST_N]; memcpy(b, E, sizeof b); for (int i = 0; i < n; ++i) E[i].a = StNorm(E[i].a + Rnd() * 4 - 2); StPlan(E, n, fr, run, rd); int moved = 0; for (int i = 0; i < n; ++i) moved += E[i].job != b[i].job || E[i].spot != b[i].spot; assert(moved <= (run ? 5 : 0)); }
    // you run: somebody gets in front
    for (int i = 0; i < 6; ++i) Mk(i, 150 + 12 * i, 700, i == 0 ? ST_C_QUICK : ST_C_FRONT, 1, 0); Mk(6, 20, 900, ST_C_FRONT, 1, 0); StPlan(E, 7, 0, 1, 0); assert(E[6].job == ST_J_CUT); { float a, r; StGoal(&E[6], 0, 0, 0, 0, &a, &r); assert(StDiff(a, 0) <= 32 && r == 600); }
    // your front follows a turn that lasts, not a spin
    { int off = 0; float f = 0; f = StFront(f, 180, 100, &off); f = StFront(f, 180, 100, &off); assert(f == 0); f = StFront(f, 5, 100, &off); assert(!off); for (int k = 0; k < 3; ++k) f = StFront(f, 180, 100, &off); assert(f == 180); }
    // a fight of 8 for 60 s, 420 cm/s legs, you turn now and then: how long until they stand, how close do they come to you on the way, how far apart are they
    { const int n = 8; float x[8], z[8]; int off = 0; float front = 0, look = 0, minD = 1e9f; long inPlace = 0, tot = 0, close = 0, pairs = 0; srand(11);
      for (int i = 0; i < n; ++i) { x[i] = 900 * sinf(0.2f * i - 0.7f); z[i] = 900 * cosf(0.2f * i - 0.7f); Mk(i, 0, 0, i < 3 ? ST_C_QUICK : ST_C_FRONT, 1, 0); }
      for (int s = 0; s < 600; ++s) { if (s % 80 == 79) look = 360 * Rnd(); front = StFront(front, look, 100, &off); float oa[8]; int od[8];
        for (int i = 0; i < n; ++i) { E[i].a = oa[i] = FkAngle(0, 0, x[i], z[i]); od[i] = E[i].d = (int)sqrtf(x[i] * x[i] + z[i] * z[i]); if (s > 30 && E[i].d < minD) minD = (float)E[i].d; }
        StPlan(E, n, front, 0, 0);
        for (int i = 0; i < n; ++i) { if (!E[i].job) continue; float a, r, sa, sr, gx, gz; StGoal(&E[i], front, 0, 0, 0, &a, &r); const int in = StArrived(E[i].a, E[i].d, a, r); inPlace += in; ++tot; FkArcStep(E[i].a, a, E[i].d, (int)r, 45, oa, od, n, i, &sa, &sr); FkPoint(0, 0, sa, sr, &gx, &gz);
            const float dx = gx - x[i], dz = gz - z[i], q = sqrtf(dx * dx + dz * dz), st = q < 42 ? q : 42; if (q > 1) { x[i] += dx / q * st; z[i] += dz / q * st; } }
        for (int i = 0; i < n; ++i) for (int j = i + 1; j < n; ++j) { const float dx = x[i] - x[j], dz = z[i] - z[j]; ++pairs; close += dx * dx + dz * dz < 120.0f * 120.0f; } }
      printf("  8 enemies, you turn every 8 s: in place %.0f%% of the time, nearest to you on the way %.0f cm, %.1f%% of the pairs closer than 1.2 m\n", 100.0 * inPlace / tot, minD, 100.0 * close / pairs); fflush(stdout);
      assert(inPlace * 100 > tot * 55 && minD > 230 && close * 100 < pairs * 6); }
    printf("steer_test ALL OK\n"); return 0;
}

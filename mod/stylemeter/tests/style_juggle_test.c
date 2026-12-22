// human 2026-12-04: Juggle Combo! (style_meter/style_juggle.h)
#include <assert.h>
#include <stdio.h>
#include "../../style_meter/style_juggle.h"
static int g_checks;
#define CHECK(x) do { assert(x); ++g_checks; } while (0)
// run the boss's feet through ys (one per 16 ms tick); hits[i] = act of a player hit that tick (0 = none). Returns the last result per tick in rs.
static void Run(SmJug* j, const SmJugCfg* c, double* t, const float* ys, const uint32_t* hits, int n, int human, int* rs) {
    for (int i = 0; i < n; ++i) { *t += 16; rs[i] = SmJugStep(j, c, *t, 16, 1, human, ys[i], hits ? hits[i] != 0 : 0, hits ? hits[i] : 0); }
}
int main(void) {
    SmJugCfg c; SmJugCfgDefaults(&c);
    CHECK(c.pct == 120 && c.minCm == 60 && c.hits == 2 && c.moves == 2);
    {   // launch, two different moves in the air -> start on the 2nd; x1.2 until it lands
        SmJug j; SmJugReset(&j); double t = 0; int r[16];
        const float ys[] = {0, 0, 0, 40, 90, 140, 170, 180, 175, 150, 110, 60, 20, 0};
        const uint32_t h[] = {0, 0, 7, 0, 0, 11, 0, 12, 0, 0, 0, 0, 0, 0};  // 7 = the launcher on the ground (not counted)
        Run(&j, &c, &t, ys, h, 14, 1, r);
        CHECK(r[4] == SM_JUG_AIR);
        CHECK(r[5] == SM_JUG_NONE && r[7] == SM_JUG_START);
        CHECK(r[12] == SM_JUG_LAND && !j.air && !j.started);
    }
    {   // same move twice: no juggle; a yokai (human 0): no juggle
        SmJug j; SmJugReset(&j); double t = 0; int r[16];
        const float ys[] = {0, 0, 90, 140, 170, 180, 175};
        const uint32_t h[] = {0, 0, 0, 11, 0, 11, 0};
        Run(&j, &c, &t, ys, h, 7, 1, r); CHECK(!j.started && j.hits == 2 && j.nActs == 1);
        const uint32_t h2[] = {0, 0, 0, 11, 0, 12, 0};
        SmJug y; SmJugReset(&y); t = 0; Run(&y, &c, &t, ys, h2, 7, 0, r); CHECK(!y.started && y.hits == 0);
    }
    {   // pct only while started and still in the air
        SmJug j; SmJugReset(&j); double t = 0; int r[16];
        const float ys[] = {0, 0, 90, 140, 170, 180};
        const uint32_t h[] = {0, 0, 0, 11, 12, 0};
        Run(&j, &c, &t, ys, h, 6, 1, r); CHECK(SmJugPct(&j, &c) == 120);
        SmJugCfg off = c; off.pct = 100; CHECK(SmJugPct(&j, &off) == 100);
    }
    {   // a slope (slow rise) is not a takeoff
        SmJug j; SmJugReset(&j); double t = 0; int r[64]; float ys[64];
        for (int i = 0; i < 64; ++i) ys[i] = (float)i * 1.5f;  // ~94 cm/s
        Run(&j, &c, &t, ys, 0, 64, 1, r); CHECK(!j.air);
    }
    {   // landed on a ledge: barely moving for 250 ms
        SmJug j; SmJugReset(&j); double t = 0; int r[40]; float ys[40];
        ys[0] = ys[1] = 0; for (int i = 2; i < 40; ++i) ys[i] = i < 5 ? (float)(i - 1) * 80.f : 300.f;
        Run(&j, &c, &t, ys, 0, 40, 1, r); CHECK(!j.air && j.ground == 300.f);
    }
    printf("style_juggle_test: all %d checks passed\n", g_checks);
    return 0;
}

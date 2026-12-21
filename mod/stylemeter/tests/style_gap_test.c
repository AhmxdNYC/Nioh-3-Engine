// style_gap.h: Gap Closer! (human 2026-11-29). Ticks of 16.7 ms; Seg = one move run.
#include <stdint.h>
#include <stdio.h>
#include "../../style_meter/style_gap.h"
static int g_checks, g_paid;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } ++g_checks; } while (0)
#define DT 16.7
static double T;
// One move run: use, ms long, distance from cm0 to cm1 (linear), hit window opens at winAt ms (-1 = none), lands at landAt ms (-1 = no),
// i-frames for the first ifrMs ms. Returns how many ticks were paid (SmGapStep 1) and leaves g_pct = the % of the landing tick.
static int g_pct;
// Positions (x, z cm): by default the boss stands at the origin and the player walks along x (x = the distance). g_bossFrom >= 0: the
// player stands at x = g_bossFrom and the BOSS walks toward them instead (same distances). g_noPos: positions unknown.
static float g_bossFrom = -1.f; static int g_noPos;
static int Seg(SmGap* g, const SmGapCfg* c, uint64_t use, double ms, float cm0, float cm1, double winAt, double landAt, double ifrMs) {
    int paid = 0; int landedOnce = 0;
    for (double a = 0; a < ms; a += DT) {
        const float d = cm0 + (cm1 - cm0) * (float)(a / ms);
        const int atk = winAt >= 0 && a >= winAt, land = landAt >= 0 && a >= landAt && !landedOnce, ifr = a < ifrMs;
        if (land) landedOnce = 1;
        float pl[2] = {d, 0.f}, b[2] = {0.f, 0.f};
        if (g_bossFrom >= 0.f) { pl[0] = g_bossFrom; b[0] = g_bossFrom - d; }
        paid += SmGapStep(g, c, T, use, atk, ifr, d, g_noPos ? 0 : pl, g_noPos ? 0 : b, land);
        if (land) g_pct = SmGapPct(g, c, use);
        T += DT;
    }
    return paid;
}
int main(void) {
    SmGapCfg c; SmGapCfgDefaults(&c);
    CHECK(c.on && c.farCm == 500 && c.closedCm == 250 && c.ms == 2000 && c.followMs == 300 && c.pct == 200);
    SmGap g = {0};
    // 1. DoP 16:59:50: a martial art started 6.55 m away (wind-up segment chained in the same use) lands at 3.6 m: Gap Closer!
    Seg(&g, &c, 1, 200, 640.f, 655.f, -1, -1, 0);
    CHECK(Seg(&g, &c, 2, 700, 655.f, 364.f, 450, 384 + 300, 0) == 1 && g_pct == 200);
    // 2. DoP 17:03:22: a dodge forward 5.72 -> 2.66 m, small runs, then an attack started 2.16 m away lands: NOT one
    SmGapReset(&g); T += 3000;
    Seg(&g, &c, 10, 184, 572.f, 266.f, -1, -1, 150);
    Seg(&g, &c, 11, 167, 266.f, 264.f, -1, -1, 0);
    Seg(&g, &c, 12, 100, 228.f, 221.f, -1, -1, 0);
    CHECK(Seg(&g, &c, 13, 634, 216.f, 56.f, 150, 200, 0) == 0 && g_pct == 100);
    // 3. running in from 8 m (no attack) then an attack from 1.5 m: NOT one
    SmGapReset(&g); T += 3000;
    Seg(&g, &c, 20, 1200, 800.f, 150.f, -1, -1, 0);
    CHECK(Seg(&g, &c, 21, 500, 150.f, 100.f, 150, 200, 0) == 0);
    // 4. DoP 16:58:01: a dash attack from 6.27 m misses (window, no hit) ending at 1.79 m, the next attack starts at once and lands: Gap Closer!
    SmGapReset(&g); T += 3000;
    Seg(&g, &c, 30, 634, 627.f, 179.f, 200, -1, 0);
    CHECK(Seg(&g, &c, 31, 600, 174.f, 45.f, 150, 200, 0) == 1 && g_pct == 200);
    // 5. ... the same, but a dodge between them: NOT one
    SmGapReset(&g); T += 3000;
    Seg(&g, &c, 40, 634, 627.f, 179.f, 200, -1, 0);
    Seg(&g, &c, 41, 200, 179.f, 120.f, -1, -1, 150);
    CHECK(Seg(&g, &c, 42, 600, 120.f, 45.f, 150, 200, 0) == 0);
    // 6. ... the same, but a pause (walking / running) of 0.6 s before the next attack: NOT one
    SmGapReset(&g); T += 3000;
    Seg(&g, &c, 50, 634, 627.f, 179.f, 200, -1, 0);
    Seg(&g, &c, 51, 600, 179.f, 120.f, -1, -1, 0);
    CHECK(Seg(&g, &c, 52, 600, 120.f, 45.f, 150, 200, 0) == 0);
    // 7. a short transition run (83 ms) between the missed closer and the follow-up is fine
    SmGapReset(&g); T += 3000;
    Seg(&g, &c, 60, 634, 627.f, 179.f, 200, -1, 0);
    Seg(&g, &c, 61, 83, 179.f, 175.f, -1, -1, 0);
    CHECK(Seg(&g, &c, 62, 600, 175.f, 45.f, 150, 200, 0) == 1);
    // 8. a ranged attack from far away that lands far away: NOT one (and not its later hits)
    SmGapReset(&g); T += 3000;
    CHECK(Seg(&g, &c, 70, 800, 900.f, 890.f, 200, 300, 0) == 0 && g_pct == 100);
    // 9. the closing attack itself took over GapCloserMs to land: NOT one
    SmGapReset(&g); T += 3000;
    CHECK(Seg(&g, &c, 80, 2600, 700.f, 100.f, 300, 2300, 0) == 0);
    // 10. started at 4.8 m: NOT one; unknown distance: NOT one
    SmGapReset(&g); T += 3000;
    CHECK(Seg(&g, &c, 90, 600, 480.f, 100.f, 150, 300, 0) == 0);
    CHECK(Seg(&g, &c, 91, 600, -1.f, -1.f, 150, 300, 0) == 0);
    // 11. two attacks that both miss after the far one, then a hit: NOT one (only the very next attack)
    SmGapReset(&g); T += 3000;
    Seg(&g, &c, 100, 634, 627.f, 179.f, 200, -1, 0);
    Seg(&g, &c, 101, 400, 179.f, 150.f, 150, -1, 0);
    CHECK(Seg(&g, &c, 102, 600, 150.f, 45.f, 150, 200, 0) == 0);
    // 13. human 2026-11-30: the BOSS rushes in from 7 m to 3 m while the player attacks in place: NOT one
    SmGapReset(&g); T += 3000; g_bossFrom = 800.f;
    CHECK(Seg(&g, &c, 120, 700, 700.f, 300.f, 300, 400, 0) == 0 && g_pct == 100 && g.lastMoveCm < 1.f);
    // 14. ... and a missed far attack while the boss rushes in, then a follow-up that lands: NOT one
    SmGapReset(&g); T += 3000;
    Seg(&g, &c, 130, 634, 627.f, 179.f, 200, -1, 0);
    CHECK(Seg(&g, &c, 131, 600, 174.f, 45.f, 150, 200, 0) == 0);
    g_bossFrom = -1.f;
    // 15. positions unknown: NOT one (the player's own approach cannot be checked)
    SmGapReset(&g); T += 3000; g_noPos = 1;
    CHECK(Seg(&g, &c, 140, 700, 655.f, 364.f, 450, 684, 0) == 0);
    g_noPos = 0;
    // 16. the player runs in 3 m with the attack while the boss backs off 1 m: still one (only the player's own movement counts)
    SmGapReset(&g); T += 3000;
    {   float pl[2], b[2]; int paid = 0;
        for (double a = 0; a < 700; a += DT) {
            const float f = (float)(a / 700); pl[0] = 600.f - 300.f * f; pl[1] = 0.f; b[0] = -100.f * f; b[1] = 0.f;
            const int land = a >= 600 && a < 600 + DT;
            paid += SmGapStep(&g, &c, T, 150, a >= 300, 0, pl[0] - b[0], pl, b, land); T += DT;
        }
        CHECK(paid == 1 && g.lastMoveCm >= 250.f);
    }
    // 12. GapCloserPct 100 = off
    SmGapReset(&g); c.pct = 100; T += 3000;
    CHECK(Seg(&g, &c, 110, 700, 655.f, 300.f, 300, 400, 0) == 0 && g_pct == 100);
    (void)g_paid;
    printf("style_gap_test: all %d checks passed\n", g_checks);
    return 0;
}

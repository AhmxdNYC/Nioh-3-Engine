// human 2026-12-07 Arts Proficiency tracker (common/ap_track_calc.h). Run by artsproficiency/build.bat.
#undef NDEBUG
#include <assert.h>
#include <string.h>
#include "../ap_track_calc.h"
static float F(double sec) { return (float)(sec * 60.0); }
int main(void) {
    ApTrack a; ApReset(&a); char l[AP_LINES][48];
    assert(ApStep(&a, 0, 0, 0) == 0 && !a.active && ApPct10(&a, AP_STEP_MS, AP_STEP_PCT10) == 0);
    // a chain: starts, levels from the martial art count, 25 s long
    assert(ApStep(&a, 1, F(0.03), 0) == 1 && a.active && a.level == 1 && a.chains == 1);
    for (int i = 1; i <= 250; ++i) ApStep(&a, 1, F(i * 0.1), i < 100 ? 2 : 9);
    assert(a.level == 6);                                     // capped at 6
    assert(a.chainMs > 24999 && a.chainMs < 25001);
    assert(ApPct10(&a, AP_STEP_MS, AP_STEP_PCT10) == 30);     // 2 full 10 s steps = +3.0 %
    assert(a.longestMs > 24999 && a.totalMs > 24900);
    ApLines(&a, 30, l);
    assert(!strcmp(l[0], "Arts Proficiency ON") && !strcmp(l[1], "Level   [######] 6 / 6") && !strcmp(l[2], "Uptime  25.0 s") && !strcmp(l[5], "Points  x1.030"));
    assert(ApStep(&a, 0, 0, 0) == -1 && !a.active && a.level == 0 && ApPct10(&a, AP_STEP_MS, AP_STEP_PCT10) == 0);
    // a second, shorter chain: longest stays, total adds
    for (int i = 0; i <= 50; ++i) ApStep(&a, 1, F(i * 0.1), 0);
    assert(a.chains == 2 && a.longestMs > 24999 && a.longestMs < 25001 && a.totalMs > 29900 && a.totalMs < 30100);
    assert(ApPct10(&a, AP_STEP_MS, AP_STEP_PCT10) == 0);      // 5 s: no step yet
    // run reset during a chain: the chain keeps going, longest counts from the reset
    ApRunReset(&a);
    assert(a.longestMs == 0 && a.totalMs == 0 && a.chains == 1 && a.active);
    for (int i = 51; i <= 120; ++i) ApStep(&a, 1, F(i * 0.1), 1);
    assert(a.longestMs > 6999 && a.longestMs < 7001 && a.totalMs > 6900 && a.totalMs < 7100);
    assert(ApPct10(&a, AP_STEP_MS, AP_STEP_PCT10) == 15);     // the multiplier uses the whole chain (12 s)
    // the object's clock restarting without a gap = a new chain
    assert(ApStep(&a, 1, F(0.02), 0) == 1 && a.chains == 2 && a.chainMs < 100);
    // a stall: a big clock jump is not added to the total
    { const double t0 = a.totalMs; ApStep(&a, 1, F(30.0), 0); assert(a.totalMs == t0 && a.chainMs > 29999); }
    // garbage frames
    ApStep(&a, 1, 0.0f / 0.0f, 0); assert(a.active);
    ApReset(&a); ApLines(&a, 0, l);
    assert(!strcmp(l[0], "Arts Proficiency off") && !strcmp(l[1], "Level   [------] 0 / 6") && !strcmp(l[2], "Uptime  0.0 s") && !strcmp(l[5], "Points  x1.000"));
    // batch F: the panel's own boss fight start = the boss HP bar going from no boss to a boss
    { int p = 0; assert(ApBossBarEdge(&p, 0) == 0); assert(ApBossBarEdge(&p, 1) == 1); assert(ApBossBarEdge(&p, 2) == 0);
      assert(ApBossBarEdge(&p, 0) == 0 && p == 0); assert(ApBossBarEdge(&p, -1) == 0 && p == 0); assert(ApBossBarEdge(&p, 2) == 1); }
    return 0;
}

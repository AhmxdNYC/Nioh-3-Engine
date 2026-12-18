// human 2026-12-10 crouch cancel trainer (crouch_cancel.h). Build: py -m ziglang cc -std=c11 -Wall -UNDEBUG tests/crouch_cancel_test.c -o build/t/crouch_cancel_test.exe
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../training/crouch_cancel.h"
static int checks;
#define CHECK(x) do { assert(x); ++checks; } while (0)
// one tick every 1000/60 ms
static double T;
static int step(CcTrain* c, const SmTmtmCfg* g, uint32_t act, int hits, int frames) { int r = 0; for (int i = 0; i < frames; ++i) { const int k = CcStep(c, g, T, act, hits, CC_TIMEOUT_MS); if (k) r = k; T += 1000.0 / 60; } return r; }
int main(void) {
    SmTmtmCfg g; SmTmtmCfgDefaults(&g); CcTrain c; CcReset(&c); char l[CC_LINES][48];
    CcLines(&c, l); CHECK(!strcmp(l[1], "Last     --") && !strcmp(l[2], "Best     --") && !strcmp(l[6], "Recent   --"));
    // attack, seal throw 1 frame, crouch 7 frames, attack that opens a window 3 frames later -> 7 frames
    T = 1000; step(&c, &g, 0x61D7, 1, 20); step(&c, &g, 0x28FD, 0, 1); CHECK(c.inThr);
    step(&c, &g, 0x830, 0, 7); CHECK(c.waiting && c.tries == 1);
    CHECK(step(&c, &g, 0x61D8, 0, 3) == 0 && c.waiting);  // wind-up, no window yet
    CHECK(step(&c, &g, 0x61D8, 1, 1) == 1 && !c.waiting);
    CHECK(c.last == 7 && c.best == 7 && c.n == 1 && c.lastMs >= 116 && c.lastMs <= 117);
    CcLines(&c, l); CHECK(!strcmp(l[1], "Last     7 f  (117 ms)") || !strcmp(l[1], "Last     7 f  (116 ms)"));
    // a stand-up action with no window in between does not end the wait: crouch 4, stand 2 (no window), attack -> 6
    step(&c, &g, 0x2, 0, 5); step(&c, &g, 0x28FD, 0, 1); step(&c, &g, 0x830, 0, 4); step(&c, &g, 0x6EF, 0, 2);
    CHECK(step(&c, &g, 0x61D7, 1, 1) == 1 && c.last == 6 && c.best == 6 && c.n == 2);
    // crouch family ids in a row are one crouch: 0x830 2 + 0x82A 3 -> 5
    step(&c, &g, 0x2, 0, 5); step(&c, &g, 0x28FD, 0, 1); step(&c, &g, 0x830, 0, 2); step(&c, &g, 0x82A, 0, 3);
    CHECK(step(&c, &g, 0x61D7, 1, 1) == 1 && c.last == 5 && c.best == 5);
    // a real summon (throw continues) is not a crouch cancel
    step(&c, &g, 0x2, 0, 5); step(&c, &g, 0x28FD, 0, 5); step(&c, &g, 0x28FB, 0, 5); step(&c, &g, 0x830, 0, 3);
    CHECK(!c.waiting && step(&c, &g, 0x61D7, 1, 1) == 0 && c.n == 3);
    // a crouch long after the throw (throw ran 5 frames = 83 ms > 60) is not a cancel
    step(&c, &g, 0x2, 0, 5); step(&c, &g, 0x28FD, 0, 5); step(&c, &g, 0x830, 0, 3); CHECK(!c.waiting);
    // no attack within the timeout -> one miss
    step(&c, &g, 0x2, 0, 5); step(&c, &g, 0x28FD, 0, 1); step(&c, &g, 0x830, 0, 2);
    CHECK(step(&c, &g, 0x830, 0, 100) == 2 && c.miss == 1 && !c.waiting);
    CcLines(&c, l); CHECK(!strcmp(l[1], "Last     no attack") && !strcmp(l[5], "No atk   1"));
    // an action that starts in time but never opens a window: miss once the hard limit passes
    step(&c, &g, 0x2, 0, 5); step(&c, &g, 0x28FD, 0, 1); step(&c, &g, 0x830, 0, 2);
    CHECK(step(&c, &g, 0x777, 0, 200) == 2 && c.miss == 2);
    // a new seal before any attack starts over (no miss)
    step(&c, &g, 0x2, 0, 5); step(&c, &g, 0x28FD, 0, 1); step(&c, &g, 0x830, 0, 2); step(&c, &g, 0x28FD, 0, 1); step(&c, &g, 0x831, 0, 9);
    CHECK(step(&c, &g, 0x61D7, 1, 1) == 1 && c.last == 9 && c.miss == 2 && c.n == 4);
    // no player (load / death) drops a wait silently
    step(&c, &g, 0x28FD, 0, 1); step(&c, &g, 0x830, 0, 2); step(&c, &g, 0, 0, 1); CHECK(!c.waiting && c.miss == 2);
    // stats: best 5, average (7+6+5+9)/4 = 6.8, recent newest first
    CcLines(&c, l);
    CHECK(!strcmp(l[2], "Best     5 f") && !strcmp(l[3], "Average  6.8 f") && !strcmp(l[4], "Count    4"));
    CHECK(!strcmp(l[6], "Recent   9 5 6 7"));
    for (int i = 0; i < 4; ++i) { step(&c, &g, 0x2, 0, 5); step(&c, &g, 0x28FD, 0, 1); step(&c, &g, 0x830, 0, 3); step(&c, &g, 0x61D7, 1, 1); }
    CcLines(&c, l); CHECK(!strcmp(l[6], "Recent   3 3 3 3 9") && c.best == 3);
    printf("crouch_cancel_test: all %d checks passed\n", checks);
    return 0;
}

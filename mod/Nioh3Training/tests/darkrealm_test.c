// darkrealm_test.c - DrPlan decisions (build: zig cc -O0 -UNDEBUG darkrealm_test.c).
#include <assert.h>
#include <stdio.h>
#include "../../training/darkrealm/darkrealm.h"
int main(void) {
    DrState s = {0}; DrAction a[DR_MAX]; DrBoss b[2] = {{0x100, 1, 0}, {0x200, 1, 1}};
    assert(DrPlan(&s, 0, 0, b, 2, 1000, a) == 0);                         // off: nothing, native sphere of 0x200 untouched
    int n = DrPlan(&s, 1, 0, b, 2, 1000, a);                              // on: enter 0x100; 0x200 already has its own sphere (not ours)
    assert(n == 1 && a[0].actor == 0x100 && a[0].op == DR_OP_ENTER);
    b[0].sphere = 1; assert(DrPlan(&s, 1, 0, b, 2, 2000, a) == 0);         // retry window
    n = DrPlan(&s, 1, 0, b, 2, 4100, a);                                  // ours, player outside -> re-centre
    assert(n == 1 && a[0].op == DR_OP_RECENTER);
    assert(DrPlan(&s, 1, 1, b, 2, 8000, a) == 0);                         // inside: nothing
    b[0].sphere = 0; n = DrPlan(&s, 1, 1, b, 2, 8000, a);                 // boss's leave event dropped it -> enter again
    assert(n == 1 && a[0].op == DR_OP_ENTER);
    b[0].sphere = 1; n = DrPlan(&s, 0, 1, b, 2, 9000, a);                 // toggle off: release only ours
    assert(n == 1 && a[0].actor == 0x100 && a[0].op == DR_OP_RELEASE && s.n == 0);
    DrState t = {0}; DrBoss d[1] = {{0x300, 0, 0}};
    assert(DrPlan(&t, 1, 0, d, 1, 1000, a) == 0);                         // dead boss: never touched
    // NIT #158152: idle only when OFF, never ON, and nothing of ours left to release
    DrState u = {0}; assert(DrIdle(&u, 0) && !DrIdle(&u, 1));
    DrBoss e[1] = {{0x400, 1, 0}}; DrPlan(&u, 1, 0, e, 1, 1000, a); assert(!DrIdle(&u, 0));  // ours live: OFF must still run once to release
    e[0].sphere = 1; assert(DrPlan(&u, 0, 0, e, 1, 2000, a) == 1 && a[0].op == DR_OP_RELEASE && DrIdle(&u, 0));  // released -> idle from now
    // log-spam fix #158152: a ring keeps recording after 32 actors (the old fixed list logged every tick after the 33rd)
    uint64_t ring[4] = {0}; int nx = 0;
    assert(DrSeenAdd(ring, 4, &nx, 1) && !DrSeenAdd(ring, 4, &nx, 1));
    for (uint64_t k = 2; k <= 40; ++k) assert(DrSeenAdd(ring, 4, &nx, k));
    assert(!DrSeenAdd(ring, 4, &nx, 40) && !DrSeenAdd(ring, 4, &nx, 37));  // recent ones stay quiet
    puts("darkrealm_test PASS"); return 0;
}

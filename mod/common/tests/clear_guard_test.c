// clear_guard_test.c - common/clear_guard.h: which "mission cleared" calls of the game are skipped, and that nothing of the player's own ever is.
#include <stdio.h>
#include "../clear_guard.h"
static int g_n, g_f;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_f; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
enum { HOME = 0x1111, A = 0x34, C = 0x35, STORY = 0x36 };
static CgState s; static uint32_t t;
static int For(uint32_t ms, uint32_t run, int quiet) { int r = CG_NONE; for (const uint32_t e = t + ms; t < e;) { t += 250; const int x = CgStep(&s, t, 1, run, quiet); if (x) r = x; } return r; }
static void Start(void) { CgEnd(&s); CgArm(&s, A, 0, t); }
int main(void) {
    t = 1000;
    CHECK(!CgBeaten(1, 0) && CgBeaten(1, 1) && !CgBeaten(1, 2) && CgBeaten(1, 0xFF) && !CgBeaten(0, 0xFF));  // not readable = not beaten: guarded
    for (uint32_t m = 0; m < 4; ++m) CHECK(!CgSkips(&s, m));                                                 // nothing started, nothing skipped, 0 is no mission
    Start(); CHECK(CgSkips(&s, A) && !CgSkips(&s, HOME) && !CgSkips(&s, STORY) && !CgSkips(&s, 0));
    CHECK(For(20000, HOME, 1) == CG_NONE && For(5000, 0, 0) == CG_NONE && For(1000, A, 0) == CG_RUNS && For(600000, A, 1) == CG_NONE && CgSkips(&s, A));
    CHECK(For(60000, 0, 0) == CG_NONE && For(1000, HOME, 1) == CG_NONE && CgSkips(&s, A));                    // a retry: a load, and another name for a moment
    CHECK(For(500, A, 1) == CG_NONE && For(2500, HOME, 1) == CG_NONE && CgSkips(&s, A));                       // the moment is counted anew
    CHECK(For(2000, HOME, 1) == CG_LEFT && !CgSkips(&s, A) && !s.mission);                                    // home: that mission for real is the player's own
    Start(); For(1000, A, 1); CHECK(For(4000, STORY, 1) == CG_LEFT && !CgSkips(&s, A) && !CgSkips(&s, STORY));  // or into another real one
    Start(); For(1000, A, 1); CgEnd(&s); CHECK(!CgSkips(&s, A) && For(9000, A, 1) == CG_NONE && !CgSkips(&s, A));  // put back, or the title: over at once
    Start(); CHECK(For(179000, HOME, 1) == CG_NONE && For(5000, HOME, 1) == CG_NEVER && !CgSkips(&s, A));      // never began
    Start(); CHECK(For(400000, HOME, 0) == CG_NONE && CgSkips(&s, A));                                        // a start still on its way stays guarded
    for (int i = 0; i < 40; ++i) { t += 250; CHECK(CgStep(&s, t, 0, 0, 1) == CG_NONE); } CHECK(CgSkips(&s, A));  // not readable ends nothing
    // the next boss from inside: both missions until the new one runs, then only that one
    Start(); For(1000, A, 1); CgArm(&s, C, 0, t); CHECK(CgSkips(&s, A) && CgSkips(&s, C) && !CgSkips(&s, HOME));
    CHECK(For(3000, A, 1) == CG_NONE && CgSkips(&s, A) && For(500, C, 0) == CG_RUNS && !CgSkips(&s, A) && CgSkips(&s, C));
    Start(); For(1000, A, 1); CgArm(&s, C, 0, t); CHECK(For(200000, A, 1) == CG_NONE && CgSkips(&s, A) && !CgSkips(&s, C) && For(4000, HOME, 1) == CG_LEFT);  // that start came to nothing
    Start(); For(1000, A, 1); CgArm(&s, C, 0, t); CgArm(&s, STORY, 0, t); CHECK(CgSkips(&s, A) && !CgSkips(&s, C) && CgSkips(&s, STORY));  // changed the pick before it began
    Start(); For(1000, A, 1); s.skipped = 3; CgArm(&s, A, 0, t); CHECK(!s.prev && !s.skipped && CgSkips(&s, A) && For(500, A, 0) == CG_RUNS);  // the same one again
    printf("%s clear_guard_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    return g_f != 0;
}

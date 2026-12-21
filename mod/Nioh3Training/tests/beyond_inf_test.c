// human 2026-12-15: Beyond Infinity timing trainer (beyond_inf.h), offline.
//   py -m ziglang cc -target x86_64-windows-gnu -O0 -UNDEBUG tests/beyond_inf_test.c -o build/beyond_inf_test.exe && build/beyond_inf_test.exe
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../../training/beyond_inf.h"
static int g_n, g_bad;
#define CHECK(x) do { ++g_n; if (!(x)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static double T; static uint64_t R;
// feed `ms` of ticks (16 ms) of act, a new run at the first tick; presses at the given offsets (ms from the run start, -1 = none)
static int Run(BifTrain* b, const BifCfg* c, uint32_t act, double ms, const double* pr, int npr, int* evs, int* ks) {
    ++R; int first = 1, ev0 = 0;
    const double t0 = T;
    for (double e = 0; e < ms; e += 16, T += 16) {
        int n = 0; for (int i = 0; i < npr; ++i) if (pr[i] >= e && pr[i] < e + 16) ++n;
        int k; const int ev = BifStep(b, c, T, act, R, n, &k);
        if (first) { ev0 = ev; if (evs) *evs = ev; if (ks) *ks = k; first = 0; }
    }
    (void)t0; return ev0;
}
int main(void) {
    BifCfg c; BifCfgDefaults(&c); BifTrain b; BifReset(&b); int ev, k;
    T = 1000;
    // a perfect chain (the user's 12:49:54 timings), a press in each section
    const double p0[1] = {700}, p1[1] = {500}, p2[1] = {450}, p3[1] = {500};
    CHECK(Run(&b, &c, 25411, 1417, p0, 1, 0, 0) == BIF_EV_START && b.sec == 0 && b.tries == 1);
    CHECK(Run(&b, &c, 25419, 1017, p1, 1, &ev, &k) == BIF_EV_GOOD && k == 0 && b.cur.res[0] == BIF_R_GOOD && b.cur.press[0] >= 688 && b.cur.press[0] <= 704);
    CHECK(Run(&b, &c, 25420, 917, p2, 1, 0, &k) == BIF_EV_GOOD && k == 1);
    CHECK(Run(&b, &c, 25421, 1000, p3, 1, 0, &k) == BIF_EV_GOOD && k == 2);
    CHECK(Run(&b, &c, 25422, 1784, 0, 0, 0, &k) == BIF_EV_PERFECT && k == 3 && b.perfects == 1 && b.streak == 1 && b.hist[0] == 'P');
    CHECK(b.last.perfect && b.last.done && b.last.res[3] == BIF_R_GOOD && b.goodN[0] == 1 && b.goodN[3] == 1 && b.goodDur[3] >= 990);
    { char l[BIF_LINES][64]; BifLines(&b, 1, l); CHECK(strstr(l[0], "perfect 1/1") && strstr(l[5], "PERFECT") && strstr(l[1], "GOOD") && strstr(l[6], "P")); }
    CHECK(Run(&b, &c, 2000, 300, 0, 0, 0, 0) == BIF_EV_NONE && b.sec == -1);  // finisher over, idle
    // a late 4th press: bad finisher 25416, learned as late
    const double p3l[1] = {1055};  // the real late press 4 (log 19:29:57)
    Run(&b, &c, 25411, 1417, p0, 1, 0, 0); Run(&b, &c, 25419, 1017, p1, 1, 0, 0); Run(&b, &c, 25420, 917, p2, 1, 0, 0); Run(&b, &c, 25421, 1117, p3l, 1, 0, 0);
    CHECK(Run(&b, &c, 25416, 1400, 0, 0, 0, &k) == BIF_EV_BAD && k == 3 && b.last.res[3] == BIF_R_BAD && b.streak == 0 && b.bestStreak == 1 && b.hist[0] == 'B');
    CHECK(b.badN[3] == 1 && !strcmp(BifSide(&b, 3, b.last.press[3]), "late"));
    { char l[BIF_LINES][64]; BifLines(&b, 1, l); CHECK(strstr(l[4], "BAD (late)") && strstr(l[5], "press 4 was late") && strstr(l[0], "perfect 1/2")); }
    // an early press 2 (25413 after press 1 in the log): bad at press 1 here is the 25413 transition from 25411
    const double p0e[1] = {200};
    Run(&b, &c, 25411, 1667, p0e, 1, 0, 0);
    CHECK(Run(&b, &c, 25413, 534, 0, 0, 0, &k) == BIF_EV_BAD && k == 0 && !strcmp(BifSide(&b, 0, 200), "early"));
    // stopped: another move after press 2
    Run(&b, &c, 25411, 1417, p0, 1, 0, 0); Run(&b, &c, 25419, 1017, p1, 1, 0, 0);
    CHECK(Run(&b, &c, 1749, 450, 0, 0, 0, &k) == BIF_EV_DROP && k == 1 && b.last.res[1] == BIF_R_DROP && b.hist[0] == 'D');
    { char l[BIF_LINES][64]; BifLines(&b, 1, l); CHECK(strstr(l[5], "press 2 far too early: the move ended") && strstr(l[6], "D B B P")); }
    // a start right after a start (the 12:49:56 single 25411): the first is dropped, the second counts as a new try
    const int tries = b.tries;
    Run(&b, &c, 25411, 300, 0, 0, 0, 0); CHECK(Run(&b, &c, 25411, 300, 0, 0, 0, &k) == BIF_EV_START && b.tries == tries + 2 && b.hist[0] == 'D');
    // the press on the section's first tick is not timed (it is the press that started it); extra presses are counted
    { BifTrain q; BifReset(&q); const double pp[3] = {0, 300, 350}; Run(&q, &c, 25411, 1417, pp, 3, 0, 0);
      CHECK(q.cur.press[0] >= 288 && q.cur.press[0] <= 304 && q.cur.extra[0] == 1); }
    // no input readable: chain still tracked from the actions
    { BifTrain q; BifReset(&q); Run(&q, &c, 25411, 1417, 0, 0, 0, 0); Run(&q, &c, 25419, 1017, 0, 0, 0, 0); Run(&q, &c, 25420, 917, 0, 0, 0, 0); Run(&q, &c, 25421, 1000, 0, 0, 0, 0);
      CHECK(Run(&q, &c, 25422, 500, 0, 0, 0, 0) == BIF_EV_PERFECT && q.goodN[0] == 0);
      char l[BIF_LINES][64]; BifLines(&q, 0, l); CHECK(strstr(l[1], "--") && strstr(l[6], "no button presses")); }
    // unrelated moves while idle: nothing
    { BifTrain q; BifReset(&q); CHECK(Run(&q, &c, 25419, 500, 0, 0, 0, 0) == BIF_EV_NONE && q.tries == 0 && q.sec == -1);
      CHECK(Run(&q, &c, 25416, 500, 0, 0, 0, 0) == BIF_EV_NONE && q.hist[0] == 0); }
    // fixed perfect windows (user's log): target = the window, early / late against it
    { BifTrain t; BifReset(&t); double lo, hi;
      CHECK(BifTarget(&t, 0, 0, &lo, &hi) == 1 && lo == 1284 && hi == 1418);
      CHECK(BifTarget(&t, 3, 0, &lo, &hi) == 1 && lo == 871 && hi == 983);
      CHECK(!strcmp(BifSide(&t, 1, 865), "early") && !strcmp(BifSide(&t, 1, 950), "") && !strcmp(BifSide(&t, 2, 938), "late"));
      char l[BIF_LINES][64]; BifLines(&t, 1, l); CHECK(strstr(l[5], "hits the green") && !strstr(l[5], "guess")); }
    // presses from the game's frames-held counters
    { uint32_t c[BIF_GAME_BTNS] = {0}, last[BIF_GAME_BTNS] = {0}; int id;
      CHECK(BifGamePresses(c, last, &id) == 0 && id == -1);
      c[5] = 1; CHECK(BifGamePresses(c, last, &id) == 1 && id == 5);          // 0 -> 1: a press
      c[5] = 4; CHECK(BifGamePresses(c, last, &id) == 0);                     // held: rising
      CHECK(BifGamePresses(c, last, &id) == 0);                               // key up: frozen
      c[5] = 1; c[9] = 2; CHECK(BifGamePresses(c, last, &id) == 2 && id == 5); // restart below the frozen value + a new one
      c[5] = 0; CHECK(BifGamePresses(c, last, &id) == 0); }
    // Talon (log 19:34): same layout, ids 126 lower; its own bad part 25288 after press 2
    { BifTrain t; BifReset(&t); int k2; const double q[1] = {1350}, q2[1] = {950}, q3[1] = {850}, q4[1] = {930};
      CHECK(Run(&t, &c, 25285, 1417, q, 1, 0, 0) == BIF_EV_START && t.base == 25285);
      CHECK(Run(&t, &c, 25293, 1018, q2, 1, 0, &k2) == BIF_EV_GOOD && k2 == 0);
      CHECK(Run(&t, &c, 25294, 917, q3, 1, 0, &k2) == BIF_EV_GOOD && k2 == 1);
      CHECK(Run(&t, &c, 25295, 1001, q4, 1, 0, &k2) == BIF_EV_GOOD && k2 == 2);
      CHECK(Run(&t, &c, 25296, 1901, 0, 0, 0, &k2) == BIF_EV_PERFECT && t.perfects == 1);
      Run(&t, &c, 25285, 1434, q, 1, 0, 0); Run(&t, &c, 25293, 1134, q2, 1, 0, 0);
      CHECK(Run(&t, &c, 25288, 1668, 0, 0, 0, &k2) == BIF_EV_BAD && k2 == 1 && t.hist[0] == 'B');
      CHECK(Run(&t, &c, 25419, 500, 0, 0, 0, 0) == BIF_EV_NONE); }  // a fists id outside a fists chain means nothing
    // Talon regular (log 19:36): 25247 -> 25255..25258 perfect, 25250 bad after press 2
    { BifTrain t; BifReset(&t); int k2; const double q[1] = {1350}, q2[1] = {950}, q3[1] = {850}, q4[1] = {930};
      Run(&t, &c, 25247, 1417, q, 1, 0, 0); Run(&t, &c, 25255, 1017, q2, 1, 0, 0); Run(&t, &c, 25256, 917, q3, 1, 0, 0); Run(&t, &c, 25257, 1001, q4, 1, 0, 0);
      CHECK(Run(&t, &c, 25258, 1901, 0, 0, 0, &k2) == BIF_EV_PERFECT && t.perfects == 1 && t.base == 25247);
      Run(&t, &c, 25247, 1434, q, 1, 0, 0); Run(&t, &c, 25255, 1134, q2, 1, 0, 0);
      CHECK(Run(&t, &c, 25250, 717, 0, 0, 0, &k2) == BIF_EV_BAD && k2 == 1); }
    // 19:48 log: a press far too early in part 1 ends the move (act 3): early, not late
    { BifTrain t; BifReset(&t); int k2; const double q[1] = {400};
      Run(&t, &c, 25285, 1984, q, 1, 0, 0);
      CHECK(Run(&t, &c, 3, 300, 0, 0, 0, &k2) == BIF_EV_DROP && k2 == 0);
      char l[BIF_LINES][64]; BifLines(&t, 1, l);
      CHECK(strstr(l[1], "ENDED (early)") && strstr(l[5], "far too early") && !strstr(l[1], "late")); }
    // 19:58 log: three presses in part 1 (217 ignored by the game, a later one counted): the latest is shown
    { BifTrain t; BifReset(&t); int k2; const double q[3] = {217, 700, 1350}, q2[1] = {950};
      Run(&t, &c, 25285, 1434, q, 3, 0, 0);
      CHECK(Run(&t, &c, 25293, 1018, q2, 1, 0, &k2) == BIF_EV_GOOD && k2 == 0 && t.cur.press[0] >= 1340 && t.cur.extra[0] == 2 && t.goodN[0] == 1); }
    printf(g_bad ? "beyond_inf_test: %d of %d checks FAILED\n" : "beyond_inf_test: all %d checks passed\n", g_bad ? g_bad : g_n, g_n);
    return g_bad != 0;
}

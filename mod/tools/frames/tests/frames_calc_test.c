// frames_calc_test.c - tools/frames/frames_calc.h (boss letters, needs, feed order). Offline.
#include <stdio.h>
#include "../frames_calc.h"
static int g_fail, g_n;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static void letters(void) {
    FrLetters m; FrLettersReset(&m); int out[30];
    int32_t a[] = {7, 9};
    CHECK(FrLettersStep(&m, a, 2, out) == 2 && out[0] == 0 && out[1] == 1);
    int32_t b[] = {9, 7};  // order changes: letters stay
    CHECK(FrLettersStep(&m, b, 2, out) == 2 && out[0] == 1 && out[1] == 0);
    int32_t c[] = {9, 12};  // 7 left: A frees, the new boss takes A
    CHECK(FrLettersStep(&m, c, 2, out) == 2 && out[0] == 1 && out[1] == 0);
    CHECK(FrLettersStep(&m, 0, 0, out) == 0 && !m.id[0] && !m.id[1]);  // nobody listed
    int32_t d[] = {5, 5, 0, -3};  // duplicates share one letter, bad ids get none
    CHECK(FrLettersStep(&m, d, 4, out) == 1 && out[0] == 0 && out[1] == 0 && out[2] == -1 && out[3] == -1);
    int32_t many[28]; for (int i = 0; i < 28; ++i) many[i] = 100 + i;
    FrLettersReset(&m);
    CHECK(FrLettersStep(&m, many, 28, out) == 26 && out[25] == 25 && out[26] == -1 && out[27] == -1);  // 26 letters, the rest wait
}
static void needs(void) {
    FrNeeds t; memset(&t, 0, sizeof t);
    CHECK(FrNeedAll(&t) == 0);
    CHECK(FrNeedSet(&t, "StyleMeter", 3) && FrNeedSet(&t, "Training", 2) && FrNeedAll(&t) == 3);
    CHECK(FrNeedSet(&t, "StyleMeter", 0) && FrNeedAll(&t) == 2);  // Style off: only Training's player need stays
    CHECK(FrNeedSet(&t, "Training", 0) && FrNeedAll(&t) == 0);
    CHECK(!FrNeedSet(&t, "", 1) && !FrNeedSet(&t, 0, 1));
    CHECK(FrNeedSet(&t, "FrameMeter", 1) && FrNeedSet(&t, "FrameMeter", 5) && FrNeedAll(&t) == 5);  // same owner twice = one entry
    char nm[8]; for (int i = 0; i < FR_NEEDS; ++i) { snprintf(nm, sizeof nm, "m%d", i); FrNeedSet(&t, nm, 1); }
    CHECK(!FrNeedSet(&t, "extra", 1));  // full
}
static void clock_holds(void) {  // the same table for "who holds the fight": the answer is everybody's together
    FrNeeds t; memset(&t, 0, sizeof t);
    CHECK(FrNeedSet(&t, "A", 1) && FrNeedSet(&t, "B", 1) && FrNeedAll(&t) == 1);
    CHECK(FrNeedSet(&t, "A", 3) && FrNeedAll(&t) == 3);  // A steps
    CHECK(FrNeedSet(&t, "A", 0) && FrNeedAll(&t) == 1);  // B still holds it
    CHECK(FrNeedSet(&t, "B", 0) && FrNeedAll(&t) == 0);
}
static void feeds(void) {
    FrFeeds t; memset(&t, 0, sizeof t); int o[FR_FEEDS];
    const int fm = FrFeedAdd(&t, 20), sc = FrFeedAdd(&t, 30), cap = FrFeedAdd(&t, 10), cc = FrFeedAdd(&t, 40), cap2 = FrFeedAdd(&t, 10);
    CHECK(FrFeedOrder(&t, o) == 5 && o[0] == cap && o[1] == cap2 && o[2] == fm && o[3] == sc && o[4] == cc);
    FrFeedRemove(&t, fm);
    CHECK(FrFeedOrder(&t, o) == 4 && o[0] == cap && o[2] == sc);
    const int again = FrFeedAdd(&t, 20);
    CHECK(again != fm && FrFeedOrder(&t, o) == 5 && o[2] == again);  // a removed handle is never reused
    FrFeedRemove(&t, 0); FrFeedRemove(&t, 99);  // ignored
    CHECK(FrFeedOrder(&t, o) == 5);
    // Combo Trials adds and removes one for every recording, every trial and every look at its page: that never fills the table
    for (int i = 0; i < 500; ++i) { const int h = FrFeedAdd(&t, 61); CHECK(h > again && FrFeedOrder(&t, o) == 6 && o[5] == h); FrFeedRemove(&t, h); FrFeedRemove(&t, h); }
    CHECK(FrFeedOrder(&t, o) == 5);
    const int a = FrFeedAdd(&t, 20), b = FrFeedAdd(&t, 20); FrFeedRemove(&t, a); FrFeedRemove(&t, again);
    const int c = FrFeedAdd(&t, 20); FrFeedRemove(&t, a);  // an old handle takes nobody else's place away; equal orders stay in add order
    CHECK(FrFeedOrder(&t, o) == 6 && o[2] == b && o[3] == c);
    int k = 6; while (FrFeedAdd(&t, 1)) ++k;
    CHECK(k == FR_FEEDS && FrFeedOrder(&t, o) == FR_FEEDS);
}
static void gone(void) {  // crash 2026-12-22 21:44:03: a boss removed since the list was made must not reach the probe or a meter
    uint64_t a[4] = {0x100, 0, 0x200, 0x300}; uint32_t c[4] = {1, 0, 2, 3}; const uint64_t live[3] = {0x300, 0x900, 0x100};
    FrDropGone(a, c, 4, live, 3);
    CHECK(a[0] == 0x100 && c[0] == 1 && !a[1] && !a[2] && !c[2] && a[3] == 0x300 && c[3] == 3);
    FrDropGone(a, c, 4, live, 0);  // table unreadable / empty: nobody
    CHECK(!a[0] && !a[3] && !c[0]);
}
int main(void) {
    letters(); needs(); clock_holds(); feeds(); gone();
    printf("frames_calc: %d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}

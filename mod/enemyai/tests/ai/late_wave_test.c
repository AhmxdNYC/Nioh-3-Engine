// late_wave_test.c - when the late ones come (ai/late_wave.h).
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../../ai/late_wave.h"
int main(void) {
    assert(!LwDue(4, 0) && !LwDue(4, 1) && LwDue(4, 2) && LwDue(5, 3) && !LwDue(5, 2) && LwDue(1, 1) && !LwDue(1, 0) && !LwDue(0, 0) && LwDue(3, 3));
    LwEnt w; memset(&w, 0, sizeof w); for (int i = 0; i < 40; ++i) LwJoin(&w, 100 + (uint64_t)(i % 36), 1); assert(w.nm == LW_M);   // nobody twice, never more than there is room for
    memset(&w, 0, sizeof w); LwJoin(&w, 1, 9); LwJoin(&w, 1, 9); LwJoin(&w, 1, 8); LwJoin(&w, 2, 9); assert(w.nm == 3);           // another enemy at the same address is another enemy
    w.m[0].st = 2; assert(LwDead(&w) == 1 && !LwDue(w.nm, LwDead(&w))); LwGone(&w, 1); assert(w.nm == 2 && LwDead(&w) == 1 && LwDue(w.nm, LwDead(&w)));   // one walked out of the world: two are left, one of them is dead
    for (int a = 0; a < LW_ADDS; ++a) for (int b = 0; b < a; ++b) assert(fabsf(LwAngle(90, a) - LwAngle(90, b)) >= 35.0f);         // at 15 m: 9 m apart
    puts("late_wave_test: ok"); return 0;
}

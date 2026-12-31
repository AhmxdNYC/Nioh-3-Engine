// dmg_boost_test.c - your damage x100, Shift + J (training/player/dmg_boost.h): the pure scaling rules
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <windows.h>
#include "../../training/player/dmg_boost.h"
int main(void) {
    assert(g_dmgx == 1);                                  // off at start, never loaded from the ini
    assert(DmgxScale(1000, 1, 1, 0) == 1000);             // off = untouched
    assert(DmgxScale(1000, 100, 1, 0) == 100000);         // the player's hit on an enemy
    assert(DmgxScale(1000, 100, 0, 0) == 1000);           // anyone else's hit (boss, summon, soul core) untouched
    assert(DmgxScale(1000, 100, 0, 1) == 1000);           // hits on the player untouched
    assert(DmgxScale(1000, 100, 1, 1) == 1000);           // the player's own hit on itself untouched
    assert(DmgxScale(0, 100, 1, 0) == 0 && DmgxScale(-5, 100, 1, 0) == -5);  // heals / zero untouched
    assert(DmgxScale(0x7FFFFFFF, 100, 1, 0) == 0x3FFFFFFF);  // no overflow
    assert(DmgxScaleKi(50.0f, 100, 1, 0) == 5000.0f && DmgxScaleKi(50.0f, 100, 0, 0) == 50.0f && DmgxScaleKi(50.0f, 100, 1, 1) == 50.0f);
    assert(DmgxScaleKi(1.0e6f, 100, 1, 0) == 1.0e7f);
    puts("dmg_boost_test: ok");
    return 0;
}

// human 2026-12-08 DPS meter (dps_meter.h). Build: py -m ziglang cc -std=c11 -Wall -UNDEBUG tests/dps_meter_test.c -o build/dps_meter_test.exe
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/dps_meter.h"
static DpsMeter d;  // big (ring): not on the stack
int main(void) {
    char l[DPS_LINES][48]; int checks = 0;
    DpsInit(&d);
    DpsLines(&d, 0, DPS_WIN_MS, l);
    assert(!strcmp(l[0], "DPS      0") && !strcmp(l[1], "Damage   0")); checks += 2;
    // one hit: counted over 1 s, not over 0 s
    assert(DpsHit(&d, 1000, 894, DPS_WIN_MS) == 1 && d.active && d.fights == 1); ++checks;
    assert(DpsValue(&d) > 893.9 && DpsValue(&d) < 894.1); ++checks;
    assert(DpsHit(&d, 1000, 0, DPS_WIN_MS) == 0 && d.hits == 1); ++checks;   // a 0 damage call is not a hit
    // 10 more hits of 1000 over 10 s: time = first to last hit
    for (int i = 1; i <= 10; ++i) assert(DpsHit(&d, 1000 + i * 1000, 1000, DPS_WIN_MS) == 0);
    assert(d.total == 10894 && d.hits == 11 && d.maxHit == 1000 && d.lastHit == 1000); ++checks;
    assert(DpsSpanMs(&d) == 10000.0 && DpsValue(&d) > 1089.3 && DpsValue(&d) < 1089.5); ++checks;
    // standing around after the last hit does not lower the DPS; the rolling window falls to 0
    DpsLines(&d, 11000, DPS_WIN_MS, l);
    assert(!strcmp(l[0], "DPS      1,089") && !strcmp(l[1], "Damage   10,894") && !strcmp(l[4], "Time     10.0 s")); checks += 3;
    assert(!strcmp(l[5], "Hits     11") && !strcmp(l[6], "Biggest  1,000") && !strcmp(l[7], "Last hit 1,000")); checks += 3;
    assert(!strcmp(l[8], "Last 5 s 1,000") && !strcmp(l[9], "Peak 5 s 1,000")); checks += 2;   // hits at 7..11 s = 5000 / 5 s
    DpsLines(&d, 20000, DPS_WIN_MS, l);
    assert(!strcmp(l[0], "DPS      1,089") && !strcmp(l[8], "Last 5 s 0") && !strcmp(l[9], "Peak 5 s 1,000")); checks += 3;
    // idle ends the fight, the numbers stay; the next hit starts a new fight
    assert(DpsIdle(&d, 11000 + DPS_IDLE_MS - 1, DPS_IDLE_MS) == 0 && d.active); ++checks;
    assert(DpsIdle(&d, 11000 + DPS_IDLE_MS, DPS_IDLE_MS) == 1 && !d.active && d.any); ++checks;
    DpsLines(&d, 30000, DPS_WIN_MS, l);
    assert(!strcmp(l[0], "DPS      1,089  (last fight)") && !strcmp(l[8], "Last 5 s 0")); checks += 2;
    assert(DpsHit(&d, 40000, 2500, DPS_WIN_MS) == 1 && d.fights == 2 && d.total == 2500 && d.hits == 1 && d.maxHit == 2500); ++checks;
    // a burst: peak window
    for (int i = 1; i <= 4; ++i) DpsHit(&d, 40000 + i * 250, 2500, DPS_WIN_MS);
    assert(d.peakWin == 12500.0 && DpsSpanMs(&d) == 1000.0 && DpsValue(&d) > 12499.9 && DpsValue(&d) < 12500.1); checks += 1;
    DpsLines(&d, 41000, DPS_WIN_MS, l);
    assert(!strcmp(l[8], "Last 5 s 2,500") && !strcmp(l[9], "Peak 5 s 2,500")); checks += 2;
    // Ki damage: same fight clock; a guarded hit (Ki only) extends the fight; KDPS over first..last hit
    DpsKi(&d, 41000, 300.f);
    assert(d.ki == 300.0 && DpsKiValue(&d) > 299.9 && DpsKiValue(&d) < 300.1); ++checks;
    DpsKi(&d, 42000, 100.5f);
    assert(DpsSpanMs(&d) == 2000.0 && d.hits == 5 && DpsKiValue(&d) > 200.2 && DpsKiValue(&d) < 200.3); ++checks;
    DpsLines(&d, 42000, DPS_WIN_MS, l);
    assert(!strcmp(l[2], "KDPS     200") && !strcmp(l[3], "Ki dmg   401")); checks += 2;
    assert(DpsKi(&d, 42000, 0.f) == 0 && DpsKi(&d, 42000, -5.f) == 0 && d.ki > 400.4 && d.ki < 400.6); ++checks;
    // death / load ends it
    assert(DpsEnd(&d) == 1 && !d.active && DpsEnd(&d) == 0); ++checks;
    // a Ki-only hit starts a fight too
    assert(DpsKi(&d, 50000, 80.f) == 1 && d.active && d.hits == 0 && d.total == 0 && d.ki == 80.0 && DpsKiValue(&d) == 80.0); ++checks;
    // more hits than the ring holds: the window still sums the newest ones
    DpsInit(&d);
    for (int i = 0; i < 1000; ++i) DpsHit(&d, i * 10.0, 1, DPS_WIN_MS);
    assert(d.hits == 1000 && d.total == 1000 && DpsWinSum(&d, 9990.0, 1000) == 100.0); ++checks;
    assert(DpsWinSum(&d, 9990.0, DPS_WIN_MS) == DPS_RING); ++checks;   // older ones dropped out of the ring
    DpsGroup(1234567, l[0], 48); assert(!strcmp(l[0], "1,234,567")); ++checks;
    printf("dps_meter_test: all %d checks passed\n", checks);
    return 0;
}

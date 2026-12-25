// pressure_test.c - pure part of src/pressure.h: gcc -O0 -Wall -Isrc tests/pressure_test.c -o /tmp/pr -lm
#define RX_PURE_ONLY
#include <stdio.h>
#include "../../ai/pressure.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    CK(PrStagPct(0, 8, 40) == 100 && PrStagPct(2, 8, 40) == 84 && PrStagPct(6, 8, 40) == 52 && PrStagPct(12, 8, 40) == 40 && PrStagPct(3, 0, 40) == 100 && PrStagPct(3, 8, 0) == 76 && PrStagPct(20, 20, 5) == 10);   // heat extra: stagger shrinks per heat, floored
    CK(PrBonusPts(0, 5, 40) == 0 && PrBonusPts(4, 5, 40) == 20 && PrBonusPts(12, 5, 40) == 40);   // Ki regen extra reuses the capped bonus
    PrCfg c = {2500, 3, 2, 6, 1800, 5000}; PrState s; memset(&s, 0, sizeof s);
    uint64_t t = 1000;
    for (int i = 1; i <= 2; ++i, t += 300) { PrHitPure(&s, &c, t); CK(s.heat == 0 && s.hits == i); }   // below StartHits: cold
    PrHitPure(&s, &c, t); t += 300; CK(s.heat == 1 && s.hits == 3);
    PrHitPure(&s, &c, t); t += 300; CK(s.heat == 1);
    PrHitPure(&s, &c, t); t += 300; CK(s.heat == 2 && s.hits == 5);
    for (int i = 0; i < 30; ++i, t += 200) PrHitPure(&s, &c, t);
    CK(s.heat == 6);                                         // capped at MaxHeat
    // quiet: heat holds while the string gap runs, then falls 1 per DecayMs
    PrDecayPure(&s, &c, t + 2000); CK(s.heat == 6);
    PrDecayPure(&s, &c, t + 4700); CK(s.heat == 6);                  // held for HoldMs (5 s)
    PrDecayPure(&s, &c, t + 5400); CK(s.heat == 5);                  // then falls
    const uint64_t t2 = t + 5400 + 1800; PrDecayPure(&s, &c, t2); CK(s.heat <= 4);
    for (uint64_t u = t2; u < t2 + 20000; u += 100) PrDecayPure(&s, &c, u);
    CK(s.heat == 0 && s.hits == 0);
    // a new string after a gap resets the hit count but keeps remaining heat
    memset(&s, 0, sizeof s); t = 5000;
    for (int i = 0; i < 9; ++i, t += 200) PrHitPure(&s, &c, t);
    const int h0 = s.heat; CK(h0 >= 3);
    t += 3000; PrHitPure(&s, &c, t); CK(s.hits == 1 && s.heat == h0);
    // percentages
    CK(PrAggPct(0, 25, 300) == 100 && PrAggPct(4, 25, 300) == 200 && PrAggPct(12, 25, 300) == 300 && PrAggPct(2, -90, 300) == 25);
    CK(PrChance(0, 15, 12, 95) == 0 && PrChance(1, 15, 12, 95) == 27 && PrChance(9, 15, 12, 95) == 95);
    CK(PrBonusPts(0, 3, 25) == 0 && PrBonusPts(4, 3, 25) == 12 && PrBonusPts(20, 3, 25) == 25);
    // move trace (deflect research, 2026-12-04 eve)
    CK(PrTraceWant(300, 500, 0x4E21, 0x4E86) == 1);          // enemy in range changed move -> one line
    CK(PrTraceWant(300, 500, 0x4E86, 0x4E86) == 0);          // same move -> nothing
    CK(PrTraceWant(600, 500, 0x4E21, 0x4E86) == 0);          // outside TraceCm
    CK(PrTraceWant(300, 500, 0x4E21, 0xFFFFFFFFu) == 0);     // unreadable act
    CK(PrTraceWant(-1, 500, 0x4E21, 0x4E86) == 0);           // no position
    CK(PrTraceWant(0, 0, 0xFFFFFFFFu, 0x61D2) == 1);         // player (always in range): first read logs
    { uint64_t ch[3] = {0, 0, 0}, se[3] = {0, 0, 0};
      CK(PrTraceSlot(ch, se, 3, 0xA) == 0); ch[0] = 0xA; se[0] = 10;
      CK(PrTraceSlot(ch, se, 3, 0xA) == 0);                  // same character keeps its slot
      CK(PrTraceSlot(ch, se, 3, 0xB) == 1); ch[1] = 0xB; se[1] = 20; ch[2] = 0xC; se[2] = 5;
      CK(PrTraceSlot(ch, se, 3, 0xD) == 2); }                // full: the one seen longest ago is reused
    printf(fails ? "pressure_test: %d FAILED\n" : "pressure_test: all ok\n", fails);
    return fails != 0;
}

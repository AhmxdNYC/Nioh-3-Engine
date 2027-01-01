// pursuit_test.c - pursuit.h: who stays on you and how long, who notices you. gcc -O1 -I. tests/ai/pursuit_test.c -lm
#include <stdio.h>
#include <string.h>
#include "../../ai/pursuit.h"
static int fails, n;
#define CK(c) do { ++n; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
#define S(t, aw, se, d, x) PqStep(&h, 1000u * (t), aw, se, d, x, 0, 0, 25000, 4500, 7000)
int main(void) {
    PqHold h; memset(&h, 0, sizeof h);
    CK(S(1, 0, 0, 500, 0) == PQ_NO && S(1, 1, 1, 1600, 0) == PQ_NO && S(1, 1, 0, 1400, 0) == PQ_NO);   // far off, or a wall between you: the game's own rules
    CK(S(2, 1, 1, 1400, 0) == PQ_ON && S(10, 1, 0, 4400, 500) == PQ_ON && S(27, 1, 0, 3000, 900) == PQ_ON && S(28, 1, 0, 3000, 900) == PQ_LOST);
    CK(S(29, 1, 1, 3000, 900) == PQ_NO && S(30, 1, 1, 1200, 900) == PQ_ON && h.x == 0);   // sees you again far off: not yet; near: again, and home is still where it began
    CK(S(31, 1, 1, 4600, 900) == PQ_FAR && S(32, 1, 1, 1000, 900) == PQ_ON && S(33, 1, 1, 1000, 7100) == PQ_HOME && !h.on);
    CK(S(34, 0, 0, 1000, 7100) == PQ_NO && S(35, 1, 1, 1000, 7100) == PQ_ON && h.x == 7100);   // he had forgotten you: a new fight, a new start
    CK(PqStep(&h, 36000, 1, 1, 500, 0, 0, 1, 25000, 4500, 7000) == PQ_SAFE && !h.on);
    memset(&h, 0, sizeof h); h.wave = 1; CK(S(1, 1, 0, 4000, 0) == PQ_ON && S(200, 1, 0, 4400, 20000) == PQ_ON && S(201, 1, 0, 4600, 20000) == PQ_FAR);   // an ambush: from the first moment, no home
    for (int t = 0, on = 0; t < 400; ++t) { if (!t) memset(&h, 0, sizeof h); const int r = S(t + 1, 1, t % 30 == 0, 900, 0); on += r == PQ_ON; if (t == 399) CK(on > 340); }   // a glimpse of you every 30 s
    memset(&h, 0, sizeof h); h.always = 1; CK(S(1, 0, 0, 500, 0) == PQ_NO && S(2, 1, 0, 4400, 0) == PQ_ON && S(300, 1, 0, 12000, 30000) == PQ_ON && PqStep(&h, 301000, 1, 0, 9000, 0, 0, 1, 25000, 4500, 7000) == PQ_ON);   // a battle scroll: no distance, no time, no home, no shrine
    CK(PqTerritory(0) == 0 && PqTerritory(1000) == 3000 && PqTerritory(-1) == -1);
    CK(PqOrdinary(1) && PqOrdinary(0) && PqOrdinary(6) && !PqOrdinary(5) && !PqOrdinary(0x2A) && !PqOrdinary(0x0B) && !PqOrdinary(0x11) && !PqOrdinary(0x3F) && !PqOrdinary(0xFF));
    CK(PqNear(1000, 0, 70, 500, 1, 1200) && !PqNear(1000, 0, 80, 500, 1, 1200) && PqNear(300, 0, 80, 500, 1, 1200) && !PqNear(300, 0, 90, 500, 1, 1200) && !PqNear(1300, 0, 0, 500, 1, 1200));
    CK(!PqNear(300, 0, 0, 200, 1, 1200) && !PqNear(300, 0, 0, 500, 0, 1200) && !PqNear(1000, 0, 0, 500, 0.5f, 1200) && PqNear(500, 0, 0, 500, 0.5f, 1200) && PqNear(1100, 0, 0, 500, 2, 1200) && !PqNear(1300, 0, 0, 500, 2, 1200));
    CK(PqNear(500, 450, 0, 500, 1, 1200) && !PqNear(500, 550, 0, 500, 1, 1200) && PqNear(1000, -590, 0, 500, 1, 1200) && !PqNear(1000, 610, 0, 500, 1, 1200) && !PqNear(500, 0, 0, 500, 1, 0));
    CK(PqBeside(500, 0, 1) && PqBeside(950, -300, 6) && !PqBeside(1100, 0, 1) && !PqBeside(400, 500, 1) && !PqBeside(400, 0, 0));   // a fight right beside him
    CK(PqHears(700, 0, 1500, 2000, 1) && !PqHears(900, 0, 1500, 2000, 1) && !PqHears(700, 400, 1500, 2000, 1) && !PqHears(700, 0, 1900, 2000, 1) && !PqHears(700, 0, 1500, 1000, 1) && !PqHears(700, 0, 1500, 2000, 4));
    printf("%d checks, %d failed\n", n, fails); return fails != 0;
}

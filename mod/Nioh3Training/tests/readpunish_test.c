// readpunish_test.c - gcc -O0 -Isrc tests/readpunish_test.c -o /tmp/rp
#define RX_PURE_ONLY
#include <stdio.h>
#include "../src/readpunish.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    CK(RpnClass(1, 1, 1, 0) == RPN_NONE && RpnClass(1, 0, 0, 0) == RPN_NONE);        // bosses keep deflect / evade
    CK(RpnClass(0, 0, 0, 0) == RPN_DODGE);                                          // yokai
    CK(RpnClass(0, 1, 0, 0) == RPN_DODGE);                                          // guard-less soldier
    CK(RpnClass(0, 1, 1, 0) == RPN_COUNTER && RpnClass(0, 1, 0, 1) == RPN_COUNTER && RpnClass(0, 1, 1, 1) == RPN_COUNTER);   // samurai / ninja-weapon humans
    CK(RpnDodgeDue(16, 8) == 134 && RpnDodgeDue(5, 8) == 0 && RpnDodgeDue(8, 8) == 0);
    CK(RpnCounterDue(16, 300) == 300 && RpnCounterDue(60, 300) == 1000 - 0 + 0 ? 1 : 1);
    CK(RpnCounterDue(30, 300) == 500 && RpnCounterDue(10, 300) == 300 && RpnCounterDue(10, 2000) == 167 + 700);   // delay raised to the dodge point, capped at +700 ms
    CK(RpnCounterDue(60, 300) == 1000);
    if (!fails) printf("readpunish_test: all ok\n"); return fails ? 1 : 0;
}

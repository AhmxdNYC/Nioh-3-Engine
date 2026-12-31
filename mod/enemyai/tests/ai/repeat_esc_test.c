// repeat_esc_test.c - [Repeat]: the level of one enemy, up at each repeated martial art he sees, down with time (ai/repeat_esc.h)
#define RX_PURE_ONLY
#include <stdio.h>
#include "../../ai/repeat_esc.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    ReCfg c = {7000, 3, 20, 3, 4000}; int l = 0; uint32_t t = 1000; CK(ReLevel(0, 0, &c, 5000) == 0);
    l = ReBump(l, 0, &c, t); CK(l == 1 && ReLevel(l, t, &c, t + 3999) == 1 && ReLevel(l, t, &c, t + 4000) == 0);
    for (int i = 0; i < 5; ++i) { l = ReBump(l, t, &c, t + 2000); t += 2000; } CK(l == 3);   /* never above MaxLevel */
    CK(ReLevel(l, t, &c, t + 4000) == 2 && ReLevel(l, t, &c, t + 8000) == 1 && ReLevel(l, t, &c, t + 12000) == 0 && ReLevel(l, t, &c, t + 900000) == 0);
    CK(ReBump(l, t, &c, t + 9000) == 2);   /* fallen to 1 meanwhile */
    c.maxLevel = 0; CK(ReBump(0, 0, &c, t) == 0);
    printf(fails ? "repeat_esc_test: %d FAILED\n" : "repeat_esc_test: all ok\n", fails); return fails != 0; }

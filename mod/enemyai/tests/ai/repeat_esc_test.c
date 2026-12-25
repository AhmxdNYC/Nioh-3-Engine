// repeat_esc_test.c - gcc -O0 -Isrc tests/repeat_esc_test.c -o /tmp/re
#define RX_PURE_ONLY
#include <stdio.h>
#include "../../ai/repeat_esc.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    ReCfg c = {7000, 10000, 3, 5, 20, 3, 4000}; ReState s; ReClear(&s);
    CK(!ReNote(&s, &c, 0x100, 1000) && !ReNote(&s, &c, 0x100, 2000));   // 1st and 2nd start: no read
    CK(ReNote(&s, &c, 0x100, 3000) && ReLevel(&s, &c, 3000) == 1 && ReAggPlus(&s, &c, 3000) == 20);   // 3rd = repetition, level 1
    CK(ReNote(&s, &c, 0x100, 4000) && ReLevel(&s, &c, 4000) == 2);   // keeps climbing
    CK(ReNote(&s, &c, 0x100, 5000) && ReNote(&s, &c, 0x100, 6000) && ReLevel(&s, &c, 6000) == 3);   // capped at MaxLevel
    CK(ReAggPlus(&s, &c, 6000) == 60);
    CK(ReLevel(&s, &c, 6000 + 4000) == 2 && ReLevel(&s, &c, 6000 + 8000) == 1 && ReLevel(&s, &c, 6000 + 12000) == 0);   // falls one level per HoldMs, never below 0
    // varied offence never escalates
    ReClear(&s); uint32_t t = 0; int any = 0; for (int i = 0; i < 12; ++i) { t += 700; any |= ReNote(&s, &c, 0x200 + i, t); } CK(!any && ReLevel(&s, &c, t) == 0);
    // a loop of 3 moves twice, then its next start = rotation
    ReClear(&s); t = 0; ReNote(&s, &c, 1, t += 600); ReNote(&s, &c, 2, t += 600); ReNote(&s, &c, 3, t += 600); ReNote(&s, &c, 1, t += 600); ReNote(&s, &c, 2, t += 600); ReNote(&s, &c, 3, t += 600);
    CK(ReNote(&s, &c, 1, t += 600) && ReLevel(&s, &c, t) >= 1);
    // old evidence outside the window does not count
    ReClear(&s); ReNote(&s, &c, 9, 0); ReNote(&s, &c, 9, 5000); CK(!ReNote(&s, &c, 9, 12000));
    // MaxLevel 0 = never any bonus
    c.maxLevel = 0; ReClear(&s); ReNote(&s, &c, 5, 0); ReNote(&s, &c, 5, 100); ReNote(&s, &c, 5, 200); CK(ReAggPlus(&s, &c, 200) == 0);
    printf(fails ? "repeat_esc_test: %d FAILED\n" : "repeat_esc_test: all ok\n", fails); return fails != 0;
}

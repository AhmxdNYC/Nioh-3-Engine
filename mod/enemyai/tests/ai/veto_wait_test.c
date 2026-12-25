// gcc -O0 -Wall -Isrc tests/veto_wait_test.c -o /tmp/vw
#include <stdio.h>
#include "../../ai/veto_wait.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    static VwState v; memset(&v, 0, sizeof v);
    // an enemy vetoed every 33 ms for 250 ms, then allowed: one wait of 250 ms, histogram bucket 0
    uint64_t t = 1000; for (int i = 0; i < 8; ++i, t += 33) CK(VwVeto(&v, 7, t, 600, 0, 1) == 0);
    VwAllow(&v, 7, t, 600); CK(v.cnt == 1 && v.max == 264); CK(v.b[0] == 1);
    // rule off (0): never bypasses however long
    memset(&v, 0, sizeof v); t = 5000; for (int i = 0; i < 100; ++i, t += 33) { CK(VwVeto(&v, 3, t, 600, 0, 1) == 0); }
    CK(v.bypass == 0);
    // rule on at 900 ms: fires once the stagger vetoes have run 900 ms, and only for stagger vetoes
    memset(&v, 0, sizeof v); t = 10000; int fired = 0; uint64_t t0 = t;
    for (int i = 0; i < 60; ++i, t += 33) { if (VwVeto(&v, 9, t, 600, 900, 1)) { fired = 1; CK(t - t0 >= 900); break; } }
    CK(fired && v.bypass == 1 && v.cnt == 1 && v.b[2] == 1);
    memset(&v, 0, sizeof v); t = 20000; for (int i = 0; i < 60; ++i, t += 33) { CK(VwVeto(&v, 9, t, 600, 900, 0) == 0); }   // cap veto: never lifted
    // a gap longer than staleMs starts a new wait (the enemy gave up in between)
    memset(&v, 0, sizeof v); VwVeto(&v, 4, 1000, 600, 900, 1); VwVeto(&v, 4, 1100, 600, 900, 1); CK(VwVeto(&v, 4, 3000, 600, 900, 1) == 0);
    // allow with no wait running records nothing; two enemies are tracked independently; table never overflows
    memset(&v, 0, sizeof v); VwAllow(&v, 1, 100, 600); CK(v.cnt == 0);
    for (uint64_t c = 1; c <= 200; ++c) VwVeto(&v, c, 1000 + c, 600, 900, 1); CK(v.cnt == 0);
    VwVeto(&v, 500, 5000, 600, 900, 1); VwVeto(&v, 501, 5100, 600, 900, 1); VwAllow(&v, 500, 5200, 600); VwAllow(&v, 501, 5400, 600); CK(v.cnt == 2 && v.max == 300);
    printf(fails ? "veto_wait_test: %d FAILED\n" : "veto_wait_test: all ok\n", fails); return fails != 0;
}

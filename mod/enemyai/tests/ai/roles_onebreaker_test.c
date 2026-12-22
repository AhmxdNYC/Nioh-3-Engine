// roles_test.c - one Breaker per group (2026-12-07). gcc -O0 -w -Isrc tests/roles_onebreaker_test.c
#define RX_PURE_ONLY
#include <stdio.h>
#include <string.h>
#include "../../ai/reactions.h"
#include "../../ai/roles.h"
int main(void) {
    int bk[8], nb = 0;   // flexible files whose primary is Breaker
    for (int f = 0; f < RX_NFILES && nb < 8; ++f) if (RoPrimary(f) == RO_BREAKER && !RoFixed(f)) bk[nb++] = f;
    if (nb < 2) { printf("need 2 flexible Breaker files, have %d\n", nb); return 1; }
    int fl[3] = {bk[0], bk[1], bk[nb > 2 ? 2 : 1]}, rl[3]; RoAssign(3, fl, rl);
    int c = 0; for (int i = 0; i < 3; ++i) c += rl[i] == RO_BREAKER;
    if (c != 1) { printf("FAIL: %d Breakers among 3 flexible Breaker files\n", c); return 1; }
    int f1[1] = {bk[0]}, r1[1]; RoAssign(1, f1, r1); if (r1[0] != RO_BREAKER) { printf("FAIL: lone Breaker lost its role\n"); return 1; }
    printf("roles_onebreaker_test: ok (%d flexible Breaker files)\n", nb); return 0;
}

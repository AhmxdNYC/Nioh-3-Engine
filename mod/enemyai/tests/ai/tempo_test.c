// tempo_test.c - gcc -O0 -Isrc tests/tempo_test.c -o /tmp/tp
#define RX_PURE_ONLY
#include <stdio.h>
#include "../../ai/tempo.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    CK(TpLullPct(0, 600, 60) == 0 && TpLullPct(599, 600, 60) == 0 && TpLullPct(600, 600, 60) == 60 && TpLullPct(5000, 600, 60) == 60 && TpLullPct(900, 600, 0) == 0);
    CK(TpPassiveLevel(0, 4000, 2000, 3) == 0 && TpPassiveLevel(3999, 4000, 2000, 3) == 0 && TpPassiveLevel(4000, 4000, 2000, 3) == 1);
    CK(TpPassiveLevel(5999, 4000, 2000, 3) == 1 && TpPassiveLevel(6000, 4000, 2000, 3) == 2 && TpPassiveLevel(8000, 4000, 2000, 3) == 3 && TpPassiveLevel(60000, 4000, 2000, 3) == 3);
    CK(TpPassiveLevel(9000, 4000, 2000, 0) == 0 && TpPassiveLevel(9000, 4000, 0, 2) == 2);
    if (!fails) printf("tempo_test: all ok\n"); return fails ? 1 : 0;
}

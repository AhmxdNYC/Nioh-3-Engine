// stun_test.c - ai/stun.h: what counts as stunned, only in a run, a wrong reading ends by itself.
#include <stdio.h>
#include "../../ai/stun.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    SuState s = {0};
    CK(SuMotion(30000) && SuMotion(30100) && SuMotion(39999) && !SuMotion(2063) && !SuMotion(2100) && !SuMotion(0) && !SuMotion(-1) && !SuMotion(41000) && !SuMotion(64000));
    CK(!SuStep(&s, 0, 30000, 1000) && SuStep(&s, 1, 30000, 1000) && SuStep(&s, 1, 30100, 3000) && !SuStep(&s, 1, 0, 3100) && SuStep(&s, 1, 30000, 3200));
    CK(SuStep(&s, 1, 30000, 11199) && !SuStep(&s, 1, 30000, 11200) && !SuStep(&s, 1, 30000, 60000) && !SuStep(&s, 1, 5, 60010) && SuStep(&s, 1, 30000, 60020));
    printf(fails ? "stun_test: %d FAILED\n" : "stun_test: OK\n", fails); return fails != 0;
}

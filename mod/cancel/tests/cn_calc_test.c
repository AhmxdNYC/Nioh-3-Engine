// cn_calc_test.c - Cancel's rules without the game: which actions count, the unchanged places, the state and its texts.
#include <stdio.h>
#include "../cn_calc.h"
static int bad;
#define CHECK(c) do { if (!(c)) { ++bad; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
int main(void) {
    int n = 0;
    for (unsigned a = 0; a < 65536; ++a) n += CnKind(a) >= 0;
    CHECK(n == 3);
    for (unsigned m = 0; m < 8; ++m) {
        CHECK(CnMask(m & 1, m >> 1 & 1, m >> 2) == m);
        CHECK(CnWants(CN_ACT_DODGE, m) == (int)(m & 1) && CnWants(CN_ACT_MIST, m) == (int)(m >> 1 & 1) && CnWants(CN_ACT_BLOCK, m) == (int)(m >> 2) && !CnWants(1051, m));
    }
    uint8_t b[CN_GATES] = {0};
    CHECK(!CnStock(b));
    memcpy(b, "\xFF\x90\x28\x01\0\0\x84\xC0\x0F\x84", 10);
    CHECK(!CnStock(b));
    memcpy(b + CN_GATE2, "\x80\x7D\x19\x02\x75\x16\x48\x8B\x06\x45\x8A\xC6\x48\x8B\xD5\x48\x8B\xCE\xFF\x90\xF0\0\0\0\x85\xC0\x74", 27);
    CHECK(CnStock(b));
    b[0] = 0xE9; CHECK(!CnStock(b)); b[0] = 0xFF;
    b[CN_GATE2] = 0xE9; CHECK(!CnStock(b));
    // the other Cancel mod wins over everything, then a missing place, then the switches
    CnIn i = {3, 0, 1, 0, 1, 1};
    CHECK(CnState(&i) == CNS_ON);
    i.player = 0; CHECK(CnState(&i) == CNS_NOPLAYER); i.player = 1;
    i.paused = 1; CHECK(CnState(&i) == CNS_PAUSED);
    i.mask = 0; CHECK(CnState(&i) == CNS_NONE); i.mask = 3; i.paused = 0;
    i.hook = 0; CHECK(CnState(&i) == CNS_WAIT); i.hook = -1; CHECK(CnState(&i) == CNS_REFUSED);
    i.places = 0; i.hook = 0; CHECK(CnState(&i) == CNS_WAIT); i.places = -1; CHECK(CnState(&i) == CNS_NOPLACE);
    i.other = 1; CHECK(CnState(&i) == CNS_OTHER);
    for (int s = 0; s < CNS_N; ++s) CHECK(!strncmp(CnTitle(s), "Status: ", 8) && strlen(CnTitle(s)) < 48 && CnWhy(s, 0)[0] && strlen(CnWhy(s, 0)) < 64 && strlen(CnWhy(s, 1)) < 64);
    CHECK(CnWhy(99, 0)[0] == 0 && CnWhy(0, 2)[0] == 0 && CnTitle(-1)[0]);
    printf("cn_calc_test: %s\n", bad ? "FAILED" : "PASS");
    return bad != 0;
}

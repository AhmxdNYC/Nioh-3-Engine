// solo_test.c - solo.h: which lone enemies are traps, when one is sprung. gcc -O1 -I. tests/ai/solo_test.c -lm
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../../ai/solo.h"
static int fails, n;
#define CK(c) do { ++n; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static uint32_t rs = 777; static uint32_t Rnd(void* p) { (void)p; rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs * 2654435761u >> 7; }
int main(void) {
    static const int M[5] = {0x96, 0xB1, 0x35, 0xE0, 0xEA}; uint8_t st[SO_NS]; int seen[SO_NS] = {0}, all = 0, bait = 0, gone = 0;
    for (int i = 0; i < SO_NS; ++i) { int k = 0; for (int m = 0; m < 5; ++m) k += kSoSpot[i].map == M[m]; CK(k == 1); for (int j = 0; j < i; ++j) CK(kSoSpot[i].pid != kSoSpot[j].pid); }
    for (int r = 0; r < 400; ++r) for (int m = 0; m < 5; ++m) { const int g = SoChoose(M[m], 50, 50, Rnd, 0, st); int k = 0;
        for (int i = 0; i < SO_NS; ++i) { if (!st[i]) continue; ++k; ++seen[i]; CK(kSoSpot[i].map == M[m]); bait += st[i] == SO_BAIT; gone += st[i] == SO_EMPTY; CK(st[i] == SO_BAIT || (st[i] == SO_EMPTY && !SoKeep(kSoSpot[i].key))); for (int j = 0; j < i; ++j) if (st[j]) CK(SoD2(i, (float)kSoSpot[j].x, (float)kSoSpot[j].z) >= SO_APART * SO_APART - 1e6f); }
        CK(k == g); all += g; }
    int never = 0, always = 0; for (int i = 0; i < SO_NS; ++i) { never += !seen[i]; always += seen[i] > 280; } CK(!never && !always);
    CK(SoChoose(0x96, 0, 50, Rnd, 0, st) == 0); { const int k = SoChoose(0x96, 100, 0, Rnd, 0, st); int e = 0; for (int i = 0; i < SO_NS; ++i) e += st[i] == SO_EMPTY; CK(k > 15 && !e); } CK(SoChoose(0x12, 100, 50, Rnd, 0, st) == 0);
    SoChoose(0x96, 100, 100, Rnd, 0, st); int a = -1; for (int i = 0; i < SO_NS && a < 0; ++i) if (st[i] == SO_EMPTY) a = i; CK(a >= 0); const float x = (float)kSoSpot[a].x, z = (float)kSoSpot[a].z;
    CK(SoNear(0x96, st, x + 4900, z, SO_NOADD, 1) >= 0 && SoNear(0xB1, st, x, z, SO_NOADD, 1) < 0); for (int i = 0; i < SO_NS; ++i) if (i != a) st[i] = 0; CK(SoNear(0x96, st, x + 4900, z, SO_NOADD, 1) == a && SoNear(0x96, st, x + 5100, z, SO_NOADD, 1) < 0); st[a] = SO_SPENT; CK(SoNear(0x96, st, x, z, SO_NOADD, 1) == a && SoNear(0x96, st, x, z, SO_NOADD, 0) < 0);
    CK(SoSprung(SO_EMPTY, 0, 0, 0, 1150, 0) && !SoSprung(SO_EMPTY, 0, 0, 0, 1250, 0) && !SoSprung(SO_EMPTY, 0, 0, 0, 500, 500) && !SoSprung(SO_NONE, 1, 1, 1, 100, 0) && !SoSprung(SO_SPENT, 1, 1, 1, 100, 0));
    CK(SoSprung(SO_BAIT, 1, 0, 0, 650, 0) && !SoSprung(SO_BAIT, 1, 0, 0, 750, 0) && SoSprung(SO_BAIT, 1, 1, 0, 1150, 0) && SoSprung(SO_BAIT, 1, 0, 1, 1150, 0) && !SoSprung(SO_BAIT, 1, 1, 1, 1250, 0) && SoSprung(SO_BAIT, 0, 0, 1, 1450, 0) && !SoSprung(SO_BAIT, 0, 0, 1, 1550, 0) && !SoSprung(SO_BAIT, 1, 1, 0, 300, -450));
    CK(SoFresh(300, 4600) && !SoFresh(600, 4600) && !SoFresh(100, 4400)); CK(SoMayGo(7100, 1) && !SoMayGo(6900, 1) && SoMayGo(3600, 0) && !SoMayGo(3400, 0));
    printf("%d checks, %d failed; %.1f traps on all five maps after a rest (%.1f bait, %.1f empty)\n", n, fails, all / 400.0, bait / 400.0, gone / 400.0); return fails != 0;
}

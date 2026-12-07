// elite_test.c - elite.h pure logic (roster table, picks, HP scale, camp spot). gcc -O0 -Wall -Isrc tests/elite_test.c -o /tmp/elt -lm && /tmp/elt
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "elite.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    // generated roster: unique non-zero ids, names set, never Kunimatsu / Kajiwara, at least 5 field bosses, Fuma (not a human boss row) absent
    int nf = 0;
    for (int i = 0; i < EL_N; ++i) {
        CK(kEl[i].chr > 1000 && kEl[i].chr < 0x10000000 && kEl[i].name[0]);
        for (int j = i + 1; j < EL_N; ++j) CK(kEl[i].chr != kEl[j].chr);
        CK(!strstr(kEl[i].name, "Kunimatsu") && !strstr(kEl[i].name, "Kajiwara") && !strstr(kEl[i].name, "Hiruko"));
        nf += kEl[i].field;
    }
    CK(EL_N >= 30 && nf >= 5 && nf < EL_N);
    for (int i = 0; i < EL_NCAMP; ++i) CK(kElCamp[i].records >= 3 && (kElCamp[i].cx != 0 || kElCamp[i].cz != 0) && kElCamp[i].stem[0]);
    // bases / pockets (2026-12-04): enemy bases always get 2-3 distinct bosses, host pockets roll by size, second boss only with a tier-legal partner
    { int nb = 0; for (int i = 0; i < EL_NCAMP; ++i) nb += kElCamp[i].area >= 2; CK(nb >= 40); }
    { int has238 = 0; for (int i = 0; i < EL_NCAMP; ++i) if (kElCamp[i].area >= 7) has238 = 1; CK(has238); }   // the Ikeda Ferry base (7 ENEMYAREA records) is a base
    { int c2 = 0, c3 = 0; for (uint32_t r = 0; r < 3000; ++r) { const int c = ElBaseCount(r, 2, 3); CK(c == 2 || c == 3); c2 += c == 2; c3 += c == 3; } CK(c2 > 1000 && c3 > 1000); }
    CK(ElBaseCount(5, 3, 2) == 3 && ElBaseCount(9, 1, 1) == 1);
    CK(ElSizePct(1, 30, 25, 20) == 0 && ElSizePct(2, 30, 25, 20) == 30 && ElSizePct(3, 30, 25, 20) == 25 && ElSizePct(4, 30, 25, 20) == 20 && ElSizePct(9, 30, 25, 20) == 20);
    { int f1 = -1, f2 = -1, n1 = -1, n2 = -1; for (int i = 0; i < EL_N; ++i) { if (kEl[i].field) { if (f1 < 0) f1 = i; else if (f2 < 0) f2 = i; } else { if (n1 < 0) n1 = i; else if (n2 < 0) n2 = i; } }
      CK(ElPairOk(f1, f2, 4) && ElPairOk(f1, n1, 4) && !ElPairOk(n1, n2, 4) && ElPairOk(n1, n2, 6)); }
    { uint32_t rng = 12345; int taken[3]; int n = 0; for (int k = 0; k < 3; ++k) { const int r = ElPickDistinct(&rng, 1, taken, n); for (int j = 0; j < n; ++j) CK(taken[j] != r); taken[n++] = r; } }
    { float ox, oz, ox2, oz2; ElSpotAng(0, 0, -1000, 0, 600, 0, &ox, &oz); CK(fabsf(ox - 600) < 1 && fabsf(oz) < 1); ElSpotAng(0, 0, -1000, 0, 600, 40, &ox2, &oz2); CK(fabsf(sqrtf(ox2 * ox2 + oz2 * oz2) - 600) < 1 && fabsf(oz2) > 100); }
    CK(EL_NPOCKET > 100); for (int i = 0; i < EL_NPOCKET; ++i) CK(kElPocket[i].size >= 2 && kElPocket[i].humans >= 1 && (kElPocket[i].cx != 0 || kElPocket[i].cz != 0));
    // HP scale
    CK(ElHpMax(41814, 100) == 41814 && ElHpMax(41814, 50) == 20907 && ElHpMax(1, 1) == 1 && ElHpMax(10, 1) == 1 && ElHpMax(1000, 2000) == 10000 && ElHpMax(0, 50) == 1);
    CK(ElHpMax(0xFFFFFFFFFFull, 100) == 0x7FFFFFFF);
    // picks: field-only never returns a non-field row; all reaches every row; deterministic by r
    int seen_nf = 0; unsigned char hit[EL_N] = {0};
    for (uint32_t r = 0; r < 5000; ++r) { const int a = ElPick(r, 0), b = ElPick(r, 1); if (!kEl[a].field) seen_nf = 1; CK(a >= 0 && a < EL_N && b >= 0 && b < EL_N); hit[b] = 1; }
    CK(!seen_nf); int all = 1; for (int i = 0; i < EL_N; ++i) all &= hit[i]; CK(all);
    CK(ElPick(7, 0) == ElPick(7, 0));
    // command arg: 1..N row, 0 random, > 1000 raw id (with / without a roster row), garbage rejected
    int row;
    CK(ElResolve(1, 0, 0, &row) == kEl[0].chr && row == 0); CK(ElResolve(EL_N, 0, 0, &row) == kEl[EL_N - 1].chr && row == EL_N - 1);
    CK(ElResolve(0, 3, 0, &row) == kEl[row].chr && row >= 0 && kEl[row].field);
    CK(ElResolve(kEl[4].chr, 0, 0, &row) == kEl[4].chr && row == 4); CK(ElResolve(826751, 0, 0, &row) == 826751 && row == -1);
    CK(ElResolve(-1, 0, 0, &row) == 0 && ElResolve(EL_N + 1, 0, 0, &row) == 0 && ElResolve(0x20000000ll, 0, 0, &row) == 0);
    CK(ElFindChr(kEl[7].chr) == 7 && ElFindChr(1) == -1);
    // camp spot: beyond the centre, away from the player
    float ox, oz; ElSpot(1000, 0, 0, 0, 600, &ox, &oz); CK(fabsf(ox - 1600) < 0.01f && fabsf(oz) < 0.01f);
    ElSpot(0, 500, 0, 0, 600, &ox, &oz); CK(fabsf(ox) < 0.01f && fabsf(oz - 1100) < 0.01f);
    ElSpot(5, 5, 5, 5, 600, &ox, &oz); CK(ox == 605 && oz == 5);   // player on the centre: any direction, no NaN
    // base reinforcements (2026-12-05): every base (area >= 2) has its own types, non-bases none; counts are pct of live, 1..max
    { int nb = 0; for (int i = 0; i < EL_NCAMP; ++i) { const int has = kElBaseTy[i][0] != 0; CK(has == (kElCamp[i].area >= 2)); nb += has;
          for (int k = 0; k < EL_BASETY; ++k) CK(kElBaseTy[i][k] < 0x10000000); }
      CK(nb == 64);
      CK(ElBaseAddCount(0, 50, 6) == 0 && ElBaseAddCount(1, 50, 6) == 1 && ElBaseAddCount(4, 50, 6) == 2 && ElBaseAddCount(5, 50, 6) == 3 && ElBaseAddCount(20, 50, 6) == 6 && ElBaseAddCount(20, 300, 12) == 12 && ElBaseAddCount(20, 300, 99) == 12);
      CK(ElBaseAddCount(7, 0, 6) == 0 && ElBaseAddCount(7, 50, 0) == 0);
      const uint32_t ty[3] = {11, 22, 0}; CK(ElBaseAddType(ty, 3, 0) == 11 && ElBaseAddType(ty, 3, 1) == 22 && ElBaseAddType(ty, 3, 2) == 11 && ElBaseAddType(ty, 3, 5) == 22);
      const uint32_t none[2] = {0, 0}; CK(ElBaseAddType(none, 2, 0) == 0); }
    printf(fails ? "elite_test: %d FAILED\n" : "elite_test: all ok (%d roster rows, %d field, %d camps)\n", fails ? fails : EL_N, nf, EL_NCAMP);
    return fails != 0;
}

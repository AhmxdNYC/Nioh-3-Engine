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
    // d152 adds kind: human adds with enough humans (or a lone human); yokai adds only for an all-yokai group (an unknown-type member blocks them)
    CK(ElAddsKind(0, 0, 0, 2, 1) == 0);
    CK(ElAddsKind(3, 2, 1, 2, 1) == 1 && ElAddsKind(1, 1, 0, 2, 1) == 1);
    CK(ElAddsKind(3, 0, 3, 2, 1) == 2 && ElAddsKind(1, 0, 1, 2, 1) == 2);
    CK(ElAddsKind(3, 0, 2, 2, 1) == 0);   // 22:06 log case: an unknown-type (possibly human) enemy in the group -> no yokai adds
    CK(ElAddsKind(2, 1, 1, 2, 1) == 0);   // mixed group with 1 human: neither (user 2026-12-13)
    CK(ElAddsKind(3, 0, 3, 2, 0) == 0);   // YokaiAdds off
    CK(ElFileHumanExtra(0xF18404FBu) && !ElFileHumanExtra(0x0D57172Fu));
    // generated roster: unique non-zero ids, names set, never Kunimatsu / Kajiwara, at least 5 field bosses, Fuma (not a human boss row) absent
    int nf = 0;
    for (int i = 0; i < EL_N; ++i) {
        CK(kEl[i].chr > 1000 && kEl[i].chr < 0x10000000 && kEl[i].name[0]);
        for (int j = i + 1; j < EL_N; ++j) CK(kEl[i].chr != kEl[j].chr);
        CK(!strstr(kEl[i].name, "Kunimatsu") && !strstr(kEl[i].name, "Kajiwara") && !strstr(kEl[i].name, "Hiruko"));
        nf += ElFieldOk(i);
    }
    CK(EL_N >= 30 && nf >= 5 && nf <= EL_N);   // 2026-12-08: field-eligible = tier 1 or 2 (kElTier), no longer the old 13-row flag
    for (int i = 0; i < EL_NCAMP; ++i) CK(kElCamp[i].records >= 3 && (kElCamp[i].cx != 0 || kElCamp[i].cz != 0) && kElCamp[i].stem[0]);
    // bases / pockets (2026-12-04): enemy bases always get 2-3 distinct bosses, host pockets roll by size, second boss only with a tier-legal partner
    { int nb = 0; for (int i = 0; i < EL_NCAMP; ++i) nb += kElCamp[i].area >= 2; CK(nb >= 40); }
    { int has238 = 0; for (int i = 0; i < EL_NCAMP; ++i) if (kElCamp[i].area >= 7) has238 = 1; CK(has238); }   // the Ikeda Ferry base (7 ENEMYAREA records) is a base
    { int c2 = 0, c3 = 0; for (uint32_t r = 0; r < 3000; ++r) { const int c = ElBaseCount(r, 2, 3); CK(c == 2 || c == 3); c2 += c == 2; c3 += c == 3; } CK(c2 > 1000 && c3 > 1000); }
    CK(ElBaseCount(5, 3, 2) == 3 && ElBaseCount(9, 1, 1) == 1);
    CK(ElSizePct(0, 30, 25, 20) == 0 && ElSizePct(1, 30, 25, 20) == 30 && ElSizePct(2, 30, 25, 20) == 30 && ElSizePct(3, 30, 25, 20) == 25 && ElSizePct(4, 30, 25, 20) == 20 && ElSizePct(9, 30, 25, 20) == 20);
    { int a1 = -1, a2 = -1, b1 = -1, b2 = -1; for (int i = 0; i < EL_N; ++i) { if (ElTier(i) == 1) { if (a1 < 0) a1 = i; else if (a2 < 0) a2 = i; } else if (ElTier(i) == 2) { if (b1 < 0) b1 = i; else if (b2 < 0) b2 = i; } }
      CK(a1 >= 0 && a2 >= 0 && b1 >= 0 && b2 >= 0 && ElPairOk(a1, a2, 4) && ElPairOk(a1, b1, 4) && ElPairOk(b1, b2, 4) && !ElPairOk(b1, b2, 3) && ElPairOk(b1, b2, 6)); }
    { uint32_t rng = 12345; int taken[3]; int n = 0; for (int k = 0; k < 3; ++k) { const int r = ElPickDistinct(&rng, 1, taken, n); for (int j = 0; j < n; ++j) CK(taken[j] != r); taken[n++] = r; } }
    { float ox, oz, ox2, oz2; ElSpotAng(0, 0, -1000, 0, 600, 0, &ox, &oz); CK(fabsf(ox - 600) < 1 && fabsf(oz) < 1); ElSpotAng(0, 0, -1000, 0, 600, 40, &ox2, &oz2); CK(fabsf(sqrtf(ox2 * ox2 + oz2 * oz2) - 600) < 1 && fabsf(oz2) > 100); }
    CK(EL_NPOCKET > 100); for (int i = 0; i < EL_NPOCKET; ++i) CK(kElPocket[i].size >= 2 && kElPocket[i].humans >= 1 && (kElPocket[i].cx != 0 || kElPocket[i].cz != 0));
    // HP scale
    CK(ElHpMax(41814, 100) == 41814 && ElHpMax(41814, 50) == 20907 && ElHpMax(1, 1) == 1 && ElHpMax(10, 1) == 1 && ElHpMax(1000, 2000) == 10000 && ElHpMax(0, 50) == 1);
    CK(ElHpMax(0xFFFFFFFFFFull, 100) == 0x7FFFFFFF);
    // picks: field-only never returns a non-field row; all reaches every row; deterministic by r
    int seen_nf = 0; unsigned char hit[EL_N] = {0};
    for (uint32_t r = 0; r < 5000; ++r) { const int a = ElPick(r, 0), b = ElPick(r, 1); if (!ElFieldOk(a)) seen_nf = 1; CK(a >= 0 && a < EL_N && b >= 0 && b < EL_N); hit[b] = 1; }
    CK(!seen_nf); int all = 1, dn = 1; for (int i = 0; i < EL_N; ++i) { if (SpawnDenied(kEl[i].chr)) dn &= !hit[i]; else all &= hit[i]; } CK(all); CK(dn);   // d147: SpawnDenied rows (user list) are never picked; every other row is
    CK(ElPick(7, 0) == ElPick(7, 0));
    // command arg: 1..N row, 0 random, > 1000 raw id (with / without a roster row), garbage rejected
    int row;
    CK(ElResolve(1, 0, 0, &row) == kEl[0].chr && row == 0); CK(ElResolve(EL_N, 0, 0, &row) == kEl[EL_N - 1].chr && row == EL_N - 1);
    CK(ElResolve(0, 3, 0, &row) == kEl[row].chr && row >= 0 && ElFieldOk(row));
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
    {   /* composition-aware adds: cap 2 per type, role classes balanced (ElRoleOf: unknown keys = melee) */
        uint32_t k3[3] = {kElRoleKey[0], kElRoleKey[1], kElRoleKey[2]}; int cnt[3] = {0, 0, 0}, cc[3] = {0, 0, 0}; int pick[8], n = 0;
        for (int i = 0; i < 8; ++i) { pick[i] = ElPickAdd(k3, 3, cnt, cc); if (pick[i] >= 0) ++n; }
        CK(n == 6);                                  /* 3 types x cap 2 */
        CK(cnt[0] <= 2 && cnt[1] <= 2 && cnt[2] <= 2);
        uint32_t one[1] = {kElRoleKey[0]}; int c1[1] = {0}, cc1[3] = {0, 0, 0}; int m = 0; for (int i = 0; i < 6; ++i) if (ElPickAdd(one, 1, c1, cc1) >= 0) ++m;
        CK(m == 2);                                  /* one type: never 3+ of the same */
        /* a melee type and a ranged type: ranged is taken before a second melee */
        uint32_t mk = 0, rk = 0; for (int i = 0; i < EL_NROLE; ++i) { if (!mk && kElRoleCls[i] == 0) mk = kElRoleKey[i]; if (!rk && kElRoleCls[i] == 2) rk = kElRoleKey[i]; }
        uint32_t two[2] = {mk, rk}; int c2[2] = {0, 0}, cc2[3] = {0, 0, 0}; ElPickAdd(two, 2, c2, cc2); ElPickAdd(two, 2, c2, cc2);
        CK(c2[0] == 1 && c2[1] == 1);
    }
    {   /* 2026-12-12 tier sets: 2 + 2 ok, 1 + 1 + 1 ok, a tier 3 only with a tier 1, no 4th, no tier 2 in a trio */
        const int a11[2] = {1, 1}, a12[2] = {1, 2}, a22[2] = {2, 2}, a31[2] = {3, 1}, a13[2] = {1, 3}, a32[2] = {3, 2}, a33[2] = {3, 3};
        CK(ElTierSetOk(a11, 2, 4) && ElTierSetOk(a12, 2, 4) && ElTierSetOk(a22, 2, 4));
        CK(ElTierSetOk(a31, 2, 4) && ElTierSetOk(a13, 2, 4) && !ElTierSetOk(a32, 2, 4) && !ElTierSetOk(a33, 2, 4));
        const int t111[3] = {1, 1, 1}, t112[3] = {1, 1, 2}, t113[3] = {1, 1, 3}, t211[3] = {2, 1, 1}, t4[4] = {1, 1, 1, 1};
        CK(ElTierSetOk(t111, 3, 4) && !ElTierSetOk(t112, 3, 4) && !ElTierSetOk(t113, 3, 4) && !ElTierSetOk(t211, 3, 4) && !ElTierSetOk(t4, 4, 4));
        CK(ElTierSetOk(a11, 1, 4) && ElTierSetOk(a11, 0, 4));
    }
    printf(fails ? "elite_test: %d FAILED\n" : "elite_test: all ok (%d roster rows, %d field, %d camps)\n", fails ? fails : EL_N, nf, EL_NCAMP);
    return fails != 0;
}

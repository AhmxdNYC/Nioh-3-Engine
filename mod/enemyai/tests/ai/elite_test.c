// elite_test.c - elite.h pure logic (roster table, picks, HP scale, camp spot). gcc -O0 -Wall -Isrc tests/elite_test.c -o /tmp/elt -lm && /tmp/elt
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    // d152 adds kind: human adds with enough humans (or a lone human); yokai adds only for an all-yokai group (an unknown-type member blocks them)
    CK(ElAddsKind(0, 0, 0, 1) == 0);
    CK(ElAddsKind(3, 2, 1, 1) == 1 && ElAddsKind(1, 1, 0, 1) == 1);
    CK(ElAddsKind(3, 0, 3, 1) == 2 && ElAddsKind(1, 0, 1, 1) == 2);
    CK(ElAddsKind(3, 0, 2, 1) == 2);   // an unidentified enemy no longer blocks yokai adds (2026-12-21)
    CK(ElAddsKind(2, 1, 1, 1) == 1 && ElAddsKind(5, 1, 4, 1) == 2 && ElAddsKind(5, 3, 2, 1) == 1);   // both kinds: the larger half, humans when equal
    CK(NpcKey(682372) && NpcKey(705446) && !NpcKey(884683) && !NpcKey(629808) && !NpcKey(0));   // the quest soldier beside the Gaki of Sengoku, "Enemy A"
    CK(ElAddsKind(3, 0, 0, 1) == 1);   // only unidentified enemies: human adds
    CK(ElAddsKind(3, 0, 3, 0) == 0);   // YokaiAdds off
    CK(SpawnDenied(26273) && SpawnDenied(26280));   // mermaids
    // who counts as what (2026-12-22 11:41: a body among 4 gaki turned the group human)
    CK(ElCountAs(2, EL_BODYFILE, 0x45, 0) == -1 && ElCountAs(1, EL_BODYFILE, 0x45, 0) == 1);   // a body; a real soldier whose own file is not up yet
    CK(ElCountAs(0, 0x37C26896u, 5, 0) == 0 && ElCountAs(1, 0xF18404FBu, 1, 0) == 1);          // Skeleton Warrior = yokai, soldier = human
    CK(ElCountAs(2, 0xF18404FBu, 1, 0) == 1 && ElCountAs(2, 0x251C8923u, 0x12, 0) == 0 && ElCountAs(2, 0x12345678u, 0, 0) == 2 && ElCountAs(2, 0x12345678u, 0, 1) == 1);
    CK(ElAddsKind(4, 0, 4, 1) == 2);   // the same group without the body: yokai adds
    {   // DLC 2 camps: only on their own map, the others never there
        int n9 = 0; for (int i = EL_CAMP2; i < EL_NCAMP; ++i) n9 += !strncmp(kElCamp[i].stem, "CH09", 4) || !strncmp(kElCamp[i].stem, "PARALLEL", 8); CK(n9 == EL_NCAMP - EL_CAMP2 && n9 > 60); int o9 = 0; for (int i = 0; i < EL_CAMP2; ++i) o9 += !strncmp(kElCamp[i].stem, "CH09", 4); CK(o9 == 0);
        g_el_map2 = 1; CK(!ElCampHere(0) && ElCampHere(EL_CAMP2)); g_el_map2 = 0; CK(ElCampHere(0) && !ElCampHere(EL_CAMP2)); g_el_map2 = -1; CK(ElCampHere(0) && ElCampHere(EL_CAMP2));
        for (int i = EL_CAMP2; i < EL_NCAMP; ++i) CK((kElCamp[i].area >= 2) == (kElBaseTy[i][0] != 0)); }
    CK(SpawnDenied(792745) && SpawnDenied(621730));   // the mermaids that really were in the yokai lists
    for (int i = 0; i < EL_NMAGE; ++i) CK(ElRole(kElMage[i]) == 2 && !SpawnDenied(kElMage[i]));
    {   // alchemists: all 14, casters; DLC guests: right kind, never denied, never a caster or ninja; every list entry can be drawn
        for (int i = 0; i < EL_NALCH; ++i) CK(ElRole(kElAlch[i]) == 2 && !SpawnDenied(kElAlch[i]) && ElIsDlcType(kElAlch[i]));
        for (int i = 0; i < EL_NDH1 + EL_NDH2 + EL_NDY; ++i) { const uint32_t k = i < EL_NDH1 ? kElDlcH1[i] : i < EL_NDH1 + EL_NDH2 ? kElDlcH2[i - EL_NDH1] : kElDlcY[i - EL_NDH1 - EL_NDH2]; const int hu = i < EL_NDH1 + EL_NDH2;
            CK(!SpawnDenied(k) && !ElIsCaster(k) && !ElIsNinja(k) && ElIsDlcType(k) && ElKindFixYokai(k) <= !hu && ElTypeOk(k, hu) && !ElTypeOk(k, !hu)); const int t = PlFind(k); CK(t >= 0 && (kPlType[t].fl & (PL_F_ADD | PL_F_ANY | PL_F_DLC)) == (PL_F_ADD | PL_F_ANY | PL_F_DLC)); }   // each of them can come on every map
        CK(SpawnDenied(450193) && SpawnDenied(541994) && SpawnDenied(225553));   // Ichimokuren (wind dragon), Mujina (NPC)
        for (int q = 0; q < EL_NKIND; ++q) for (int i = 0; i < EL_NALCH; ++i) if (kElKindKey[q] == kElAlch[i]) CK(kElKindVal[q] == 1);
        CK(DlcIdx(665531) < 0 && DlcIdx(569286) >= 0); for (int i = 0; i < DLC_NPOS; ++i) if (DlcIdx(kDlcPos[i].key) < 0) CK(0); }
    CK(ElIsCaster(240622) && ElIsCaster(798417) && !ElIsCaster(12014) && !ElIsNinja(626769));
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
    for (int i = 0; i < EL_NCAMP; ++i) CK(kElCamp[i].records >= (i < EL_CAMP2 ? 3 : 1) && (kElCamp[i].cx != 0 || kElCamp[i].cz != 0) && kElCamp[i].stem[0]);
    // bases / pockets (2026-12-04): enemy bases always get 2-3 distinct bosses, host pockets roll by size, second boss only with a tier-legal partner
    { int nb = 0; for (int i = 0; i < EL_NCAMP; ++i) nb += kElCamp[i].area >= 2; CK(nb >= 40); }
    // which camp is a base depends on the map: Edo Ueno (camp 531) only in Edo, the Sengoku base 217 only in Sengoku; a map the table does not name keeps the old answer
    CK(ElAreaOn(531, 0x35) == 8 && ElAreaOn(531, 0x96) == 0 && ElAreaOn(217, 0x96) == 5 && ElAreaOn(217, 0x35) == 0 && ElAreaOn(217, 0) == kElCamp[217].area && ElAreaOn(217, 0x39) == kElCamp[217].area && ElAreaOn(-1, 0x96) == 0 && ElAreaOn(EL_NCAMP, 0x96) == 0);
    { int maps[5] = {0x96, 0xB1, 0x35, 0xE0, 0xEA}; for (int m = 0; m < 5; ++m) { int k = 0; for (int i = 0; i < EL_NCAMP; ++i) k += ElAreaOn(i, maps[m]) >= 2; CK(k >= 5 && k < 60); } }
    // every enemy of the open world stands in the circle of a camp (30 m) or a pocket (25 m): the pair of Gaki near the first shrine of the log had none
    { int hit = 0; for (int i = 0; i < EL_NPOCKET; ++i) { const float dx = (float)kElPocket[i].cx - 304923, dz = (float)kElPocket[i].cz - 243219; hit |= dx * dx + dz * dz < 2500.0f * 2500.0f; } CK(hit); }
    { int has238 = 0; for (int i = 0; i < EL_NCAMP; ++i) if (kElCamp[i].area >= 7) has238 = 1; CK(has238); }   // the Ikeda Ferry base (7 ENEMYAREA records) is a base
    { int c2 = 0, c3 = 0; for (uint32_t r = 0; r < 3000; ++r) { const int c = ElBaseCount(r, 2, 3); CK(c == 2 || c == 3); c2 += c == 2; c3 += c == 3; } CK(c2 > 1000 && c3 > 1000); }
    CK(ElBaseCount(5, 3, 2) == 3 && ElBaseCount(9, 1, 1) == 1);
    CK(ElSizePct(0, 30, 25, 20) == 0 && ElSizePct(1, 30, 25, 20) == 30 && ElSizePct(2, 30, 25, 20) == 30 && ElSizePct(3, 30, 25, 20) == 25 && ElSizePct(4, 30, 25, 20) == 20 && ElSizePct(9, 30, 25, 20) == 20);
    { int a1 = -1, a2 = -1, b1 = -1, b2 = -1; for (int i = 0; i < EL_N; ++i) { if (ElTier(i) == 1) { if (a1 < 0) a1 = i; else if (a2 < 0) a2 = i; } else if (ElTier(i) == 2) { if (b1 < 0) b1 = i; else if (b2 < 0) b2 = i; } }
      CK(a1 >= 0 && a2 >= 0 && b1 >= 0 && b2 >= 0 && ElPairOk(a1, a2, 4) && ElPairOk(a1, b1, 4) && ElPairOk(b1, b2, 4) && !ElPairOk(b1, b2, 3) && ElPairOk(b1, b2, 6)); }
    { uint32_t rng = 12345; int taken[3]; int n = 0; for (int k = 0; k < 3; ++k) { const int r = ElPickDistinct(&rng, 1, taken, n); for (int j = 0; j < n; ++j) CK(taken[j] != r); taken[n++] = r; } }
    { float ox, oz, ox2, oz2; ElSpotAng(0, 0, -1000, 0, 600, 0, &ox, &oz); CK(fabsf(ox - 600) < 1 && fabsf(oz) < 1); ElSpotAng(0, 0, -1000, 0, 600, 40, &ox2, &oz2); CK(fabsf(sqrtf(ox2 * ox2 + oz2 * oz2) - 600) < 1 && fabsf(oz2) > 100); }
    CK(EL_NPOCKET > 100); for (int i = 0; i < EL_NPOCKET; ++i) CK((i >= EL_POCKET_PAIRS || (kElPocket[i].size >= 2 && kElPocket[i].humans >= 1)) && kElPocket[i].size >= 1 && (kElPocket[i].cx != 0 || kElPocket[i].cz != 0));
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
      CK(nb == 64 + 5);
      CK(ElFieldAddCount(0, 1, 4, 0) == 0 && ElFieldAddCount(1, 1, 4, 0) == 2 && ElFieldAddCount(2, 0, 4, 0) == 2 && ElFieldAddCount(2, 1, 4, 0) == 3 && ElFieldAddCount(5, 0, 4, 0) == 3 && ElFieldAddCount(9, 1, 5, 0) == 4 && ElFieldAddCount(9, 1, 3, 0) == 3);   // a mission: 2 to 4 (2026-12-28 17:21)
      CK(ElFieldAddCount(0, 1, 5, 1) == 0 && ElFieldAddCount(1, 1, 5, 1) == 3 && ElFieldAddCount(2, 0, 5, 1) == 3 && ElFieldAddCount(2, 1, 5, 1) == 4 && ElFieldAddCount(5, 0, 5, 1) == 4 && ElFieldAddCount(9, 1, 5, 1) == 5 && ElFieldAddCount(9, 1, 3, 1) == 3);   // the open field: 3 to 5 (2026-12-31)
      CK(ElAddPct(0, 50, 51, 52, 30) == 0 && ElAddPct(1, 50, 51, 52, 30) == 50 && ElAddPct(2, 50, 51, 52, 30) == 50 && ElAddPct(3, 50, 51, 52, 30) == 51 && ElAddPct(4, 50, 51, 52, 30) == 52 && ElAddPct(5, 50, 51, 52, 30) == 30 && ElAddPct(12, 50, 51, 52, 30) == 30);
      CK(ElNotEnemy(0x0D57172Fu, 0) && ElNotEnemy(0xCE576129u, 0) && ElNotEnemy(0x04DD9527u, 0) && ElNotEnemy(0x3C67F836u, 64) && ElNotEnemy(0x67E2408Au, 2) && ElNotEnemy(0xE0F6BB53u, 1) && ElNotEnemy(0, 0));   // corpses, crows, Scampuss, a named NPC, not read yet
      CK(!ElNotEnemy(0xF18404FBu, 1) && !ElNotEnemy(0xF18404FBu, 0) && !ElNotEnemy(0x95A50CA1u, 0x45) && !ElNotEnemy(0x9BCFDDF3u, 5) && !ElNotEnemy(0x251C8923u, 0x12) && !ElNotEnemy(0x4CFC2E99u, 0));   // real fighters, also in the shared human files and an unnamed one with attacks
      CK(ElBaseAddCount(0, 50, 6) == 0 && ElBaseAddCount(1, 75, 6) == 2 && ElBaseAddCount(4, 75, 6) == 3 && ElBaseAddCount(5, 75, 6) == 4 && ElBaseAddCount(12, 75, 6) == 6 && ElBaseAddCount(20, 50, 6) == 6 && ElBaseAddCount(20, 300, 12) == 12 && ElBaseAddCount(20, 300, 99) == 12);
      { memset(g_el_cl, 0, sizeof g_el_cl);   // one base = camps within 40 m: shared allowance (the 21:54 playtest's three camps)
        ElCluster* a = ElClusterAt(276691, 228966, 1000); a->boss += 2; a->adds += 2;
        CK(ElClusterAt(277794, 226874, 2000) == a && ElClusterAt(275075, 229268, 2000) == a && ElClusterAt(314733, 240157, 2000) != a);
        CK(ElRoom(2, EL_CL_BOSS, a->boss) == 0 && ElRoom(9, EL_CL_ADDS, a->adds) == EL_CL_ADDS - 2 && ElRoom(1, EL_CL_ADDS, 0) == 1 && ElRoom(5, EL_CL_ADDS, 9) == 0);
        ElClusterTick(276691, 228966, 7000, 5000, 120000); CK(a->seen == 5000);
        ElClusterTick(0, 0, 7000, 200000, 120000); CK(a->seen == 0); }
      { memset(g_el_bs, 0, sizeof g_el_bs);   // never more than 3 added bosses within 100 m
        CK(ElBossRoom(0, 0) == 3); ElBossAdd(0, 0, 1000); ElBossAdd(0, 0, 1000);
        CK(ElBossRoom(5000, 0) == 1 && ElBossRoom(10100, 0) == 3);
        ElBossAdd(9000, 0, 1000); CK(ElBossRoom(0, 0) == 0 && ElBossRoom(9000, 0) == 0);
        CK(ElBossRoom(18000, 0) == 0);   /* the spot at 90 m already has 3 around it */
        CK(ElBossRoom(19100, 0) == 3 && ElBossRoom(30000, 0) == 3);
        ElBossTick(0, 0, 5000, 120000); CK(g_el_bs[0].seen == 5000);
        ElBossTick(90000, 0, 200000, 120000); CK(ElBossRoom(0, 0) == 3); }
      { // the base label counts our spawns (hud_count.h)
        CK(HcNext(HC_NEW, 1, 0, 0, 0, 100, 100) == HC_NEW && HcNext(HC_NEW, 1, 1, 0, 0, 0, 100) == HC_ALIVE && HcNext(HC_ALIVE, 1, 0, 1, 1, 0, 9) == HC_DEAD && HcNext(HC_ALIVE, 0, 0, 0, 0, 0, 9) == HC_GONE);
        CK(HcNext(HC_DEAD, 0, 0, 0, 0, 0, 9) == HC_DEAD && HcNext(HC_DEAD, 1, 1, 0, 0, 0, 9) == HC_DEAD && HcNext(HC_NEW, 0, 0, 0, 0, 0, 20000) == HC_GONE && HcNext(HC_ALIVE, 1, 1, 0, 0, 0, 99999) == HC_ALIVE);
        CK(HcNext(HC_ALIVE, 1, 0, 0, 1, 200, 9) == HC_ALIVE && HcNext(HC_ALIVE, 1, 0, 0, 1, 11000, 9) == HC_GONE && HcNext(HC_ALIVE, 1, 0, 1, 0, 0, 9) == HC_GONE);   /* there with HP and no enemy for a moment: no kill; dead before you came: no kill either */
        CK(BxWonBy(1, 11, 11) && !BxWonBy(1, 0, 11) && !BxWonBy(1, 10, 11) && BxWonBy(0, 0, 11) && BxWonBy(1, 0, 0));   /* a kept conquest: only while all of the game's own are dead; a count that never said so has no say */
        CK(HcYours(1, 80, 30) && HcYours(0, 20, 0) && !HcYours(0, 60, 0) && !HcYours(0, 30, 12));   /* chased away and thrown off a cliff counts; fallen on his own does not */
        CK(HcBackMay(192, 3, 77) && HcBackMay(192, 3, 77) && HcBackMay(192, 4, 77) && HcBackMay(192, 3, 77) && !HcBackMay(192, 3, 77) && HcBackMay(192, 4, 77)); memset(g_hc_back, 0, sizeof g_hc_back); CK(HcBackMay(192, 3, 77));   /* three times each until the next rest */
        memset(g_hc_back, 0, sizeof g_hc_back);
        memset(g_hc, 0, sizeof g_hc); int k, t; for (int i = 0; i < 6; ++i) HcAddRaw(100 + i, 192, 58033, 1); HcAddRaw(100, 192, 58033, 1); HcAddRaw(200, 5, 777, 1);
        HcSum(58033, &k, &t); CK(k == 0 && t == 0);   /* not in the world yet */
        for (int i = 0; i < HC_N; ++i) if (g_hc[i].h) g_hc[i].st = HC_ALIVE;
        HcSum(58033, &k, &t); CK(k == 0 && t == 6); uint32_t a = 0, b = 11; HcMerge(&a, &b, k, t, 0); CK(a == 0 && b == 17);   /* the user's 0/11 -> 0/17 */
        { float y[7] = {10331, 9808, 10317, 9831, 10177, 9832, 9830}, f = 0; CK(ElLowThird(y, 7, &f) && f == 9831); float z[2] = {10300, 9800}; CK(ElLowThird(z, 2, &f) && f == 9800); CK(!ElLowThird(z, 0, &f)); }
        g_hc[0].st = HC_DEAD; HcAddRaw(100, 192, 58033, 1); { int c = 0; for (int i = 0; i < HC_N; ++i) c += g_hc[i].h == 100; CK(c == 2); } HcDrop(100); HcSum(58033, &k, &t); CK(k == 1); HcDrop(101); HcSum(58033, &k, &t); CK(k == 1 && t == 5);
        a = 11; b = 11; HcMerge(&a, &b, 5, 5, 1); CK(a == 16 && b == 17);   /* one still queued: not complete */
        a = 11; b = 11; HcMerge(&a, &b, 5, 5, 0); CK(a == 16 && b == 16); a = 0; b = 0; HcMerge(&a, &b, 0, 4, 0); CK(a == 0 && b == 0);
        HcDropLive(); HcSum(58033, &k, &t); CK(k == 1 && t == 1); memset(g_hc, 0, sizeof g_hc); }
      CK(!ElKindFixYokai(12014) && ElKindFixYokai(999088) && ElKindFixYokai(109203) && ElKindFixYokai(433499) && !ElKindFixYokai(151933));
      { static const float s[3][3] = {{0, 100, 0}, {3000, 100, 0}, {9000, 5000, 0}}; float d2 = 0;   // ground samples
        CK(ElNearSample(s, 3, 2500, 0, 100, 20000, 0, &d2) == 1 && d2 == 250000.0f);
        CK(ElNearSample(s, 3, 2500, 0, 100, 3000, 0, 0) == 0);        /* the sample under the player is not used */
        CK(ElNearSample(s, 3, 9000, 0, 100, 20000, 0, 0) == -1);      /* other height, and the rest over 40 m away */
        CK(ElNearSample(s, 0, 0, 0, 0, 0, 0, 0) == -1); }
      CK(ElBaseAddCount(7, 0, 6) == 0 && ElBaseAddCount(7, 50, 0) == 0);
      const uint32_t ty[3] = {11, 22, 0}; CK(ElBaseAddType(ty, 3, 0) == 11 && ElBaseAddType(ty, 3, 1) == 22 && ElBaseAddType(ty, 3, 2) == 11 && ElBaseAddType(ty, 3, 5) == 22);
      const uint32_t none[2] = {0, 0}; CK(ElBaseAddType(none, 2, 0) == 0); }
    {   /* role classes */
        /* both DLCs: the class comes from the role, not from the name (they all were "melee") */
        CK(ElRole(766716) == 2 && ElRole(279367) == 2 && ElRole(808646) == 1 && ElRole(149808) == 3 && ElRole(859974) == 3 && ElRole(97403) == 3 && ElRole(774101) == 3 && ElRole(272983) == 0 && ElRole(766841) == 0);
        CK(ElRole(144085) == 2 && ElRole(771222) == 3 && ElRole(183574) == 3 && ElRole(784697) == 0);   /* small / big Jailer Oni, grown / normal Gaki */
        CK(ElRole(854502) == 2 && SpawnDenied(341630) && SpawnDenied(702304) && SpawnDenied(938553) && SpawnDenied(141060));
        for (int i = 0; i < EL_NMAGE; ++i) CK(ElIsMage(kElMage[i]));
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

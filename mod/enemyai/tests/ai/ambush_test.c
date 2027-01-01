// ambush_test.c - which zones are armed, which one you stand in, which fight comes (ai/ambush.h).
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
#include "../../ai/wave_show.h"
#include "../../ai/ambush_site.h"
#include "../../ai/ambush.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static uint32_t rs = 12345; static uint32_t Rnd(void* p) { (void)p; rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return ElMix(rs); }
int main(void) {
    static uint8_t st[AB_NZ]; static int hits[AB_NZ]; int sum = 0;
    CK(AbMap(0x96) == 0 && AbMap(0xEA) >= 0 && AbMap(0x12) < 0 && AbMap(-1) < 0);
    for (int m = 0; m < AB_NMAP; ++m) { int tot[4] = {0, 0, 0, 0}, skip = -1; const int a = kAbMap[m].first, e = a + kAbMap[m].n; if (m) CK(a == kAbMap[m - 1].first + kAbMap[m - 1].n); CK(e <= AB_NZ && kAbMap[m].nfree <= kAbMap[m].n);
        for (int t = 0; t < 200; ++t) { int g[4]; AbArm(m, 40, 6000.0f, 5, skip, Rnd, 0, st, g); int k = 0, last = -1;
            for (int i = 0; i < AB_NZ; ++i) { if (!st[i]) continue; CK(i >= a && i < e && i != skip); ++k; ++hits[i]; last = i; int near_ = 0; for (int q = a; q < e; ++q) if (q != i && st[q]) { const float d = AbD2(i, q); CK(d >= 6000.0f * 6000.0f); near_ += d < 20000.0f * 20000.0f; } CK(near_ < 5); }
            CK(k == g[1] + g[3] && g[1] == (g[0] * 40 + 99) / 100); for (int q = 0; q < 4; ++q) tot[q] += g[q]; skip = last; }
        int never = 0; for (int i = a; i < e; ++i) never += !hits[i]; sum += tot[1] / 200;
        printf("%-10s zones %3d | after a rest: %.1f of %.1f that are free at once, %.1f of %.1f others | %d zones never came in 200 rests\n", kAbMap[m].name, kAbMap[m].n, tot[1] / 200.0, tot[0] / 200.0, tot[3] / 200.0, tot[2] / 200.0, never);
        CK(never * 10 < 6 * kAbMap[m].n); int g[4];   /* 60 m and 5 in 200 m here: the denser table of 2026-12-28 cannot all come */ AbArm(m, 100, 6000.0f, 5, -1, Rnd, 0, st, g); CK(g[1] == g[0] && g[3] == g[2]); AbArm(m, 0, 6000.0f, 5, -1, Rnd, 0, st, g); CK(!g[1] && !g[3]); }
    { int g[4]; AbArm(-1, 33, 6000.0f, 5, -1, Rnd, 0, st, g); CK(!g[1]); CK(AbAt(-1, st, 0, 0) < 0); }
    memset(st, 0, sizeof st); { const float x = kAbZone[3][0] * 10.0f, z = kAbZone[3][1] * 10.0f; CK(AbAt(0, st, x, z) < 0); st[3] = AB_ARMED; CK(AbAt(0, st, x + 1900, z) == 3 && AbAt(0, st, x + 2100, z) < 0 && AbAt(1, st, x, z) < 0); st[3] = AB_SPENT; CK(AbAt(0, st, x, z) < 0); }
    { uint64_t r[40]; for (unsigned k = 0; k < 40; ++k) { r[k] = AbRoundSeed(0x123456789Aull, k); CK(r[k] >> 63 && r[k] == AbRoundSeed(0x123456789Aull, k) && r[k] != AbRoundSeed(0x123456789Bull, k)); for (unsigned j = 0; j < k; ++j) CK(r[j] != r[k]); } CK(r[0] == (0x123456789Aull | 1ull << 63)); }   // a code: a new set every round, round 0 = the code itself
    // the same seed: the same zones and the same fights after every rest; another seed: others. A fight does not come twice next to each other
    { static uint8_t s1[AB_NZ], s2[AB_NZ]; int g[4], same = 0, n = 0, cnt[WS_N] = {0}; uint8_t all[WS_N]; memset(all, 1, sizeof all);
      for (int m = 0; m < AB_NMAP; ++m) { AbSeeded(0xABCDEF, m, 60, 6000.0f, 5, s1, g); AbSeeded(0xABCDEF, m, 60, 6000.0f, 5, s2, g); CK(!memcmp(s1, s2, sizeof s1) && g[1] > 0); AbSeeded(0xABCDF0, m, 60, 6000.0f, 5, s2, g); for (int i = 0; i < AB_NZ; ++i) if (s1[i]) { ++n; same += s2[i] != 0; } }
      CK(same < n * 9 / 10); int so[3] = {0}, kp = 0, never = 0; for (int z = 0; z < 7000; ++z) { const int k = AbSeedFight(5, z, all, 0); CK(k >= 0 && k < WS_N && k == AbSeedFight(5, z, all, 0) && (!z || k != AbSeedFight(5, z - 1, all, 0))); ++cnt[k]; ++so[WsSorts()[k] & 3]; kp += WsSorts()[k] >> 2; } for (int i = 0; i < WS_N; ++i) never += !cnt[i];
      printf("seeded fights: humans %d%%, mixed %d%%, yokai %d%%, round Kappa %.1f%%, %d never\n", so[0] / 70, so[1] / 70, so[2] / 70, kp / 70.0, never); CK(!never && abs(so[0] / 70 - WS_PCT_MEN) <= 3 && abs(so[1] / 70 - WS_PCT_MIX) <= 3 && kp < 7000 * 3 / 100);
      memset(all, 0, sizeof all); CK(AbSeedFight(5, 1, all, 0) < 0); all[7] = 1; CK(AbSeedFight(5, 1, all, 0) == 7); printf("seeded: %d zones armed, %d of them armed with another seed too\n", n, same); }
    CK(AbNear(0, st, kAbZone[3][0] * 10.0f, kAbZone[3][1] * 10.0f, 6000.0f) < 0); st[3] = AB_ARMED; CK(AbNear(0, st, kAbZone[3][0] * 10.0f + 5900, kAbZone[3][1] * 10.0f, 6000.0f) == 3); st[3] = 0;
    // ambushes first: everywhere on every map, evenly; a group knows whether one is planned near it; never at a shrine or a base, whatever zone it belongs to
    for (int m = 0; m < AB_NMAP; ++m) { int g[4], lone = 0; AbArm(m, 100, 15000.0f, 5, -1, Rnd, 0, st, g); CK(g[1] + g[3] >= 5); const int a0 = kAbMap[m].first, e0 = a0 + kAbMap[m].n; int armed = 0;
        for (int i = a0; i < e0; ++i) { armed += st[i] != 0; float bd = 1e30f; for (int q = a0; q < e0; ++q) { const float d = AbD2(i, q); if (q != i && st[i] && st[q]) CK(d >= 14990.0f * 14990.0f); if (st[q] && d < bd) bd = d; } lone += bd > 15100.0f * 15100.0f; }
        CK(!lone); printf("%-10s %d ambushes, every place has one within 150 m\n", kAbMap[m].name, armed);
        for (int i = a0; i < e0; ++i) { const int kr = AbKeep(kAbMap[m].map, kAbZone[i][0] * 10.0f, kAbZone[i][1] * 10.0f); CK(!kr || kr == 60); if (st[i]) { const float x = kAbZone[i][0] * 10.0f, z = kAbZone[i][1] * 10.0f; CK(AbPlanned(m, st, x + 9000, z, 10000.0f)); st[i] = AB_SPENT; CK(AbPlanned(m, st, x + 9000, z, 10000.0f)); st[i] = AB_ARMED; } } }
    // 2027-01-01 (user: "ambushes should not exist near field bosses"): a place marked as beside a boss is never chosen, neither drawn nor by the seed; the places of the game's own bosses reach 45 m
    { int g[4], n = 0; for (int i = 0; i < AB_NZ; ++i) n += g_ab_no[i] = i % 3 == 0; for (int m = 0; m < AB_NMAP; ++m) { AbArm(m, 100, 7000.0f, 14, -1, Rnd, 0, st, g); CK(g[1] > 0); for (int i = 0; i < AB_NZ; ++i) CK(!(st[i] && g_ab_no[i])); AbSeeded(0xABCDEF, m, 100, 7000.0f, 14, st, g); CK(g[1] > 0); for (int i = 0; i < AB_NZ; ++i) CK(!(st[i] && g_ab_no[i])); } memset(g_ab_no, 0, sizeof g_ab_no); CK(n > 400 && AbKeepR(60) == 45); }
    { int n = 0; CK(!AbEg(kEg[0].map, kEg[0].mid[0], kEg[0].mid[2])); g_ab_eg = 1; for (int i = 0; i < EG_N; ++i) { const float* m = kEg[i].mid; n += kEg[i].map == 0xE0; CK(AbEg(kEg[i].map, m[0] + 3400, m[2]) && !AbEg(1, m[0], m[2])); } CK(n == 26); g_ab_eg = 0; }   // groups on empty ground: no ambush within 35 m
    { int seen = 0; for (int i = 0; i < AB_NKEEP; ++i) if (kAbKeep[i].r == 60) { ++seen; CK(AbKeep(kAbKeep[i].map, kAbKeep[i].x * 10.0f + 4400, kAbKeep[i].z * 10.0f)); } CK(seen > 10); }
    memset(st, 0, sizeof st); CK(!AbPlanned(0, st, 0, 0, 1e6f) && !AbPlanned(-1, st, 0, 0, 1e6f)); CK(AbKeep(kAbKeep[0].map, kAbKeep[0].x * 10.0f + 2100, kAbKeep[0].z * 10.0f) && !AbKeep(kAbKeep[0].map, 0, 0) && AB_NKEEP > 300 && AbKeepR(35) == 22 && AbKeepR(40) == 25 && AbKeepR(45) == 32 && AbKeepR(50) == 45 && AbKeepR(60) == 45);
    AbBag b; memset(&b, 0, sizeof b); uint8_t may[WS_N]; memset(may, 1, sizeof may); int prev = -1;
    // the sorts come as often as they should; none twice before all of its sort were there; between two fights round Kappa at least WS_KAPPA_GAP others, also where the place is full of Kappa
    for (int wet = 0; wet < 2; ++wet) { uint8_t fit[WS_N]; for (int i = 0; i < WS_N; ++i) fit[i] = wet && WsSorts()[i] & 4 ? 180 : 3; int so[3] = {0}, at = -1000, kp = 0, seen[WS_N] = {0}, left[3] = {0}, tot[3] = {0}; for (int i = 0; i < WS_N; ++i) ++tot[WsSorts()[i] & 3];
        memset(&b, 0, sizeof b); prev = -1; for (int r = 0; r < 20000; ++r) { const int k = AbNext(&b, may, fit, Rnd, 0); CK(k >= 0 && k < WS_N && k != prev); if (k < 0) break; const int v = WsSorts()[k], q = v & 3; ++so[q]; CK(!seen[k] || left[q] >= tot[q] - 4); if (seen[k]) { for (int i = 0; i < WS_N; ++i) if ((WsSorts()[i] & 3) == q) seen[i] = 0; left[q] = 0; } seen[k] = 1; ++left[q]; if (v & 4) { CK(r - at > WS_KAPPA_GAP); at = r; ++kp; } prev = k; }
        printf("%s: humans %.1f%%, mixed %.1f%%, yokai %.1f%%, round Kappa %.1f%%\n", wet ? "by the water" : "anywhere", so[0] / 200.0, so[1] / 200.0, so[2] / 200.0, kp / 200.0); CK(abs(so[0] - 8000) < 300 && abs(so[1] - 7000) < 300 && kp < 20000 * 5 / 100); }
    memset(may, 0, sizeof may); CK(AbNext(&b, may, 0, Rnd, 0) < 0); may[4] = 1; for (int i = 0; i < 5; ++i) CK(AbNext(&b, may, 0, Rnd, 0) == 4);   // one possible fight only: again and again
    printf(fails ? "ambush_test: %d FAILED\n" : "ambush_test: OK\n", fails); return fails != 0;
}

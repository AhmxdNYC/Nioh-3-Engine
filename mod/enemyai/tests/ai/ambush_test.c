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
        CK(never * 10 < 3 * kAbMap[m].n); int g[4]; AbArm(m, 100, 6000.0f, 5, -1, Rnd, 0, st, g); CK(g[1] == g[0] && g[3] == g[2]); AbArm(m, 0, 6000.0f, 5, -1, Rnd, 0, st, g); CK(!g[1] && !g[3]); }
    { int g[4]; AbArm(-1, 33, 6000.0f, 5, -1, Rnd, 0, st, g); CK(!g[1]); CK(AbAt(-1, st, 0, 0) < 0); }
    memset(st, 0, sizeof st); { const float x = kAbZone[3][0] * 10.0f, z = kAbZone[3][1] * 10.0f; CK(AbAt(0, st, x, z) < 0); st[3] = AB_ARMED; CK(AbAt(0, st, x + 1900, z) == 3 && AbAt(0, st, x + 2100, z) < 0 && AbAt(1, st, x, z) < 0); st[3] = AB_SPENT; CK(AbAt(0, st, x, z) < 0); }
    { uint64_t r[40]; for (unsigned k = 0; k < 40; ++k) { r[k] = AbRoundSeed(0x123456789Aull, k); CK(r[k] >> 63 && r[k] == AbRoundSeed(0x123456789Aull, k) && r[k] != AbRoundSeed(0x123456789Bull, k)); for (unsigned j = 0; j < k; ++j) CK(r[j] != r[k]); } CK(r[0] == (0x123456789Aull | 1ull << 63)); }   // a code: a new set every round, round 0 = the code itself
    // the same seed: the same zones and the same fights after every rest; another seed: others. A fight does not come twice next to each other
    { static uint8_t s1[AB_NZ], s2[AB_NZ]; int g[4], same = 0, n = 0, cnt[WS_N] = {0}; uint8_t all[WS_N]; memset(all, 1, sizeof all);
      for (int m = 0; m < AB_NMAP; ++m) { AbSeeded(0xABCDEF, m, 60, 6000.0f, 5, s1, g); AbSeeded(0xABCDEF, m, 60, 6000.0f, 5, s2, g); CK(!memcmp(s1, s2, sizeof s1) && g[1] > 0); AbSeeded(0xABCDF0, m, 60, 6000.0f, 5, s2, g); for (int i = 0; i < AB_NZ; ++i) if (s1[i]) { ++n; same += s2[i] != 0; } }
      CK(same < n * 9 / 10); for (int z = 0; z < WS_N * 10; ++z) { const int k = AbSeedFight(5, z, all, 0); CK(k >= 0 && k < WS_N && k == AbSeedFight(5, z, all, 0) && (!z || k != AbSeedFight(5, z - 1, all, 0))); ++cnt[k]; } for (int i = 0; i < WS_N; ++i) CK(cnt[i] == 10);
      memset(all, 0, sizeof all); CK(AbSeedFight(5, 1, all, 0) < 0); all[7] = 1; CK(AbSeedFight(5, 1, all, 0) == 7); printf("seeded: %d zones armed, %d of them armed with another seed too\n", n, same); }
    CK(AbNear(0, st, kAbZone[3][0] * 10.0f, kAbZone[3][1] * 10.0f, 6000.0f) < 0); st[3] = AB_ARMED; CK(AbNear(0, st, kAbZone[3][0] * 10.0f + 5900, kAbZone[3][1] * 10.0f, 6000.0f) == 3); st[3] = 0;
    // ambushes first: everywhere on every map, evenly; a group knows whether one is planned near it; never at a shrine or a base, whatever zone it belongs to
    for (int m = 0; m < AB_NMAP; ++m) { int g[4], lone = 0; AbArm(m, 100, 15000.0f, 5, -1, Rnd, 0, st, g); CK(g[1] + g[3] >= 5); const int a0 = kAbMap[m].first, e0 = a0 + kAbMap[m].n; int armed = 0;
        for (int i = a0; i < e0; ++i) { armed += st[i] != 0; float bd = 1e30f; for (int q = a0; q < e0; ++q) { const float d = AbD2(i, q); if (q != i && st[i] && st[q]) CK(d >= 14990.0f * 14990.0f); if (st[q] && d < bd) bd = d; } lone += bd > 15100.0f * 15100.0f; }
        CK(!lone); printf("%-10s %d ambushes, every place has one within 150 m\n", kAbMap[m].name, armed);
        for (int i = a0; i < e0; ++i) { CK(!AbKeep(kAbMap[m].map, kAbZone[i][0] * 10.0f, kAbZone[i][1] * 10.0f)); if (st[i]) { const float x = kAbZone[i][0] * 10.0f, z = kAbZone[i][1] * 10.0f; CK(AbPlanned(m, st, x + 9000, z, 10000.0f)); st[i] = AB_SPENT; CK(AbPlanned(m, st, x + 9000, z, 10000.0f)); st[i] = AB_ARMED; } } }
    memset(st, 0, sizeof st); CK(!AbPlanned(0, st, 0, 0, 1e6f) && !AbPlanned(-1, st, 0, 0, 1e6f)); CK(AbKeep(kAbKeep[0].map, kAbKeep[0].x * 10.0f + 3400, kAbKeep[0].z * 10.0f) && AB_NKEEP > 300);
    AbBag b; memset(&b, 0, sizeof b); uint8_t may[WS_N]; memset(may, 1, sizeof may); int prev = -1;
    for (int r = 0; r < 50; ++r) { int seen[WS_N] = {0}; for (int i = 0; i < WS_N; ++i) { const int k = AbNext(&b, may, 0, Rnd, 0); CK(k >= 0 && k < WS_N && !seen[k] && k != prev); if (k >= 0) seen[k] = 1; prev = k; } }
    memset(may, 0, sizeof may); CK(AbNext(&b, may, 0, Rnd, 0) < 0); may[4] = 1; for (int i = 0; i < 5; ++i) CK(AbNext(&b, may, 0, Rnd, 0) == 4);   // one possible fight only: again and again
    printf(fails ? "ambush_test: %d FAILED\n" : "ambush_test: OK\n", fails); return fails != 0;
}

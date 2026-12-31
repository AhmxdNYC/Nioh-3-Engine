// region_test.c - region.h: who belongs where. gcc -O2 -I. tests/ai/region_test.c -lm
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
static int fails; static SdAns A[SD_NGROUP]; static PlSet S[SD_NGROUP], all_[SD_NGROUP];
#define CK(c) do { if (!(c)) { if (fails < 30) printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) { BlSet(BL_DEFAULT, 0, 0);
    // a field: 0 .. 1, smooth, the same again, another one for another seed or map
    float mx = 0, lo = 1, hi = 0; for (int i = 0; i < 200000; ++i) { const float x = (float)(i % 4000) * 100.0f, z = (float)(i / 4000) * 7000.0f, a = RgField(7, 3, x, z, RG_NAME), b = RgField(7, 3, x + 100.0f, z, RG_NAME); if (fabsf(a - b) > mx) mx = fabsf(a - b); if (a < lo) lo = a; if (a > hi) hi = a; CK(a >= 0 && a <= 1 && a == RgField(7, 3, x, z, RG_NAME)); }
    printf("field %.2f .. %.2f, most change on one metre %.4f\n", lo, hi, mx); CK(mx < 0.006f && lo < 0.1f && hi > 0.9f);
    uint8_t w[PL_NNAME], v[PL_NNAME]; uint64_t h[2]; SdRegion(5, 0x96, 270000, 240000, w, h); SdRegion(5, 0x96, 270000, 240000, v, h); CK(!memcmp(w, v, sizeof w)); SdRegion(6, 0x96, 270000, 240000, v, h); CK(memcmp(w, v, sizeof w)); SdRegion(5, 0xE0, 270000, 240000, v, h); CK(memcmp(w, v, sizeof w)); for (int i = 0; i < PL_NNAME; ++i) CK(w[i] >= 1 && w[i] <= 180);
    // a step of 10 m never turns a cast over: no kind goes from strong to gone
    for (int i = 0; i < 3000; ++i) { const float x = 100000.0f + (float)(i % 60) * 4000.0f, z = 150000.0f + (float)(i / 60) * 4000.0f; SdRegion(9, 0x96, x, z, w, h); RgWeights(9, 0x96, x + 1000.0f, z, kPlFam, PL_NFAM, PL_NNAME, h, v); for (int k = 0; k < PL_NNAME; ++k) if (PlLook(k) != PN_GAKI /* a third of their weight on purpose */) CK(abs((int)w[k] - (int)v[k]) <= 80); }
    // over whole worlds: how often two groups share a guest (a kind the group itself has not), by distance; how often a guest is met again
    static const float B[] = {0, 60, 120, 200, 450, 1200}; double sh[5] = {0}, pr[5] = {0}; long again = 0, ng = 0, kinds[PL_NNAME] = {0};
    for (int q = 0; q < 10; ++q) { CK(SdWorld(1000 + (uint64_t)q * 77, A));
        for (int i = 0; i < SD_NGROUP; ++i) { const SdGroup* g = &kSdGroup[i]; PlSet own = {{0, 0}}; memset(&S[i], 0, sizeof S[i]); for (int k = 0; k < g->nn; ++k) PlPut(&own, kPlType[kSdNat[g->nat + k].t].name); all_[i] = own;
            for (int k = 0; k < A[i].na[0]; ++k) { const int n = kPlType[PlFind(kSdType[A[i].a[0][k]].key)].name; PlPut(&all_[i], n); if (!PlHas(&own, n)) { PlPut(&S[i], n); ++kinds[n]; } } }
        for (int i = 0; i < SD_NGROUP; ++i) { if (!(S[i].b[0] | S[i].b[1])) continue; float x, z; SdPos(kSdGroup[i].owner, &x, &z); PlSet met = {{0, 0}};
            for (int j = 0; j < SD_NGROUP; ++j) { if (j == i || kSdGroup[j].tab != kSdGroup[i].tab) continue; float a, b; SdPos(kSdGroup[j].owner, &a, &b); const float d = hypotf(a - x, b - z) / 100.0f; if (d >= 25 && d <= 250) { met.b[0] |= all_[j].b[0]; met.b[1] |= all_[j].b[1]; } if (d >= B[5] || !(S[j].b[0] | S[j].b[1])) continue; int k = 0; while (d >= B[k + 1]) ++k; ++pr[k]; sh[k] += ((S[i].b[0] & S[j].b[0]) | (S[i].b[1] & S[j].b[1])) != 0; }
            for (int k = 0; k < PL_NNAME; ++k) if (PlHas(&S[i], k)) { ++ng; again += PlHas(&met, k); } } }
    for (int k = 0; k < 5; ++k) printf("%4.0f - %4.0f m: %4.1f %% share a guest\n", B[k], B[k + 1], 100 * sh[k] / pr[k]); int nk = 0; for (int k = 0; k < PL_NNAME; ++k) nk += kinds[k] > 0; printf("met again within 250 m: %.0f %%, %d kinds in all\n", 100.0 * again / ng, nk);
    const double nearS = (sh[0] + sh[1] + sh[2]) / (pr[0] + pr[1] + pr[2]);
    CK(nearS > 1.05 * sh[4] / pr[4] && sh[0] / pr[0] < 0.30 && again > ng * 65 / 100 && nk >= 45);   // a region still has its own folk (people of the same families), but since 2026-12-28 22:55 neighbours do not bring the same one over and over (SdGlut): (1.15 until 2026-12-31: with 3 to 5 in a group any two groups have more in common) until then 40 to 60 % of neighbours within 60 m shared a guest
    printf(fails ? "region_test: %d FAILED\n" : "region_test: OK\n", fails); return fails != 0; }

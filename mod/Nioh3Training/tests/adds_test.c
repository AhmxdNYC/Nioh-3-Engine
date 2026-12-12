// adds_test.c - composition adds (TODO 1.17) pure logic: anchor lookup over the generated table, the per-pocket state machine, add positions.
// gcc -O0 -Wall -Isrc tests/adds_test.c -o /tmp/adt -lm && /tmp/adt
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#define RX_PURE_ONLY 1
#include "adds.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    { if (AdScaleCount(3, 100) != 3 || AdScaleCount(3, 50) != 2 || AdScaleCount(1, 10) != 1 || AdScaleCount(2, 0) != 0 || AdScaleCount(3, 400) != AD_MAXADD || AdScaleCount(0, 100) != 0) { printf("FAIL AdScaleCount\n"); return 1; } }
    // ---- generated table: sorted, unique anchors; every pocket has 1..AD_MAXADD adds inside kAdChar; every anchor resolves to its pocket
    for (int i = 1; i < AD_NANCHORS; ++i) CK(kAdAnchor[i - 1].pid < kAdAnchor[i].pid);
    int bad = 0, maxadd = 0;
    for (int p = 0; p < AD_NPOCKETS; ++p) {
        const AdPocket* P = &kAdPocket[p];
        if (P->nadd < 1 || P->nadd > AD_MAXADD || P->add0 + P->nadd > AD_NCHARS || P->reason > 3) ++bad;
        if (P->nadd > maxadd) maxadd = P->nadd;
        for (int k = 0; k < P->nadd; ++k) if (!kAdChar[P->add0 + k]) ++bad;
    }
    CK(bad == 0); CK(maxadd <= AD_MAXADD);   // 2026-12-08: was <= 3; the yokai-cap regeneration has 4-add pockets, AD_MAXADD is 4
    for (int i = 0; i < AD_NANCHORS; ++i) if (AdFind(kAdAnchor[i].pid) != kAdAnchor[i].pk) ++bad;
    CK(bad == 0);
    CK(AdFind(0) == -1 && AdFind(1) == -1 && AdFind(0xFFFFFFFFu) == -1);
    CK(AdFind(kAdAnchor[0].pid - 1) == -1 || kAdAnchor[0].pid == 0);
    // every pocket has at least one anchor
    { static unsigned char has[AD_NPOCKETS]; for (int i = 0; i < AD_NANCHORS; ++i) has[kAdAnchor[i].pk] = 1; int miss = 0; for (int p = 0; p < AD_NPOCKETS; ++p) miss += !has[p]; CK(miss == 0); }
    // ---- state machine: window 25-70 m, reset 60 s
    int go, st;
    st = AdDecide(AD_ST_IDLE, 1, 9000, 2500, 7000, 0, 1000, 1000, 60000, &go); CK(st == AD_ST_IDLE && !go);          // seen far away: wait
    st = AdDecide(st, 1, 6000, 2500, 7000, 0, 2000, 2000, 60000, &go); CK(st == AD_ST_DONE && go);                    // walked into the window: spawn
    st = AdDecide(st, 1, 3000, 2500, 7000, 0, 3000, 3000, 60000, &go); CK(st == AD_ST_DONE && !go);                   // once per visit
    st = AdDecide(st, 0, 0, 2500, 7000, 2, 70000, 3000, 60000, &go); CK(st == AD_ST_DONE && !go);                     // anchors gone but adds alive: keep
    st = AdDecide(st, 0, 0, 2500, 7000, 0, 62000, 3000, 60000, &go); CK(st == AD_ST_DONE);                            // gone 59 s
    st = AdDecide(st, 0, 0, 2500, 7000, 0, 63000, 3000, 60000, &go); CK(st == AD_ST_IDLE && !go);                    // gone 60 s, no adds: reset
    st = AdDecide(AD_ST_IDLE, 1, 1000, 2500, 7000, 0, 5000, 5000, 60000, &go); CK(st == AD_ST_CLOSE && !go);         // first seen next to the player: skip
    st = AdDecide(st, 1, 5000, 2500, 7000, 0, 6000, 6000, 60000, &go); CK(st == AD_ST_CLOSE && !go);                  // walking off does not re-arm it
    st = AdDecide(AD_ST_IDLE, 1, 2500, 2500, 7000, 0, 0, 0, 60000, &go); CK(st == AD_ST_DONE && go);                  // edges inclusive
    st = AdDecide(AD_ST_IDLE, 1, 7000, 2500, 7000, 0, 0, 0, 60000, &go); CK(st == AD_ST_DONE && go);
    st = AdDecide(AD_ST_IDLE, 0, 0, 2500, 7000, 0, 99999, 0, 60000, &go); CK(st == AD_ST_IDLE && !go);               // never seen
    // ---- positions: anchor at (1000, 0), player at the origin looking +x: adds land beyond the anchor (x > 1000), r = 400 from it, spread +-60 deg
    { float x, z;
      AdSpot(1000, 0, 0, 0, 0, 1, 400, &x, &z); CK(fabsf(x - 1400) < 0.5f && fabsf(z) < 0.5f);
      AdSpot(1000, 0, 0, 0, 0, 3, 400, &x, &z); CK(x > 1000 && fabsf(sqrtf((x - 1000) * (x - 1000) + z * z) - 400) < 0.5f && fabsf(z) > 300);
      float x2, z2; AdSpot(1000, 0, 0, 0, 2, 3, 400, &x2, &z2); CK(fabsf(x2 - x) < 0.5f && fabsf(z2 + z) < 0.5f);  // mirror image
      AdSpot(1000, 0, 0, 0, 1, 3, 400, &x, &z); CK(fabsf(x - 1400) < 0.5f && fabsf(z) < 0.5f); }
    printf(fails ? "adds_test: %d FAILED\n" : "adds_test: all ok (%d pockets, %d adds, %d anchors)\n", fails ? fails : AD_NPOCKETS, AD_NCHARS, AD_NANCHORS);
    return fails != 0;
}

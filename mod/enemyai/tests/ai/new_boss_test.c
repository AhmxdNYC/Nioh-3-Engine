// new_boss_test.c - nobody of ours round a new boss (ai/new_boss.h): every boss of Zack's tables is found by his own row, on his map, in his mission, while his row is on. A row added to those tables later is tested here by itself
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
#include "../../ai/field_boss_gen.h"
#include "../../ai/new_boss.h"
static int n_, bad_;
#define CK(x) do { ++n_; if (!(x)) { ++bad_; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
int main(void) {
    int left = 0;
    for (int i = 0; i < FB_ALL; ++i) { const FbRow* r = FbR(i); const float x = r->at[0][0], z = r->at[0][2]; const int f = !r->mission; float o[2][2]; if (NwLeft(r)) { CK(NwFind(r->map, r->mission, 1, 1, 1, x, z, 6000.0f, 0) == 0); ++left; continue; }   // Kasha in Crucible Manifested: the groups round her keep everybody
        CK(NwFind(r->map, r->mission, 1, 1, 0, x, z, NW_R, o) >= 1); CK(NwFind(r->map, r->mission, 1, 1, 0, x + 3400.0f, z, NW_R, 0) >= 1); CK(NwFind(r->map, r->mission, 0, 0, 0, x, z, NW_R, 0) == 0); CK(NwFind(r->map, r->mission ^ 0x55555u, 1, 1, 0, x, z, 100.0f, 0) == 0 || !f); }
    CK(left == 1); for (int i = 0; i < FB_ALL; ++i) CK(FbR(i)->mission != 0x34 || FbR(i)->no == 16);
    for (int i = 0; i < FB_NSWAP; ++i) { CK(NwFind(kFbSwap[i].map, 0, 0, 0, 1, kFbSwap[i].at[0], kFbSwap[i].at[2], NW_R, 0) >= 1); CK(NwFind(kFbSwap[i].map, 0, 0, 0, 0, kFbSwap[i].at[0], kFbSwap[i].at[2], NW_R, 0) == 0); }
    for (int i = 0; i < MB_NSWAP; ++i) CK(NwFind(0, kMbSwap[i].mission, 0, 0, 1, kMbSwap[i].at[0], kMbSwap[i].at[2], NW_R, 0) >= 1);
    CK(NwFind(0x96, 0, 1, 1, 1, 1e6f, 1e6f, NW_R, 0) == 0); int hit[2] = {0}, all = 0;   // how many groups of the open field that takes
    for (int i = 0; i < SD_NGROUP; ++i) { const int m = kSdTabMap[kSdGroup[i].tab]; if (!m) continue; float x, z; SdPos(kSdGroup[i].owner, &x, &z); ++all; hit[0] += NwFind(m, 0, 1, 1, 1, x, z, NW_R, 0) > 0; } CK(hit[0] > 0 && hit[0] * 10 < all);
    printf("%d of %d groups of the open field stand beside a new boss\nnew_boss: %d checks, %d bad\n", hit[0], all, n_, bad_); return bad_ != 0; }

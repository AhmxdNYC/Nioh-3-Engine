// hell_keep_test.c - nobody of ours in a lesser crucible before its waves (ai/hell_keep.h); moves nobody is made to start with (half_moves_gen.h). Run from mod/enemyai.
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
#include "../../ai/hell_keep.h"
#include "../../ai/reactions.h"
static int fails, checks;
#define CK(x) do { ++checks; if (!(x)) { ++fails; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)
int main(void) {
    // the two of 2027-01-01: 14:37, the village in Sengoku (camp 164 stood in the middle of the crucible), 14:44, the temple (camp 67)
    float x, z, o[2]; SdPos(164, &x, &z); CK(HlFind(0x96, x, 1e9f, z, HL_GROUP, o) && hypotf(o[0] - x, o[1] - z) < 500); SdPos(67, &x, &z); CK(HlFind(0x96, x, 1e9f, z, HL_GROUP, 0)); CK(!HlFind(0xE0, x, 1e9f, z, HL_GROUP, 0) && !HlFind(0, x, 1e9f, z, HL_GROUP, 0));
    // every one of them: its own middle counts, 50 m beside it nothing does, another floor neither; and there is a group in the tables in nearly all of them that used to bring adds
    int hells = 0, groups = 0, last = -1; for (int i = 0; i < CW_N; ++i) { const CwRow* c = &kCw[i]; if (!c->hell || !c->map || c->fight == last) continue; last = c->fight; ++hells; CK(HlFind(c->map, (float)c->x, (float)c->y, (float)c->z, HL_KEEP, 0) && !HlFind(c->map, (float)c->x, (float)c->y + 4000.0f, (float)c->z, HL_KEEP, 0)); }
    for (int i = 0; i < SD_NGROUP; ++i) { const int map = kSdTabMap[kSdGroup[i].tab]; SdPos(kSdGroup[i].owner, &x, &z); groups += map && HlFind(map, x, 1e9f, z, HL_GROUP, 0); }
    printf("%d lesser crucibles, %d groups of the tables stand in one\n", hells, groups); CK(hells == 31 && groups >= 29 && groups < 60);
    // the landing of the skeletons' leap, and the same for the whole table: sorted, found, nothing else found
    const int f = RxFileByKey(0x37C26896u); CK(f >= 0 && HmHalf(f, 0x4E93) && !HmHalf(f, 0x4E2A) && !HmHalf(-1, 0x4E93) && HmGun(f)); for (int i = 0; i < HM_N; ++i) CK((!i || kHm[i] > kHm[i - 1]) && HmHalf((int)(kHm[i] >> 16), kHm[i] & 0xFFFF));
    { RxLearnTab t; memset(&t, 0, sizeof t); uint32_t rng = 7; int why; for (int i = 0; i < 3; ++i) RxLearnAdd(&t, f, 0x4E93, 300); (void)why; CK(RxChooseMove(&t, f, 300, 200, 100, &rng, &why) == 0); }
    printf("hell_keep_test: %d checks, %d failed\n", checks, fails); return fails != 0;
}

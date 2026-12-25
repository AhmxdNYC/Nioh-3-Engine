// readpunish_test.c - gcc -O0 -Isrc tests/readpunish_test.c -o /tmp/rp
#define RX_PURE_ONLY
#include <stdio.h>
#include "../../ai/readpunish.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static int okAll(const DmRow* r, void* c) { (void)r; (void)c; return 1; }
static int okNone(const DmRow* r, void* c) { (void)r; (void)c; return 0; }
static int okFront(const DmRow* r, void* c) { (void)c; return r->dir == 0; }
int main(void) {
    CK(RpnAnswers(0, 0, 0) && RpnAnswers(0, 1, 1));                                  // regular enemies always dodge -> poke
    CK(RpnAnswers(1, 1, 0) && !RpnAnswers(1, 1, 1) && !RpnAnswers(1, 0, 0));         // bosses: only humans with no real deflect / evade
    {   // the enemy's own dodge out of the full list (2026-12-22)
        int files = 0; for (int q = 0; q < 380; ++q) files += kDmOff[q + 1] > kDmOff[q]; CK(files >= 160 && kDmOff[380] == DM_N);
        for (int q = 0; q < DM_N; ++q) CK(kDm[q].dir <= 3 && kDm[q].id && kDm[q].mo < 10000);
        int f = -1; for (int q = 0; q < 380; ++q) for (int k = kDmOff[q]; k < kDmOff[q + 1]; ++k) if (kDm[k].id == 0x4E8F && kDm[k].mo == 1080 && kDmOff[q + 1] - kDmOff[q] == 15) f = q;   // F18404FB, the soldier that "had no dodge"
        CK(f >= 0); const DmRow* r = &kDm[kDmOff[f]]; const int n = kDmOff[f + 1] - kDmOff[f]; int side = 0, back = 0;
        for (uint32_t k = 0; k < 4000; ++k) { const int b = RpnDodgeRow(r, n, 0x4E8A, k * 2654435761u, okAll, 0); CK(b >= 0 && r[b].dir != 0); CK(r[b].id >= 0x4E8D && r[b].id <= 0x4E92); if (r[b].dir == 1) ++back; else ++side; }   // his stance's set
        CK(side > 2 * back && back > 500);
        for (uint32_t k = 0; k < 200; ++k) { const int b = RpnDodgeRow(r, n, 0, k * 7919u, okFront, 0); CK(b >= 0 && r[b].dir == 0); }   // only a front step works: that one
        CK(RpnDodgeRow(r, n, 0, 5, okNone, 0) == -1 && RpnDodgeRow(r, 0, 0, 5, okAll, 0) == -1);
    }
    CK(RpnDodgeDue(16, 8) == 134 && RpnDodgeDue(5, 8) == 0 && RpnDodgeDue(8, 8) == 0);
    CK(!RpnHitDrops(4000) && !RpnHitDrops(1080) && !RpnHitDrops(0) && RpnHitDrops(30000) && RpnHitDrops(31010));   // only a hit cancels a pending dodge
    if (!fails) printf("readpunish_test: all ok\n"); return fails ? 1 : 0;
}

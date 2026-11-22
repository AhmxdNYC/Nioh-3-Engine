// GH #158 (#128707): the retry pose needs floor proof from where the player stood. Offline, no game.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include "../src/retry_pose.h"
static void At(float x, float y, float z, int w, unsigned t, int ok, const float* pose) { float p[4] = {x, y, z, 7}; RpSampleTick(p, w, t, ok, pose); }
int main(void) {
    float o[4];
    // Report 158: round-1 pose 76403 3557 55897 is a void. The player stood on the arena floor elsewhere, then fell.
    const float voidPose[4] = {76403, 3557, 55897, 90};
    RpReset();
    At(76000, 3400, 56500, 0x96, 0, 1, voidPose); At(76050, 3402, 56520, 0x96, 500, 1, voidPose);  // grounded, 6 m away: no proof
    assert(!RpProven(voidPose));
    At(76403, 3557, 55897, 0x96, 1000, 1, voidPose);   // warped onto the void pose (step > RP_MAX_STEP? no: 6 m) ...
    At(76403, 2900, 55897, 0x96, 1500, 1, voidPose);   // ... and fell: not grounded
    At(76403, 1200, 55897, 0x96, 2000, 1, voidPose);
    assert(!RpProven(voidPose));
    assert(RpPick(voidPose, 0x96, o) == 2 && o[0] == 76050 && o[1] == 3402 && o[2] == 56520);
    assert(RpPick(voidPose, 0x97, o) == 1 && o[0] == 76403);   // another world: nothing better, keep
    // A real floor pose: the player landed ~1 m below it and stood -> proven, kept even after 64+ later samples.
    const float good[4] = {132925, 23421, 215347, 0};
    RpReset();
    At(132925, 23421, 215347, 0x96, 0, 1, good); At(132930, 23330, 215350, 0x96, 500, 1, good); At(132931, 23328, 215352, 0x96, 1000, 1, good);
    assert(RpProven(good));
    for (unsigned i = 0; i < 100; i++) At(140000 + (float)i * 10, 23000, 215000, 0x96, 1500 + i * 500, 1, good);
    assert(RpPick(good, 0x96, o) == 1 && o[0] == 132925 && o[1] == 23421);
    // Not a floor: dead / held / hazard samples (ok 0), a mid-air freeze would need ok=0 from the caller, warps break the pair.
    RpReset();
    At(0, 0, 0, 1, 0, 0, 0); At(0, 0, 0, 1, 500, 0, 0); assert(g_rp.n == 0);
    At(0, 0, 0, 1, 1000, 1, 0); At(5000, 0, 0, 1, 1500, 1, 0); assert(g_rp.n == 0);   // 50 m in 0.5 s = warp
    At(5010, 5, 0, 1, 2000, 1, 0); assert(g_rp.n == 1);
    At(5010, 5, 0, 2, 2500, 1, 0); assert(g_rp.n == 0);   // world change drops old floors
    const float none[4] = {1, 2, 3, 4};
    RpReset(); assert(RpPick(none, 1, o) == 1 && o[0] == 1 && o[3] == 4);   // nothing known: keep
    float bad[4] = {NAN, 0, 0, 0}; RpSampleTick(bad, 1, 0, 1, 0); assert(!g_rp.hasPrev);
    // Proof via RpPick from the stored ring (pose set after the samples).
    RpReset(); At(10, 100, 10, 3, 0, 1, 0); At(12, 98, 12, 3, 500, 1, 0);
    const float later[4] = {0, 150, 0, 0}; assert(RpPick(later, 3, o) == 1 && RpProven(later));
    puts("retry pose PASS: GH158 void round-1 pose -> last grounded pose; real floor kept; dead/warp/world-change samples ignored");
    return 0;
}

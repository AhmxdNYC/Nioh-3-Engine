// user 2026-12-25 16:2x: plan-level combo start (mod/training/moves/move_plan_hold.h), offline.
// Checks the plan -> action map (Rodrigo seed + majority learning), the hold mask (head plan and movement plans stay free, every other
// attack plan held), the held recast never reaching 0 while held, and the release back to the native value (saved minus time held).
// The model planner below is the game's weighted pick (920D40) as far as it matters here: a plan whose recast > 0 is skipped.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "../../training/moves/move_plan_hold.h"

static int is_atk(uint32_t chr, uint32_t a) { (void)chr; return a >= 0x4E20 && a != 0x4E35; }  // test rule: steps 0x3FB.. and the phase change are not attacks
// model planner: weighted pick over candidate plans, skipping plans with recast > 0 (deterministic: the eligible plan with most weight)
static int pick(const int* cand, const int* w, int nc, const float* rec) {
    int best = -1, bw = 0;
    for (int k = 0; k < nc; ++k) if (!(rec[cand[k]] > 0.f) && w[k] > bw) { bw = w[k]; best = cand[k]; }
    return best;
}
int main(void) {
    const uint32_t ROD = 478923;
    MvPlanMap* m = MvPmFor(ROD, 1);
    assert(m && m->chr == ROD);
    // seed: 6-hit fire combo head 0x55F0 = plan 20, follow-ups 21 / 22; Fire combo A 0x5604 = plan 24; step 0x3FB = plan 8
    assert(MvPmPlanOf(m, 0x55F0) == 20 && MvPmPlanOf(m, 0x55F1) == 21 && MvPmPlanOf(m, 0x55F2) == 22);
    assert(MvPmPlanOf(m, 0x5604) == 24 && MvPmPlanOf(m, 0x3FB) == 8);
    assert(MvPmPlanOf(m, 0x1234) == -1);
    // majority learning: a single forced / misread pair does not overwrite a seeded plan, a new plan is learned
    MvPmLearn(m, 20, 0x5208); assert(MvPmPlanOf(m, 0x55F0) == 20);
    MvPmLearn(m, 50, 0x5730); assert(MvPmPlanOf(m, 0x5730) == 50);
    MvPmLearn(m, 50, 0x5730); MvPmLearn(m, 50, 0x5999); assert(m->act[50] == 0x5730);  // 2 votes vs 1
    // the boss map is found again, not rebuilt
    assert(MvPmFor(ROD, 1) == m && MvPmFor(12345, 0) == 0);

    // hold mask for the 6-hit fire combo (keep plan 20): plans 13 (0x5208), 72 (0x5DC0), 24 (0x5604) held; 8 (step), 12 (0x4E35), 20 free
    const int n = 81; uint8_t mask[MV_PLAN_N];
    const int k = MvPhMask(m, n, 20, 1, is_atk, mask);
    assert(k > 30);
    assert(mask[13] && mask[72] && mask[24] && mask[21] && mask[22]);
    assert(!mask[20] && !mask[8] && !mask[9] && !mask[10] && !mask[12]);
    assert(mask[0]);  // no learned action: held (holdUnknown); movement plans of Rodrigo are all learned / seeded
    uint8_t mask2[MV_PLAN_N]; MvPhMask(m, n, 20, 0, is_atk, mask2); assert(!mask2[0]);
    // gap: every attack plan held, the head too
    uint8_t gap[MV_PLAN_N]; MvPhMask(m, n, -1, 1, is_atk, gap); assert(gap[20] && !gap[8]);

    // live model (16:23:16 .. 16:23:31 own decisions): candidates his tree offered: plan 72 (0x5DC0, w 30), 13 (0x5208, w 40), 8 (step, w 10),
    // 20 (0x55F0, w 30). Without the hold the planner never gives 20 (13 wins); with the hold it gives 20, the head, as his own plan.
    float rec[MV_PLAN_N]; memset(rec, 0, sizeof rec);
    rec[72] = 0.25f;  // a plan already cooling down natively
    const int cand[] = {72, 13, 8, 20}; const int w[] = {30, 40, 10, 30};
    assert(pick(cand, w, 4, rec) == 13);
    MvPlanHold h; memset(&h, 0, sizeof h);
    DWORD now = 1000;
    assert(MvPhApply(&h, rec, n, mask, now) == k);
    assert(rec[13] >= MV_PLAN_HOLD_S && rec[72] >= MV_PLAN_HOLD_S && rec[20] == 0.f && rec[8] == 0.f);
    assert(pick(cand, w, 4, rec) == 20);
    // native timers tick down between pump ticks; the next tick raises them again: never 0 while held
    for (int t = 0; t < 50; ++t) { for (int p = 0; p < n; ++p) if (rec[p] > 0.f) rec[p] -= 0.016f; now += 16; MvPhApply(&h, rec, n, mask, now); assert(rec[13] > 0.f && rec[72] > 0.f); }
    // release after 800 ms held: plan 72 had 0.25 s natively -> 0; plan 13 had 0 -> 0; never raised above the current value
    MvPhReleaseAll(&h, rec, now);
    assert(rec[72] == 0.f && rec[13] == 0.f && !MvPhAny(&h));
    // a long native recast is given back minus the time held
    memset(&h, 0, sizeof h); rec[40] = 5.0f; uint8_t one[MV_PLAN_N]; memset(one, 0, sizeof one); one[40] = 1;
    MvPhApply(&h, rec, n, one, 2000); assert(rec[40] == 5.0f);  // already above the hold value: untouched
    MvPhReleaseAll(&h, rec, 3000); assert(rec[40] > 3.99f && rec[40] < 4.01f);
    // a plan leaving the mask is released at once (follow-up plans free when the round plays)
    memset(&h, 0, sizeof h); rec[21] = 0.f; memset(one, 0, sizeof one); one[21] = 1;
    MvPhApply(&h, rec, n, one, 4000); assert(rec[21] >= MV_PLAN_HOLD_S);
    one[21] = 0; MvPhApply(&h, rec, n, one, 4100); assert(rec[21] == 0.f && !h.held[21]);
    puts("plan_hold_test: OK");
    return 0;
}

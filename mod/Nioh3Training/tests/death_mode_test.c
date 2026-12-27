// user 2026-12-25 'When you die in a boss fight' (mod/training/player/death_mode.h), offline.
// Normal death (default 0): no session NoDeath, only HP 0 is a death (low HP is not), no RetryGrace refill, no field boss lethal reset,
// session stop only after the delay and never during a load. Reset (1) and Boss Rush keep the old rules.
#include <stdio.h>
#include <stdint.h>
#undef NDEBUG
#include <assert.h>
#include "../../training/player/death_mode.h"
int main(void) {
    assert(g_cfg_death_reset == 0);  // default = normal death
    // session NoDeath: only in reset mode or Boss Rush
    assert(DmNoDeath(1, 1, 0, 0) == 0);
    assert(DmNoDeath(1, 1, 1, 0) == 1);
    assert(DmNoDeath(0, 1, 1, 0) == 1);
    assert(DmNoDeath(0, 0, 1, 0) == 0);
    assert(DmNoDeath(1, 1, 0, 1) == 1);   // Boss Rush keeps NoDeath
    // beaten reading
    assert(DmBeaten(0, 0, 0, 0) == DM_NONE);
    assert(DmBeaten(0, 0, 1, 0) == DM_DIED);      // normal death: HP 0 = died, no refill / no round reset
    assert(DmBeaten(0, 0, 1, 1) == DM_NONE);      // HP 1 (or 1 % of max) without NoDeath is low HP, still alive
    assert(DmBeaten(0, 0, 1, 25) == DM_NONE);
    assert(DmBeaten(1, 0, 1, 1) == DM_RESET);     // reset mode: the old floor = beaten -> round reset
    assert(DmBeaten(0, 1, 1, 1) == DM_RESET);     // Boss Rush: old rule
    // RetryGrace refill only on the reset path
    assert(DmGraceApplies(0, 0) == 0 && DmGraceApplies(1, 0) == 1 && DmGraceApplies(0, 1) == 1);
    // field boss lethal-hit reset only in reset mode
    assert(DmFbrLethal(0) == 0 && DmFbrLethal(1) == 1);
    // session stop after a normal death
    assert(DmStopDue(0, 5000, 0) == 0);
    assert(DmStopDue(1, DM_NORMAL_STOP_MS - 1, 0) == 0);
    assert(DmStopDue(1, DM_NORMAL_STOP_MS, 0) == 1);
    assert(DmStopDue(1, 5000, 1) == 0);          // never during a load
    printf("death_mode_test: ok\n");
    return 0;
}

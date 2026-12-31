// death_mode_test.c - 'Normal death in boss fights' (training/player/death_mode.h), offline.
#include <stdio.h>
#undef NDEBUG
#include <assert.h>
#include "../../training/player/death_mode.h"
int main(void) {
    assert(g_cfg_normal_death == 0 && g_tr_died == 0);   // 3.0's behaviour is the default
    assert(DmNoDeath(1, 1, 0, 0) && DmNoDeath(0, 1, 0, 0) && !DmNoDeath(0, 0, 0, 0));  // off: as before
    assert(!DmNoDeath(1, 1, 1, 0) && DmNoDeath(1, 1, 1, 1));   // on: the game's own death, but not in a Boss Rush run
    assert(DmBeaten(0, 0, 0) == DM_RESET && DmBeaten(0, 0, 25) == DM_RESET && DmBeaten(1, 1, 1) == DM_RESET);
    assert(DmBeaten(1, 0, 0) == DM_DIED && DmBeaten(1, 0, 1) == DM_NONE && DmBeaten(1, 0, 25) == DM_NONE);  // low health is not a death
    assert(!DmStopDue(DM_NORMAL_STOP_MS - 1, 0) && DmStopDue(DM_NORMAL_STOP_MS, 0) && !DmStopDue(5000, 1));  // never while the game loads
    puts("death_mode_test: ok");
    return 0;
}

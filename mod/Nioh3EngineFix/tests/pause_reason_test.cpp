// pause_reason_test.cpp - menu::GamePauseReason order (src/menu/pause_reason_calc.h, GH #297) and the freeze cause it feeds.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../src/menu/pause_reason_calc.h"
#include "../../overlay/perfsnap_core.h"

int main() {
    assert(PauseReasonOf(false, false, false) == 0);
    assert(PauseReasonOf(true, false, false) == 1);
    assert(PauseReasonOf(false, true, false) == 2);
    assert(PauseReasonOf(true, true, false) == 1);
    // a loading screen: the 58A byte with the stop flags (and maybe the menu signal) -> loading
    assert(PauseReasonOf(false, true, true) == 3);
    assert(PauseReasonOf(true, true, true) == 3);
    assert(PauseReasonOf(false, false, true) == 3);
    // report #297 freeze #21 (inside load #7): 236 ms, read 55.5 MB, game thread 0 %, pause from the stop flags + 58A
    perfsnap::HitchIn h;
    h.gapMs = 236, h.gtCpuMs = 0, h.procCores = 4.04, h.rdMb = 55.5, h.gfMs = 27.5, h.w6Ms = 0, h.pso = 0;
    h.pause = PauseReasonOf(false, true, true);
    assert(!strcmp(perfsnap::HitchCauseName(perfsnap::ClassifyHitch(h, 12)), "loading"));
    h.pause = 2;  // the old order (stop flags first)
    assert(!strcmp(perfsnap::HitchCauseName(perfsnap::ClassifyHitch(h, 12)), "menu_or_pause"));
    // the mod menu open during a load still counts as the menu (its own freeze, not the load's)
    h.pause = 3, h.menu = true;
    assert(perfsnap::ClassifyHitch(h, 12) == perfsnap::kHMenu);
    std::printf("pause_reason_test: PASS\n");
    return 0;
}

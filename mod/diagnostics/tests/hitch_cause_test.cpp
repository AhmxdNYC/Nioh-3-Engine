// hitch_cause_test.cpp - the freeze cause a pause reason leads to (perfsnap_core.h ClassifyHitch, GH #297). The reason itself (1 game
// menu, 2 time stopped, 3 loading) comes from EngineFix through the Probe tool.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../perfsnap_core.h"

int main() {
    // report #297 freeze #21 (inside load #7): 236 ms, read 55.5 MB, game thread 0 %, pause from the stop flags + 58A
    perfsnap::HitchIn h;
    h.gapMs = 236, h.gtCpuMs = 0, h.procCores = 4.04, h.rdMb = 55.5, h.gfMs = 27.5, h.w6Ms = 0, h.pso = 0;
    h.pause = 3;
    assert(!strcmp(perfsnap::HitchCauseName(perfsnap::ClassifyHitch(h, 12)), "loading"));
    h.pause = 2;  // the old order (stop flags first)
    assert(!strcmp(perfsnap::HitchCauseName(perfsnap::ClassifyHitch(h, 12)), "menu_or_pause"));
    // the mod menu open during a load still counts as the menu (its own freeze, not the load's)
    h.pause = 3, h.menu = true;
    assert(perfsnap::ClassifyHitch(h, 12) == perfsnap::kHMenu);
    std::printf("hitch_cause_test: PASS\n");
    return 0;
}

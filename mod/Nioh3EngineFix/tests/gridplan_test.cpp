// gridplan_test.cpp - [Debug] GridProbe/GridFast -> 0x4A2E00 hook choice (#160086: GridFast = 1 works without GridProbe).
#include "../../perf/gridplan.h"
#include <cstdio>
using namespace gridplan;
static int fails = 0;
static void Check(int probe, int fast, Hook h, int mode, bool dropped) {
    const Plan p = Resolve(probe, fast);
    if (p.hook != h || p.fastMode != mode || p.fastModeDropped != dropped) {
        std::printf("FAIL probe=%d fast=%d -> hook %d mode %d dropped %d\n", probe, fast, (int)p.hook, p.fastMode, p.fastModeDropped);
        ++fails;
    }
}
int main() {
    Check(0, 0, Hook::None, 0, false);       // defaults: nothing hooked
    Check(0, 1, Hook::FastOnly, 1, false);   // #160086: GridFast alone installs the hook
    Check(0, 2, Hook::None, 0, true);        // A/B needs the probe's report windows
    Check(1, 0, Hook::Probe, 0, false);
    Check(1, 1, Hook::Probe, 1, false);
    Check(1, 2, Hook::Probe, 2, false);
    Check(0, 3, Hook::None, 0, false);       // out of range = off (as before)
    Check(1, -1, Hook::Probe, 0, false);
    std::printf(fails ? "gridplan_test: %d FAIL\n" : "gridplan_test: 8/8 PASS\n", fails);
    return fails ? 1 : 0;
}

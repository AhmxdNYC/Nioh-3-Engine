// vrr_start_test.cpp - VRR startup rule (FramePacing ready AND saved setting) and the online guard. No game.
#include "../../perf/vrr_start_calc.h"
#include <cstdio>
using namespace vrrstart;
static int bad = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++bad; } } while (0)

int main() {
    // the four combinations
    CHECK(!UserEnable(false, false));
    CHECK(!UserEnable(false, true));
    CHECK(!UserEnable(true, false));
    CHECK(UserEnable(true, true));
    // ... with every VRROnline value: only 0 changes the start value, and nothing turns it on without both
    for (int online = -1; online <= 1; ++online)
        for (int k = 0; k < 4; ++k) {
            const bool ready = (k & 1) != 0, saved = (k & 2) != 0;
            CHECK(StartEnable(ready, saved, online) == (k == 3 && online != 0));
        }
    // the online watcher runs only in auto mode with FramePacing ready
    CHECK(StartMode(true, -1) == Mode::Watch && StartMode(true, 0) == Mode::ForcedOff && StartMode(true, 1) == Mode::ForcedOn);
    for (int online = -1; online <= 1; ++online) CHECK(StartMode(false, online) == Mode::NotReady);

    // disarm at once, one time; rearm after 50 clean polls in a row
    Guard g;
    CHECK(g.Poll(false) == Act::None);
    CHECK(g.Poll(true) == Act::Suspend);
    CHECK(g.Poll(true) == Act::None);
    for (int i = 0; i < kPollsToRearm - 1; ++i) CHECK(g.Poll(false) == Act::None);
    CHECK(g.Poll(true) == Act::None);  // flicker: the count starts again
    for (int i = 0; i < kPollsToRearm - 1; ++i) CHECK(g.Poll(false) == Act::None);
    CHECK(g.Poll(false) == Act::Restore);
    CHECK(g.Poll(false) == Act::None);
    CHECK(g.Poll(true) == Act::Suspend);  // a second session disarms again
    static_assert(kPollsToRearm == 50);
    printf(bad ? "vrr_start_test: FAILED\n" : "vrr_start_test: PASS\n");
    return bad ? 1 : 0;
}

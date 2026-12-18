// GH #332: formtab::Step (boss_rematch/common/form_tab_chord.h), offline. Build: cl /EHsc /std:c++17 /I..\.. form_tab_chord_test.cpp
#include <cstdio>
#include "boss_rematch/common/form_tab_chord.h"
static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main() {
    using namespace formtab;
    constexpr uint16_t A = 0x1000, DU = 0x0001, DD = 0x0002;
    State s;
    CHECK(Step(s, 0) == 0);
    CHECK(Step(s, kRB) == 0);                                   // RB alone never shown
    CHECK(Step(s, kRB | kDLeft) == kRB);                        // RB leads the d-pad by one read
    CHECK(Step(s, kRB | kDLeft) == (kRB | kDLeft));
    CHECK(Step(s, kRB | kDLeft | kDRight) == (kRB | kDLeft));   // a second tab bit pressed mid-chord: pending one read
    CHECK(Step(s, kRB | kDLeft | kDRight) == (kRB | kDLeft | kDRight));
    CHECK(Step(s, kRB | kDRight | A) == (kRB | kDRight));       // A is not ours to pass
    CHECK(Step(s, kRB) == 0);
    // same-read press of RB and the d-pad: still RB first
    CHECK(Step(s, 0) == 0);
    CHECK(Step(s, kRB | kDRight) == kRB);
    CHECK(Step(s, kRB | kDRight) == (kRB | kDRight));
    CHECK(Step(s, kDRight) == 0);                               // RB released first: the d-pad is hidden
    CHECK(Step(s, kRB | kDRight) == 0);                         // and stays hidden until released
    CHECK(Step(s, kRB) == 0);
    // d-pad first (a soul core press), RB after: hidden
    CHECK(Step(s, kDLeft) == 0);
    CHECK(Step(s, kDLeft | kRB) == 0);
    CHECK(Step(s, kRB) == 0);
    // up / down never pass
    CHECK(Step(s, kRB | DU) == 0);
    CHECK(Step(s, kRB | DD) == 0);
    // a long chord stays shown; repeated taps each get the RB lead
    for (int i = 0; i < 3; ++i) {
        CHECK(Step(s, kRB) == 0);
        CHECK(Step(s, kRB | kDLeft) == kRB);
        for (int k = 0; k < 10; ++k) CHECK(Step(s, kRB | kDLeft) == (kRB | kDLeft));
    }
    // reset
    Reset(s);
    CHECK(s.eaten == 0 && s.live == 0 && s.pend == 0 && !s.rbShown);
    std::printf("form tab chord: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}

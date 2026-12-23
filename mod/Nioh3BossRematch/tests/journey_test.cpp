// journey_test.cpp - Boss Match difficulty rules (boss_rematch/journey_calc.h), offline. Run from mod/Nioh3BossRematch (build.bat does).
#include <cstdio>
#include "../../boss_rematch/journey_calc.h"

static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    using namespace journey;
    CHECK(!strcmp(Name(0), "your current Journey") && !strcmp(Name(4), "Nioh's Journey") && !strcmp(Name(5), "?") && !strcmp(Name(-1), "?"));

    // the header copy: only the first byte differs, and nothing is built from a header that looks different
    uint8_t h[16];
    uint64_t inner = 0;
    CHECK(Header(kSelCurrent, 0x123456789ABCull, 3, h));
    memcpy(&inner, h + 8, 8);
    CHECK(h[0] == 3 && !h[1] && !h[7] && inner == 0x123456789ABCull);
    CHECK(Header(1, 1, 4, h) && Header(5, 1, 1, h));
    CHECK(!Header(0, 1, 1, h) && !Header(7, 1, 1, h) && !Header(kSelCurrent, 0, 1, h) && !Header(kSelCurrent, 1, 0, h) && !Header(kSelCurrent, 1, 5, h));

    // unlocked: the current Journey, or a higher one with a cleared mission; a lower one never counts down
    const int none[5] = {}, third[5] = {0, 9, 0, 1, 0}, first[5] = {0, 40, 0, 0, 0};
    CHECK(Highest(1, none) == 1 && Highest(3, first) == 3 && Highest(1, third) == 3 && Highest(4, third) == 4);
    CHECK(Highest(0, third) == 0 && Highest(5, third) == 0);

    // the menu: round trip both ways, never your own Journey, never a locked one
    CHECK(Step(0, 1, 1, 3) == 2 && Step(2, 1, 1, 3) == 3 && Step(3, 1, 1, 3) == 0);
    CHECK(Step(0, -1, 1, 3) == 3 && Step(3, -1, 1, 3) == 2 && Step(2, -1, 1, 3) == 0);
    CHECK(Step(0, 1, 1, 1) == 0 && Step(0, -1, 1, 1) == 0 && Step(4, 1, 1, 0) == 0);
    CHECK(Step(4, 1, 1, 2) == 2);  // a choice from another save starts over
    for (int hi = 1; hi <= kCount; ++hi)
        for (int cur = 1; cur <= hi; ++cur)
            for (int dir = -1; dir <= 1; dir += 2)
                for (int p = 0, k = 0; k < 12; ++k) { p = Step(p, dir, cur, hi); CHECK(p >= 0 && p <= hi && p != cur); }

    // a start is refused unless everything is known and allowed
    CHECK(!Refusal(2, 3, 1, 0, 0, 0) && !Refusal(3, 3, 0, 7, -1, -1));
    CHECK(Refusal(2, 0, 1, 0, 1, 1) && Refusal(4, 3, 1, 0, 1, 1));
    CHECK(Refusal(2, 3, kModeInMission, 0, 1, 1) && Refusal(2, 3, 1, -1, 1, 1));
    CHECK(Refusal(2, 3, 1, 8, 0, 1) && Refusal(2, 3, 1, 8, -1, 1) && !Refusal(2, 3, 1, 8, 1, 0));
    CHECK(Refusal(2, 3, 1, 9, 1, 0) && Refusal(2, 3, 1, 9, 1, -1) && !Refusal(2, 3, 1, 9, 0, 1));
    printf("journey_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}

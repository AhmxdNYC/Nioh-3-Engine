// of_gate_test.cpp - of_gate_calc.h: the GameState tool's sample -> "may a change run on this frame". No game.
#include <cstdio>
#include <initializer_list>
#include "../of_gate_calc.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
using namespace ofgate;

static N3GameState S(uint32_t on, uint32_t known = kNeedKnown, uint32_t age = 5) {
    N3GameState s{};
    s.size = sizeof s;
    s.known = known;
    s.on = on;
    s.samples = 7;
    s.age_ms = age;
    return s;
}

int main() {
    // what the tool must have found: all three signals, once its search is over
    CHECK(CapsFound(0) == kSearching && CapsFound(kNeedCaps) == kSearching);
    CHECK(CapsFound(N3GS_CAP_SEARCHED | kNeedCaps) == kReady && CapsFound(N3GS_CAP_SEARCHED | kNeedCaps | N3GS_CAP_BLOCKS) == kReady);
    for (uint32_t c : {N3GS_CAP_FLAGS, N3GS_CAP_MENU, N3GS_CAP_CONTROL}) CHECK(CapsFound(N3GS_CAP_SEARCHED | (kNeedCaps & ~c)) == kNotHere);

    // no sample, none taken yet, or an old one: never usable, and the settle time starts again
    Watch w;
    CHECK(!w.Read(false, S(0), 1000).usable && !w.since);
    N3GameState none = S(0);
    none.samples = 0;
    CHECK(!w.Read(true, none, 1000).usable && !w.since);
    CHECK(!w.Read(true, S(0), 1000).usable && w.since);                      // first sample: not trusted yet
    CHECK(!w.Read(true, S(0), 1000 + kSettleMs - 1).usable);
    CHECK(w.Read(true, S(0), 1000 + kSettleMs).usable);
    CHECK(!w.Read(true, S(0, kNeedKnown, kFreshMs + 1), 2000).usable && !w.since);
    CHECK(!w.Read(true, S(0), 2010).usable);
    CHECK(w.Read(true, S(0, kNeedKnown, kFreshMs), 2010 + kSettleMs).usable);

    // the same two answers the menu's own detection gave: any of menu / time stop / control off = "a game menu", control off by itself
    auto at = [&](uint32_t on, uint32_t known = kNeedKnown) { return w.Read(true, S(on, known), 9000); };
    CHECK(!at(0).gameMenu && !at(0).controlOff);
    CHECK(at(N3GS_MENU).gameMenu && !at(N3GS_MENU).controlOff);
    CHECK(at(N3GS_PAUSED).gameMenu && !at(N3GS_PAUSED).controlOff);
    CHECK(at(N3GS_CONTROL_OFF).gameMenu && at(N3GS_CONTROL_OFF).controlOff);
    CHECK(!at(N3GS_LOADING | N3GS_MENU_NOW | N3GS_STICK_SCREEN).gameMenu);   // raw bits are not the debounced gate

    // a signal that could not be read counts as "on"
    for (uint32_t k : {N3GS_MENU, N3GS_PAUSED, N3GS_CONTROL_OFF}) CHECK(at(0, kNeedKnown & ~k).gameMenu && at(0, kNeedKnown & ~k).controlOff);
    w.Reset();
    CHECK(!w.since);
    printf("of_gate_test: %s\n", g_fail ? "FAIL" : "ok");
    return g_fail ? 1 : 0;
}

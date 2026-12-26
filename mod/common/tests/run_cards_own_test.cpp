// run_cards_own_test.cpp - which cards a build can use (run_cards_own_calc.h), alone and through the draw of the Boss run.
#include <cstdio>
#include "../run_cards_offer_calc.h"
static int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { if (++fails < 40) std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace n3run;
static bool Suits(const char* key, const PickOwn& o) { const int i = PickIndex(key); CHECK(i >= 0); return PickSuits(key, PickAt(i).weapon, o); }
int main() {
    PickOwn o;
    for (int i = 0; i < PickCount(); ++i) CHECK(PickSuits(PickAt(i).key, PickAt(i).weapon, o));  // not read: everything as before
    o.known = 1; o.weapons = 1u << 0 | 1u << 9;  // a spear and Ninja dual swords, nothing else
    CHECK(Suits("sig_spear", o) && Suits("sig_ninjaduals", o) && !Suits("sig_axe", o) && !Suits("sig_ninjato", o));
    CHECK(!Suits("bloodarts", o) && !Suits("readyarts", o) && !Suits("forbiddenart", o) && !Suits("endlesspouch", o) && !Suits("hungrycore", o));
    CHECK(Suits("twinsouls", o) && Suits("roninsvow", o) && Suits("shadowsvow", o) && Suits("threemasks", o) && Suits("livingpulse", o));
    o.arts = 1; CHECK(Suits("bloodarts", o) && !Suits("forbiddenart", o)); o.arts = 2; CHECK(Suits("forbiddenart", o));
    o.ninjutsu = 1; o.cores = 1; CHECK(Suits("endlesspouch", o) && Suits("hungrycore", o));
    o.weapons = 1u << 9; CHECK(!Suits("twinsouls", o) && !Suits("roninsvow", o) && !Suits("threemasks", o) && Suits("shadowsvow", o));
    o.weapons = 0; o.arts = o.ninjutsu = o.cores = -1; for (int i = 0; i < PickCount(); ++i) CHECK(PickSuits(PickAt(i).key, PickAt(i).weapon, o));  // what could not be read holds nothing back
    // every draw, elite draw and trade of many runs: never a card the build cannot use
    for (int code = 1; code <= 400; ++code) {
        PickRun p; PickStart(p, true, code * 97); p.own.known = 1; p.own.weapons = 1u << code % 8 | 1u << (8 + code % 7);
        for (int fight = 1; fight <= 25; ++fight) {
            if (!PickDraw(p, fight, ~0u, nullptr, fight % 4 == 0)) continue;
            for (int c : p.offer) CHECK(PickSuits(PickAt(c).key, PickAt(c).weapon, p.own));
            PickTake(p, fight % 3);
        }
    }
    std::printf("run_cards_own: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}

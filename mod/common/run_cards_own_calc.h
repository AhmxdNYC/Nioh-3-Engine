// run_cards_own_calc.h - the run's cards when the player keeps his own character (Roguelike: "My build" and the Boss run): which of them his build can use. One rule for both.
// Pure, no game access; tests: common/tests/run_cards_own_test.cpp. Who reads the character: roguelike/rl_kit_game.h KitOwn.
#pragma once
#include <cstdint>
#include <cstring>

namespace n3run {

struct PickOwn {
    int known = 0;         // 0 = not read (yet): nothing is held back
    uint32_t weapons = 0;  // bit = weapon type 0..15 (run_cards_build_calc.h kWeapons), every one he carries, not only the one in hand
    int arts = 0, ninjutsu = 0, talismans = 0, cores = 0;  // how many of each he has ready; -1 = this one could not be read
};
inline bool PickSuits(const char* key, int weapon, const PickOwn& o) {  // may this card be offered to this build. weapon: the card's own weapon, -1 = none
    if (!o.known) return true;
    const auto is = [key](const char* k) { return !std::strcmp(key, k); };
    if (weapon >= 0) return !o.weapons || (o.weapons >> weapon & 1);
    if (is("bloodarts") || is("readyarts")) return o.arts != 0;
    if (is("forbiddenart")) return o.arts < 0 || o.arts > 1;  // it forbids the one used most
    if (is("endlesspouch")) return o.ninjutsu != 0;           // it refills ninjutsu only
    if (is("hungrycore") || is("yokaiecho") || is("soulharvest") || is("corefury")) return o.cores != 0;
    if (is("threemasks") || is("roninsvow")) return !o.weapons || (o.weapons & 0x00FF);  // stances and the Samurai style
    if (is("shadowsvow")) return !o.weapons || (o.weapons & 0xFF00);
    if (is("twinsouls")) return !o.weapons || (o.weapons & (o.weapons - 1));  // a weapon he does not hold
    return true;
}

}  // namespace n3run

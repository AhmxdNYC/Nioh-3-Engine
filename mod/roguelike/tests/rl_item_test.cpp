// rl_item_test.cpp - Roguelike: the orders the run content hands to the game side (rl_item.h).
#include <cstdio>
#include "../rl_item.h"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace rl;
int main() {
    Orders o; Item it;
    CHECK(!o.Add(kOpGive, it) && !o.n);  // nothing is no order
    it.kind = kItWeapon; it.weapon = kAxe; it.gameId = 0x1C06; it.level = 5;
    for (int i = 0; i < kOrdersMax; ++i) CHECK(o.Add(kOpGive, it));
    CHECK(!o.Add(kOpGive, it) && o.n == kOrdersMax);
    Item b = it; b.level = 9; b.rank = 3; CHECK(SameThing(it, b));
    CHECK(ArmOf(it) == 0); b.place = 1; CHECK(ArmOf(b) == 2 && !SameThing(it, b)); b.weapon = kTonfa; CHECK(ArmOf(b) == 3); b.place = -1; CHECK(ArmOf(b) == 1); b = it;
    b.gameId = 0x8E8A; CHECK(!SameThing(it, b));
    Item s; s.kind = kItStat; s.stat = kMagic; Item t = s; t.amount = 10; CHECK(SameThing(s, t)); t.stat = kHeart; CHECK(!SameThing(s, t));
    Item c; c.kind = kItCard; c.def = 3; SetText(c.key, sizeof c.key, "tides"); Item d = c; CHECK(SameThing(c, d)); SetText(d.key, sizeof d.key, "a key that is far too long"); CHECK(!SameThing(c, d) && std::strlen(d.key) == sizeof d.key - 1);
    CHECK(StyleOf(kNinjaHoko) == kNinja && StyleOf(kHoko) == kSamurai && !std::strcmp(WeaponName(kWeapons), "?") && !std::strcmp(WeaponName(kSpear), "Spear"));
    std::printf(fails ? "%d FAILED\n" : "rl_item: ALL PASSED\n", fails);
    return fails != 0;
}

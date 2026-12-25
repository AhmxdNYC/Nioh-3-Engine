// rl_gear_calc.h - Roguelike: the gear of a run. Two weapons a style can be carried: a run starts with one each, and after the first boss a find may go into the empty
// second place. With both places full a find of another type asks which one goes. The same type never stands twice in one style: it is an upgrade of the one he has.
// Included at the end of rl_run_calc.h, which declares what it calls. Pure. Tests: tests/rl_content_test.cpp, tests/rl_sim_test.cpp.
#pragma once
#include "rl_run_calc.h"

namespace rl {

constexpr int kRollSecond = 70;     // a roll of its own (rl_classes_calc.h What), so that the rest of a run code stays what it was
constexpr int kSecondPct = 50;      // of the finds that could go into an empty second place
constexpr int kSwapAskPct = 38;     // of the finds of a third type with both places full: the player is asked which one goes. The others become the weaker one of his two, better

// a weapon as the kit gets it: with the one that stays beside it
inline Item ArmOrder(const Run& r, int arm) { Item it = Arm(r, arm); it.mateId = Arm(r, arm ^ 2).gameId; return it; }

inline void WearWeapon(Run& r, const Item& w, Orders& out, int place) {
    const int arm = StyleOf(w.weapon) + 2 * place;
    Item& old = Arm(r, arm);
    const bool other = old.weapon != w.weapon;
    if (old.kind) out.Add(kOpTake, old);
    old = w; old.place = (int16_t)place; out.Add(kOpGive, ArmOrder(r, arm));
    if (!other) return;
    bool any = false;
    for (int i = 0; i < kArtsEach; ++i) {  // arts learned earlier for this weapon wake up again; a new kind of weapon brings its first one
        const int d = w.weapon * kArtsEach + i;
        if (r.rank[d]) { any = true; out.Add(kOpRaise, DefItem(d, r.rank[d])); }
    }
    for (int i = 0; i < kArtsEach && !any; ++i) if (!r.blocked[w.weapon * kArtsEach + i]) { r.rank[w.weapon * kArtsEach + i] = 1; out.Add(kOpGive, DefItem(w.weapon * kArtsEach + i, 1)); any = true; }
}

// where a find of this type goes: 0, 1, or -1 = both places are full, the player says which one goes
inline int PlaceFor(const Run& r, int weapon) {
    const Item &a = r.weapon[StyleOf(weapon)], &b = r.second[StyleOf(weapon)];
    if (a.weapon == weapon) return 0;
    if (b.kind) return b.weapon == weapon ? 1 : -1;
    return r.bosses > 0 && Dice(r.code, r.room, kRollSecond).Pct(kSecondPct) ? 1 : 0;
}
inline Item MakeDrop(const Run& r) {  // never something that is worse in every way than what is worn
    Dice d(r.code, r.room, kRollDrop);
    const int type = r.now.type, level = HardFor(r).level + d.Roll(4) + (type == kNormal ? 0 : 3);
    if (d.Pct(45)) {
        const int set = d.Roll(kArmourSets), slot = d.Roll(kSlots), worn = r.armour[slot].level;
        return MakeArmour(set, slot, level > worn ? level : worn + 1);
    }
    const int style = d.Roll(2);
    int w = d.Pct(60) ? ClassAt(r.cls).pick[style][d.Roll(kPicks)] : style * 8 + d.Roll(8);
    const Item &a = r.weapon[style], &b = r.second[style];
    if (PlaceFor(r, w) < 0 && !Dice(r.code, r.room, kRollSecond + 1).Pct(kSwapAskPct)) w = b.level < a.level ? b.weapon : a.weapon;  // a fast run is not stopped by the same question all the time
    const int place = PlaceFor(r, w);
    const Item &worn = b.kind && (place > 0 || (place < 0 && b.level < a.level)) ? b : a;  // the one it is measured by
    Item it = MakeWeapon(w, d.Roll(kLooks), level > worn.level - 6 ? level : worn.level - 6);  // a reforged weapon does not make every find worthless
    if (type != kNormal || d.Pct(60)) { const Trait& t = TraitAt(d.Roll(kTraits)); it.fx = (int16_t)t.fx; it.fxValue = (int16_t)t.value; SetText(it.text, sizeof it.text, t.text); }
    if (it.weapon == worn.weapon && (!it.fx || it.fx == worn.fx) && it.level <= worn.level) it.level = worn.level + 1;
    it.place = (int16_t)place;
    return it;
}
// the choice at a find: take it or not; with both places full the first goes, the second goes, or not. The last row always leaves it
inline int GearRows(const Run& r) { return r.drop.kind == kItWeapon && r.drop.place < 0 ? 3 : 2; }
// second: only with both places full: it is the second weapon that goes, not the first
inline bool RunGear(Run& r, bool take, Orders& out, bool second) {
    out.n = 0;
    if (r.phase != kPhGear) return false;
    if (take && r.drop.kind == kItWeapon) { const Item w = r.drop; WearWeapon(r, w, out, w.place < 0 ? second : w.place); }
    if (take && r.drop.kind == kItArmour) { out.Add(kOpTake, r.armour[r.drop.slot]); r.armour[r.drop.slot] = r.drop; out.Add(kOpGive, r.drop); }
    r.drop = Item{};
    if (r.room < 0x7FFFFFF0) ++r.room;
    r.phase = kPhDoors;
    return RunDoors(r);
}

}  // namespace rl

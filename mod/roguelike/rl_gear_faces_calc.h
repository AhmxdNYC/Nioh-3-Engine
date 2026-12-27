// rl_gear_faces_calc.h - Roguelike: the words of the choice at a find (rl_gear_calc.h). Included at the end of rl_driver_calc.h. Pure; tests: tests/rl_driver_calc_test.cpp.
#pragma once
#include "rl_driver_calc.h"

namespace rl {

// what stands where the find would go; an empty Item = nothing, it goes into the empty second place
inline const Item& WornFor(const Run& r) { return r.drop.kind == kItWeapon ? Arm(r, ArmOf(r.drop)) : r.armour[r.drop.slot >= 0 && r.drop.slot < kSlots ? r.drop.slot : 0]; }
// the art a weapon of another type comes with: one learned earlier wakes up, else its first (WearWeapon). -1 = none
inline int ArtWith(const Run& r, int weapon) {
    for (int pass = 0; pass < 2; ++pass) for (int d = weapon * kArtsEach; d < (weapon + 1) * kArtsEach; ++d) if (pass ? !r.blocked[d] : r.rank[d] > 0) return d;
    return -1;
}
inline const char* TraitWords(const Item& t) {
    if (t.kind == kItArmour) { const int a = ArmourTraitOf(t); return a >= 0 ? ArmourTraitAt(a).text : t.text; }
    const int i = TraitOf(t); return i >= 0 ? TraitAt(i).text : "No special trait.";
}
inline void ArtRow(n3run::PickFace& f, int art, const char* what, const Combos& c) {
    if (art < 0) return;
    snprintf(f.foot, sizeof f.foot, "%s: %s", what, DefAt(art).name); snprintf(f.keys, sizeof f.keys, "%s", ComboOf(c, DefAt(art).skillId));
}
inline n3run::PickFace LeaveFace(const char* text) {
    n3run::PickFace f; f.kind = n3run::kPkPlain; f.icon = n3run::kIcLeave;
    snprintf(f.tag, sizeof f.tag, "Keep"); snprintf(f.name, sizeof f.name, "Leave it"); snprintf(f.text, sizeof f.text, "%s", text);
    return f;
}
inline n3run::PickFace SwapFace(const Run& r, int place, const Combos& c) {  // both places are full: the one that would go
    n3run::PickFace f; const Item& t = Arm(r, StyleOf(r.drop.weapon) + 2 * place); char s[96];
    f.kind = n3run::kPkDeal; f.icon = IconOf(t);
    snprintf(f.tag, sizeof f.tag, "Swap"); snprintf(f.right, sizeof f.right, "%s", place ? "Second weapon" : "First weapon");
    snprintf(f.name, sizeof f.name, "Swap out the %s", WeaponName(t.weapon));
    snprintf(s, sizeof s, "%s, level %d.", t.name, (int)t.level); snprintf(f.text, sizeof f.text, "%s %s", s, t.fx ? TraitWords(t) : "");
    if (!t.fx) SetText(f.text, sizeof f.text, s);
    ArtRow(f, ArtWith(r, t.weapon), "Its Martial Arts rest then, like", c);
    return f;
}
inline n3run::PickFace GearFace(const Run& r, int place, const Combos& c) {  // one row of the choice (GearRows); the last one leaves the find
    if (GearRows(r) == 3) return place < 2 ? SwapFace(r, place, c) : LeaveFace("Keep both of yours.");
    const bool free = r.drop.kind == kItWeapon && !WornFor(r).kind;  // the empty second place
    if (free && place) { char s[96]; snprintf(s, sizeof s, "Keep only the %s.", WeaponName(r.weapon[StyleOf(r.drop.weapon)].weapon)); return LeaveFace(s); }
    n3run::PickFace f; const Item& t = place ? WornFor(r) : r.drop;
    f.kind = place ? n3run::kPkPlain : n3run::kPkBuff; f.icon = IconOf(t);
    snprintf(f.tag, sizeof f.tag, "%s", place ? "Keep" : "Take");
    snprintf(f.right, sizeof f.right, "%s", place ? "You wear this" : free ? "Second weapon" : t.kind == kItWeapon ? WeaponName(t.weapon) : SlotName(r.drop.slot));
    ThingName(t, f.name, sizeof f.name);
    if (free) snprintf(f.text, sizeof f.text, "%s, level %d. You keep the %s too.", WeaponName(t.weapon), (int)t.level, WeaponName(r.weapon[StyleOf(t.weapon)].weapon));
    else snprintf(f.text, sizeof f.text, "Level %d. %.80s", (int)t.level, TraitWords(t));
    const int art = !place && t.kind == kItWeapon && t.weapon != WornFor(r).weapon ? ArtWith(r, t.weapon) : -1;  // the same type keeps the arts it has, on their buttons
    if (art >= 0) ArtRow(f, art, r.rank[art] ? "Your Martial Art for it" : "All its Martial Arts, like", c);
    return f;
}
// the find swaps one of two, or comes on top: the line under the rows is about it, what the room gave is told another way
inline bool GearAsks(const Run& r) { return r.drop.kind == kItWeapon && (r.drop.place < 0 || !WornFor(r).kind); }
inline const char* GearHead(const Run& r) { return GearRows(r) == 3 ? "You already carry two" : "Take or keep"; }
// the line under the rows: what the room gave; with a weapon that swaps or comes on top, what the rows do not say about it
inline void GearLine(const Run& r, const Combos& c, const char* got, char* out, int cap) {
    const Item& t = r.drop;
    if (t.kind == kItWeapon && !WornFor(r).kind) { snprintf(out, (size_t)cap, "%s: %s", t.name, TraitWords(t)); return; }
    if (GearRows(r) != 3) { snprintf(out, (size_t)cap, "%s", got); return; }
    int n = snprintf(out, (size_t)cap, "New: %s, %s, level %d. %s", WeaponName(t.weapon), t.name, (int)t.level, TraitWords(t));
    const int art = ArtWith(r, t.weapon); if (art < 0 || n < 0 || n >= cap) return;
    const char* const keys = ComboOf(c, DefAt(art).skillId);
    snprintf(out + n, (size_t)(cap - n), " %s: %s%s%s.", r.rank[art] ? "Your Martial Art for it" : "All its Martial Arts, like", DefAt(art).name, keys[0] ? ", " : "", keys);
}

}  // namespace rl

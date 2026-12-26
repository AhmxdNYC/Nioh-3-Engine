// rl_kit_orders_calc.h - Roguelike kit: which orders make sense, the ninjutsu slots and what the run gave that is used up. The last part of rl_kit_calc.h (include
// that one). Pure: no game. Tests: tests/rl_kit_test.cpp.
#pragma once
#include "rl_kit_calc.h"

namespace rl {
namespace kit {

// ---- which orders make sense at all ----
enum Why : int { kOk = 0, kNothing, kBadOrder, kNoId_, kNoPart, kNotHeld, kNotAllowed, kNoRoom, kNotThere, kNotRight, kFault };
inline const char* WhyText(int w) {
    static const char* const n[] = {"done", "nothing for the kit to do", "the order makes no sense", "no game id", "that part was not found on this game version", "no run is held, nothing touched",
                                    "the game does not allow this item here", "no room", "it is not there", "the game did something else than asked", "it faulted, nothing is touched again"};
    return w >= 0 && w <= kFault ? n[w] : "?";
}
constexpr int kUseTool = 4, kUseTalisman = 5, kUseAny = 6;  // SupplyKind kSupOneTool, kSupOneTalisman, kSupOneAny of the run loop: `amount` uses, each to the emptiest one
inline int Check(const Order& o, int can) {
    const Item& i = o.item;
    if (i.kind == kItCard || i.kind == kItTrait) return kNothing;
    if (o.op < kOpGive || o.op > kOpTake) return kBadOrder;
    switch (i.kind) {
        case kItWeapon: case kItArmour:
            if (!i.gameId) return kNoId_;
            if (i.kind == kItWeapon ? i.weapon < 0 || i.weapon >= kWeapons : i.slot < 0 || i.slot >= kSlots) return kBadOrder;
            if (o.op != kOpTake && (i.level < 1 || i.level > kLevelTop)) return kBadOrder;
            return can & kCanGear ? kOk : kNoPart;
        case kItRanged:
            if (!i.gameId) return kNoId_;
            if (o.op != kOpTake && (i.level < 1 || i.level > kLevelTop)) return kBadOrder;
            return can & kCanGear ? kOk : kNoPart;
        case kItAccessory:
            if (!i.gameId) return kNoId_;
            if (i.slot < 0 || i.slot > 1) return kBadOrder;
            if (o.op != kOpTake && (i.level < 1 || i.level > kLevelTop)) return kBadOrder;
            return can & kCanGear ? kOk : kNoPart;
        case kItArt: return !i.skillId ? kNoId_ : can & kCanSkills ? kOk : kNoPart;
        case kItSkill: return !i.skillId ? kNoId_ : i.amount > 0 ? ((can & (kCanSkills | kCanSkillActive)) == (kCanSkills | kCanSkillActive) ? kOk : kNoPart) : (can & kCanSkills ? kOk : kNoPart);
        case kItTool: return !i.skillId ? kNoId_ : o.op != kOpTake && (i.amount < 1 || i.amount > 99) ? kBadOrder : can & kCanNinjutsu ? kOk : kNoPart;
        case kItTalisman: return !i.gameId ? kNoId_ : o.op != kOpTake && (i.amount < 1 || i.amount > 99) ? kBadOrder : can & kCanTalismans ? kOk : kNoPart;
        case kItCore:
            if (!i.gameId) return kNoId_;
            if (i.slot < 0 || i.slot >= kCoreSlots) return kBadOrder;
            if (o.op != kOpTake && (i.level < 1 || i.level > kLevelTop)) return kBadOrder;
            return can & kCanCores ? kOk : kNoPart;
        case kItSpirit:
            if (!i.gameId && o.op != kOpTake) return kNoId_;
            if (i.slot < 0 || i.slot > 1) return kBadOrder;
            return can & kCanSpirits ? kOk : kNoPart;
        case kItStat: return i.stat < 0 || i.stat >= kStats || o.op == kOpTake || i.amount < 1 ? kBadOrder : can & kCanStats ? kOk : kNoPart;
        case kItSupply:
            if (o.op == kOpTake || i.amount < 1) return kBadOrder;
            if (i.supply == kSupHealth) return i.amount == 100 ? kOk : kBadOrder;  // the game has a full recovery, not a part of one
            if (i.supply == kSupUses) return kOk;
            if (i.supply == kSupGauge) return i.amount > 100 ? kBadOrder : can & kCanSpiritGauge ? kOk : kNoPart;
            if (i.supply >= kUseTool && i.supply <= kUseAny) return i.amount > 99 ? kBadOrder : can & ((i.supply != kUseTalisman ? kCanGauge : 0) | (i.supply != kUseTool ? kCanTalismans : 0)) ? kOk : kNoPart;
            if (i.supply == kSupItem || i.supply == kSupElixir) return !i.gameId && i.supply == kSupItem ? kNoId_ : i.amount > 99 ? kBadOrder : can & kCanSupplies ? kOk : kNoPart;
            return kBadOrder;
        default: return kBadOrder;
    }
}

// ---- ninjutsu slots: u16 each, 0 = free ----
inline int SlotWith(const uint16_t* s, int n, uint16_t a, uint16_t b) { for (int i = 0; i < n; ++i) if (s[i] && (s[i] == a || s[i] == b)) return i; return -1; }
inline int SlotFree(const uint16_t* s, int n) { for (int i = 0; i < n; ++i) if (!s[i]) return i; return -1; }
// uses back on a ninjutsu gauge: one use = the gauge's most divided by how many uses the run says it holds. Broken numbers stay as they are.
inline float GaugeBack(float now, float most, int uses, int back) {
    if (!(most > 0) || !(most <= 100000.f) || !(now >= 0) || !(now <= most) || back < 1) return now;
    const float to = back >= 99 || uses < 1 ? most : now + most * (float)back / (float)uses;
    return to > most ? most : to;
}
// what the run gave that is used up: the talisman list of the game is built again from the soul cores at every load, rest and core change, so what is on it by
// our hand is gone then. Remembered here, put back with "uses". The run loop says it again after a restart (kOpRaise).
constexpr int kKeepMax = 16;
constexpr int kOwnUses = 4;  // "My build": one use back = a quarter of the gauge. How many uses one of his own ninjutsu has is not read
struct Kept { int16_t kind; uint16_t id, skill; int uses; };
struct Keep {
    int n = 0; Kept k[kKeepMax] = {};
    Kept* Find(int kind, uint16_t id, uint16_t skill) { for (int i = 0; i < n; ++i) if (k[i].kind == kind && (kind == kItTool ? k[i].skill == skill : k[i].id == id)) return &k[i]; return nullptr; }
    bool Set(int kind, uint16_t id, uint16_t skill, int uses) {
        Kept* f = Find(kind, id, skill);
        if (!f) { if (n >= kKeepMax) return false; f = &k[n++]; }
        f->kind = (int16_t)kind; f->id = id; f->skill = skill; f->uses = uses;
        return true;
    }
    void Drop(int kind, uint16_t id, uint16_t skill) { Kept* f = Find(kind, id, skill); if (f) { *f = k[n - 1]; --n; } }
};
constexpr int kStrangers = 64;  // more things in the bag than a run can own: that is not the run's bag, hands off
constexpr int kThingsMost = 0x4000;  // lines in the game's list of things the kit can remember: what N3ItDecode takes at most (3.00.02 has 1500)
constexpr int kBagTidy = 2000, kTidyAtOnce = 200;  // the game's bag holds 2500: from here on, what he picked up and does not wear makes room

}  // namespace kit
}  // namespace rl

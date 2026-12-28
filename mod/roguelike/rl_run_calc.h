// rl_run_calc.h - Roguelike: one run from the class pick to death: three doors, their rewards, gear to take or keep, improvements without end. Pure, no game
// access, no allocation; Run is plain data and may be copied. Tests: tests/rl_content_test.cpp, tests/rl_sim_test.cpp.
//
// The run loop (rl_driver.h) calls, in this order:
//   RunStart(run, code, class, samurai pick, ninja pick, orders)      -> the kit carries out the orders
//   RunDoors(run)                                                     -> run.door[0..2]: the room and the exact reward behind each
//   RunEnter(run, door) -> run.now is the room to build; fight; on a clear:
//   RunClear(run, orders)                                             -> the rewards of that door, supplies; run.drop is the piece of gear on the ground
//   RunGear(run, take, orders, second)                                -> only then the next doors (RunDoors was called for them already by RunGear)
// The orders are to be done one after the other: what goes (kOpTake) stands before what comes.
// A wrong call at a wrong time returns false and changes nothing. An order that failed in the game: RunFailed gives a stat step for it.
// Same code and same choices = the same run, on every machine. Only integers decide what is offered.
#pragma once
#include <initializer_list>
#include "rl_rewards_calc.h"
#include "rl_meta_calc.h"
#include "../common/run_cards_own_calc.h"
#include "rl_powers_calc.h"
#include "../common/move_names/an_names_gen.h"

namespace rl {

enum Phase : int { kPhNone = 0, kPhDoors, kPhFight, kPhGear, kPhOver };
constexpr int kDoors = 3, kRewardsMax = 2, kRecent = 12, kPouch = 6, kCoreCarry = 2, kRangedCarry = 1, kAccCarry = 2, kStatStep = 10, kReforge = 3;
// What an offer is, as one number: a Def, a stat, a weapon (+ Arm) or armour (+ Slot) made better, or supplies.
constexpr int kOffStat = 1000, kOffReforge = 1100, kOffArmReforge = 1120, kOffSupply = 1200, kOffBig = 1300;  // from kOffBig on: the big ones of the first rooms (rl_early_calc.h)
struct Offer {
    int id = -1;        // see above
    int op = 0;         // kOpGive new, kOpRaise better
    Item item;          // as it will be handed to the kit
    int partner = -1;   // the Def (or kClassPartner / kTraitPartner) it goes with, -1 = none
    int makes = -1;     // Def two cards become when this one is taken, -1 = none
};
constexpr int kClassPartner = 2000, kTraitPartner = 2100 /* + Arm */, kArmTraitPartner = 2110 /* + Slot */, kOwnPartner = 2200, kPowerPartner = 2300;  // + the way: his own arts, ninjutsu, talismans or cores
struct Door { Room room; int nRewards = 0; Offer reward[kRewardsMax]; int dropKind = kItNone, dropHeavy = 0, dropSlot = -1; int move = -1; };  // move: the Martial Art that is learned there on top (rl_learn_calc.h), a line of kFull; -1 = none
constexpr int kMoveBytes = (kFullArts + 7) / 8;
struct Run {
    int phase = kPhNone, code = 0, cls = 0, levelCap = 0, spirit = 0;  // spirit: SpiritAt, -1 = could not be given
    bool noGauge = false;    // this game version cannot fill the Amrita and Spirit gauge: nothing that speaks of it is offered
    int room = 0;            // the room at hand; also how many were cleared
    int bosses = 0;          // how many bosses fell
    int rank[kDefs] = {};    // 0 = not owned
    bool blocked[kDefs] = {};
    bool artsPlain = false;  // this game version cannot tell which move is on: a Martial Art can be had, but its improvements would do nothing
    Item weapon[2], armour[kSlots], second[2];  // by style; second: the second weapon of a style, empty until one is found (rl_gear_calc.h)
    int stat[kStats] = {};
    int power = -1, powerRank = 0, kiPct = kKiOwn;  // the starting power (rl_powers_calc.h), and his most Ki without it, % of the game's own
    int16_t coreAt[2] = {-1, -1}, accAt[2] = {-1, -1};  // what sits in the two places for soul cores and for accessories
    int recent[kRecent] = {};  // offers of the last doors, not to be repeated at once
    int nRecent = 0;
    int redo = 0;            // how often new rewards were bought for the doors at hand (rl_shop_calc.h)
    int freeRerolls = 0, traitBonusPct = 0;  // from the upgrades (rl_meta_calc.h)
    Door door[kDoors];
    Room now;
    int taken = 0;           // the door that was taken
    Item drop;
    uint8_t moves[kMoveBytes] = {}, noMove[kMoveBytes] = {};  // the Martial Arts learned besides the three of each weapon, a bit for each line of kFull; noMove: the game did not give it
    // "My build" (cls == kMine): what the player came with (KitOwn). weapon[] and armour[] stay empty, nothing in them is ever ordered
    n3run::PickOwn own;
    int first = kFirstLevel;  // the level of the first room
    Can can;                  // what this game can do, for the rooms
    Seen seen;                // who fought in the last two rooms: the next ones have others
    bool Mine() const { return cls == kMine; }
};
inline const Item& Arm(const Run& r, int i) { return i & 2 ? r.second[i & 1] : r.weapon[i & 1]; }  // the four weapons: rl_item.h ArmOf
inline Item& Arm(Run& r, int i) { return i & 2 ? r.second[i & 1] : r.weapon[i & 1]; }
inline Hard HardFor(const Run& r) { return HardOf(r.room, r.levelCap, r.first); }
inline bool Carries(const Run& r, int weapon) { return r.Mine() ? !r.own.weapons || (r.own.weapons >> weapon & 1) : r.weapon[StyleOf(weapon)].weapon == weapon || r.second[StyleOf(weapon)].weapon == weapon; }
inline int OwnWays(const Run& r) { return !r.Mine() ? 0 : (r.own.arts ? kWayArts : 0) | (r.own.ninjutsu ? kWayTools : 0) | (r.own.talismans ? kWayTalismans : 0) | (r.own.cores ? kWayCore : 0); }
// the k-th (0, 1) of the two stats this run improves most: the class's, or the highest ones of his own that are not full. -1 = none
inline int MainStat(const Run& r, int k) {
    if (!r.Mine()) return ClassAt(r.cls).stat[k];
    int a = -1, b = -1;
    for (int s = 0; s < kStats; ++s) { if (r.stat[s] >= kStatMax) continue; if (a < 0 || r.stat[s] > r.stat[a]) { b = a; a = s; } else if (b < 0 || r.stat[s] > r.stat[b]) b = s; }
    return k ? b : a;
}
inline int LowStat(const Run& r) {  // of those two the lower one that is not full, -1 = none
    int low = -1;
    for (int k = 0; k < 2; ++k) { const int s = MainStat(r, k); if (s >= 0 && r.stat[s] < kStatMax && (low < 0 || r.stat[s] < r.stat[low])) low = s; }
    return low;
}
inline int LoopOf(const Run& r) { return PlaceOf(r.room).loop; }

// ---- what the player has ----
inline bool Active(const Run& r, int def) {  // owned and of use now: an art or a card of a weapon that is not worn rests
    const Def d = DefAt(def);
    return r.rank[def] > 0 && (d.weapon < 0 || Carries(r, d.weapon));
}
inline int Pouch(const Run& r) { int n = 0; for (int i = kArtDefs; i < kDefs; ++i) if (r.rank[i] && (OtherAt(i - kArtDefs).kind == kItTool || OtherAt(i - kArtDefs).kind == kItTalisman)) ++n; return n; }
inline int Cores(const Run& r) { int n = 0; for (int i = kArtDefs; i < kDefs; ++i) if (r.rank[i] && OtherAt(i - kArtDefs).kind == kItCore) ++n; return n; }
inline int RangedCount(const Run& r) { int n = 0; for (int i = kArtDefs; i < kDefs; ++i) if (r.rank[i] && OtherAt(i - kArtDefs).kind == kItRanged) ++n; return n; }
inline int Accessories(const Run& r) { int n = 0; for (int i = kArtDefs; i < kDefs; ++i) if (r.rank[i] && OtherAt(i - kArtDefs).kind == kItAccessory) ++n; return n; }
// where a soul core or an accessory sits: its own place, else a free one. A place whose thing is gone is free
inline int SeatOf(const Run& r, const int16_t (&at)[2], int def) {
    for (int i = 0; i < 2; ++i) if (at[i] == def) return i;
    for (int i = 0; i < 2; ++i) if (at[i] < 0 || !r.rank[at[i]]) return i;
    return 0;
}
static_assert(kCoreCarry == 2 && kAccCarry == 2, "SeatOf");
inline int Cards(const Run& r) { int n = 0; for (int i = kArtDefs; i < kDefs; ++i) if (OtherAt(i - kArtDefs).kind == kItCard) n += r.rank[i]; return n; }
inline int TraitOf(const Item& w) { for (int i = 0; i < kTraits; ++i) if (w.fx && TraitAt(i).fx == w.fx) return i; return -1; }
inline int ArmourTraitsOf(const Run& r) { return r.noGauge ? kArmourTraits - 1 : kArmourTraits; }  // the last one fills the gauges
inline int ArmourTraitOf(const Item& a) { for (int i = 0; i < kArmourTraits; ++i) if (a.fx && ArmourTraitAt(i).fx == a.fx) return i; return -1; }
// What goes with a thing that gives and likes these: something owned that gives what it likes, or likes what it gives. A Martial Art alone is no partner of
// "everybody has arts": it counts only the other way round, for a card or the like that lives from arts.
inline int PartnerOf(const Run& r, int gives, int likes, int self) {
    const ClassRow& c = ClassAt(r.cls);
    for (int pass = 0; pass < 2; ++pass) {  // cards and tools first, arts last
        for (int i = pass ? 0 : kArtDefs, e = pass ? kArtDefs : kDefs; i < e; ++i) {
            if (i == self || !Active(r, i)) continue;
            const Def d = DefAt(i);
            if ((likes & d.gives) || (gives & d.likes)) return i;
        }
        if (!pass) {
            if ((likes | gives) & PowerWays(r.power)) return kPowerPartner;
            if ((likes & c.gives) || (gives & c.likes)) return kClassPartner;
            for (int w : {kWayArts, kWayTools, kWayTalismans, kWayCore}) if (likes & w & OwnWays(r)) return kOwnPartner + w;
            for (int s = 0; s < 4; ++s) { const int t = TraitOf(Arm(r, s)); if (t >= 0 && ((likes & TraitAt(t).gives) || (gives & TraitAt(t).likes))) return kTraitPartner + s; }
            for (int s = 0; s < kSlots; ++s) { const int t = ArmourTraitOf(r.armour[s]); if (t >= 0 && ((likes & ArmourTraitAt(t).gives) || (gives & ArmourTraitAt(t).likes))) return kArmTraitPartner + s; }
        }
    }
    return -1;
}
inline const char* PartnerName(const Run& r, int p) {
    static_assert(kDefs < kOffStat && kOffSupply < kClassPartner, "numbers overlap");
    return p == kPowerPartner ? "your power" : p >= kOwnPartner ? p == kOwnPartner + kWayArts ? "your Martial Arts" : p == kOwnPartner + kWayTools ? "your ninjutsu" : p == kOwnPartner + kWayCore ? "your soul cores" : "your talismans" :
           p >= kArmTraitPartner ? SlotName(p - kArmTraitPartner) :
           p >= kTraitPartner ? WeaponName(Arm(r, p - kTraitPartner).weapon) :
           p == kClassPartner ? "your class bonus" : p >= 0 ? DefAt(p).name : "";
}
struct PairIds { int a, b, to; };
inline const PairIds& PairIdsAt(int i) {
    static const PairIds k[kPairs] = {
        {DefByKey(PairAt(0).a), DefByKey(PairAt(0).b), DefByKey(PairAt(0).to)},
        {DefByKey(PairAt(1).a), DefByKey(PairAt(1).b), DefByKey(PairAt(1).to)},
        {DefByKey(PairAt(2).a), DefByKey(PairAt(2).b), DefByKey(PairAt(2).to)},
    };
    return k[i];
}
inline int Makes(const Run& r, int def) {
    for (int i = 0; i < kPairs; ++i) {
        const PairIds& p = PairIdsAt(i);
        if ((def == p.a && r.rank[p.b]) || (def == p.b && r.rank[p.a])) return p.to;
    }
    return -1;
}

// ---- may it be offered, and as what ----
inline int MayNew(const Run& r, int def) {
    const Def d = DefAt(def);
    if (r.rank[def] || r.blocked[def] || (d.flags & kFlMerged)) return 0;
    if (r.noGauge && (d.kind == kItCard || d.kind == kItAccessory) && (d.gives & kWaySpirit)) return 0;
    if (r.Mine() ? d.kind != kItCard && d.kind != kItTrait : (d.flags & kFlMine) != 0) return 0;  // his own arts, ninjutsu and talismans stay what they are
    if (r.Mine() && ((!std::strcmp(d.key, "t_arts") && (!r.own.arts || r.artsPlain)) || !n3run::PickSuits(d.key, d.weapon, r.own))) return 0;
    if (d.weapon >= 0 && !Carries(r, d.weapon)) return 0;
    if (d.kind == kItTool || d.kind == kItTalisman) return Pouch(r) < kPouch;
    if (d.kind == kItCore) return Cores(r) < kCoreCarry;
    if (d.kind == kItRanged) return RangedCount(r) < kRangedCarry;
    if (d.kind == kItAccessory) return Accessories(r) < kAccCarry;
    if ((d.flags & kFlBossOnly) && !BossSoon(r.room)) return 0;
    if ((d.flags & kFlFew) && Cards(r) > 2 && Makes(r, def) < 0) return 0;
    if (d.flags & kFlStyle) for (int i = kArtDefs; i < kDefs; ++i) if (r.rank[i] && (OtherAt(i - kArtDefs).flags & kFlStyle)) return 0;
    if (d.flags & kFlNeeds) { bool ok = (OwnWays(r) & d.likes) != 0; for (int i = 0; i < kDefs && !ok; ++i) { const Def g = DefAt(i); ok = (g.kind == kItTool || g.kind == kItTalisman || g.kind == kItCore) && Active(r, i) && (g.gives & d.likes); } if (!ok) return 0; }
    for (int i = 0; i < kPairs; ++i) { const PairIds& p = PairIdsAt(i); if (r.rank[p.to] && (def == p.a || def == p.b)) return 0; }
    return 1;
}
inline int MayRaise(const Run& r, int def) {
    if (r.blocked[def] || !Active(r, def)) return 0;
    const Def d = DefAt(def);
    if (r.artsPlain && d.kind == kItArt) return 0;
    if (r.artsPlain && !std::strcmp(d.key, "t_arts")) return 0;
    return r.rank[def] < (d.kind == kItCard || d.kind == kItSkill ? d.max : d.kind == kItTrait ? TrainMost(d) : RankMaxOf(d.kind));
}
inline Item DefItem(int def, int rank) {
    const Def d = DefAt(def);
    Item it;
    it.kind = (int16_t)d.kind; it.def = (int16_t)def; it.weapon = (int16_t)d.weapon; it.gameId = d.gameId; it.skillId = d.skillId;
    it.proof = (int16_t)(d.gameId || d.skillId ? kFromTable : kNoId); it.rank = (int16_t)rank; it.amount = d.kind == kItTrait ? 0 : UsesOf(d, rank);
    SetText(it.key, sizeof it.key, d.key); SetText(it.name, sizeof it.name, d.name);
    if (d.kind == kItTrait) TrainText(d, rank, it.text, sizeof it.text);
    else if (rank > 1) RankText(d.kind, rank, it.text, sizeof it.text);
    else if (d.kind == kItArt) { SetText(it.text, sizeof it.text, "Martial Art: "); SetText(it.text + 13, sizeof it.text - 13, WeaponName(d.weapon)); }
    else SetText(it.text, sizeof it.text, d.text);
    return it;
}
inline Offer BigOffer(const Run& r, int id);
inline bool EarlyCore(const Run& r, int def);
inline bool EarlyOn(const Run& r);
inline const char* EarlyText(int def);
inline Offer MakeOffer(const Run& r, int id) {
    if (id >= kOffBig) return BigOffer(r, id);
    Offer o; o.id = id;
    const int level = HardFor(r).level;
    if (id < kDefs) {
        const Def d = DefAt(id);
        o.op = r.rank[id] ? kOpRaise : kOpGive;
        o.item = DefItem(id, r.rank[id] + 1);
        if (EarlyOn(r) && !r.rank[id] && EarlyText(id)[0]) SetText(o.item.text, sizeof o.item.text, EarlyText(id));  // before -> after
        if (EarlyCore(r, id)) { char t[100]; snprintf(t, sizeof t, "%s With a full gauge: you can throw it at once.", d.text); SetText(o.item.text, sizeof o.item.text, t); }
        if (d.kind == kItCore) { o.item.slot = (int16_t)SeatOf(r, r.coreAt, id); o.item.level = level; }
        if (d.kind == kItRanged) { o.item.level = level + (r.rank[id] ? kReforge : 0); }
        if (d.kind == kItAccessory) { o.item.slot = (int16_t)SeatOf(r, r.accAt, id); o.item.level = level + (r.rank[id] ? kReforge : 0); }
        o.partner = o.op == kOpGive ? PartnerOf(r, d.gives, d.likes, id) : -1;
        o.makes = Makes(r, id);
    } else if (id >= kOffSupply) {
        const int idx = id - kOffSupply;
        o.op = kOpGive; o.item.kind = kItSupply;
        o.item.supply = (int16_t)(idx == 3 ? kSupGauge : idx + 1);
        o.item.amount = o.item.supply == kSupElixir ? 3 : o.item.supply == kSupUses ? 99 : 100;
        if (o.item.supply == kSupElixir) { o.item.gameId = 0x05E7; o.item.proof = kFromTable; }
        SetText(o.item.name, sizeof o.item.name, o.item.supply == kSupElixir ? "3 Elixirs" : o.item.supply == kSupUses ? "Full ninjutsu and talismans" : o.item.supply == kSupGauge ? "Full Spirit and Amrita" : "Full Health");
        SetText(o.item.text, sizeof o.item.text, o.item.supply == kSupElixir ? "You get 3 Elixirs." : o.item.supply == kSupUses ? "Refills all ninjutsu and talisman uses." : o.item.supply == kSupGauge ? "Fills your Amrita and Spirit gauges." : "Heals you completely.");
    } else if (id >= kOffArmReforge) {
        const int slot = id - kOffArmReforge;
        const Item& a = r.armour[slot];
        o.op = kOpRaise; o.item = a; o.item.level = (a.level > level ? a.level : level) + kReforge; if (a.rank < kRankTop) ++o.item.rank;
        if (!a.fx) { const Trait& t = ArmourTraitAt(Dice(r.code, r.room, kRollReforge + 10 + slot).Roll(ArmourTraitsOf(r))); o.item.fx = (int16_t)t.fx; o.item.fxValue = (int16_t)t.value; SetText(o.item.text, sizeof o.item.text, t.text); }
    } else if (id >= kOffReforge) {
        const Item& w = Arm(r, id - kOffReforge);
        o.op = kOpRaise; o.item = w; o.item.level = (w.level > level ? w.level : level) + kReforge; if (w.rank < kRankTop) ++o.item.rank;
        if (!w.fx) { const Trait& t = TraitAt(Dice(r.code, r.room, kRollReforge + id - kOffReforge).Roll(kTraits)); o.item.fx = (int16_t)t.fx; o.item.fxValue = (int16_t)t.value; SetText(o.item.text, sizeof o.item.text, t.text); }
    } else {
        o.op = kOpRaise; o.item = MakeStat(id - kOffStat, kStatMax - r.stat[id - kOffStat] < kStatStep ? kStatMax - r.stat[id - kOffStat] : kStatStep);
    }
    return o;
}

inline bool RunDoors(Run& r);  // the three doors: rl_doors_calc.h

}  // namespace rl
#include "rl_early_calc.h"    // the first four rooms
#include "rl_learn_calc.h"    // the Martial Arts that are learned during the run
#include "rl_doors_calc.h"    // RunDoors: what stands at the three doors
#include "rl_run_steps_calc.h"  // Take, RunStart, RunEnter, RunClear, RunFailed
#include "rl_gear_calc.h"     // RunGear and the finds
#include "rl_run_own_calc.h"  // RunStartOwn: the start of a run with the player's own character

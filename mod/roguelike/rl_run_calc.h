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
#include "../common/run_cards_own_calc.h"

namespace rl {

enum Phase : int { kPhNone = 0, kPhDoors, kPhFight, kPhGear, kPhOver };
constexpr int kDoors = 3, kRewardsMax = 2, kRecent = 12, kPouch = 6, kStatStep = 10, kReforge = 3;
// What an offer is, as one number: a Def, a stat, a weapon (+ Arm) made better, or supplies.
constexpr int kOffStat = 1000, kOffReforge = 1100, kOffSupply = 1200;
struct Offer {
    int id = -1;        // see above
    int op = 0;         // kOpGive new, kOpRaise better
    Item item;          // as it will be handed to the kit
    int partner = -1;   // the Def (or kClassPartner / kTraitPartner) it goes with, -1 = none
    int makes = -1;     // Def two cards become when this one is taken, -1 = none
};
constexpr int kClassPartner = 2000, kTraitPartner = 2100 /* + Arm */, kOwnPartner = 2200;  // + the way: his own arts, ninjutsu or talismans
struct Door { Room room; int nRewards = 0; Offer reward[kRewardsMax]; };
struct Run {
    int phase = kPhNone, code = 0, cls = 0, levelCap = 0;
    int room = 0;            // the room at hand; also how many were cleared
    int bosses = 0;          // how many bosses fell
    int rank[kDefs] = {};    // 0 = not owned
    bool blocked[kDefs] = {};
    bool artsPlain = false;  // this game version cannot tell which move is on: a Martial Art can be had, but its improvements would do nothing
    Item weapon[2], armour[kSlots], second[2];  // by style; second: the second weapon of a style, empty until one is found (rl_gear_calc.h)
    int stat[kStats] = {};
    int recent[kRecent] = {};  // offers of the last doors, not to be repeated at once
    int nRecent = 0;
    Door door[kDoors];
    Room now;
    int taken = 0;           // the door that was taken
    Item drop;
    // "My build" (cls == kMine): what the player came with (KitOwn). weapon[] and armour[] stay empty, nothing in them is ever ordered
    n3run::PickOwn own;
    int first = kFirstLevel;  // the level of the first room
    Can can;                  // what this game can do, for the rooms
    bool Mine() const { return cls == kMine; }
};
inline const Item& Arm(const Run& r, int i) { return i & 2 ? r.second[i & 1] : r.weapon[i & 1]; }  // the four weapons: rl_item.h ArmOf
inline Item& Arm(Run& r, int i) { return i & 2 ? r.second[i & 1] : r.weapon[i & 1]; }
inline Hard HardFor(const Run& r) { return HardOf(r.room, r.levelCap, r.first); }
inline bool Carries(const Run& r, int weapon) { return r.Mine() ? !r.own.weapons || (r.own.weapons >> weapon & 1) : r.weapon[StyleOf(weapon)].weapon == weapon || r.second[StyleOf(weapon)].weapon == weapon; }
inline int OwnWays(const Run& r) { return !r.Mine() ? 0 : (r.own.arts ? kWayArts : 0) | (r.own.ninjutsu ? kWayTools : 0) | (r.own.talismans ? kWayTalismans : 0); }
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
inline int Pouch(const Run& r) { int n = 0; for (int i = kArtDefs; i < kDefs; ++i) if (r.rank[i] && OtherAt(i - kArtDefs).kind != kItCard) ++n; return n; }
inline int Cards(const Run& r) { int n = 0; for (int i = kArtDefs; i < kDefs; ++i) if (OtherAt(i - kArtDefs).kind == kItCard) n += r.rank[i]; return n; }
inline int TraitOf(const Item& w) { for (int i = 0; i < kTraits; ++i) if (w.fx && TraitAt(i).fx == w.fx) return i; return -1; }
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
            if ((likes & c.gives) || (gives & c.likes)) return kClassPartner;
            for (int w : {kWayArts, kWayTools, kWayTalismans}) if (likes & w & OwnWays(r)) return kOwnPartner + w;
            for (int s = 0; s < 4; ++s) { const int t = TraitOf(Arm(r, s)); if (t >= 0 && ((likes & TraitAt(t).gives) || (gives & TraitAt(t).likes))) return kTraitPartner + s; }
        }
    }
    return -1;
}
inline const char* PartnerName(const Run& r, int p) {
    static_assert(kDefs < kOffStat && kOffSupply < kClassPartner, "numbers overlap");
    return p >= kOwnPartner ? p == kOwnPartner + kWayArts ? "your Martial Arts" : p == kOwnPartner + kWayTools ? "your ninjutsu" : "your talismans" : p >= kTraitPartner ? WeaponName(Arm(r, p - kTraitPartner).weapon) : p == kClassPartner ? ClassAt(r.cls).passive : p >= 0 ? DefAt(p).name : "";
}
inline int Makes(const Run& r, int def) {
    for (int i = 0; i < kPairs; ++i) {
        const int a = DefByKey(PairAt(i).a), b = DefByKey(PairAt(i).b);
        if ((def == a && r.rank[b]) || (def == b && r.rank[a])) return DefByKey(PairAt(i).to);
    }
    return -1;
}

// ---- may it be offered, and as what ----
inline int MayNew(const Run& r, int def) {
    const Def d = DefAt(def);
    if (r.rank[def] || r.blocked[def] || (d.flags & kFlMerged)) return 0;
    if (r.Mine() ? d.kind != kItCard && d.kind != kItTrait : (d.flags & kFlMine) != 0) return 0;  // his own arts, ninjutsu and talismans stay what they are
    if (r.Mine() && ((!std::strcmp(d.key, "t_arts") && (!r.own.arts || r.artsPlain)) || !n3run::PickSuits(d.key, d.weapon, r.own))) return 0;
    if (d.weapon >= 0 && !Carries(r, d.weapon)) return 0;
    if (d.kind == kItTool || d.kind == kItTalisman) return Pouch(r) < kPouch;
    if ((d.flags & kFlBossOnly) && !BossSoon(r.room)) return 0;
    if ((d.flags & kFlFew) && Cards(r) > 2 && Makes(r, def) < 0) return 0;
    if (d.flags & kFlStyle) for (int i = kArtDefs; i < kDefs; ++i) if (r.rank[i] && (OtherAt(i - kArtDefs).flags & kFlStyle)) return 0;
    if (d.flags & kFlNeeds) { bool ok = (OwnWays(r) & d.likes) != 0; for (int i = 0; i < kDefs && !ok; ++i) ok = Active(r, i) && (DefAt(i).gives & d.likes); if (!ok) return 0; }
    for (int i = 0; i < kPairs; ++i) if (r.rank[DefByKey(PairAt(i).to)] && (!std::strcmp(d.key, PairAt(i).a) || !std::strcmp(d.key, PairAt(i).b))) return 0;
    return 1;
}
inline int MayRaise(const Run& r, int def) {
    if (r.blocked[def] || !Active(r, def)) return 0;
    const Def d = DefAt(def);
    if (r.artsPlain && d.kind == kItArt) return 0;
    if (r.artsPlain && !std::strcmp(d.key, "t_arts")) return 0;
    return r.rank[def] < (d.kind == kItCard ? d.max : d.kind == kItTrait ? TrainMost(d) : RankMaxOf(d.kind));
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
inline Offer MakeOffer(const Run& r, int id) {
    Offer o; o.id = id;
    const int level = HardFor(r).level;
    if (id < kDefs) {
        const Def d = DefAt(id);
        o.op = r.rank[id] ? kOpRaise : kOpGive;
        o.item = DefItem(id, r.rank[id] + 1);
        o.partner = o.op == kOpGive ? PartnerOf(r, d.gives, d.likes, id) : -1;
        o.makes = Makes(r, id);
    } else if (id >= kOffSupply) {
        o.op = kOpGive; o.item.kind = kItSupply; o.item.supply = (int16_t)(id - kOffSupply + 1);
        o.item.amount = o.item.supply == kSupElixir ? 3 : o.item.supply == kSupUses ? 99 : 100;
        if (o.item.supply == kSupElixir) { o.item.gameId = 0x05E7; o.item.proof = kFromTable; }
        SetText(o.item.name, sizeof o.item.name, o.item.supply == kSupElixir ? "Three Elixirs" : o.item.supply == kSupUses ? "Full Pouch" : "Full Health");
    } else if (id >= kOffReforge) {
        const Item& w = Arm(r, id - kOffReforge);
        o.op = kOpRaise; o.item = w; o.item.level = (w.level > level ? w.level : level) + kReforge; if (w.rank < kRankTop) ++o.item.rank;
        SetText(o.item.text, sizeof o.item.text, "Reforged: lifted above today's level.");
        if (!w.fx) { const Trait& t = TraitAt(Dice(r.code, r.room, kRollReforge + id - kOffReforge).Roll(kTraits)); o.item.fx = (int16_t)t.fx; o.item.fxValue = (int16_t)t.value; SetText(o.item.text, sizeof o.item.text, t.text); }
    } else {
        o.op = kOpRaise; o.item = MakeStat(id - kOffStat, kStatMax - r.stat[id - kOffStat] < kStatStep ? kStatMax - r.stat[id - kOffStat] : kStatStep);
    }
    return o;
}

// ---- the three doors ----
enum Seat : int { kSeatPartner = 0, kSeatNew, kSeatGrow, kSeats };
struct Choice { int id[kDefs + 32]; int w[kDefs + 32]; int n = 0; void Add(int i, int v) { if (v > 0 && n < kDefs + 32) { id[n] = i; w[n] = v; ++n; } } };
inline bool Recent(const Run& r, int id, int newest = kRecent) { for (int i = 0; i < r.nRecent && i < newest; ++i) if (r.recent[i] == id) return true; return false; }
inline void Fill(const Run& r, int seat, int pass, const int* got, int nGot, Choice& c) {  // pass 0: as wanted; 1: anything that was not there lately; 2: not in the very last choice; 3: anything
    const ClassRow& cls = ClassAt(r.cls);
    int owned = 0, kinds = 0; const int last = r.room > 0 && TypeOf(r.code, r.room - 1) != kNormal ? 2 * kDoors : r.room > 0 && MidRoom(r.code, r.room - 1) ? kDoors + 1 : kDoors;
    for (int i = 0; i < kDefs; ++i) if (Active(r, i)) owned |= DefAt(i).gives;
    for (int i = 0; i < nGot; ++i) if (got[i] < kDefs) kinds |= 1 << DefAt(got[i]).kind;
    const auto free = [&](int id) { for (int i = 0; i < nGot; ++i) if (got[i] == id) return false; return pass == 3 || !Recent(r, id, pass == 2 ? last : kRecent); };
    if (seat != kSeatGrow || pass)
        for (int i = 0; i < kDefs; ++i) {
            if (!free(i) || !MayNew(r, i)) continue;
            const Def d = DefAt(i);
            int w = 4 + ((d.gives | d.likes) & cls.ways ? 4 : 0) + (d.weapon >= 0 && d.kind == kItCard ? 4 : 0) + (kinds >> d.kind & 1 ? -3 : 0);
            if (seat == kSeatPartner && !pass) {
                const int p = PartnerOf(r, d.gives, d.likes, i);
                if (p < 0) continue;
                if (p == kClassPartner) w = 1 + w / 4;  // what the player chose himself counts for more than the class
                if (Makes(r, i) >= 0) w += 30;
            }
            if (seat == kSeatNew && !pass && d.gives && !(d.gives & ~owned)) w = 1;  // a way the player does not walk yet comes first
            c.Add(i, w);
        }
    if (seat == kSeatGrow || pass) {
        for (int i = 0; i < kDefs; ++i) if (free(i) && MayRaise(r, i)) c.Add(i, 6);
        for (int s = 0; s < 4 && !r.Mine(); ++s) if (Arm(r, s).kind && free(kOffReforge + s)) c.Add(kOffReforge + s, Arm(r, s).level + 6 < HardFor(r).level ? 14 : 5);
        for (int s = 0; s < kStats; ++s) if (free(kOffStat + s) && r.stat[s] < kStatMax) c.Add(kOffStat + s, MainStat(r, 0) == s || MainStat(r, 1) == s ? 7 : 2);
    }
    if (pass && c.n < 7) for (int s = 0; s < 3; ++s) if (free(kOffSupply + s)) c.Add(kOffSupply + s, 2);  // very deep, when little is left to improve: supplies rather than the same doors again
}
inline bool RunDoors(Run& r) {
    if (r.phase != kPhDoors) return false;
    const int type = TypeOf(r.code, r.room), each = type == kNormal ? 1 : 2;
    int got[kDoors * kRewardsMax + 1], n = 0;
    Dice d(r.code, r.room, kRollOffer);
    for (int k = 0; k < each; ++k)
        for (int s = 0; s < kSeats; ++s)
            for (int pass = 0; pass < 4; ++pass) {
                Choice c; Fill(r, s, pass, got, n, c);
                int sum = 0; for (int i = 0; i < c.n; ++i) sum += c.w[i];
                if (!sum) continue;
                int x = d.Roll(sum), i = 0;
                while (x >= c.w[i]) x -= c.w[i++];
                got[n++] = c.id[i];
                break;
            }
    int place[kDoors] = {0, 1, 2};
    Dice m(r.code, r.room, kRollShuffle);
    for (int i = kDoors - 1; i > 0; --i) { const int j = m.Roll(i + 1), t = place[i]; place[i] = place[j]; place[j] = t; }
    for (int i = 0; i < kDoors; ++i) {
        Door& o = r.door[place[i]];
        o = Door{};
        o.room = MakeRoom(r.code, r.room, place[i], r.levelCap, r.first, r.can);
        for (int k = 0; k < each; ++k) if (k * kSeats + (i + k) % kSeats < n) o.reward[o.nRewards++] = MakeOffer(r, got[k * kSeats + (i + k) % kSeats]);  // the second one from another seat than the first
    }
    for (int i = 0; i < kDoors && each == 1; ++i) if (r.door[i].room.mid) {  // the smaller boss is worth two: the second one goes with what he has, if there is such a thing
        Dice x(r.code, r.room, kRollMidReward);
        for (int pass = 0; pass < 4 && r.door[i].nRewards < 2; ++pass) {
            Choice c; Fill(r, kSeatPartner, pass, got, n, c);
            int sum = 0, k = 0; for (int j = 0; j < c.n; ++j) sum += c.w[j];
            if (!sum) continue;
            int at = x.Roll(sum); while (at >= c.w[k]) at -= c.w[k++];
            got[n++] = c.id[k]; r.door[i].reward[r.door[i].nRewards++] = MakeOffer(r, c.id[k]);
        }
    }
    int keep[kRecent], k = 0;  // the newest first
    for (int i = 0; i < n && k < kRecent; ++i) keep[k++] = got[i];
    for (int i = 0; i < r.nRecent && k < (n > 3 ? kRecent : 6); ++i) keep[k++] = r.recent[i];
    for (int i = 0; i < k; ++i) r.recent[i] = keep[i];
    r.nRecent = k;
    return true;
}

// ---- taking things. The gear is in rl_gear_calc.h ----
inline Item ArmOrder(const Run& r, int arm);
inline void WearWeapon(Run& r, const Item& w, Orders& out, int place = 0);
inline Item MakeDrop(const Run& r);
inline bool RunGear(Run& r, bool take, Orders& out, bool second = false);
inline int Take(Run& r, const Offer& o, Orders& out) {  // returns the card two others just became, or -1
    if (o.id >= kOffSupply) { out.Add(o.op, o.item); return -1; }
    if (o.id >= kOffReforge) { Arm(r, o.id - kOffReforge) = o.item; out.Add(o.op, ArmOrder(r, o.id - kOffReforge)); return -1; }
    if (o.id >= kOffStat) { r.stat[o.id - kOffStat] += o.item.amount; out.Add(o.op, o.item); return -1; }
    if (o.id < 0) return -1;
    ++r.rank[o.id];
    out.Add(o.op, DefItem(o.id, r.rank[o.id]));
    for (int i = 0; i < kPairs; ++i) {
        const int a = DefByKey(PairAt(i).a), b = DefByKey(PairAt(i).b), to = DefByKey(PairAt(i).to);
        if (!r.rank[a] || !r.rank[b]) continue;
        out.Add(kOpTake, DefItem(a, 1)); out.Add(kOpTake, DefItem(b, 1)); out.Add(kOpGive, DefItem(to, 1));
        r.rank[a] = r.rank[b] = 0; r.rank[to] = 1;
        return to;
    }
    return -1;
}
inline bool RunStart(Run& r, int code, int cls, int samurai, int ninja, Orders& out, int levelCap = 0) {
    r = Run{}; out.n = 0;
    if (code < 1 || code > kCodeMax || cls < 0 || cls >= kClasses || samurai < 0 || samurai >= kStartPicks || ninja < 0 || ninja >= kStartPicks) return false;
    const ClassRow& c = ClassAt(cls);
    r.code = code; r.cls = cls; r.levelCap = levelCap;
    const int level = HardOf(0, levelCap).level;
    for (int s = 0; s < kStats; ++s) { r.stat[s] = StartStat(cls, s); out.Add(kOpGive, MakeStat(s, r.stat[s])); }  // as whole numbers: the kit writes them
    for (int s = 0; s < kSlots; ++s) { r.armour[s] = MakeArmour(c.armour, s, level); out.Add(kOpGive, r.armour[s]); }
    WearWeapon(r, MakeWeapon(StartWeapon(cls, 0, samurai), 0, level), out);
    WearWeapon(r, MakeWeapon(StartWeapon(cls, 1, ninja), 0, level), out);
    for (int i = 0; i < kStartTools; ++i) { const int d = DefByName(c.tools[i]); if (d >= 0) { r.rank[d] = 1; out.Add(kOpGive, DefItem(d, 1)); } }
    Item e; e.kind = kItSupply; e.supply = kSupElixir; e.gameId = 0x05E7; e.proof = kFromTable; e.amount = 3; SetText(e.name, sizeof e.name, "Elixir");
    out.Add(kOpGive, e);
    r.phase = kPhDoors;
    return RunDoors(r);
}
inline bool RunEnter(Run& r, int door) {
    if (r.phase != kPhDoors || door < 0 || door >= kDoors) return false;
    r.taken = door; r.now = r.door[door].room; r.phase = kPhFight;
    return true;
}
inline bool RunClear(Run& r, Orders& out, int* merged = nullptr) {
    out.n = 0;
    if (merged) *merged = -1;
    if (r.phase != kPhFight) return false;
    const Door& o = r.door[r.taken];
    for (int k = 0; k < o.nRewards; ++k) { const int m = Take(r, o.reward[k], out); if (merged && m >= 0) *merged = m; }
    const bool boss = r.now.type == kBoss;
    Item s; s.kind = kItSupply; s.supply = kSupUses; s.amount = boss ? 99 : 1; SetText(s.name, sizeof s.name, "Ninjutsu and talismans");
    out.Add(kOpGive, s);
    if (boss) { s.supply = kSupHealth; s.amount = 100; SetText(s.name, sizeof s.name, "Full health"); out.Add(kOpGive, s); ++r.bosses; }
    const int elixirs = boss ? kElixirBoss : r.now.type == kElite ? kElixirElite : r.room % kElixirEvery == 0;
    if (elixirs) {
        s.supply = kSupElixir; s.gameId = 0x05E7; s.proof = kFromTable; s.amount = elixirs; SetText(s.name, sizeof s.name, "Elixir"); out.Add(kOpGive, s);
    }
    if (!r.Mine()) r.drop = MakeDrop(r);  // his own gear stays on: no find, the next doors come at once
    r.phase = kPhGear;
    return true;
}
inline void RunOver(Run& r) { r.phase = kPhOver; }  // died or left; room, bosses and the loop stay readable for the end card and the records

// ---- when something does not work out in the game ----
inline void RunBlock(Run& r, int def) { if (def >= 0 && def < kDefs) r.blocked[def] = true; }  // before the start's first doors or any time: never offered from the next doors on
inline void RunBlockCard(Run& r, const char* key) { RunBlock(r, DefByKey(key)); }
inline void RunFailed(Run& r, const Item& it, Orders& out) {  // the kit could not do this order: the thing is gone and does not come back; a stat step or elixirs instead
    out.n = 0;
    if (it.def < 0 || it.def >= kDefs) return;
    RunBlock(r, it.def);
    if (it.rank <= 1) r.rank[it.def] = 0; else if (r.rank[it.def] >= it.rank) r.rank[it.def] = it.rank - 1;
    const int low = LowStat(r);
    Take(r, MakeOffer(r, low >= 0 ? kOffStat + low : kOffSupply), out);
}
inline void RunLoseCards(Run& r) {  // Death's Bargain was called in: one of it is used up and all other cards are gone
    const int b = DefByKey("deathsbargain"), left = r.rank[b] - 1;
    for (int i = kArtDefs; i < kDefs; ++i) if (OtherAt(i - kArtDefs).kind == kItCard) r.rank[i] = 0;
    r.rank[b] = left > 0 ? left : 0;
}

}  // namespace rl
#include "rl_gear_calc.h"     // RunGear and the finds
#include "rl_run_own_calc.h"  // RunStartOwn: the start of a run with the player's own character

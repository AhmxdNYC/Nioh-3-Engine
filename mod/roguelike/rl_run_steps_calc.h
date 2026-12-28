// rl_run_steps_calc.h - Roguelike: taking rewards, starting, entering, clearing and failing steps of a run. Included at the end of rl_run_calc.h.
// Pure; tests: tests/rl_content_test.cpp, rl_sim_test.cpp.
#pragma once
#include "rl_run_calc.h"

namespace rl {

// ---- taking things. The gear is in rl_gear_calc.h ----
inline Item ArmOrder(const Run& r, int arm);
inline void WearWeapon(Run& r, const Item& w, Orders& out, int place = 0);
inline Item MakeDrop(const Run& r);
inline bool RunGear(Run& r, bool take, Orders& out, bool second = false);
inline int Take(Run& r, const Offer& o, Orders& out) {  // returns the card two others just became, or -1
    if (BigIs(o.id)) {  // the big ones of the first rooms
        const int b = o.id - kOffBig;
        if (b < kBigArmour) { Arm(r, b) = o.item; out.Add(o.op, ArmOrder(r, b)); }
        else if (b == kBigArmour) for (Item& a : r.armour) { const int level = HardFor(r).level; a.level = (a.level > level ? a.level : level) + kBigArmourLevels; if (a.rank < kRankTop) ++a.rank; out.Add(kOpRaise, a); }
        else if (b == kBigElixir) out.Add(o.op, o.item);
        else if (b == kBigPower) r.powerRank = 2;
        else if (b == kBigKi || b == kBigKiShop) r.kiPct += b == kBigKi ? kKiStep : kKiShop;  // the frame writes it (rl_fx.h): nothing for the kit to do
        else if (b >= kBigSecond) WearWeapon(r, o.item, out, 1);
        return -1;
    }
    const bool gauge = EarlyCore(r, o.id);
    if (o.id >= kOffSupply) { out.Add(o.op, o.item); return -1; }
    if (o.id >= kOffArmReforge) { r.armour[o.id - kOffArmReforge] = o.item; out.Add(o.op, o.item); return -1; }
    if (o.id >= kOffReforge) { Arm(r, o.id - kOffReforge) = o.item; out.Add(o.op, ArmOrder(r, o.id - kOffReforge)); return -1; }
    if (o.id >= kOffStat) { r.stat[o.id - kOffStat] += o.item.amount; out.Add(o.op, o.item); return -1; }
    if (o.id < 0) return -1;
    const Def td = DefAt(o.id);
    const int slot = td.kind == kItCore ? SeatOf(r, r.coreAt, o.id) : td.kind == kItAccessory ? SeatOf(r, r.accAt, o.id) : -1;
    if (slot >= 0) (td.kind == kItCore ? r.coreAt : r.accAt)[slot] = (int16_t)o.id;
    ++r.rank[o.id];
    Item it = DefItem(o.id, r.rank[o.id]);
    if (it.kind == kItCore) { it.slot = (int16_t)slot; it.level = HardFor(r).level; }
    if (it.kind == kItRanged) { it.level = HardFor(r).level + (r.rank[o.id] > 1 ? kReforge : 0); }
    if (it.kind == kItAccessory) { it.slot = (int16_t)slot; it.level = HardFor(r).level + (r.rank[o.id] > 1 ? kReforge : 0); }
    out.Add(o.op, it);
    if (gauge) { Item g; g.kind = kItSupply; g.supply = kSupGauge; g.amount = 100; SetText(g.name, sizeof g.name, "Spirit and Amrita"); out.Add(kOpGive, g); }
    if (it.kind == kItRanged) {
        uint16_t ammoId = 0; int amt = 0; AmmoOfRanged(it.gameId, &ammoId, &amt);
        Item am; am.kind = kItSupply; am.supply = kSupItem; am.gameId = ammoId; am.proof = kFromTable; am.amount = amt;
        SetText(am.name, sizeof am.name, "Ammo");
        out.Add(kOpGive, am);
    }
    for (int i = 0; i < kPairs; ++i) {
        const PairIds& p = PairIdsAt(i);
        if (!r.rank[p.a] || !r.rank[p.b]) continue;
        out.Add(kOpTake, DefItem(p.a, 1)); out.Add(kOpTake, DefItem(p.b, 1)); out.Add(kOpGive, DefItem(p.to, 1));
        r.rank[p.a] = r.rank[p.b] = 0; r.rank[p.to] = 1;
        return p.to;
    }
    return -1;
}
// one of the table's things he starts with, at rank 1: the doors then only offer to make it better
inline void StartThing(Run& r, int def, int level, Orders& out) {
    if (def < 0 || r.rank[def]) return;
    const int kind = DefAt(def).kind; Item it = DefItem(def, 1);
    if (kind == kItCore || kind == kItAccessory) { int16_t (&at)[2] = kind == kItCore ? r.coreAt : r.accAt; it.slot = (int16_t)SeatOf(r, at, def); at[it.slot] = (int16_t)def; it.level = level; }
    if (kind == kItRanged) it.level = level;
    if (kind == kItSkill) it.amount = -1;
    r.rank[def] = 1; out.Add(kOpGive, it);
    if (kind != kItRanged) return;
    uint16_t ammoId = 0; int amt = 0; AmmoOfRanged(it.gameId, &ammoId, &amt);
    Item am; am.kind = kItSupply; am.supply = kSupItem; am.gameId = ammoId; am.proof = kFromTable; am.amount = amt;
    SetText(am.name, sizeof am.name, "Ammo"); out.Add(kOpGive, am);
}
inline bool RunStart(Run& r, int code, int cls, int samurai, int ninja, Orders& out, int levelCap = 0, int spirit = 0, const MetaBonus& meta = MetaBonus{}, int power = -1) {
    r = Run{}; out.n = 0;
    if (code < 1 || code > kCodeMax || cls < 0 || cls >= kClasses || samurai < 0 || samurai >= kStartPicks || ninja < 0 || ninja >= kStartPicks) return false;
    const ClassRow& c = ClassAt(cls);
    r.code = code; r.cls = cls; r.levelCap = levelCap; r.spirit = spirit >= 0 && spirit < kSpirits ? spirit : 0;
    r.freeRerolls = meta.freeRerolls > 0 ? meta.freeRerolls : 0;
    r.traitBonusPct = meta.traitBonusPct > 0 ? meta.traitBonusPct : 0;
    r.kiPct = kKiStart; r.power = power >= 0 && power < kPowers ? power : -1; r.powerRank = r.power >= 0;
    const int level = HardOf(0, levelCap).level + kStartAhead;
    for (int s = 0; s < kStats; ++s) {
        r.stat[s] = StartStat(cls, s) + (meta.bonusStat > 0 && (c.stat[0] == s || c.stat[1] == s) ? meta.bonusStat : 0);
        out.Add(kOpGive, MakeStat(s, r.stat[s]));  // as whole numbers: the kit writes them
    }
    for (int s = 0; s < kSlots; ++s) { r.armour[s] = MakeArmour(c.armour, s, level); out.Add(kOpGive, r.armour[s]); }
    for (int i = 0; i < kBaseSkills; ++i) { Item b; b.kind = kItSkill; b.skillId = BaseSkillAt(i).id; b.proof = kFromTable; b.amount = -1; SetText(b.name, sizeof b.name, BaseSkillAt(i).name); out.Add(kOpGive, b); }
    for (const char* n : {"Flux", "Flux II", "Evade"}) StartThing(r, DefByName(n), level, out);
    WearWeapon(r, MakeWeapon(StartWeapon(cls, 0, samurai), 0, level), out);
    WearWeapon(r, MakeWeapon(StartWeapon(cls, 1, ninja), 0, level), out);
    for (int s = 0; s < 2; ++s) out.Add(kOpGive, MakeSpirit(r.spirit, s));
    for (const char* n : c.tools) StartThing(r, DefByName(n), level, out);
    StartThing(r, DefByName(c.ranged), level, out);
    StartThing(r, DefByName(c.accessory), level, out);
    Item e; e.kind = kItSupply; e.supply = kSupElixir; e.gameId = 0x05E7; e.proof = kFromTable; e.amount = kStartElixirs + (meta.elixirs > 0 ? meta.elixirs : 0); SetText(e.name, sizeof e.name, "Elixir");
    out.Add(kOpGive, e);
    if (meta.startSpiritPct > 0) {
        Item sp; sp.kind = kItSupply; sp.supply = kSupGauge; sp.amount = meta.startSpiritPct > 100 ? 100 : meta.startSpiritPct;
        SetText(sp.name, sizeof sp.name, "Spirit and Amrita"); out.Add(kOpGive, sp);
    }
    if (meta.pouch) {  // one more thing, of the kind he wants; the run code decides which
        int of[10], n = 0;
        for (int i = 0; i < kOtherDefs && n < 10; ++i) if (OtherAt(i).kind == (meta.pouch == kPouchCore ? kItCore : kItAccessory) && !r.rank[kArtDefs + i]) of[n++] = kArtDefs + i;  // the first ten soul cores are not from a DLC
        if (n) StartThing(r, of[Dice(code, 0, kRollDrop + 300).Roll(n)], level, out);
    }
    r.phase = kPhDoors;
    return RunDoors(r);
}
inline bool RunEnter(Run& r, int door) {
    if (r.phase != kPhDoors || door < 0 || door >= kDoors) return false;
    r.taken = door; r.now = r.door[door].room; r.phase = kPhFight; SeeRoom(r.seen, r.now);
    return true;
}
inline bool RunClear(Run& r, Orders& out, int* merged = nullptr) {
    out.n = 0;
    if (merged) *merged = -1;
    if (r.phase != kPhFight) return false;
    const Door& o = r.door[r.taken];
    for (int k = 0; k < o.nRewards; ++k) { const int m = Take(r, o.reward[k], out); if (merged && m >= 0) *merged = m; }
    if (o.move >= 0 && LearnMove(r, o.move)) out.Add(kOpGive, MoveItem(r, o.move));
    const bool boss = r.now.type == kBoss;
    Item s; s.kind = kItSupply; s.supply = kSupUses; s.amount = boss ? 99 : 1; SetText(s.name, sizeof s.name, "Ninjutsu and talismans");
    out.Add(kOpGive, s);
    if (boss) { s.supply = kSupHealth; s.amount = 100; SetText(s.name, sizeof s.name, "Full health"); out.Add(kOpGive, s); ++r.bosses; }
    const int elixirs = (r.power == kPwKillHeal ? 0 : boss ? kElixirBoss : r.now.type == kElite ? kElixirElite : kElixirNormal) + (r.now.deal == kDealElixir ? kDealElixirs : 0);
    if (elixirs) {
        s.supply = kSupElixir; s.gameId = 0x05E7; s.proof = kFromTable; s.amount = elixirs; SetText(s.name, sizeof s.name, "Elixir"); out.Add(kOpGive, s);
    }
    if (!r.Mine()) {
        for (int i = kArtDefs; i < kDefs; ++i) {
            if (!r.rank[i] || OtherAt(i - kArtDefs).kind != kItRanged) continue;
            uint16_t ammoId = 0; int amt = 0; AmmoOfRanged(OtherAt(i - kArtDefs).gameId, &ammoId, &amt);
            Item am; am.kind = kItSupply; am.supply = kSupItem; am.gameId = ammoId; am.proof = kFromTable; am.amount = boss ? amt : AmmoAfter(amt);
            SetText(am.name, sizeof am.name, "Ammo");
            out.Add(kOpGive, am);
            break;
        }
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

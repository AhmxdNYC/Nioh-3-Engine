// rl_driver_calc.h - Roguelike: what the run loop (rl_driver.h) decides, without the game: where an enemy may stand, who of a room is still to come, stands, fell or
// got lost, when the next group is due and when a room is won, what the Combat tool is told, and the words on the doors. Pure; tests: tests/rl_driver_calc_test.cpp.
#pragma once
#include <cmath>
#include <cstdio>
#include "rl_run_calc.h"
#include "rl_fight_calc.h"
#include "rl_acts_calc.h"
#include "rl_fx_calc.h"
#include "rl_combo_calc.h"
#include "../shared/abi/combat_abi.h"
#include "../shared/abi/bosses_abi.h"
#include "../common/run_cards_offer_calc.h"
#include "../common/bossrush_difficulty_calc.h"
#include "../common/boss_rhythm.h"

namespace rl {

constexpr int kLevelCap = 120;   // the highest level of a room, as in combat_level_calc.h: health grows to 3.5 times and not without end; past it damage goes on
constexpr int kLootOver = 6;     // the game itself varies the level it rolls by a few: only what is above that is wrong
constexpr int kGearTop = 200;    // the game's own highest level of a piece of gear (rl_kit_calc.h kLevelTop)

// ---- what the Combat tool is told. Every number of a room comes from HardOf; tier: the difficulty the player chose, 0 .. 3 ----
inline int Within(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
inline int SpeedOf(const Hard& h, int tier) { return Within(h.speedPct + TierAt(kSpeedTier, tier), 50, 200); }
inline int DamageOf(const Hard& h, int tier) { return Within(h.dmgPct + TierAt(kDmgTier, tier) + TierAt(kDmgTierAct, tier) * h.act, 10, 1000); }
inline void ListOf(const FightNow& f, int tier, N3RunRoom* out) {
    const Hard& h = f.room.hard;
    *out = N3RunRoom{}; out->size = sizeof *out;
    out->level = Within(h.level, 1, 999); out->speedPct = SpeedOf(h, tier); out->dmgPct = DamageOf(h, tier);
    for (int pass = 0; pass < 2; ++pass) for (int i = 0; i < f.n && out->n < N3RN_FOES; ++i) {  // the living first: the list may be too short for all who fell
        const FoeNow& e = f.foe[i];
        if (!e.handle || e.state < kFsComing || e.state > kFsDead || (e.state == kFsDead) != (pass == 1)) continue;  // a dead partner is still told: that he fell is what the rule waits for
        bool twice = false; for (int k = 0; k < out->n; ++k) twice = twice || out->foe[k].handle == e.handle;
        if (twice) continue;
        N3RunFoe& o = out->foe[out->n++];
        o.handle = e.handle; o.chr = e.chr; o.kind = e.kind; o.rules = e.rules; o.mate = e.mate >= 0 ? f.foe[e.mate].handle : 0;
    }
}
inline bool SameList(const N3RunRoom& a, const N3RunRoom& b) { return !std::memcmp(&a, &b, sizeof a); }
// A boss has the health of his level, the room's damage and the room's speed, which stays the same all the time; he fights with the game's own moves and choices. With the boss
// rhythm (common/boss_rhythm.h, off unless the player wants it) he fights as in Boss Rush on the difficulty of the run instead. What the cards do to him comes on top.
// calm: he has just appeared, and the player looks round first: he moves slowly and nothing of a rhythm comes yet.
constexpr int kBossCalmMs = 1800, kBossCalmSpeed = 45;
constexpr float kBossNarrow = 550.0f;  // cm: how far he may start where the arena is not known to be wide
inline float BossReach(float dist, bool wide) { return wide || dist < kBossNarrow ? dist : kBossNarrow; }
// What a boss's room may take from the player within a second, in % of his whole health: no fight is over before he could do anything. Rises with the difficulty, 100 = no limit
inline int BossMost(int tier) { static const int k[4] = {50, 65, 80, 100}; return k[Within(tier, 0, 3)]; }
inline int BossMostHit(int hit, uint64_t now, uint64_t before, uint64_t max, int most) {  // before: his health up to a second ago
    if (most >= 100 || !max || hit <= 0) return hit;
    const uint64_t part = max * (uint64_t)most / 100;
    if (before < now) before = now;
    const uint64_t floor = before > part ? before - part : 0;
    if (now <= floor) return 0;
    return floor && (uint64_t)hit > now - floor ? (int)(now - floor) : hit;
}
inline N3RushCfg BossCfg(const Room& r, int tier, bool rhythm, int code, const n3run::PickFx& fx, bool calm = false) {
    brush::Mods m = brush::DiffMods(Within(tier, 0, 3));
    m.v[brush::kMHpPct] = 100; m.v[brush::kMDmgPct] = 100; m.v[brush::kMKiPct] = 100; m.v[brush::kMMomDmg] = m.v[brush::kMMomSpd] = 0;
    N3RushCfg c = brush::BuildRushCfg(m, 0, Mix((uint32_t)code, (uint32_t)r.room + 1));
    c.dmgPct = DamageOf(r.hard, tier);
    if (!rhythm) rhythm::Off(c, SpeedOf(r.hard, tier));
    n3run::PickOnBoss(c, fx);
    if (calm) { c.basePct = kBossCalmSpeed; c.chancePct = 0; c.enrageAddPct = 0; }
    N3RushSanitize(&c);
    return c;
}

// ---- the kit's orders ----
inline bool SamePlace(const Item& a, const Item& b) { return a.kind == b.kind && (a.kind == kItWeapon ? ArmOf(a) == ArmOf(b) : a.kind == kItArmour && a.slot == b.slot); }
inline void FitOrders(Orders& o) {  // levels the game knows; and no gear is taken away before the new piece is on: the kit takes the old one out itself, so a new one that fails leaves him what he wore
    Orders r;
    for (int i = 0; i < o.n; ++i) {
        Order& x = o.o[i];
        if (x.item.kind == kItCard) continue;  // a card is no thing in the bag: the driver tells the fight itself (CardsTo)
        const bool gear = x.item.kind == kItWeapon || x.item.kind == kItArmour;
        if (gear || x.item.kind == kItRanged || x.item.kind == kItAccessory || x.item.kind == kItCore) x.item.level = Within(x.item.level, 1, kGearTop);
        bool follows = false; for (int k = i + 1; k < o.n && gear && x.op == kOpTake; ++k) follows = follows || (o.o[k].op == kOpGive && SamePlace(x.item, o.o[k].item));
        if (!follows) r.Add(x.op, x.item);
    }
    o = r;
}
inline void FitGear(Run& r) { for (int i = 0; i < 4; ++i) if (Arm(r, i).level > kGearTop) Arm(r, i).level = kGearTop; for (Item& a : r.armour) if (a.level > kGearTop) a.level = kGearTop; if (r.drop.level > kGearTop) r.drop.level = kGearTop; }
inline void Instead(Run& r, Orders& out) {  // for a reward that could not be given: a stat step of the class, or elixirs when those are full
    const int low = LowStat(r);
    Take(r, MakeOffer(r, low >= 0 ? kOffStat + low : kOffSupply), out);
}
// What the kit could not do. was = the run before these orders; what has to be done now goes into more. first = the orders of the run itself, not what followed from
// a failure. false = the run cannot go on (the start kit is not there).
inline bool AfterKit(Run& r, const Run& was, const Orders& o, const bool* done, bool start, bool first, bool* redraw, Orders& more) {
    more.n = 0;
    const auto add = [&more](const Orders& x) { for (int i = 0; i < x.n; ++i) more.Add(x.o[i].op, x.o[i].item); };
    for (int i = 0; i < o.n; ++i) {
        const Item& t = o.o[i].item; const int op = o.o[i].op;
        if (done[i] || op == kOpTake) continue;  // an old piece that is still in the bag harms nobody
        Orders x;
        if (start && (t.kind == kItWeapon || t.kind == kItStat)) return false;
        if (t.def >= 0) { RunFailed(r, t, x); if (r.phase == kPhDoors) *redraw = true; }
        else if (t.kind == kItArt) { MoveFailed(r, t.skillId); if (r.phase == kPhDoors) *redraw = true; Instead(r, x); }  // a move the game does not have: it is not offered again
        else if (!first && (t.kind == kItWeapon || t.kind == kItArmour)) continue;  // he wears what he wore: that was only made sure
        else if (t.kind == kItWeapon) {
            const int s = ArmOf(t);
            Arm(r, s) = Arm(was, s); *redraw = true;
            if (op == kOpGive && Arm(r, s).kind) x.Add(kOpRaise, ArmOrder(r, s)); else Instead(r, x);  // raise: nothing to do when he still has it
        } else if (t.kind == kItArmour) {
            if (start) { r.armour[t.slot].level = 1; continue; }  // a hole in the start armour: the next find for it is always better
            r.armour[t.slot] = was.armour[t.slot]; if (r.armour[t.slot].kind) x.Add(kOpRaise, r.armour[t.slot]);
        } else if (t.kind == kItSpirit) r.spirit = -1;  // the run goes on without
        else if (t.kind == kItStat) r.stat[t.stat] -= (int)t.amount;  // only this step: another one for the same stat may have gone through
        add(x);
    }
    return true;
}

// ---- the cards: the run content owns which ones the player has, common/run_cards_* what they do ----
inline void CardsTo(const Run& r, n3run::PickRun& p) {
    for (int i = kArtDefs; i < kDefs; ++i) {
        if (OtherAt(i - kArtDefs).kind != kItCard) continue;
        const int k = n3run::PickIndex(DefAt(i).key);
        if (k >= 0) p.taken[k] = r.rank[i];
    }
}
inline bool CardCan(int def, uint32_t can) {  // does this game version do what the card says
    const int k = n3run::PickIndex(DefAt(def).key);
    return k >= 0 && n3run::PickTagOf(k) != n3run::kTagNone && !(n3run::PickRoomNeed(k) & ~can);
}

// ---- the words ----
inline const char* CardWords(int def, int rank) { const int k = n3run::PickIndex(DefAt(def).key); return k < 0 ? DefAt(def).text : n3run::PickRoomText(k, rank - 1); }  // what the card says at this rank
inline const char* RewardText(const Offer& o) { return BigIs(o.id) ? o.item.text : o.item.kind == kItStat ? "" : o.item.kind == kItCard && o.item.rank > 1 && o.item.def >= 0 ? CardWords(o.item.def, o.item.rank) : o.item.text; }
inline const char* KindWord(const Item& t) {  // what sort of thing it is, for the front of its name; "" = the name says it
    switch (t.kind) {
        case kItWeapon: return std::strstr(t.name, WeaponName(t.weapon)) || std::strstr(t.name, "Hoko") ? "" : WeaponName(t.weapon);
        case kItArmour: return "Armour"; case kItArt: return "Martial Art"; case kItTool: return "Ninjutsu"; case kItTalisman: return "Talisman"; case kItCore: return "Soul Core"; case kItSkill: return "Skill";
        case kItAccessory: return "Accessory"; case kItRanged: return t.gameId == 0x10C9 ? "Matchlock" : t.gameId == 0x1A69 ? "Hand Cannon" : "Bow";
        case kItTrait: return std::strstr(t.name, "Training") ? "" : "Training"; default: return "";
    }
}
inline int ThingName(const Item& t, char* out, int cap) {  // "Soul Core: Enki", "Talisman: Fire", "Odachi: Yamato Odachi"
    const char* const k = KindWord(t); const char* const tail = t.kind == kItCore ? " Core" : t.kind == kItTalisman ? " Talisman" : "";
    const size_t n = std::strlen(t.name), m = std::strlen(tail); const bool off = m && n > m && !std::strcmp(t.name + n - m, tail);
    return snprintf(out, (size_t)cap, "%s%s%.*s", k, k[0] ? ": " : "", (int)(off ? n - m : n), t.name);
}
inline void RewardName(const Offer& o, char* out, int cap) {
    if (o.id >= kOffBig + kBigArmour) { const char* const front = o.id == kOffBig + kBigArmour ? "Armour" : o.id == kOffBig + kBigPower ? "Your power, stronger" : o.id >= kOffBig + kBigSecond ? "Second weapon" : ""; snprintf(out, (size_t)cap, "%s%s%s", front, front[0] ? ": " : "", o.id >= kOffBig + kBigSecond ? WeaponName(o.item.weapon) : o.item.name); return; }
    if (o.item.kind == kItStat) snprintf(out, (size_t)cap, "%s +%d", o.item.name, (int)o.item.amount);
    else if (o.op == kOpRaise && o.item.kind != kItWeapon && o.item.kind != kItArmour) { const int n = ThingName(o.item, out, cap); if (n > 0 && n < cap) snprintf(out + n, (size_t)(cap - n), ", rank %d", (int)o.item.rank); }
    else ThingName(o.item, out, cap);
}
inline int IconOf(const Item& t) {  // run_cards_icons_calc.h
    static const struct { const char* name; int icon; } k[] = {
        {"Shuriken", n3run::kIcStar}, {"Kunai", n3run::kIcKunai}, {"Fire Shuriken", n3run::kIcFlame}, {"Poison Shuriken", n3run::kIcPoison}, {"Pinwheel Shuriken", n3run::kIcStar}, {"Storm Kunai", n3run::kIcKunai},
        {"Caltrops", n3run::kIcSpikes}, {"Groundfire", n3run::kIcTrap}, {"Toxic Groundfire", n3run::kIcPoison}, {"Paralytic Groundfire", n3run::kIcBolt},
        {"Fire Talisman", n3run::kIcFlame}, {"Water Talisman", n3run::kIcWater}, {"Lightning Talisman", n3run::kIcBolt}, {"Wind Talisman", n3run::kIcWind}, {"Sloth Talisman", n3run::kIcSlow},
        {"Barrier Talisman", n3run::kIcShield}, {"Power Talisman", n3run::kIcFist}, {"Steel Talisman", n3run::kIcChest}, {"Life Leech Talisman", n3run::kIcDrop}, {"Weakness Talisman", n3run::kIcBroken},
        {"Fire Shot", n3run::kIcFlame}, {"Water Shot", n3run::kIcWater}, {"Lightning Shot", n3run::kIcBolt}, {"Wind Shot", n3run::kIcWind}, {"Explosive Shot", n3run::kIcFlame}, {"Fire Familiar", n3run::kIcFlame},
        {"Ki-Carving Talisman", n3run::kIcBroken}, {"Grudge Shot", n3run::kIcFlame}, {"Binding Talisman", n3run::kIcSlow}, {"Poisonfield Talisman", n3run::kIcPoison},
        {"Deflect", n3run::kIcShield}, {"Flux", n3run::kIcWind}, {"Flux II", n3run::kIcWind}, {"Flash Attack", n3run::kIcSword}, {"Evade", n3run::kIcWind}, {"Mist Flash", n3run::kIcSword}, {"Mid-Air Dodge", n3run::kIcWind}, {"Burst Break", n3run::kIcStar},
        {"Running Water", n3run::kIcWind}, {"Versatility", n3run::kIcSword}, {"Unshakable", n3run::kIcShield}, {"Yokai Banisher", n3run::kIcBroken}, {"Backstab Life Siphon", n3run::kIcDrop}, {"Polished Form", n3run::kIcHeart}, {"Recoup", n3run::kIcDrop}, {"Thrown Blade Counter", n3run::kIcKunai}};
    if (t.kind == kItWeapon || t.kind == kItArt) return n3run::PickWeaponIcon(t.weapon);
    if (t.kind == kItArmour) return n3run::kIcHelm + (t.slot >= 0 && t.slot < kSlots ? t.slot : 0);
    if (t.kind == kItRanged) return n3run::kIcKunai;
    if (t.kind == kItAccessory) return n3run::kIcStar;
    if (t.kind == kItCore) return n3run::kIcCore;
    if (t.kind == kItSpirit) return n3run::kIcStar;
    if (t.kind == kItSupply && t.supply == kSupGauge) return n3run::kIcFlame;
    if (t.kind == kItStat) return t.stat == kConstitution ? n3run::kIcHeart : n3run::kIcUp;
    if ((t.kind == kItCard || t.kind == kItTrait) && t.def >= 0) { const Def d = DefAt(t.def); return n3run::PickIconFor(d.key, d.weapon); }
    for (const auto& i : k) if (!std::strcmp(i.name, t.name)) return i.icon;
    return n3run::kIcPouch;
}
inline void MoveWords(const Run& r, int line, const Combos& c, char* out, int cap) {  // "New move: Kick. X, then Y (Mid or Low Stance)"
    if (!PagesFree(r, line)) { snprintf(out, (size_t)cap, "New move: %s. Put it on a button in the game's menu", MoveName(kFull[line].id)); return; }  // another art lies on its button
    char how[96]; MoveKeys(c, kFull[line], how, sizeof how);
    snprintf(out, (size_t)cap, "New move: %s%s%s", MoveName(kFull[line].id), how[0] ? ". " : "", how);
}
inline n3run::PickFace DoorFace(const Run& r, int door, const Combos& c) {  // the reward is what the player builds with: it is the big part; the room stands at the right end
    n3run::PickFace f; const Door& d = r.door[door]; const Offer& o = d.reward[0]; char t[64];
    f.kind = d.room.type == kNormal ? n3run::kPkBuff : d.room.type == kElite ? n3run::kPkDeal : n3run::kPkCurse;
    RoomTitle(d.room, t, sizeof t); snprintf(f.tag, sizeof f.tag, "%.31s", t);
    RoomCount(d.room, f.right, sizeof f.right);
    f.icon = o.id == kOffBig + kBigPower ? PowerAt(r.power).icon : o.id == kOffBig + kBigKi ? (int)n3run::kIcPulse : IconOf(o.item);
    int k = 0;
    if (o.makes >= 0) k = snprintf(f.foot, sizeof f.foot, "Makes %.39s", DefAt(o.makes).name);
    else if (o.partner >= 0 && d.move < 0) k = snprintf(f.foot, sizeof f.foot, "Works with %.39s", PartnerName(r, o.partner));
    if (d.nRewards > 1) {
        RewardName(d.reward[1], t, sizeof t);
        if (k && k + 15 + (int)std::strlen(t) > 44) k = 0;  // keep 720p footer uncut: second reward wins over partner hint
        snprintf(f.foot + k, sizeof f.foot - (size_t)k, "%sYou also get %.47s", k ? ". " : "", t);
        if (d.move >= 0) {  // named here as far as it fits; under the rows it always stands, with its buttons
            char a[96]; const char* const m = MoveName(kFull[d.move].id); const int most = 40;
            if (o.makes >= 0) snprintf(a, sizeof a, "%.60s, a move", f.foot);
            else if (snprintf(a, sizeof a, "Also: %.47s. Move: %s", t, m) > most) snprintf(a, sizeof a, "Also: %.47s and a move", t);
            if ((int)std::strlen(a) <= most) snprintf(f.foot, sizeof f.foot, "%s", a);
        }
    } else if (d.move >= 0) {
        char how[96]; FullArt bare = kFull[d.move]; bare.pages = 7; MoveKeys(c, bare, how, sizeof how);  // without the stance: that stands under the rows
        const char* const m = MoveName(kFull[d.move].id); const bool alone = o.makes < 0, fits = alone && how[0] && PagesFree(r, d.move) && std::strlen(m) + std::strlen(how) + 12 <= 44;
        if (alone) snprintf(f.foot, sizeof f.foot, "New move: %s%s%s", m, fits ? ". " : "", fits ? how : "");
        else if (k + std::strlen(m) + 8 <= 40) snprintf(f.foot + k, sizeof f.foot - (size_t)k, ". Move: %s", m);
    }
    RewardName(o, t, sizeof t); snprintf(f.name, sizeof f.name, "%s", t);
    if (o.id == kOffBig + kBigPower || o.item.kind == kItCard) snprintf(f.say, sizeof f.say, "%s", o.item.kind == kItCard ? n3run::PickPlain(o.item.key) : PowerAt(r.power).say);
    if (o.id >= kOffBig + kBigSecond) snprintf(f.text, sizeof f.text, "Level %d, beside your %s (level %d). %.50s", (int)Within(o.item.level, 1, kGearTop), WeaponName(r.weapon[StyleOf(o.item.weapon)].weapon), (int)r.weapon[StyleOf(o.item.weapon)].level, o.item.text);
    else if (o.id >= kOffBig + kBigArmour) snprintf(f.text, sizeof f.text, "%.95s", o.item.text);
    else if (o.item.kind == kItStat) snprintf(f.text, sizeof f.text, "From %d to %d.", r.stat[o.item.stat], r.stat[o.item.stat] + (int)o.item.amount);
    else if (o.op == kOpRaise && (o.item.kind == kItWeapon || o.item.kind == kItArmour)) snprintf(f.text, sizeof f.text, "Level %d -> %d. %.66s", (int)Within(o.item.kind == kItArmour ? r.armour[o.item.slot].level : Arm(r, ArmOf(o.item)).level, 1, kGearTop), (int)Within(o.item.level, 1, kGearTop), RewardText(o));
    else if (o.item.kind == kItWeapon || o.item.kind == kItArmour) snprintf(f.text, sizeof f.text, "Level %d. %.70s", (int)Within(o.item.level, 1, kGearTop), RewardText(o));
    else {  // the title names the kind already
        const char* s = RewardText(o); const char* const word = KindWord(o.item); const size_t n = std::strlen(word); const bool twice = n && !std::strncmp(s, word, n) && s[n] == ':';
        if (twice) s += n + 2;
        snprintf(f.text, sizeof f.text, "%.95s", s); if (twice && f.text[0] >= 'a' && f.text[0] <= 'z') f.text[0] = (char)(f.text[0] - 32);
    }
    if (o.item.kind == kItArt) snprintf(f.keys, sizeof f.keys, "%s", ComboOf(c, o.item.skillId));
    return f;
}
inline void DoorLine(const Run& r, int door, const Combos& c, char* out, int cap) {  // all of the door that is lit: who waits, its rule, the second reward
    const Door& d = r.door[door]; char t[48], what[256];
    RoomTitle(d.room, t, sizeof t); RoomText(d.room, what, sizeof what);
    int k = snprintf(out, (size_t)cap, "%s: %s", t, what);
    if (d.move >= 0 && k > 0 && k + 110 < cap) { char m[96]; MoveWords(r, d.move, c, m, sizeof m); k += snprintf(out + k, (size_t)(cap - k), "%s %s.", out[k - 1] == '.' ? "" : ".", m); }
    if (d.nRewards > 1 && k > 0 && k < cap) { RewardName(d.reward[1], t, sizeof t); k += snprintf(out + k, (size_t)(cap - k), "%s%s: %s", what[0] || d.move >= 0 ? " " : "", t, RewardText(d.reward[1])); }
    for (int i = 0; i < d.nRewards; ++i) {
        const Item& a = d.reward[i].item; if (a.kind != kItArt) continue;
        const char *const on = i ? ComboOf(c, a.skillId) : "", *const o = OverOf(c, a.skillId);  // the first one's buttons stand in its row
        if (on[0] && k > 0 && k + (int)std::strlen(on) + 8 < cap) k += snprintf(out + k, (size_t)(cap - k), "%s %s.", out[k - 1] == '.' ? "" : ".", on);
        if (o[0] && k > 0 && k + (int)(std::strlen(o) + std::strlen(a.name)) + 28 < cap) k += snprintf(out + k, (size_t)(cap - k), " %s takes the button of %s.", a.name, o);
    }
    if (d.dropKind != kItNone && k > 0 && k + 42 < cap && k < 165) {  // nobody drops anything: the choice "Take or keep" comes when the room is won
        const char* gear = d.dropKind == kItWeapon ? "a weapon" : d.dropHeavy ? "heavy armour" : "light armour";
        k += snprintf(out + k, (size_t)(cap - k), "%s After the room: %s%s.", out[k - 1] == '.' ? "" : ".", gear, k < 140 ? " to choose" : "");
    }
}
inline void BossLine(const Run& r, char* out, int cap) {  // the boss of this loop is known from its start
    const Place p = PlaceOf(r.room); const BossPlan b = BossOf(r.code, p.loop, r.can); const int left = p.steps - 1 - p.step;
    char who[80]; snprintf(who, sizeof who, "%s%s%s", BossAt(b.boss).name, b.mate >= 0 ? " and " : "", b.mate >= 0 ? BossAt(b.mate).name : "");
    if (left) snprintf(out, (size_t)cap, "Room %d, act %d.  %s in %d %s", r.room + 1, p.loop + 1, who, left, left == 1 ? "room" : "rooms");
    else snprintf(out, (size_t)cap, "Room %d, act %d.  Now: %s", r.room + 1, p.loop + 1, who);
}
inline n3run::PickFace WeaponFace(int cls, int style, int pick, const Combos& c) {
    n3run::PickFace f; const int w = StartWeapon(cls, style, pick);
    f.icon = n3run::PickWeaponIcon(w); f.kind = pick < kPicks ? n3run::kPkBuff : n3run::kPkPlain;
    if (pick < kPicks) snprintf(f.tag, sizeof f.tag, "Suggested");
    snprintf(f.name, sizeof f.name, "%s", WeaponName(w));
    snprintf(f.text, sizeof f.text, "%s", WeaponAt(w, 0).name);
    (void)c;  // its three Martial Arts stand under the rows: ArtLines
    return f;
}

}  // namespace rl
#include "rl_gear_faces_calc.h"  // GearFace: the choice at a find
#include "rl_shop_calc.h"        // what the Amrita of the run buys
#include "rl_start_calc.h"       // what a new character starts with, in words

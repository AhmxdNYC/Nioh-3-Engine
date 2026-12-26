// rl_early_calc.h - Roguelike: what the doors offer in the first four rooms: only things that are felt in the very next fight. Of three rewards one is about the weapon and gear he
// wears, one goes with his class, his power and what he took already, and one opens another way to play. Small steps, things that pay off late and things that need what he does not
// have come after that (rl_doors_calc.h Fill). Every text says what changes now, before -> after. Included by rl_run_calc.h. Pure. Tests: tests/rl_content_test.cpp (Early).
#pragma once
#include "rl_run_calc.h"

namespace rl {
constexpr int kEarlyRooms = 4, kRollEarly = 150;
constexpr int kBigLevels = 10, kBigArmourLevels = 8, kBigElixirs = 4, kSecondLevels = 6;
enum Big : int { kBigArm = 0 /* + arm */, kBigArmour = 4, kBigKi, kBigElixir, kBigPower, kBigKiShop, kBigSecond = 16 /* + weapon */, kBigEnd = 32 };  // Offer::id = kOffBig + this

inline bool EarlyOn(const Run& r) { return r.room < kEarlyRooms; }
inline int KiNow(const Run& r) { const int k = r.kiPct + PowerKi(r.power, r.powerRank); return k < kKiLeast ? kKiLeast : k > kKiMost ? kKiMost : k; }

// the cards that are strong enough at once, with what they do to him now.
struct EarlyCard { const char *key, *text; };
constexpr int kEarlyCards = 37;
inline const EarlyCard& EarlyCardAt(int i) {
    static const EarlyCard k[kEarlyCards] = {
        {"bloodarts", "Martial Arts: damage 100 -> 200. Each one costs 5 % health."}, {"twinsouls", "A weapon put away for 20 s: damage 100 -> 200 for 8 s."},
        {"nevertwice", "Each new move: damage +15 %, up to +90 %. A repeat: 100 -> 50."}, {"threemasks", "By stance: damage 100 -> 150, damage taken 100 -> 50, Ki x2."},
        {"dulledge", "Damage 100 -> 140, 4 less per hit. Put it away for 8 s: 140."},
        {"perfectionist", "Damage 100 -> 140 until an enemy hits you, then 60."}, {"thousandcuts", "The same move again: damage +25 % each time, up to 300."},
        {"loadeddice", "One hit in six: damage 100 -> 400. All others: 100 -> 75."}, {"heavyhands", "Martial Arts and strong hits: Ki damage 100 -> 135."},
        {"lifethief", "Each hit heals 0.4 % health, up to 4 hits a second."}, {"titansheart", "Health 100 -> 135, healing 100 -> 130. You: 8 % slower."},
        {"secondskin", "After a hit: damage you take 100 -> 65 for 5 s."}, {"braceswarm", "Damage you take 100 -> 90, and 8 less per extra enemy."},
        {"shatter", "Enemies out of Ki: your damage 100 -> 135."}, {"windtaker", "Breaking an enemy's Ki gives you 4 % health and 35 % Ki."},
        {"spiritstart", "Every room starts with 40 % more Spirit and Amrita gauge."},
        {"roninsvow", "Samurai style only. Damage 100 -> 160."}, {"shadowsvow", "Ninja style only. Damage 100 -> 160."},
        {"bloodbargain", "Damage 100 -> 130. In fights you lose 0.3 % health a second."}, {"hungrycore", "Throw a soul core: 8 % health, damage 100 -> 150 for 20 s."},
        {"corefury", "Soul cores: damage and Ki damage 100 -> 145."}, {"yokaiecho", "Throw a soul core: damage, Ki damage 100 -> 130 for 10 s."},
        {"sig_spear", "Spear, first hit of each attack: damage 100 -> 150."}, {"sig_sword", "Sword, every fifth hit: damage 100 -> 300."},
        {"sig_glaive", "Switchglaive: a hit heals 0.4 % health, 4 times a second."}, {"sig_duals", "Dual swords: damage +4 % per hit, up to 148, until you are hit."},
        {"sig_axe", "Axe: Ki damage 100 -> 160."}, {"sig_odachi", "Odachi: damage 100 -> 140. You are 10 % slower."},
        {"sig_fists", "Fists: the less health you have, the more damage, up to 180."}, {"sig_hoko", "Hoko and shield: damage you take 100 -> 70."},
        {"sig_ninjato", "Ninja sword, not hit for 10 s: damage 100 -> 150."}, {"sig_ninjaduals", "Ninja dual swords: you are 12 % faster."},
        {"sig_kusari", "Kusarigama: every eighth hit heals 3 % of your health."}, {"sig_tonfa", "Tonfa: Ki damage +5 % per hit, up to 160, until you are hit."},
        {"sig_hatchets", "Hatchets, every fourth hit: damage 100 -> 200."}, {"sig_staff", "Splitstaff, another attack than the last: damage 100 -> 140."},
        {"sig_ninjahoko", "Ninja hoko: damage 100 -> 115, damage you take 100 -> 80."},
    };
    return k[i >= 0 && i < kEarlyCards ? i : 0];
}
inline int EarlyDef(int i) { static const struct Ids { int d[kEarlyCards]; Ids() { for (int k = 0; k < kEarlyCards; ++k) d[k] = DefByKey(EarlyCardAt(k).key); } } t; return i >= 0 && i < kEarlyCards ? t.d[i] : -1; }
inline const char* EarlyText(int def) { for (int i = 0; i < kEarlyCards; ++i) if (def >= 0 && EarlyDef(i) == def) return EarlyCardAt(i).text; return ""; }
inline bool EarlyCore(const Run& r, int def) { return EarlyOn(r) && !r.noGauge && def >= kArtDefs && def < kDefs && OtherAt(def - kArtDefs).kind == kItCore && !r.rank[def]; }  // comes with a full gauge

inline Item BigWeapon(const Run& r, int weapon) {  // a second weapon of another type, better than the one he wears in that style
    Dice d(r.code, r.room, kRollEarly + 20 + weapon); const Item& a = r.weapon[StyleOf(weapon)]; const int level = HardFor(r).level + kStartAhead;
    Item it = MakeWeapon(weapon, d.Roll(kLooks), (a.level > level ? a.level : level) + kSecondLevels); const Trait& t = TraitAt(d.Roll(kTraits));
    it.fx = (int16_t)t.fx; it.fxValue = (int16_t)t.value; SetText(it.text, sizeof it.text, t.text); it.place = 1; return it;
}
inline Offer BigOffer(const Run& r, int id) {
    Offer o; o.id = id; o.op = kOpRaise; const int b = id - kOffBig, level = HardFor(r).level; char t[sizeof o.item.text];
    if (b < kBigArmour) {
        const Item& w = Arm(r, b); o.item = w; o.item.level = (w.level > level ? w.level : level) + kBigLevels; if (w.rank < kRankTop) ++o.item.rank;
        if (!w.fx) { const Trait& x = TraitAt(Dice(r.code, r.room, kRollEarly + 10 + b).Roll(kTraits)); o.item.fx = (int16_t)x.fx; o.item.fxValue = (int16_t)x.value; SetText(o.item.text, sizeof o.item.text, x.text); }
    } else if (b == kBigArmour) {
        o.item = r.armour[0]; o.item.level = (r.armour[0].level > level ? r.armour[0].level : level) + kBigArmourLevels; SetText(o.item.name, sizeof o.item.name, "All 5 pieces");
        int low = r.armour[0].level; for (const Item& a : r.armour) if (a.level < low) low = a.level;
        std::snprintf(t, sizeof t, "All 5 pieces are 8 levels better. The weakest: level %d -> %d.", low, (low > level ? low : level) + kBigArmourLevels); SetText(o.item.text, sizeof o.item.text, t);
    } else if (b >= kBigSecond) {
        o.op = kOpGive; o.item = BigWeapon(r, b - kBigSecond);
    } else {
        o.item.kind = kItSupply; o.item.proof = kFromTable;
        if (b == kBigElixir) { o.op = kOpGive; o.item.supply = kSupElixir; o.item.gameId = 0x05E7; o.item.amount = kBigElixirs; SetText(o.item.name, sizeof o.item.name, "4 Elixirs"); SetText(o.item.text, sizeof o.item.text, "You get 4 Elixirs at once."); }
        else if (b == kBigPower) { SetText(o.item.name, sizeof o.item.name, PowerAt(r.power).name); PowerText(r.power, 2, r.kiPct, t, sizeof t); SetText(o.item.text, sizeof o.item.text, t); }
        else { const int step = b == kBigKi ? kKiStep : kKiShop, now = KiNow(r); SetText(o.item.name, sizeof o.item.name, "More Ki"); std::snprintf(t, sizeof t, "Your most Ki: %d -> %d.", now, now + step); SetText(o.item.text, sizeof o.item.text, t); }
    }
    return o;
}
inline bool BigIs(int id) { return id >= kOffBig && id < kOffBig + kBigEnd; }

// ---- the draw ----
enum EarlySeat : int { kEarlyGear = 0, kEarlyFits, kEarlyOther };
inline bool EarlyFits(const Run& r, int def) {  // it goes with his weapons, his class, his power or a thing he took
    const Def d = DefAt(def);
    return d.weapon >= 0 || ((d.gives | d.likes) & (PowerWays(r.power) | ClassAt(r.cls).ways)) || PartnerOf(r, d.gives, d.likes, def) >= 0;
}
template <class List> inline void EarlyFill(const Run& r, int seat, int pass, const int* got, int nGot, List& c) {  // pass 0: nothing that was there lately; 1: not in the last choice; 2: anything
    const auto free = [&](int id) { for (int i = 0; i < nGot; ++i) if (got[i] == id) return false; for (int i = 0; i < r.nRecent && i < (pass ? kDoors : kRecent); ++i) if (pass < 2 && r.recent[i] == id) return false; return true; };
    if (seat == kEarlyGear && !r.Mine()) {
        for (int s = 0; s < 4; ++s) if (Arm(r, s).kind && free(kOffBig + kBigArm + s)) c.Add(kOffBig + kBigArm + s, 7);
        if (r.armour[0].kind && free(kOffBig + kBigArmour)) c.Add(kOffBig + kBigArmour, 7);
    }
    if (seat == kEarlyFits || (r.Mine() && seat == kEarlyGear)) {
        if (free(kOffBig + kBigKi) && r.kiPct + kKiStep <= 240) c.Add(kOffBig + kBigKi, 10);
        if (r.power >= 0 && r.powerRank < 2 && r.room > 0 && free(kOffBig + kBigPower)) c.Add(kOffBig + kBigPower, 12);
    }
    if (seat == kEarlyOther) {
        if (r.power != kPwKillHeal || pass) if (free(kOffBig + kBigElixir)) c.Add(kOffBig + kBigElixir, 5);
        if (!r.Mine()) for (int w = 0; w < kWeapons; ++w) if (!r.second[StyleOf(w)].kind && !Carries(r, w) && free(kOffBig + kBigSecond + w)) c.Add(kOffBig + kBigSecond + w, 1);
        if (!r.Mine()) for (int i = kArtDefs; i < kDefs; ++i) if (OtherAt(i - kArtDefs).kind == kItCore && free(i) && MayNew(r, i) && !Cores(r)) c.Add(i, 1);
    }
    for (int i = 0; i < kEarlyCards; ++i) {
        const int def = EarlyDef(i); if (def < 0 || !free(def) || !MayNew(r, def)) continue;
        const bool own = DefAt(def).weapon >= 0, fits = EarlyFits(r, def);
        if (pass == 2 || (seat == kEarlyGear ? own : seat == kEarlyFits ? fits && !own : !fits)) c.Add(def, seat == kEarlyGear ? 8 : seat == kEarlyFits ? PartnerOf(r, DefAt(def).gives, DefAt(def).likes, def) >= 0 ? 4 : 2 : 2);
    }
}
}  // namespace rl

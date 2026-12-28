// rl_item.h - Roguelike: the one shape in which the run content (rl_rewards_calc.h) tells the game side WHAT the player gets. The content decides,
// the kit (rl_kit_game.h) only carries it out, the run loop (rl_driver.h) passes it on. Plain data, no game access, no allocation: may be copied and compared.
//
// How the kit reads it: a list of RlOrder. Each says do this (op) with this thing (item). It answers with one bool per order; a false one is told to the run
// (RlFailed in rl_rewards_calc.h), which then never offers that thing again in this run and gives something else.
#pragma once
#include <cstdint>
#include <cstring>

namespace rl {

// ---- weapons: the order of common/move_names/an_names_gen.h k_ao_weapons (and of the Boss Rush cards). 0..7 Samurai, 8..15 Ninja ----
enum Weapon : int { kSpear = 0, kSword, kSwitchglaive, kDualSwords, kAxe, kOdachi, kFists, kHoko, kNinjaSword, kNinjaDuals, kKusarigama, kTonfa, kHatchets, kSplitstaff, kTalons,
    kNinjaHoko, kWeapons };
enum Style : int { kSamurai = 0, kNinja = 1 };
inline int StyleOf(int weapon) { return weapon >= kNinjaSword ? kNinja : kSamurai; }
inline const char* WeaponName(int w) {
    static const char* const n[kWeapons] = {"Spear", "Sword", "Switchglaive", "Dual Swords", "Axe", "Odachi", "Fists", "Hoko and Shield", "Ninja Sword", "Ninja Dual Swords",
        "Kusarigama", "Tonfa", "Hatchets", "Splitstaff", "Talons", "Ninja Hoko and Shield"};
    return w >= 0 && w < kWeapons ? n[w] : "?";
}
enum Stat : int { kConstitution = 0, kHeart, kStamina, kStrength, kSkill, kIntellect, kMagic, kStats };
inline const char* StatName(int s) {
    static const char* const n[kStats] = {"Constitution", "Heart", "Stamina", "Strength", "Skill", "Intellect", "Magic"};
    return s >= 0 && s < kStats ? n[s] : "?";
}
enum Slot : int { kHead = 0, kBody, kHands, kWaist, kFeet, kSlots };
inline const char* SlotName(int s) { static const char* const n[kSlots] = {"Head", "Body", "Hands", "Waist", "Feet"}; return s >= 0 && s < kSlots ? n[s] : "?"; }

// ---- how sure an id is ----
enum Proof : int {
    kNoId = 0,      // no game id: the thing exists only in our mod (a card, a stat step)
    kFromTable,     // the id stands in the game's own table (decoded files); never tried in the running game by this mode
    kSeenLive,      // it was used in the running game and worked
};

// ---- what a thing is, and what the kit does with it ----
enum ItemKind : int {
    kItNone = 0,
    kItWeapon,      // gameId = item id; weapon, level. place = first or second of its style; what stood there is taken out of the inventory, mateId stays
    kItArmour,      // gameId = item id; slot, level. Goes into BOTH style sets, the old piece is taken out
    kItArt,         // skillId = Martial Art; weapon. Every art comes with its weapon, with all levels (rl_arts_gen.h); this is one of the three the run can make stronger
    kItTool,        // gameId = ninjutsu item, skillId = its skill; amount = uses it holds when full
    kItTalisman,    // gameId = talisman item; amount = uses when full. Handled like kItTool
    kItStat,        // stat, amount = points to add. The kit writes the sum and recomputes
    kItSupply,      // gameId = item, amount = how many to add, or `supply` below when it is no single item
    kItCard,        // a rule of ours: key = the card's key in the Boss Rush cards (common/run_* once package C is merged). Nothing for the kit to do, the run loop applies it
    kItTrait,       // a rule of ours on a weapon or a class passive (Fx). Nothing for the kit to do
    kItCore,        // gameId = soul core item id; slot = Yang slot 0..1, level. Equipped via CoreJob
    kItSpirit,      // gameId = Guardian Spirit id; slot = style 0 (Samurai) or 1 (Ninja). Added & equipped via spiritAdd + spiritSet
    kItSkill,       // skillId = Samurai / Ninja / Common skill; amount == 0 auto-active (f84 == 0), -1 = the same, one of those every run starts with, amount > 0 Skill Management passive (f84 > 0, activeLevel = 1)
    kItRanged,      // gameId = ranged weapon item id (Bow / Matchlock / Hand Cannon); equipped to slot 13 in both styles; ammo given via kSupItem
    kItAccessory,   // gameId = accessory item id; slot = 0..1 (game slots 9..10) in both styles, level
};
enum SupplyKind : int { kSupItem = 0, kSupElixir, kSupUses, kSupHealth,  // elixirs; uses back for every tool and talisman; amount % of full health
    kSupOneTool, kSupOneTalisman, kSupOneAny, kSupGauge };  // in a fight (Fx): emptiest tool/talisman/either; kSupGauge: amount % of the Amrita and the Spirit gauge on top
enum ItemOp : int {
    kOpGive = 1,    // it is new: make, add, equip
    kOpRaise,       // the player has it: bring it to the item's level / amount / rank. Never a second copy
    kOpTake,        // remove it (the gear that was swapped out, an art or tool that is gone)
};

// ---- rules of our own ("Fx"): what the run loop has to do in a fight. value = %, or a count where it says so ----
enum Fx : int {
    kFxNone = 0,
    // class passives
    kFxStrongHeals,   // a strong attack that hits heals value % of the last hit you took (once per hit taken)
    kFxDodgeGivesUse, // an Evade (the move the game turns a Ninja dodge into right before a hit) gives back `value` uses of the emptiest tool
    kFxHitsGiveUse,   // every value-th weapon hit gives back one use of the emptiest talisman
    // ranks of what the player owns (RlRankFx)
    kFxArtGivesKi,    // a hit of this Martial Art gives back value % of full Ki
    kFxArtKillGivesUse,  // an enemy killed by it: `value` uses back
    kFxArtDamage,     // it deals value % more damage
    kFxToolMarks,     // an enemy hit by it takes value % more damage from Martial Arts for 6 s
    kFxToolDamage,    // it deals value % more damage
    kFxTalismanEdge,  // after its use: value % more weapon damage for 10 s
    // traits of a weapon that dropped
    kFxKillKi,        // a kill fills value % of your Ki
    kFxKillHeal,      // a kill heals value % of your health
    kFxCrowd,         // value % more damage for each living enemy beyond the first
    kFxFirstBlood,    // the first hit on each enemy deals value % more
    kFxSwapHit,       // the first hit after changing weapon or style deals value % more
    kFxLowHealth,     // under half health: value % more damage
    kFxRepeatKi,      // a different attack than the last one costs value % less Ki
    // traits of a piece of armour that dropped or was reforged
    kFxArmGuard,      // take value % less HP damage
    kFxArmGuardKi,    // enemy attacks cost value % less Ki
    kFxArmKiRegen,    // Ki recovers value % faster
    kFxArmHp,         // max health + value %
    kFxArmKiBreak,    // deal value % more Ki damage to enemies
    kFxArmSpirit,     // each kill fills value % Amrita & Spirit Force gauge
    // soul core ranks (RankFxOf for kItCore)
    kFxCoreDamage,    // soul core attacks deal value % more damage
    kFxCoreSpirit,    // throwing a soul core fills value % Amrita & Spirit Force gauge
    kFxArtFocus,      // a Martial Art: it deals value % more damage, every other Martial Art kArtFocusLess % less
    kFxCount
};

constexpr int kArtFocusLess = 10;

struct Item {
    int16_t kind = kItNone;
    int16_t def = -1;          // index in the content's own table (RlDef); -1 = gear, stat or supply. Stable within one version of the mod
    int16_t weapon = -1;       // Weapon, where it has one
    int16_t slot = -1;         // Slot of armour
    int16_t stat = -1;         // Stat
    int16_t supply = 0;        // SupplyKind
    uint16_t gameId = 0;       // item table +0x152 (tools/re, notes/items.md: high half of word 84). 0 = none known
    uint16_t skillId = 0;      // skill table +0x00 (an_names_gen.h k_ao_skills). 0 = none
    int16_t proof = kNoId;     // Proof of gameId / skillId
    int16_t rank = 1;          // 1 = as new; each improvement +1, no upper end
    int32_t level = 0;         // item level of gear (rl_rooms_calc.h RoomLevel); the run's own scale, package H and D translate it
    int32_t amount = 0;        // uses, points or pieces, see kind
    int16_t fx = kFxNone;      // rule of ours that comes with it (trait of a weapon)
    int16_t fxValue = 0;
    int16_t place = 0;         // weapon: 0 = the first of its style, 1 = the second; a find: -1 = both are full, the player says which one goes
    uint16_t mateId = 0;       // weapon, for the kit: gameId of the other weapon of that style, 0 = none
    char key[16] = "";         // card key, else ""
    char name[40] = "";        // for the picture
    char text[100] = "";       // one line, what it does; "" = nothing to say
};

struct Order { int op = 0; Item item; };
constexpr int kOrdersMax = 56;  // a start kit has about 40
struct Orders {
    int n = 0; Order o[kOrdersMax];
    bool Add(int op, const Item& it) { if (n >= kOrdersMax || it.kind == kItNone) return false; o[n].op = op; o[n].item = it; ++n; return true; }
};
inline void SetText(char* to, int cap, const char* s) { int i = 0; for (; s && s[i] && i < cap - 1; ++i) to[i] = s[i]; to[i] = 0; }
// one number for the four places of a weapon, as the game counts them (run_cards_build.h PkHand): style + 2 for the second place
inline int ArmOf(const Item& w) { return StyleOf(w.weapon) + (w.place > 0 ? 2 : 0); }
// the same thing, whatever its rank or level (what kOpRaise and kOpTake look for)
inline bool SameThing(const Item& a, const Item& b) {
    if (a.kind != b.kind) return false;
    switch (a.kind) {
        case kItWeapon: return a.gameId == b.gameId && ArmOf(a) == ArmOf(b);
        case kItArmour: return a.gameId == b.gameId && a.slot == b.slot;
        case kItRanged: return a.gameId == b.gameId;
        case kItAccessory: return a.gameId == b.gameId && a.slot == b.slot;
        case kItSpirit: return a.gameId == b.gameId && a.slot == b.slot;
        case kItStat: return a.stat == b.stat;
        case kItArt: return a.skillId == b.skillId;
        case kItSupply: return a.supply == b.supply && a.gameId == b.gameId;
        default: return a.def == b.def && !std::strcmp(a.key, b.key);
    }
}

}  // namespace rl

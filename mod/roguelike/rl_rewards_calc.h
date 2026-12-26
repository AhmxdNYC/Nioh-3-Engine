// rl_rewards_calc.h - Roguelike: what a run can give, and the table of it: Martial Arts, ninjutsu, talismans and cards, with what goes with what, and what an
// improvement of an owned thing does. The run itself (three doors, taking, gear): rl_run_calc.h. Pure, no game access. Tests: tests/rl_content_test.cpp.
//
// Cards are the Boss Rush cards, named by their key (package C moves them to common/run_*); a card the running game cannot do is taken out with RunBlock.
// Left out on purpose: plain number cards, and those that do nothing against normal enemies today (Faster Foe, Heavy Air, Relentless, Broken Mask ..).
#pragma once
#include <cstdio>
#include "rl_rooms_calc.h"

namespace rl {

enum DefFlag : int {
    kFlBossOnly = 1,  // does something only against a boss: offered only with the boss close
    kFlStyle = 2,     // holds the style: only one of these
    kFlMerged = 4,    // made from two others, never offered
    kFlNeeds = 8,     // worthless without something it likes
    kFlMine = 32,     // only for the player's own build
    kFlFew = 16,      // punishes other cards: only while the player holds at most two
};
struct Def { int kind; const char* key; const char* name; const char* text; int gives, likes, flags, max, weapon; uint16_t gameId, skillId; int amount; };
constexpr int kArtDefs = kWeapons * kArtsEach, kOtherDefs = 141, kDefs = kArtDefs + kOtherDefs;
inline const Def& OtherAt(int i) {
    constexpr int A = kWayArts, T = kWayTools, M = kWayTalismans, S = kWaySwap, O = kWayStay, P = kWayPulse, R = kWayRisk, H = kWayHeal, C = kWayClean, K = kWayCore, G = kWaySpirit;
    static const Def k[kOtherDefs] = {
        // ninjutsu: item and skill of the same name
        {kItTool, "", "Shuriken", "A quick throw at one enemy.", T, 0, 0, 0, -1, 0xD09D, 0x346D, 6},
        {kItTool, "", "Kunai", "A thrown blade, stronger than a shuriken.", T, 0, 0, 0, -1, 0xE554, 0x5D92, 5},
        {kItTool, "", "Fire Shuriken", "A thrown star of the fire element.", T, 0, 0, 0, -1, 0xA915, 0x2C06, 4},
        {kItTool, "", "Poison Shuriken", "A thrown star that poisons.", T, 0, 0, 0, -1, 0xBD1C, 0xDDD0, 4},
        {kItTool, "", "Pinwheel Shuriken", "One big thrown star.", T, 0, 0, 0, -1, 0x5DDF, 0xD48F, 3},
        {kItTool, "", "Storm Kunai", "Throws many blades at once.", T, 0, 0, 0, -1, 0x39B8, 0x0C56, 3},
        {kItTool, "", "Caltrops", "Spikes on the ground. They hurt whoever steps on them.", T, C, 0, 0, -1, 0x55B1, 0x0E60, 3},
        {kItTool, "", "Groundfire", "A fire trap on the ground. It burns whoever steps on it.", T, C, 0, 0, -1, 0xA269, 0xA098, 3},
        {kItTool, "", "Toxic Groundfire", "A poison trap on the ground. It poisons whoever steps on it.", T, C, 0, 0, -1, 0x8CE9, 0x4632, 3},
        {kItTool, "", "Paralytic Groundfire", "A trap on the ground. It paralyses whoever steps on it.", T, C, 0, 0, -1, 0x0BA1, 0x40EE, 2},
        // talismans. Numbers: the game's own tables (3.00.02): what a talisman puts on somebody, in thousandths, and for how many 60ths of a second. "At least": it grows
        // with his Magic. No number stands where the table does not say it (Sloth, the shots, the ninjutsu)
        {kItTalisman, "", "Fire Talisman", "Puts fire on your weapon for 30 s.", M, 0, 0, 0, -1, 0xD810, 0, 4},
        {kItTalisman, "", "Water Talisman", "Puts water on your weapon for 30 s.", M, 0, 0, 0, -1, 0xCBC3, 0, 4},
        {kItTalisman, "", "Lightning Talisman", "Puts lightning on your weapon for 30 s.", M, 0, 0, 0, -1, 0xF450, 0, 4},
        {kItTalisman, "", "Wind Talisman", "Puts wind on your weapon for 30 s.", M, 0, 0, 0, -1, 0xF36A, 0, 4},
        {kItTalisman, "", "Sloth Talisman", "Slows an enemy down for a while.", M, 0, 0, 0, -1, 0x3363, 0, 3},
        {kItTalisman, "", "Barrier Talisman", "Ki comes back 50% faster for 30 s. Clears the Yokai Realm.", M, P, 0, 0, -1, 0xBBEB, 0, 3},
        {kItTalisman, "", "Power Talisman", "You deal at least 15% more damage for 20 s.", M, A, 0, 0, -1, 0x729D, 0, 3},
        {kItTalisman, "", "Steel Talisman", "You take at least 20% less damage for 60 s.", M, R, 0, 0, -1, 0xAFFD, 0, 3},
        {kItTalisman, "", "Life Leech Talisman", "Hits on the marked enemy heal you for 45 s.", M | H, R, 0, 0, -1, 0x6E0A, 0, 3},
        {kItTalisman, "", "Weakness Talisman", "An enemy takes 20% more damage for 20 s.", M, 0, 0, 0, -1, 0xED03, 0, 3},
        // the shots. The kit asks the game whether the item is a talisman and allowed
        {kItTalisman, "", "Fire Shot", "Shoots a ball of fire at an enemy.", M, M, 0, 0, -1, 0x3FEA, 0, 5},
        {kItTalisman, "", "Water Shot", "Shoots a ball of water at an enemy.", M, M, 0, 0, -1, 0x0F9F, 0, 5},
        {kItTalisman, "", "Lightning Shot", "Shoots a bolt of lightning at an enemy.", M, M, 0, 0, -1, 0xB3E8, 0, 5},
        {kItTalisman, "", "Wind Shot", "Shoots a blade of wind at an enemy.", M, M, 0, 0, -1, 0x4A3F, 0, 5},
        {kItTalisman, "", "Explosive Shot", "A fireball that explodes and hits everyone near it.", M | R, M, 0, 0, -1, 0xEE79, 0, 4},
        {kItTalisman, "", "Fire Familiar", "Fireballs circle you for 30 s and burn enemies close to you.", M | A, M, 0, 0, -1, 0x75C6, 0, 3},
        // of a DLC: the kit asks the game whether he may have it
        {kItTalisman, "", "Ki-Carving Talisman", "At least 30% more damage to an enemy's maximum Ki for 15 s.", M | A, M | A, 0, 0, -1, 0x3011, 0, 3},
        // cards. text: "enemy" where the Boss Rush card says "boss"
        {kItCard, "livingpulse", "Living Pulse", "A perfect Ki Pulse heals 3% of your health.", H | P, P | R, 0, 3, -1, 0, 0, 0},
        {kItCard, "endlesspouch", "Endless Pouch", "Perfect Ki Pulse: ninjutsu refilled. Weapon hits deal 30% less.", P, T | M, kFlNeeds, 1, -1, 0, 0, 0},
        {kItCard, "drunkenmonk", "Drunken Monk", "Imperfect Ki Pulse: next hit deals double. Perfect: -4% health.", P | R, P, 0, 2, -1, 0, 0, 0},
        {kItCard, "threemasks", "Three Masks", "Each stance differs: +50% damage, half damage taken or Ki x2.", S, 0, 0, 1, -1, 0, 0, 0},
        {kItCard, "bloodarts", "Blood Arts", "Martial Arts deal double damage and cost 5% of your health.", R, A | H, 0, 1, -1, 0, 0, 0},
        {kItCard, "forbiddenart", "Forbidden Art", "Most used Martial Art: 90% less damage. All else: 40% more.", S, A, 0, 1, -1, 0, 0, 0},
        {kItCard, "readyarts", "Ready Arts", "Every room starts with Arts Proficiency full.", 0, A, 0, 1, -1, 0, 0, 0},
        {kItCard, "twinsouls", "Twin Souls", "The weapon put away charges: up to +100% damage for 8 s on swap.", S, S, 0, 1, -1, 0, 0, 0},
        {kItCard, "nevertwice", "Never Twice", "New move: +15% damage, up to 90%. One of your last 4: half, reset.", S, S, 0, 1, -1, 0, 0, 0},
        {kItCard, "restless", "Restless", "Your style changes by itself every 20 s. 35% more damage.", S, S, kFlStyle, 1, -1, 0, 0, 0},
        {kItCard, "dulledge", "Dull Edge", "40% more damage, 4% less per hit. Put away for 8 s: full again.", S, S, 0, 1, -1, 0, 0, 0},
        {kItCard, "married", "Sworn Blade", "Each room cleared: 12% more damage. Swap weapons in a fight: lost.", O, O, 0, 1, -1, 0, 0, 0},
        {kItCard, "thousandcuts", "Thousand Cuts", "Same move again: 25% more each time, to 200%. Other move: reset.", O, O | A, 0, 1, -1, 0, 0, 0},
        {kItCard, "roninsvow", "Ronin's Vow", "Samurai style only, in every fight. 60% more damage.", O, O, kFlStyle, 1, -1, 0, 0, 0},
        {kItCard, "shadowsvow", "Shadow's Vow", "Ninja style only, in every fight. 60% more damage.", O, T | O, kFlStyle, 1, -1, 0, 0, 0},
        {kItCard, "lonewolf", "Lone Wolf", "60% more damage, less 15% for every other card you hold.", 0, O, kFlFew, 1, -1, 0, 0, 0},
        {kItCard, "glasscannon", "Glass Cannon", "40% more damage, but only half your health.", R, H | C, 0, 1, -1, 0, 0, 0},
        {kItCard, "bloodbargain", "Blood Bargain", "30% more damage, but you lose 0.3% health a second in fights.", R, H, 0, 1, -1, 0, 0, 0},
        {kItCard, "badmedicine", "Bad Medicine", "Healing costs you health, but then 60% more damage for 20 s.", R, H, 0, 1, -1, 0, 0, 0},
        {kItCard, "lifethief", "Life Thief", "Each hit heals 0.4% of your health, up to 4 hits a second.", H, R, 0, 2, -1, 0, 0, 0},
        {kItCard, "deathsbargain", "Death's Bargain", "One deadly hit leaves you 1 health and takes all other cards.", 0, R, 0, 2, -1, 0, 0, 0},
        {kItCard, "perfectionist", "Perfectionist", "40% more damage until an enemy hits you, then 40% less.", C, C, 0, 2, -1, 0, 0, 0},
        {kItCard, "snowball", "Snowball", "Each room cleared: 10% more damage. Hit to under 25% health: lost.", C, C | H, 0, 2, -1, 0, 0, 0},
        {kItCard, "burstmaster", "Burst Master", "Your Burst Counter deals 50% more damage and Ki damage.", C, 0, 0, 2, -1, 0, 0, 0},
        {kItCard, "loadeddice", "Loaded Dice", "One hit in six deals 4x damage, the others 25% less.", 0, S, 0, 2, -1, 0, 0, 0},
        {kItCard, "tides", "Tides", "Every 15 s it switches: you deal 50% more, then enemies do.", 0, C, 0, 2, -1, 0, 0, 0},
        {kItCard, "twofaces", "Two Faces", "Both sides deal half damage. Boss under half health: double.", 0, C, kFlBossOnly, 1, -1, 0, 0, 0},
        {kItCard, "whirlwind", "Whirlwind", "New move: +20%, up to 120%; a repeat resets. Swap in: up to +150%.", S, S, kFlMerged, 1, -1, 0, 0, 0},
        {kItCard, "lastsamurai", "Last Samurai", "Samurai style only. Damage x2, less 10% per other card you hold.", O, O, kFlMerged | kFlStyle, 1, -1, 0, 0, 0},
        {kItCard, "eclipse", "Eclipse", "12 s you deal 2.5x and take half, 12 s it is the other way round.", R, C, kFlMerged, 1, -1, 0, 0, 0},
        // one for each weapon, only while it is worn
        {kItCard, "sig_spear", "First Thrust", "Spear: the first hit of each attack deals 50% more damage.", S, 0, 0, 1, kSpear, 0, 0, 0},
        {kItCard, "sig_sword", "Fifth Cut", "Sword: every fifth hit deals triple damage.", 0, O, 0, 1, kSword, 0, 0, 0},
        {kItCard, "sig_glaive", "Moon Drinker", "Switchglaive: each hit heals 0.4%, up to 4 hits a second.", H, R, 0, 1, kSwitchglaive, 0, 0, 0},
        {kItCard, "sig_duals", "Steel Rain", "Dual swords: +4% damage per hit, to 48%, until you are hit.", C, C, 0, 1, kDualSwords, 0, 0, 0},
        {kItCard, "sig_axe", "Mountain Fall", "Axe: 60% more Ki damage.", 0, A, 0, 1, kAxe, 0, 0, 0},
        {kItCard, "sig_odachi", "Giant Step", "Odachi: 40% more damage, but you are 10% slower.", R, 0, 0, 1, kOdachi, 0, 0, 0},
        {kItCard, "sig_fists", "Last Stand", "Fists: the less health you have, the more damage, up to 80%.", R, R, 0, 1, kFists, 0, 0, 0},
        {kItCard, "sig_hoko", "Living Wall", "Hoko and shield: you take 30% less damage.", 0, R, 0, 1, kHoko, 0, 0, 0},
        {kItCard, "sig_ninjato", "Untouched", "Ninja sword: not hit for 10 s, you deal 50% more damage.", C, C, 0, 1, kNinjaSword, 0, 0, 0},
        {kItCard, "sig_ninjaduals", "Storm Step", "Ninja dual swords: you are 12% faster.", C, 0, 0, 1, kNinjaDuals, 0, 0, 0},
        {kItCard, "sig_kusari", "Soul Reaper", "Kusarigama: every eighth hit heals 3% of your health.", H, R, 0, 1, kKusarigama, 0, 0, 0},
        {kItCard, "sig_tonfa", "Drum Roll", "Tonfa: 5% more Ki damage per hit, to 60%, until you are hit.", C, C, 0, 1, kTonfa, 0, 0, 0},
        {kItCard, "sig_hatchets", "Twin Fall", "Hatchets: every fourth hit deals double damage.", 0, T, 0, 1, kHatchets, 0, 0, 0},
        {kItCard, "sig_staff", "New Shape", "Splitstaff: an attack unlike the last one: 40% more damage.", S, S, 0, 1, kSplitstaff, 0, 0, 0},
        {kItCard, "sig_talons", "Blood Scent", "Talons: 40% more damage once the boss is at half health.", 0, S, kFlBossOnly, 1, kTalons, 0, 0, 0},
        {kItCard, "sig_ninjahoko", "Quiet Wall", "Ninja hoko: 15% more damage, and you take 20% less.", 0, R, 0, 1, kNinjaHoko, 0, 0, 0},
        // soul cores: item ids of the summoning seals of the first game year, no DLC. The kit asks the game whether he may have one
        {kItCore, "", "Ippon-Datara Core", "Calls Ippon-Datara into the fight.", K | G, K | P, 0, 0, -1, 0x9153, 0, 1},
        {kItCore, "", "Enki Core", "Calls Enki into the fight.", K | G, K | A, 0, 0, -1, 0xA8AF, 0, 1},
        {kItCore, "", "Kasha Core", "Calls Kasha into the fight.", K | G, K | H, 0, 0, -1, 0x7076, 0, 1},
        {kItCore, "", "Gozuki Core", "Calls Gozuki into the fight.", K | G, K | P, 0, 0, -1, 0x907D, 0, 1},
        {kItCore, "", "Mezuki Core", "Calls Mezuki into the fight.", K | G, K | R, 0, 0, -1, 0x2B42, 0, 1},
        {kItCore, "", "Enenra Core", "Calls Enenra into the fight.", K | G, K | S, 0, 0, -1, 0x58A9, 0, 1},
        {kItCore, "", "Kamaitachi Core", "Calls Kamaitachi into the fight.", K | G, K | T, 0, 0, -1, 0x7768, 0, 1},
        {kItCore, "", "Ryomen Sukuna Core", "Calls Ryomen Sukuna into the fight.", K | G, K | M, 0, 0, -1, 0xD551, 0, 1},
        {kItCore, "", "Onryoki Core", "Calls Onryoki into the fight.", K | G, K | R, 0, 0, -1, 0x5613, 0, 1},
        {kItCore, "", "Magatsu Warrior Core", "Calls the Magatsu Warrior into the fight.", K | G, K | A, 0, 0, -1, 0x62C4, 0, 1},
        // of a DLC: the kit asks the game whether he may have it
        {kItCore, "", "Giant Toad Core", "Calls Giant Toad into the fight.", K | G, K | A, 0, 0, -1, 0x2FA4, 0, 1},
        {kItCore, "", "Ichimokuren Core", "Calls Ichimokuren into the fight.", K | G, K | P, 0, 0, -1, 0x8E34, 0, 1},
        {kItCore, "", "Tesso Core", "Calls Tesso into the fight.", K | G, K | T, 0, 0, -1, 0xC0BE, 0, 1},
        // skills of the game that work without a button. Offered only when he does not have them yet
        {kItSkill, "", "Deflect", "Samurai: guard at the last moment to deflect a hit and get Ki.", P | C | A, C | P, 0, 1, -1, 0, 0x67D2, 0},
        {kItSkill, "", "Flux", "Samurai: change stance during a Ki Pulse for extra Ki.", P | S, P | A, 0, 1, -1, 0, 0xCEC4, 0},
        {kItSkill, "", "Flux II", "Samurai: change stance twice during a Ki Pulse for more Ki.", P | S, P | S, 0, 1, -1, 0, 0x2C67, 0},
        {kItSkill, "", "Flash Attack", "Samurai: swap weapons during a Ki Pulse for an extra attack.", S | P, S | P, 0, 1, -1, 0, 0x44AC, 0},
        {kItSkill, "", "Evade", "Ninja: dodge at the last moment to get Ki and ninjutsu back.", C | T, T | C, 0, 1, -1, 0, 0xC0E4, 0},
        {kItSkill, "", "Mist Flash", "Ninja: swap weapons during Mist for an extra quick attack.", S | T, S | T, 0, 1, -1, 0, 0x7087, 0},
        {kItSkill, "", "Mid-Air Dodge", "Ninja: you can dodge in the air too.", C | S, T | C, 0, 1, -1, 0, 0x5AB1, 0},
        {kItSkill, "", "Burst Break", "Your Guardian Spirit can counter Burst Attacks.", G | C, G | C, 0, 1, -1, 0, 0x956C, 0},
        // skills of the Skill Management page: amount 1 = learned and then switched on. What they do and the numbers: the game's own description rows
        {kItSkill, "", "Running Water", "A dodge does a Ki Pulse by itself.", P | C, P | C, 0, 1, -1, 0, 0x2E34, 1},
        {kItSkill, "", "Versatility", "Hit with different Martial Arts: more damage each time, 9 times.", A | S, A | S, 0, 1, -1, 0, 0x8781, 1},
        {kItSkill, "", "Unshakable", "You take 10% less damage while you attack.", C | O, R | H, 0, 1, -1, 0, 0x08DD, 1},
        {kItSkill, "", "Yokai Banisher", "Ninja: Mist inside a Yokai Realm removes it.", P | A, P | A, 0, 1, -1, 0, 0x696A, 1},
        {kItSkill, "", "Backstab Life Siphon", "Hits from behind heal you.", H | C, R | T, 0, 1, -1, 0, 0xDDCC, 1},
        {kItSkill, "", "Polished Form", "Martial Arts cost 5% less Ki.", C | H, C | H, 0, 1, -1, 0, 0x0F61, 1},
        {kItSkill, "", "Recoup", "A Ki Pulse gives back part of the Ki your guard lost.", H | P, P | R, 0, 1, -1, 0, 0x0F6A, 1},
        {kItSkill, "", "Thrown Blade Counter", "Ninja: after an Evade you can throw shuriken at your target.", T | C, T | C, 0, 1, -1, 0, 0x6674, 1},
        // a bow, a matchlock or a hand cannon, for both styles. Ammo comes with it and after every room (AmmoOfRanged)
        {kItRanged, "", "Seer's Bow", "Light bow. 10 arrows, 8 more after every room.", T | C, T | C, 0, 0, -1, 0x3009, 0, 1},
        {kItRanged, "", "Ryomen Sukuna's Bow", "Heavy bow. 10 arrows, 8 more after every room.", T | A, P | A, 0, 0, -1, 0x364D, 0, 1},
        {kItRanged, "", "Inadome Matchlock", "Matchlock. 7 bullets, 6 more after every room.", A | O, A | O, 0, 0, -1, 0x10C9, 0, 1},
        {kItRanged, "", "Dragon's Roar", "Hand cannon. 5 shells, 4 more after every room.", R | A, R | A, 0, 0, -1, 0x1A69, 0, 1},
        // two accessories, for both styles. The bonus is the run's own: rl_fx_calc.h FxOf
        {kItAccessory, "", "Soul Core Box", "15% more soul core damage; a kill fills 10% Spirit and Amrita.", K | G, K | G, 0, 0, -1, 0xD4C8, 0, 1},
        {kItAccessory, "", "Yasakani Magatama", "10% more Martial Art damage; your Ki recovers 8% faster.", A | S, A | P, 0, 0, -1, 0x4987, 0, 1},
        {kItAccessory, "", "Yata Mirror", "Take 8% less damage; enemy attacks cost 12% less Ki.", C | H, R | H, 0, 0, -1, 0x5C5F, 0, 1},
        {kItAccessory, "", "Omamori", "10% more max health and 10% more Ki damage to enemies.", H, H | P, 0, 0, -1, 0x2B98, 0, 1},
        {kItAccessory, "", "Prayer Beads", "15% more damage for 10 s after a talisman; a kill fills 8% Spirit.", M | G, M | G, 0, 0, -1, 0x31BA, 0, 1},
        {kItAccessory, "", "Medicine Case", "8% more max health; a kill heals 4% of your health.", H, R | H, 0, 0, -1, 0x3A40, 0, 1},
        // defence, Ki break, max-HP bar, soul core, and spirit gauge cards
        {kItCard, "ironskin", "Iron Skin", "You take 15% less damage.", C | H, R | H, 0, 3, -1, 0, 0, 0},
        {kItCard, "firmguard", "Firm Guard", "Enemy attacks cost you 25% less Ki.", P | C, P | O, 0, 2, -1, 0, 0, 0},
        {kItCard, "secondskin", "Second Skin", "After you are hit: take 35% less damage for 5 s.", H | C, R | H, 0, 2, -1, 0, 0, 0},
        {kItCard, "braceswarm", "Brace for Many", "Take 10% less damage, plus 8% less per extra enemy.", C | H, R | H, 0, 2, -1, 0, 0, 0},
        {kItCard, "stoicguard", "Stoic Guard", "Every 12 s: the next hit you take deals 40% less damage.", C | H, C | R, 0, 2, -1, 0, 0, 0},
        {kItCard, "kibreaker", "Ki Breaker", "20% more Ki damage to enemies.", P | A, P | A, 0, 3, -1, 0, 0, 0},
        {kItCard, "shatter", "Shatter", "Deal 35% more damage to enemies whose Ki is broken.", P | A, P | A, 0, 2, -1, 0, 0, 0},
        {kItCard, "windtaker", "Wind Taker", "Breaking an enemy's Ki: +4% health and +35% of your Ki.", P | H, P | A, 0, 2, -1, 0, 0, 0},
        {kItCard, "heavyhands", "Heavy Hands", "Martial Arts and strong hits deal 35% more Ki damage.", A | P, A | P, 0, 2, -1, 0, 0, 0},
        {kItCard, "deeproots", "Deep Roots", "Your max health is 20% higher.", H, H | R, 0, 3, -1, 0, 0, 0},
        {kItCard, "bloodfeast", "Blood Feast", "Each room cleared: +6% max health for the rest of the run.", H, H | R, 0, 2, -1, 0, 0, 0},
        {kItCard, "titansheart", "Titan's Heart", "Max health +35%, and healing gives 30% more, but 8% slower.", H, H | R, 0, 1, -1, 0, 0, 0},
        {kItCard, "yokaiecho", "Yokai Echo", "Throwing a soul core: 30% more damage and Ki damage for 10 s.", K | P, K, kFlNeeds, 2, -1, 0, 0, 0},
        {kItCard, "soulharvest", "Soul Harvest", "Throwing a soul core heals 6% of your health.", K | H, K, kFlNeeds, 2, -1, 0, 0, 0},
        {kItCard, "corefury", "Core Fury", "Your soul core attacks deal 45% more damage and Ki damage.", K, K, kFlNeeds, 2, -1, 0, 0, 0},
        {kItCard, "spiritstart", "Awakened Spirit", "Every room starts with 40% Spirit and Amrita gauge filled.", G, G | K, 0, 2, -1, 0, 0, 0},
        {kItCard, "spiritpulse", "Spirit Pulse", "A perfect Ki Pulse fills 10% Spirit and Amrita gauge.", G | P, G | P, 0, 2, -1, 0, 0, 0},
        {kItCard, "spiritwell", "Spirit Surge", "25% more damage while Amrita or Spirit gauge is over half.", G, G, 0, 2, -1, 0, 0, 0},
        {kItCard, "spiritkill", "Spirit Siphon", "Each kill fills 15% Spirit and Amrita gauge.", G, G | R, 0, 2, -1, 0, 0, 0},
        {kItCard, "glasscrown", "Glass Crown", "65% more damage. Under 25% health: enemies deal double this room.", R | C, H | C, 0, 1, -1, 0, 0, 0},
        // unlocked for both class runs (once a soul core is equipped) and My build (when o.cores > 0)
        {kItCard, "hungrycore", "Hungry Core", "Throwing a soul core costs 8% health: 50% more damage for 20 s.", K | R, K, kFlNeeds, 1, -1, 0, 0, 0},
        // only for the player's own build: a rule of ours on what he has. Without an upper end, so a long run never runs dry
        {kItTrait, "t_arts", "Ki from Martial Arts", "Hits of your Martial Arts give back 8% of your Ki.", A, 0, kFlMine, 0, -1, 0, 0, 0},
        {kItTrait, "t_killki", "Ki for a kill", "A kill fills 40% of your Ki.", A, 0, kFlMine, 0, -1, 0, 0, kFxKillKi},
        {kItTrait, "t_killheal", "Health for a kill", "A kill heals 5% of your health.", H, R, kFlMine, 0, -1, 0, 0, kFxKillHeal},
        {kItTrait, "t_crowd", "Damage against groups", "8% more damage per extra living enemy.", R, 0, kFlMine, 0, -1, 0, 0, kFxCrowd},
        {kItTrait, "t_first", "Damage on the first hit", "First hit on each enemy: 60% more damage.", S, 0, kFlMine, 0, -1, 0, 0, kFxFirstBlood},
        {kItTrait, "t_swap", "Damage after a swap", "After a weapon or style swap: first hit +70%.", S, S, kFlMine, 0, -1, 0, 0, kFxSwapHit},
        {kItTrait, "t_low", "Damage at low health", "Under half health: 30% more damage.", R, R, kFlMine, 0, -1, 0, 0, kFxLowHealth},
        {kItTrait, "t_ki", "Less Ki for a new move", "An attack unlike the last one costs 25% less Ki.", S, S, kFlMine, 0, -1, 0, 0, kFxRepeatKi},
    };
    return k[i >= 0 && i < kOtherDefs ? i : 0];
}
// All of them in one row: first the Martial Arts, weapon by weapon, then the others.
inline Def DefAt(int d) {
    if (d >= kArtDefs) return OtherAt(d - kArtDefs);
    const int w = d / kArtsEach;
    const ArtRow& a = ArtAt(w, d % kArtsEach);
    return {kItArt, "", a.name, "", kWayArts, 0, 0, 0, w, 0, a.skill, 0};
}
inline int DefByKey(const char* key) { for (int i = 0; i < kOtherDefs; ++i) if (key[0] && !std::strcmp(OtherAt(i).key, key)) return kArtDefs + i; return -1; }
inline int DefByName(const char* name) { for (int i = 0; i < kOtherDefs; ++i) if (name[0] && !std::strcmp(OtherAt(i).name, name)) return kArtDefs + i; return -1; }

struct Pair { const char *a, *b, *to; };
constexpr int kPairs = 3;
inline const Pair& PairAt(int i) {
    static const Pair k[kPairs] = {{"twinsouls", "nevertwice", "whirlwind"}, {"roninsvow", "lonewolf", "lastsamurai"}, {"tides", "twofaces", "eclipse"}};
    return k[i];
}

// ---- what rank n of an owned thing does on top of n - 1. Rank 2 and 3 add a rule, from 4 on it grows and never ends ----
struct RankFx { int fx, value; };
constexpr int kRankTop = 30000;
// How far a kind of thing can be improved. Ninjutsu: not at all, one has all its uses from the start (the game keeps no number for more). The use of a talisman is seen
// (its count goes down). The hit of a thrown tool is not told apart from a shot, a talisman or a trap that lies there, and one thrown while a weapon hits would be missed.
inline int RankMaxOf(int kind) { return kind == kItSkill || kind == kItTool ? 1 : kRankTop; }
inline RankFx RankFxOf(int kind, int rank, int which) {  // which = 0, 1, 2: every rule that holds at this rank; the run loop asks for all three
    const int more = rank > 3 ? (rank - 3) * 15 : 0;
    if (kind == kItArt) {
        if (which == 0 && rank >= 2) return {kFxArtFocus, 30 + (rank > 4 ? (rank - 4) * 15 : 0)};
        if (which == 1 && rank >= 3) return {kFxArtGivesKi, 8};
        if (which == 2 && rank >= 4) return {kFxArtKillGivesUse, 1};
    } else if (kind == kItTalisman && which == 1 && rank >= 2) return {kFxTalismanEdge, 25 + (rank - 2) * 15};
    else if (kind == kItCore) {
        if (which == 0 && rank >= 2) return {kFxCoreDamage, 25 + more};
        if (which == 1 && rank >= 3) return {kFxCoreSpirit, 20};
    }
    return {kFxNone, 0};
}
inline RankFx ArtsTraining(int rank, int which) {  // t_arts: for every Martial Art of the player's own character
    if (which == 0 && rank >= 1) return {kFxArtGivesKi, 8};
    if (which == 1 && rank >= 2) return {kFxArtKillGivesUse, 1};
    if (which == 2 && rank >= 3) return {kFxArtDamage, (rank - 2) * 15};
    return {kFxNone, 0};
}
inline int UsesOf(const Def& d, int) { return d.amount; }
inline void AmmoOfRanged(uint16_t gameId, uint16_t* ammoId, int* amount) {
    if (gameId == 0x10C9) { *ammoId = 0x79CF; *amount = 7; }        // Matchlock -> Rifle Ammunition
    else if (gameId == 0x1A69) { *ammoId = 0x9DA3; *amount = 5; }   // Hand Cannon -> Hand Cannon Ammunition
    else { *ammoId = 0xF3EE; *amount = 10; }                        // Bows -> Arrow
}
inline void RankText(int kind, int rank, char* out, int cap) {  // what the step TO this rank brings
    const char* t = "";
    if (kind == kItArt) t = rank == 2 ? "30% more damage. Your other Martial Arts deal 10% less." : rank == 3 ? "Its hits give back 8% of your Ki." : rank == 4 ? "An enemy killed by it gives back one ninjutsu or talisman use." : "It deals 15% more damage.";
    if (kind == kItTalisman) t = rank == 2 ? "After its use: 25% more weapon damage for 10 s." : "15% more weapon damage after its use.";
    if (kind == kItCore) t = rank == 2 ? "Soul core attacks deal 25% more damage." : rank == 3 ? "Throwing a soul core refills 20% Spirit and Amrita gauge." : "Soul core attacks deal 15% more damage.";
    if (kind == kItRanged) t = "The same weapon at a higher level, with new ammo.";
    if (kind == kItAccessory) t = rank <= 3 ? "A higher level and a stronger bonus." : "A higher level.";
    if (kind == kItCard) t = "The same card once more.";
    SetText(out, cap, t);
}

// ---- traits a dropped weapon can have ----
struct Trait { int fx, value; const char* text; int gives, likes; };
constexpr int kTraits = 7;
inline const Trait& TraitAt(int i) {
    static const Trait k[kTraits] = {
        {kFxKillKi, 40, "A kill fills 40% of your Ki.", kWayArts, 0}, {kFxKillHeal, 5, "A kill heals 5% of your health.", kWayHeal, kWayRisk},
        {kFxCrowd, 8, "8% more damage per extra living enemy.", kWayRisk, 0}, {kFxFirstBlood, 60, "First hit on each enemy: 60% more damage.", kWaySwap, 0},
        {kFxSwapHit, 70, "After a weapon or style swap: first hit +70%.", kWaySwap, kWaySwap}, {kFxLowHealth, 30, "Under half health: 30% more damage.", kWayRisk, kWayRisk},
        {kFxRepeatKi, 25, "An attack unlike the last one costs 25% less Ki.", kWaySwap, kWaySwap},
    };
    return k[i >= 0 && i < kTraits ? i : 0];
}

// ---- traits a piece of armour can have ----
constexpr int kArmourTraits = 6;
inline const Trait& ArmourTraitAt(int i) {
    static const Trait k[kArmourTraits] = {
        {kFxArmGuard, 5, "Armour: take 5% less damage.", kWayClean | kWayHeal, kWayRisk},
        {kFxArmGuardKi, 8, "Armour: enemy attacks cost 8% less Ki.", kWayPulse, kWayStay},
        {kFxArmKiRegen, 6, "Armour: your Ki recovers 6% faster.", kWayPulse, kWayArts},
        {kFxArmHp, 5, "Armour: +5% max health.", kWayHeal, kWayRisk},
        {kFxArmKiBreak, 6, "Armour: 6% more Ki damage to enemies.", kWayArts | kWayPulse, kWayArts},
        {kFxArmSpirit, 5, "Armour: kills fill 5% Spirit and Amrita gauge.", kWaySpirit, kWayCore},
    };
    return k[i >= 0 && i < kArmourTraits ? i : 0];
}
inline const Trait* ArmourTraitOfFx(int fx) { for (int i = 0; i < kArmourTraits; ++i) if (ArmourTraitAt(i).fx == fx) return &ArmourTraitAt(i); return nullptr; }

// ---- the trainings of "My build" (kFlMine, kItTrait). Def::amount = the rule of a weapon trait that they are; 0 = Arts Training, which has steps of its own
// (ArtsTraining) and holds for every art he has ----
inline const Trait* TraitOfFx(int fx) { for (int i = 0; i < kTraits; ++i) if (TraitAt(i).fx == fx) return &TraitAt(i); return nullptr; }
inline int TrainMost(const Def& d) { return d.amount == kFxRepeatKi ? 4 : d.amount == kFxKillKi ? 4 : d.amount == kFxKillHeal ? 5 : kRankTop; }  // more than all of the Ki, or a full heal for each kill, says nothing more
inline int TrainValue(int fx, int rank) { const Trait* t = TraitOfFx(fx); return t && rank > 0 ? t->value + t->value * (rank < 200 ? rank - 1 : 199) / 2 : 0; }  // each step half of the first one more
inline void TrainText(const Def& d, int rank, char* out, int cap) {  // what the step TO this rank brings
    if (!d.amount) { if (rank < 2) SetText(out, cap, d.text); else SetText(out, cap, rank == 2 ? "A kill with a Martial Art gives back one ninjutsu or talisman use." : "Your Martial Arts deal 15% more damage."); return; }
    if (rank < 2) { SetText(out, cap, d.text); return; }
    static const char* const what[kTraits] = {"of your Ki for a kill", "of your health for a kill", "more damage per extra enemy", "more on the first hit", "more after changing weapon or style", "more under half health", "less Ki for another attack"};
    char t[100]; snprintf(t, sizeof t, "Now %d%% %s.", TrainValue(d.amount, rank), what[d.amount - kFxKillKi]);
    SetText(out, cap, t);
}

}  // namespace rl

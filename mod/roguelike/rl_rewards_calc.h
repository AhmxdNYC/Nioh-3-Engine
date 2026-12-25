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
constexpr int kArtDefs = kWeapons * kArtsEach, kOtherDefs = 75, kDefs = kArtDefs + kOtherDefs;
inline const Def& OtherAt(int i) {
    constexpr int A = kWayArts, T = kWayTools, M = kWayTalismans, S = kWaySwap, O = kWayStay, P = kWayPulse, R = kWayRisk, H = kWayHeal, C = kWayClean;
    static const Def k[kOtherDefs] = {
        // ninjutsu: item and skill of the same name
        {kItTool, "", "Shuriken", "Ninjutsu: quick throw.", T, 0, 0, 0, -1, 0xD09D, 0x346D, 6},
        {kItTool, "", "Kunai", "Ninjutsu: thrown blade.", T, 0, 0, 0, -1, 0xE554, 0x5D92, 5},
        {kItTool, "", "Fire Shuriken", "Ninjutsu: a throw that burns.", T, 0, 0, 0, -1, 0xA915, 0x2C06, 4},
        {kItTool, "", "Poison Shuriken", "Ninjutsu: a throw that poisons.", T, 0, 0, 0, -1, 0xBD1C, 0xDDD0, 4},
        {kItTool, "", "Pinwheel Shuriken", "Ninjutsu: one big blade.", T, 0, 0, 0, -1, 0x5DDF, 0xD48F, 3},
        {kItTool, "", "Storm Kunai", "Ninjutsu: many blades at once.", T, 0, 0, 0, -1, 0x39B8, 0x0C56, 3},
        {kItTool, "", "Caltrops", "Ninjutsu: spikes on the ground. Lead them over it.", T, C, 0, 0, -1, 0x55B1, 0x0E60, 3},
        {kItTool, "", "Groundfire", "Ninjutsu: a fire trap. Lead them over it.", T, C, 0, 0, -1, 0xA269, 0xA098, 3},
        {kItTool, "", "Toxic Groundfire", "Ninjutsu: a poison trap. Lead them over it.", T, C, 0, 0, -1, 0x8CE9, 0x4632, 3},
        {kItTool, "", "Paralytic Groundfire", "Ninjutsu: a trap that paralyses.", T, C, 0, 0, -1, 0x0BA1, 0x40EE, 2},
        // talismans
        {kItTalisman, "", "Fire Talisman", "Talisman of fire.", M, 0, 0, 0, -1, 0xD810, 0, 3},
        {kItTalisman, "", "Water Talisman", "Talisman of water.", M, 0, 0, 0, -1, 0xCBC3, 0, 3},
        {kItTalisman, "", "Lightning Talisman", "Talisman of lightning.", M, 0, 0, 0, -1, 0xF450, 0, 3},
        {kItTalisman, "", "Wind Talisman", "Talisman of wind.", M, 0, 0, 0, -1, 0xF36A, 0, 3},
        {kItTalisman, "", "Sloth Talisman", "Talisman that slows an enemy.", M, 0, 0, 0, -1, 0x3363, 0, 2},
        {kItTalisman, "", "Barrier Talisman", "Talisman that guards you.", M, P, 0, 0, -1, 0xBBEB, 0, 2},
        {kItTalisman, "", "Power Talisman", "Talisman of strength.", M, A, 0, 0, -1, 0x729D, 0, 2},
        {kItTalisman, "", "Steel Talisman", "Talisman that hardens you.", M, R, 0, 0, -1, 0xAFFD, 0, 2},
        {kItTalisman, "", "Life Leech Talisman", "Talisman that turns hits into health.", M | H, R, 0, 0, -1, 0x6E0A, 0, 2},
        {kItTalisman, "", "Weakness Talisman", "Talisman that weakens an enemy.", M, 0, 0, 0, -1, 0xED03, 0, 2},
        // cards. text: "enemy" where the Boss Rush card says "boss"
        {kItCard, "livingpulse", "Living Pulse", "A perfect Ki Pulse heals 3% of your health.", H | P, P | R, 0, 3, -1, 0, 0, 0},
        {kItCard, "endlesspouch", "Endless Pouch", "A perfect Ki Pulse refills ninjutsu. Weapon hits: 30% less.", P, T | M, kFlNeeds, 1, -1, 0, 0, 0},
        {kItCard, "drunkenmonk", "Drunken Monk", "Imperfect Ki Pulse: next hit x2. Perfect: lose 4% health.", P | R, P, 0, 2, -1, 0, 0, 0},
        {kItCard, "threemasks", "Three Masks", "One stance hits +50%, one halves hits, one doubles Ki recovery.", S, 0, 0, 1, -1, 0, 0, 0},
        {kItCard, "bloodarts", "Blood Arts", "Martial Arts deal double damage and cost 5% of your health.", R, A | H, 0, 1, -1, 0, 0, 0},
        {kItCard, "forbiddenart", "Forbidden Art", "Your most used Martial Art does 90% less, all else 40% more.", S, A, 0, 1, -1, 0, 0, 0},
        {kItCard, "readyarts", "Ready Arts", "Every room starts with Arts Proficiency full.", 0, A, 0, 1, -1, 0, 0, 0},
        {kItCard, "twinsouls", "Twin Souls", "A weapon you do not hold charges. Drawn: up to +100% for 8 s.", S, S, 0, 1, -1, 0, 0, 0},
        {kItCard, "nevertwice", "Never Twice", "Each new move +15%, to 90%. One of your last 4: half, and from 0.", S, S, 0, 1, -1, 0, 0, 0},
        {kItCard, "restless", "Restless", "Your style flips by itself every 20 s. 35% more damage.", S, S, kFlStyle, 1, -1, 0, 0, 0},
        {kItCard, "dulledge", "Dull Edge", "40% more damage, 4% less per hit. 8 s on your back sharpens it.", S, S, 0, 1, -1, 0, 0, 0},
        {kItCard, "married", "Sworn Blade", "Each room: 12% more damage. Swap weapons in a fight: all gone.", O, O, 0, 1, -1, 0, 0, 0},
        {kItCard, "thousandcuts", "Thousand Cuts", "Repeat one move: 25% more each time, up to 200%. Another: gone.", O, O | A, 0, 1, -1, 0, 0, 0},
        {kItCard, "roninsvow", "Ronin's Vow", "Samurai style only, in every fight. 60% more damage.", O, O, kFlStyle, 1, -1, 0, 0, 0},
        {kItCard, "shadowsvow", "Shadow's Vow", "Ninja style only, in every fight. 60% more damage.", O, T | O, kFlStyle, 1, -1, 0, 0, 0},
        {kItCard, "lonewolf", "Lone Wolf", "60% more damage, less 15% for every other card you hold.", 0, O, kFlFew, 1, -1, 0, 0, 0},
        {kItCard, "glasscannon", "Glass Cannon", "40% more damage, but only half your health.", R, H | C, 0, 1, -1, 0, 0, 0},
        {kItCard, "bloodbargain", "Blood Bargain", "30% more damage, but your health runs down slowly in fights.", R, H, 0, 1, -1, 0, 0, 0},
        {kItCard, "badmedicine", "Bad Medicine", "Healing hurts you, but then you hit 60% harder for 20 s.", R, H, 0, 1, -1, 0, 0, 0},
        {kItCard, "lifethief", "Life Thief", "Your hits heal you a little.", H, R, 0, 2, -1, 0, 0, 0},
        {kItCard, "deathsbargain", "Death's Bargain", "One deadly hit leaves you 1 health and takes all other cards.", 0, R, 0, 2, -1, 0, 0, 0},
        {kItCard, "perfectionist", "Perfectionist", "40% more damage until an enemy hits you, then 40% less.", C, C, 0, 2, -1, 0, 0, 0},
        {kItCard, "snowball", "Snowball", "Each room: 10% more damage. A hit that leaves you under 25%: gone.", C, C | H, 0, 2, -1, 0, 0, 0},
        {kItCard, "burstmaster", "Burst Master", "Your Burst Counter deals 50% more damage and Ki damage.", C, 0, 0, 2, -1, 0, 0, 0},
        {kItCard, "loadeddice", "Loaded Dice", "One hit in six deals 4x damage, the others 25% less.", 0, S, 0, 2, -1, 0, 0, 0},
        {kItCard, "tides", "Tides", "Every 15 s it turns: you hit 50% harder, then the enemies do.", 0, C, 0, 2, -1, 0, 0, 0},
        {kItCard, "twofaces", "Two Faces", "Half damage both ways. Once the boss is at half: double.", 0, C, kFlBossOnly, 1, -1, 0, 0, 0},
        {kItCard, "whirlwind", "Whirlwind", "Each new move +20%, to 120%; a repeat resets. Drawn: up to +150%.", S, S, kFlMerged, 1, -1, 0, 0, 0},
        {kItCard, "lastsamurai", "Last Samurai", "Samurai style only. Damage x2, less 10% per other card you hold.", O, O, kFlMerged | kFlStyle, 1, -1, 0, 0, 0},
        {kItCard, "eclipse", "Eclipse", "12 s you deal 2.5x and take half, 12 s it is the other way round.", R, C, kFlMerged, 1, -1, 0, 0, 0},
        // one for each weapon, only while it is worn
        {kItCard, "sig_spear", "First Thrust", "Spear: the first hit of each attack deals 50% more.", S, 0, 0, 1, kSpear, 0, 0, 0},
        {kItCard, "sig_sword", "Fifth Cut", "Sword: every fifth hit deals triple damage.", 0, O, 0, 1, kSword, 0, 0, 0},
        {kItCard, "sig_glaive", "Moon Drinker", "Switchglaive: your hits heal you a little.", H, R, 0, 1, kSwitchglaive, 0, 0, 0},
        {kItCard, "sig_duals", "Steel Rain", "Dual swords: 4% more per hit, up to 48%, until an enemy hits you.", C, C, 0, 1, kDualSwords, 0, 0, 0},
        {kItCard, "sig_axe", "Mountain Fall", "Axe: 60% more Ki damage.", 0, A, 0, 1, kAxe, 0, 0, 0},
        {kItCard, "sig_odachi", "Giant Step", "Odachi: 40% more damage, but you are 10% slower.", R, 0, 0, 1, kOdachi, 0, 0, 0},
        {kItCard, "sig_fists", "Last Stand", "Fists: the less health you have, the harder. Up to 80% more.", R, R, 0, 1, kFists, 0, 0, 0},
        {kItCard, "sig_hoko", "Living Wall", "Hoko and shield: you take 30% less damage.", 0, R, 0, 1, kHoko, 0, 0, 0},
        {kItCard, "sig_ninjato", "Untouched", "Ninja sword: not hit for 10 s, you deal 50% more damage.", C, C, 0, 1, kNinjaSword, 0, 0, 0},
        {kItCard, "sig_ninjaduals", "Storm Step", "Ninja dual swords: you are 12% faster.", C, 0, 0, 1, kNinjaDuals, 0, 0, 0},
        {kItCard, "sig_kusari", "Soul Reaper", "Kusarigama: every eighth hit heals 3% of your health.", H, R, 0, 1, kKusarigama, 0, 0, 0},
        {kItCard, "sig_tonfa", "Drum Roll", "Tonfa: 5% more Ki damage per hit, to 60%, until you are hit.", C, C, 0, 1, kTonfa, 0, 0, 0},
        {kItCard, "sig_hatchets", "Twin Fall", "Hatchets: every fourth hit deals double damage.", 0, T, 0, 1, kHatchets, 0, 0, 0},
        {kItCard, "sig_staff", "New Shape", "Splitstaff: an attack unlike the last one deals 40% more.", S, S, 0, 1, kSplitstaff, 0, 0, 0},
        {kItCard, "sig_talons", "Blood Scent", "Talons: 40% more damage once the boss is at half health.", 0, S, kFlBossOnly, 1, kTalons, 0, 0, 0},
        {kItCard, "sig_ninjahoko", "Quiet Wall", "Ninja hoko: 15% more damage, and you take 20% less.", 0, R, 0, 1, kNinjaHoko, 0, 0, 0},
        // only for the player's own build: a rule of ours on what he has. Without an upper end, so a long run never runs dry
        {kItCard, "hungrycore", "Hungry Core", "Throwing a soul core costs 8% health: 50% more damage for 20 s.", R, H, kFlMine, 1, -1, 0, 0, 0},
        {kItTrait, "t_arts", "Arts Training", "Hits of your Martial Arts give back 8% of your Ki.", A, 0, kFlMine, 0, -1, 0, 0, 0},
        {kItTrait, "t_killki", "Second Wind", "A kill fills 40% of your Ki.", A, 0, kFlMine, 0, -1, 0, 0, kFxKillKi},
        {kItTrait, "t_killheal", "Trophy Hunter", "A kill heals 5% of your health.", H, R, kFlMine, 0, -1, 0, 0, kFxKillHeal},
        {kItTrait, "t_crowd", "Outnumbered", "8% more damage per extra living enemy.", R, 0, kFlMine, 0, -1, 0, 0, kFxCrowd},
        {kItTrait, "t_first", "First Strike", "First hit on each enemy: 60% more.", S, 0, kFlMine, 0, -1, 0, 0, kFxFirstBlood},
        {kItTrait, "t_swap", "Changing Winds", "First hit after changing weapon or style: 70% more.", S, S, kFlMine, 0, -1, 0, 0, kFxSwapHit},
        {kItTrait, "t_low", "Cornered", "Under half health: 30% more damage.", R, R, kFlMine, 0, -1, 0, 0, kFxLowHealth},
        {kItTrait, "t_ki", "Free Flow", "Another attack than the last: 25% less Ki.", S, S, kFlMine, 0, -1, 0, 0, kFxRepeatKi},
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
// How far a kind of thing can be improved. The hit of a thrown tool and the use of a talisman cannot be told apart in the game yet, so their rules of rank 3
// and later could not be kept: not offered until the run loop can see them (rl_fx.h).
inline int RankMaxOf(int kind) { return kind == kItTool || kind == kItTalisman ? 2 : kRankTop; }
inline RankFx RankFxOf(int kind, int rank, int which) {  // which = 0, 1, 2: every rule that holds at this rank; the run loop asks for all three
    const int more = rank > 3 ? (rank - 3) * 15 : 0;
    if (kind == kItArt) {
        if (which == 0 && rank >= 2) return {kFxArtGivesKi, 8};
        if (which == 1 && rank >= 3) return {kFxArtKillGivesUse, 1};
        if (which == 2 && more) return {kFxArtDamage, more};
    } else if (kind == kItTool) {
        if (which == 1 && rank >= 3) return {kFxToolMarks, 25};
        if (which == 2 && more) return {kFxToolDamage, more};
    } else if (kind == kItTalisman && which == 1 && rank >= 3) return {kFxTalismanEdge, 25 + more};
    return {kFxNone, 0};
}
inline int UsesOf(const Def& d, int rank) { return d.amount + (rank >= 2 ? (d.kind == kItTool ? 2 : 1) : 0); }
inline void RankText(int kind, int rank, char* out, int cap) {  // what the step TO this rank brings
    const char* t = "";
    if (kind == kItArt) t = rank == 2 ? "Its hits give back 8% of your Ki." : rank == 3 ? "An enemy killed by it gives back one ninjutsu or talisman use." : "It deals 15% more damage.";
    if (kind == kItTool) t = rank == 2 ? "Two more uses." : rank == 3 ? "An enemy hit by it takes 25% more from Martial Arts for 6 s." : "It deals 15% more damage.";
    if (kind == kItTalisman) t = rank == 2 ? "One more use." : rank == 3 ? "After its use: 25% more weapon damage for 10 s." : "15% more weapon damage after its use.";
    if (kind == kItCard) t = "The same card once more: its rule grows.";
    SetText(out, cap, t);
}

// ---- traits a dropped weapon can have ----
struct Trait { int fx, value; const char* text; int gives, likes; };
constexpr int kTraits = 7;
inline const Trait& TraitAt(int i) {
    static const Trait k[kTraits] = {
        {kFxKillKi, 40, "A kill fills 40% of your Ki.", kWayArts, 0}, {kFxKillHeal, 5, "A kill heals 5% of your health.", kWayHeal, kWayRisk},
        {kFxCrowd, 8, "8% more damage per extra living enemy.", kWayRisk, 0}, {kFxFirstBlood, 60, "First hit on each enemy: 60% more.", kWaySwap, 0},
        {kFxSwapHit, 70, "First hit after changing weapon or style: 70% more.", kWaySwap, kWaySwap}, {kFxLowHealth, 30, "Under half health: 30% more damage.", kWayRisk, kWayRisk},
        {kFxRepeatKi, 25, "Another attack than the last: 25% less Ki.", kWaySwap, kWaySwap},
    };
    return k[i >= 0 && i < kTraits ? i : 0];
}

// ---- the trainings of "My build" (kFlMine, kItTrait). Def::amount = the rule of a weapon trait that they are; 0 = Arts Training, which goes the way of an improved
// Martial Art, one step earlier, for every art he has ----
inline const Trait* TraitOfFx(int fx) { for (int i = 0; i < kTraits; ++i) if (TraitAt(i).fx == fx) return &TraitAt(i); return nullptr; }
inline int TrainMost(const Def& d) { return d.amount == kFxRepeatKi ? 4 : d.amount == kFxKillKi ? 4 : d.amount == kFxKillHeal ? 5 : kRankTop; }  // more than all of the Ki, or a full heal for each kill, says nothing more
inline int TrainValue(int fx, int rank) { const Trait* t = TraitOfFx(fx); return t && rank > 0 ? t->value + t->value * (rank < 200 ? rank - 1 : 199) / 2 : 0; }  // each step half of the first one more
inline void TrainText(const Def& d, int rank, char* out, int cap) {  // what the step TO this rank brings
    if (!d.amount) { if (rank < 2) SetText(out, cap, d.text); else SetText(out, cap, rank == 2 ? "A kill with a Martial Art gives back one ninjutsu or talisman use." : "Your Martial Arts deal 15% more damage."); return; }
    if (rank < 2) { SetText(out, cap, d.text); return; }
    static const char* const what[kFxCount - kFxKillKi] = {"of your Ki for a kill", "of your health for a kill", "more damage per extra enemy", "more on the first hit", "more after changing weapon or style", "more under half health", "less Ki for another attack"};
    char t[100]; snprintf(t, sizeof t, "Now %d%% %s.", TrainValue(d.amount, rank), what[d.amount - kFxKillKi]);
    SetText(out, cap, t);
}

}  // namespace rl

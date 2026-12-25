// rl_ambush_calc.h - Roguelike: the 48 wave fights. A few enemies, and more of them while you are still busy with the first ones.
// The fights and their numbers are Hennadiy1's work (mod/enemyai/ai/wave_show.h, public PR 359); here without his code around them. Nothing of the game in here, only whole numbers.
// Changed: at most kAliveMax alive at once (his: 7), and "Named Hunter" brings a strong warrior, not a field boss.
// Names, health and "dlc" are the game's table. role and threat are our own judgement by health and by his role classes. A few have stood in our running game (kSeenLive), the others not yet (kFromTable).
#pragma once
#include "rl_hard_calc.h"
namespace rl {

struct AmbushKind { Foe foe; bool dlc; };  // dlc: his mark for kinds of the expansion; ten of them are not in the 2.02 table at all. If enemy_preload gives back fewer than asked for, leave the fight out
constexpr int kAmbushKinds = 79, kAmbushes = 48, kAmbushParts = 6, kAmbushGroups = 5, kAmbushTrigs = kAmbushGroups - 1, kAmbushMen = 16;
inline const AmbushKind& AmbushKindAt(int i) {
    static const AmbushKind k[kAmbushKinds] = {
        {{999088, "Yoki", kHeavy, 4, 3400, kSeenLive}, false}, {{3842, "Gaki", kRusher, 1, 1000, kFromTable}, false}, {{986563, "Gaki", kHeavy, 3, 2600, kFromTable}, false},
        {{243822, "One-eyed Oni", kHeavy, 4, 3620, kFromTable}, false}, {{198204, "Snowclops", kHeavy, 4, 3620, kFromTable}, false},
        {{561851, "Skeleton Warrior", kRusher, 1, 700, kFromTable}, false}, {{972465, "Skeleton Warrior", kFighter, 2, 1300, kFromTable}, false},
        {{445093, "Magatsu Warrior", kHeavy, 4, 3400, kFromTable}, false}, {{149808, "Abura-sumashi", kRanged, 3, 3000, kFromTable}, true},
        {{143228, "Oni-bi", kRanged, 1, 360, kFromTable}, false}, {{629808, "Thorned Gaki", kRusher, 1, 1000, kSeenLive}, false}, {{429222, "Ubume", kRanged, 4, 3400, kFromTable}, false},
        {{977294, "Konaki-Jiji", kFighter, 3, 2600, kFromTable}, false}, {{553568, "Kappa", kFighter, 2, 1800, kSeenLive}, false},
        {{163259, "Red Kappa", kRusher, 2, 1400, kFromTable}, false}, {{272983, "Garappa", kHeavy, 4, 4000, kFromTable}, true}, {{528612, "Spider", kRanged, 3, 2500, kFromTable}, false},
        {{17288, "Spider", kRanged, 1, 195, kFromTable}, false}, {{278238, "Rebel Member", kFighter, 2, 1450, kFromTable}, true},
        {{766841, "Black Knight", kFighter, 2, 1900, kFromTable}, true}, {{955921, "Alchemist", kRanged, 2, 1900, kFromTable}, true},
        {{321979, "Takeda Soldier", kFighter, 2, 1060, kFromTable}, false}, {{560912, "Yasha", kHeavy, 4, 3600, kFromTable}, false},
        {{663148, "Flying Bolt", kRusher, 3, 2400, kFromTable}, false}, {{884683, "Outlaw", kFighter, 2, 1060, kSeenLive}, false}, {{931704, "Ninja", kRanged, 2, 1320, kFromTable}, false},
        {{626769, "Onmyo Mage", kRanged, 2, 960, kFromTable}, false}, {{109203, "Enki", kHeavy, 4, 3600, kFromTable}, false}, {{226987, "Ninja", kRanged, 2, 1320, kFromTable}, false},
        {{168877, "Ninja", kRanged, 2, 1320, kFromTable}, false}, {{240622, "Alchemist Soldier", kRanged, 2, 1900, kFromTable}, true},
        {{512025, "Doronyudo", kHeavy, 5, 5000, kFromTable}, true}, {{322604, "Rebel Member", kHeavy, 4, 3400, kFromTable}, true},
        {{26204, "Karakasa Umbrella", kRanged, 1, 750, kFromTable}, false}, {{353832, "One-eyed Imp", kRusher, 1, 1000, kFromTable}, false},
        {{340807, "Shunobon", kRanged, 2, 1700, kFromTable}, false}, {{460253, "Wheelmonk", kRusher, 2, 1800, kFromTable}, false}, {{912932, "Yamabiko", kRanged, 2, 1500, kFromTable}, false},
        {{257993, "Yagyo Soldier", kHeavy, 4, 3600, kFromTable}, false}, {{521334, "Tsurara-onna", kRanged, 4, 3840, kFromTable}, false},
        {{281442, "Akaname", kRanged, 3, 2600, kFromTable}, false}, {{97403, "Tesso", kHeavy, 4, 3600, kFromTable}, true}, {{270192, "Crucible Wasp", kRanged, 1, 250, kFromTable}, false},
        {{970966, "Karasu Tengu", kHeavy, 4, 3600, kFromTable}, false}, {{27859, "Ippon-Datara", kHeavy, 4, 3200, kFromTable}, false},
        {{112396, "Lesser Umi-bozu", kRusher, 1, 500, kFromTable}, false}, {{875240, "Nure-onna", kHeavy, 3, 2600, kFromTable}, false},
        {{433499, "Itsumade", kHeavy, 5, 6000, kFromTable}, false}, {{317568, "Ninja", kRanged, 2, 1320, kFromTable}, false},
        {{874309, "Takeda Soldier", kFighter, 2, 1450, kFromTable}, false}, {{743166, "Black Knight", kFighter, 2, 1900, kFromTable}, true},
        {{572983, "Nozuchi", kHeavy, 4, 3800, kFromTable}, false}, {{98643, "Yamatai Soldier", kFighter, 1, 500, kFromTable}, false},
        {{309651, "Kamakura Warrior", kFighter, 2, 1060, kFromTable}, false}, {{97634, "Shinsengumi Member", kFighter, 2, 1450, kFromTable}, false},
        {{530144, "Ninja Yoki", kRusher, 3, 2245, kFromTable}, false}, {{410613, "Yamainu", kHeavy, 3, 3000, kFromTable}, false}, {{115893, "Waira", kHeavy, 4, 3500, kFromTable}, false},
        {{863061, "Yamanba", kFighter, 2, 1800, kFromTable}, false}, {{697167, "Sunakake-baba", kRanged, 4, 3200, kFromTable}, false},
        {{315139, "Bakegani", kHeavy, 3, 2500, kFromTable}, false}, {{536709, "Kyokotsu", kRusher, 3, 2600, kFromTable}, false}, {{929389, "Dweller", kFighter, 2, 1225, kFromTable}, false},
        {{365788, "Mikoshi Nyudo", kRanged, 5, 6500, kFromTable}, false}, {{766716, "Takurobi", kRanged, 3, 2400, kFromTable}, true}, {{47997, "Rogue", kFighter, 2, 1450, kFromTable}, false},
        {{56972, "Rogue", kFighter, 2, 1450, kFromTable}, false}, {{268425, "Rogue", kFighter, 2, 1900, kFromTable}, false}, {{192469, "Onmyo Mage", kRanged, 2, 1320, kFromTable}, false},
        {{808646, "Fuku Kappa", kRusher, 2, 1800, kFromTable}, true}, {{60140, "Onmyo Mage", kRanged, 2, 960, kFromTable}, false},
        {{714984, "Aberrant Soldier", kFighter, 2, 1700, kSeenLive}, true}, {{829851, "Alchemist", kRanged, 2, 1900, kSeenLive}, true},
        {{125223, "Shogunate Soldier", kFighter, 2, 1060, kFromTable}, false}, {{271157, "Shogunate Soldier", kFighter, 2, 1450, kFromTable}, false},
        {{193768, "Shogunate Soldier", kFighter, 2, 1900, kFromTable}, false}, {{375229, "Shinsengumi Member", kFighter, 2, 1450, kFromTable}, false},
        {{42179, "Shinsengumi Member", kFighter, 2, 1900, kFromTable}, false}, {{871444, "Outlaw", kFighter, 2, 1060, kFromTable}, false},
    };
    return k[i >= 0 && i < kAmbushKinds ? i : 0];
}
inline const Foe& FoeAt(int i) { return i >= kFoes && i < kFoes + kAmbushKinds ? AmbushKindAt(i - kFoes).foe : FirstFoeAt(i); }  // the eight, then these
inline int AmbushKindOf(uint32_t chr) { for (int i = 0; i < kAmbushKinds; ++i) if (AmbushKindAt(i).foe.chr == chr) return i; return -1; }

// When the next group comes. kTrigHalf: at most half of the last group is left; kTrigAllDead; kTrigFirstHurt: the first enemy of the fight has `value` % health or is dead; kTrigTime: only by the clock.
enum Trig : int { kTrigNone = 0, kTrigHalf, kTrigAllDead, kTrigFirstHurt, kTrigTime };
struct AmbushTrig { int trig, value, seconds; };  // seconds: it comes that long after the last group at the latest, 0 = never by time
// n of one kind: dist in cm from the player (0 = where the dead ones fell), angle in degrees from the middle of the fight (180 = behind you), step between two of them.
// 5 to 20 m is farther than our own groups stand: they need N3_EF_KNOWS, or they only idle.
struct AmbushPart { int group, n; uint32_t chr; int dist, angle, step; };
struct Ambush { const char *name, *text; AmbushTrig trig[kAmbushTrigs]; int rage; AmbushPart part[kAmbushParts]; };  // trig[i]: for group i + 1. rage: attack rate of the later groups in %, 0 = normal
inline const Ambush& AmbushAt(int i) {
    static const Ambush k[kAmbushes] = {
        {"The Grudge", "a Yoki; dead, his twin rises where he fell and attacks faster", {{kTrigAllDead, 0, 0}}, 200, {{0, 1, 999088, 700, 0, 0}, {1, 1, 999088, 0, 0, 0}}},
        {"Dinner Bell", "4 weak Gaki; half dead, the grown one comes", {{kTrigHalf, 0, 15}}, 0, {{0, 4, 3842, 600, 0, 50}, {1, 1, 986563, 700, 0, 0}}},
        {"Two Kings", "a One-eyed Oni; at 35 % HP a Snowclops joins", {{kTrigFirstHurt, 35, 20}}, 0, {{0, 1, 243822, 800, 0, 0}, {1, 1, 198204, 800, 0, 0}}},
        {"Funeral March", "3 Skeleton Warriors, 3 more, then the Magatsu Warrior", {{kTrigHalf, 0, 15}, {kTrigHalf, 0, 25}}, 0, {{0, 3, 561851, 700, 0, 40}, {1, 3, 972465, 700, 0, 60}, {2, 1, 445093, 800, 0, 0}}},
        {"Oil and Fire", "Abura-sumashi; at 70 % HP Oni-bi rise", {{kTrigFirstHurt, 70, 12}}, 0, {{0, 1, 149808, 800, 0, 0}, {1, 3, 143228, 600, 60, 120}}},
        {"Lullaby", "an Ubume behind 2 Gaki; two of them dead, 2 Konaki-Jiji come", {{kTrigHalf, 0, 15}}, 0, {{0, 2, 629808, 600, 0, 60}, {0, 1, 429222, 1400, 0, 0}, {1, 2, 977294, 600, 0, 110}}},
        {"River Kings", "3 Kappa, then 2 Red Kappa who paralyse, then a Garappa", {{kTrigHalf, 0, 12}, {kTrigHalf, 0, 20}}, 0, {{0, 3, 553568, 700, 0, 45}, {1, 2, 163259, 700, 0, 90}, {2, 1, 272983, 800, 0, 0}}},
        {"Nest", "a big Spider; at half HP small ones come from both sides", {{kTrigFirstHurt, 50, 12}}, 0, {{0, 1, 528612, 800, 0, 0}, {1, 2, 17288, 600, 80, 35}, {1, 2, 17288, 600, -80, 35}}},
        {"The Professionals", "3 soldiers; two dead, an alchemist and his Black Knight run in", {{kTrigHalf, 0, 15}}, 0, {{0, 3, 278238, 1800, 180, 40}, {1, 1, 766841, 1800, 160, 0}, {1, 1, 955921, 2000, 180, 0}}},
        {"Hell Opens", "4 soldiers; half dead, a Yasha steps out of a yokai pool", {{kTrigHalf, 0, 18}}, 0, {{0, 4, 321979, 1800, 180, 30}, {1, 1, 560912, 700, 0, 0}}},
        {"Storm Front", "3 Red Kappa who paralyse; two dead, 2 Flying Bolt strike", {{kTrigHalf, 0, 10}}, 0, {{0, 3, 163259, 700, 0, 45}, {1, 2, 663148, 800, 0, 100}}},
        {"The Dead Rise", "3 outlaws; all dead, Skeleton Warriors rise where they fell", {{kTrigAllDead, 0, 0}}, 0, {{0, 3, 884683, 1800, 180, 40}, {1, 3, 972465, 0, 0, 0}}},
        {"Hold Him Down", "2 Red Kappa who paralyse; one dead, 2 ninjas run in from behind", {{kTrigHalf, 0, 10}}, 0, {{0, 2, 163259, 700, 0, 60}, {1, 2, 931704, 1800, 180, 50}}},
        {"The Summoner", "an Onmyo mage and 2 guards; the mage at 60 % HP: an Enki rises", {{kTrigFirstHurt, 60, 15}}, 0, {{0, 1, 626769, 2000, 180, 0}, {0, 2, 278238, 1800, 180, 70}, {1, 1, 109203, 700, 0, 0}}},
        {"Bounty Hunters", "3 Thorned Gaki; two dead, 3 ninjas run in", {{kTrigHalf, 0, 12}}, 0, {{0, 3, 629808, 700, 0, 45}, {1, 2, 226987, 1800, 180, 60}, {1, 1, 168877, 1900, 180, 0}}},
        {"Mud and Powder", "2 alchemist soldiers; one dead, a Doronyudo rises", {{kTrigHalf, 0, 15}}, 0, {{0, 2, 240622, 1900, 180, 60}, {1, 1, 512025, 800, 0, 0}}},
        {"The Duel", "one strong warrior; at 40 % HP 2 ninjas join him", {{kTrigFirstHurt, 40, 25}}, 0, {{0, 1, 322604, 1800, 180, 0}, {1, 2, 931704, 1800, 180, 60}}},
        {"Night Parade", "umbrella, imp, Shunobon; Wheelmonk and Yamabiko; the Yagyo Soldier", {{kTrigHalf, 0, 15}, {kTrigHalf, 0, 20}}, 0, {{0, 1, 26204, 700, -45, 0}, {0, 1, 353832, 700, 0, 0}, {0, 1, 340807, 700, 45, 0}, {1, 1, 460253, 700, -30, 0}, {1, 1, 912932, 800, 40, 0}, {2, 1, 257993, 800, 0, 0}}},
        {"Frozen Court", "a Tsurara-onna and 2 imps; two dead, a Snowclops rises", {{kTrigHalf, 0, 18}}, 0, {{0, 2, 353832, 600, 0, 70}, {0, 1, 521334, 1300, 0, 0}, {1, 1, 198204, 800, 0, 0}}},
        {"Plague Cart", "2 Akaname; one dead, a Tesso; then a swarm of wasps", {{kTrigHalf, 0, 12}, {kTrigHalf, 0, 20}}, 0, {{0, 2, 281442, 700, 0, 60}, {1, 1, 97403, 800, 0, 0}, {2, 4, 270192, 700, 0, 60}}},
        {"Crow and Kappa", "2 Red Kappa who paralyse; a Karasu Tengu dives in", {{kTrigHalf, 0, 12}}, 0, {{0, 2, 163259, 750, 0, 0}, {1, 1, 970966, 900, 0, 0}}},
        {"Hammer and Nails", "3 One-eyed Imps; an Ippon-Datara lands among them", {{kTrigHalf, 0, 12}}, 0, {{0, 3, 353832, 700, 0, 0}, {1, 1, 27859, 700, 0, 0}}},
        {"Drowned Road", "4 Lesser Umi-bozu; a Nure-onna rises behind them", {{kTrigHalf, 0, 15}}, 0, {{0, 4, 112396, 750, 0, 0}, {1, 1, 875240, 900, 0, 0}}},
        {"Thunderhead", "2 Flying Bolts; an Itsumade comes down", {{kTrigHalf, 0, 15}}, 0, {{0, 2, 663148, 900, 0, 0}, {1, 1, 433499, 900, 0, 0}}},
        {"Execution Squad", "3 ninjas; a strong warrior comes to finish it", {{kTrigHalf, 0, 15}}, 0, {{0, 1, 226987, 1300, 0, 0}, {0, 1, 931704, 1300, 0, 0}, {0, 1, 317568, 1300, 0, 0}, {1, 1, 322604, 1800, 180, 0}}},
        {"Cursed Patrol", "3 soldiers; 2 Wheelmonks crash into the fight", {{kTrigHalf, 0, 12}}, 0, {{0, 3, 874309, 1300, 0, 0}, {1, 2, 460253, 800, 0, 120}}},
        {"Iron Wall", "a Black Knight and a mage behind him; the second knight", {{kTrigHalf, 0, 18}}, 0, {{0, 1, 743166, 1200, 0, 0}, {0, 1, 626769, 1400, 0, 0}, {1, 1, 766841, 1800, 180, 0}}},
        {"Hunger", "3 weak Gaki; 3 Thorned Gaki; then a Nozuchi", {{kTrigHalf, 0, 10}, {kTrigHalf, 0, 25}}, 0, {{0, 3, 3842, 700, 0, 0}, {1, 3, 629808, 700, 0, 70}, {2, 1, 572983, 800, 0, 0}}},
        {"Black Ice", "a Snowclops; at 60 % HP a Tsurara-onna and an imp", {{kTrigFirstHurt, 60, 20}}, 0, {{0, 1, 198204, 850, 0, 0}, {1, 1, 521334, 1300, 0, 0}, {1, 1, 353832, 700, 90, 0}}},
        {"Three Demons", "a Yasha; at 60 % HP a Yoki; then a One-eyed Oni", {{kTrigFirstHurt, 60, 25}, {kTrigHalf, 0, 40}}, 0, {{0, 1, 560912, 800, 0, 0}, {1, 1, 999088, 800, 0, 0}, {2, 1, 243822, 900, 0, 0}}},
        {"Time Rift", "3 Yamatai Soldiers; 3 Kamakura Warriors; 3 Shinsengumi", {{kTrigHalf, 0, 12}, {kTrigHalf, 0, 18}}, 0, {{0, 3, 98643, 1200, 0, 0}, {1, 3, 309651, 1800, 180, 45}, {2, 3, 97634, 1800, 180, 45}}},
        {"Turncoats", "3 ninjas; all dead, Ninja Yoki rise where they fell", {{kTrigAllDead, 0, 0}}, 0, {{0, 1, 226987, 1300, 0, 0}, {0, 1, 931704, 1300, 0, 0}, {0, 1, 317568, 1300, 0, 0}, {1, 3, 530144, 0, 0, 0}}},
        {"Wild Hunt", "3 Yamainu; a Waira comes at your side", {{kTrigHalf, 0, 15}}, 0, {{0, 3, 410613, 900, 0, 0}, {1, 1, 115893, 800, 110, 0}}},
        {"Two Hags", "a Yamanba in your face; a Sunakake-baba joins from range", {{kTrigFirstHurt, 70, 12}}, 0, {{0, 1, 863061, 700, 0, 0}, {1, 1, 697167, 1300, 0, 0}}},
        {"Shell Wall", "2 Bakegani block the way; a Kyokotsu slips in", {{kTrigHalf, 0, 12}}, 0, {{0, 2, 315139, 900, 0, 0}, {1, 1, 536709, 700, 0, 0}}},
        {"The Tall One", "3 Dwellers; a Mikoshi Nyudo", {{kTrigHalf, 0, 18}}, 0, {{0, 3, 929389, 900, 0, 0}, {1, 1, 365788, 900, 0, 0}}},
        {"Named Hunter", "2 ninja scouts; a strong warrior comes for you", {{kTrigHalf, 0, 15}}, 0, {{0, 1, 931704, 1300, 0, 0}, {0, 1, 226987, 1300, 0, 0}, {1, 1, 322604, 1800, 180, 0}}},
        {"Hold the Line", "5 small waves, one every 8 seconds", {{kTrigTime, 0, 8}, {kTrigTime, 0, 8}, {kTrigTime, 0, 8}, {kTrigTime, 0, 8}}, 0, {{0, 3, 3842, 800, 0, 0}, {1, 3, 884683, 1800, 180, 40}, {2, 3, 353832, 700, 0, 60}, {3, 3, 972465, 700, 0, 60}, {4, 2, 931704, 1800, 180, 60}}},
        {"Lantern Procession", "2 Takurobi; 3 Oni-bi flare up around you; then Abura-sumashi", {{kTrigHalf, 0, 12}, {kTrigHalf, 0, 20}}, 0, {{0, 2, 766716, 900, 0, 0}, {1, 3, 143228, 600, 60, 120}, {2, 1, 149808, 800, 0, 0}}},
        {"Hired Blades", "3 Rogues; two dead, their captain and an Onmyo mage run in", {{kTrigHalf, 0, 15}}, 0, {{0, 2, 47997, 1800, 0, 0}, {0, 1, 56972, 1800, 0, 0}, {1, 1, 268425, 1800, 160, 0}, {1, 1, 192469, 2000, 180, 0}}},
        {"Lucky Catch", "a Fuku Kappa and 2 Kappa; two dead, a Nure-onna rises", {{kTrigHalf, 0, 15}}, 0, {{0, 1, 808646, 700, 0, 0}, {0, 2, 553568, 800, 0, 0}, {1, 1, 875240, 900, 0, 0}}},
        {"Blood Rite", "2 Onmyo mages behind 2 Skeleton Warriors; two dead, a Yasha answers", {{kTrigHalf, 0, 18}}, 0, {{0, 2, 972465, 800, 0, 0}, {0, 2, 60140, 1400, 0, 0}, {1, 1, 560912, 800, 0, 0}}},
        {"Sky and Soil", "a Karasu Tengu; at 60 % HP a Waira breaks out", {{kTrigFirstHurt, 60, 18}}, 0, {{0, 1, 970966, 900, 0, 0}, {1, 1, 115893, 600, 110, 0}}},
        {"Runaway Wheels", "2 Wheelmonks; 2 more from the sides; then an Ippon-Datara", {{kTrigHalf, 0, 12}, {kTrigHalf, 0, 25}}, 0, {{0, 2, 460253, 1200, 0, 0}, {1, 2, 460253, 1000, 0, 160}, {2, 1, 27859, 700, 0, 0}}},
        {"The Laboratory", "2 Aberrant Soldiers; one dead, their alchemist brings the third", {{kTrigHalf, 0, 15}}, 0, {{0, 2, 714984, 900, 0, 0}, {1, 1, 714984, 800, 90, 0}, {1, 1, 829851, 2000, 180, 0}}},
        {"Shogun's Justice", "4 Shogunate Soldiers; half dead, their captain and a ninja", {{kTrigHalf, 0, 18}}, 0, {{0, 2, 125223, 1200, 0, 0}, {0, 2, 271157, 1200, 0, 0}, {1, 1, 193768, 1800, 180, 0}, {1, 1, 226987, 1800, 120, 0}}},
        {"Wolves of Mibu", "2 Shinsengumi; 2 more behind you; then their captain", {{kTrigHalf, 0, 10}, {kTrigHalf, 0, 15}}, 0, {{0, 2, 97634, 1200, 0, 0}, {1, 2, 375229, 1800, 180, 50}, {2, 1, 42179, 1800, 180, 0}}},
        {"The Pincer", "2 outlaws in front, 2 behind you, then one from each side", {{kTrigHalf, 0, 10}, {kTrigHalf, 0, 10}}, 0, {{0, 2, 884683, 1200, 0, 0}, {1, 2, 871444, 1800, 180, 40}, {2, 1, 47997, 1800, 90, 0}, {2, 1, 47997, 1800, -90, 0}}},
    };
    return k[i >= 0 && i < kAmbushes ? i : 0];
}

inline int AmbushGroups(const Ambush& a) { int n = 1; while (n < kAmbushGroups && a.trig[n - 1].trig) ++n; return n; }
inline int AmbushCount(const Ambush& a, int group) { int n = 0; for (const AmbushPart& p : a.part) if (p.n && (group < 0 || p.group == group)) n += p.n; return n; }  // group -1: the whole fight
inline int AmbushThreat(const Ambush& a) { int t = 0; for (const AmbushPart& p : a.part) if (p.n) t += p.n * AmbushKindAt(AmbushKindOf(p.chr)).foe.threat; return t; }  // same measure as Hard::budget
inline bool AmbushDlc(const Ambush& a) { for (const AmbushPart& p : a.part) if (p.n && AmbushKindAt(AmbushKindOf(p.chr)).dlc) return true; return false; }
inline int AmbushLoad(const Ambush& a, uint32_t (&chr)[kAmbushParts]) {  // every kind once, for enemy_preload
    int n = 0;
    for (const AmbushPart& p : a.part) { bool have = !p.n; for (int i = 0; i < n; ++i) have = have || chr[i] == p.chr; if (!have) chr[n++] = p.chr; }
    return n;
}
struct AmbushSpot { uint32_t chr; int dist, angle; };  // dist 0: at the nth dead one of the group before
inline int AmbushSpots(const Ambush& a, int group, AmbushSpot (&s)[kAliveMax]) {
    int n = 0;
    for (const AmbushPart& p : a.part) if (p.group == group)
        for (int i = 0; i < p.n && n < kAliveMax; ++i) s[n++] = {p.chr, p.dist, p.angle + p.step * (2 * i - (p.n - 1)) / 2};
    return n;
}
// Does group `next` (1 ..) come now? called / alive: of all groups so far; firstHp: health of the first enemy in %, 0 = dead; ms: since the last group stood there.
inline bool AmbushDue(const Ambush& a, int next, int called, int alive, int firstHp, int64_t ms) {
    if (next < 1 || next >= AmbushGroups(a) || called <= 0 || alive + AmbushCount(a, next) > kAliveMax) return false;  // no room: it waits for you
    const AmbushTrig& t = a.trig[next - 1];
    if (alive <= 0) return true;  // nobody left to wait for
    if (t.seconds && ms >= t.seconds * 1000ll) return true;
    return t.trig == kTrigHalf ? called > alive && alive * 2 <= AmbushCount(a, next - 1) : t.trig == kTrigFirstHurt && firstHp <= t.value;
}

}  // namespace rl

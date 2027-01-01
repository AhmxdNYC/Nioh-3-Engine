// wave_show.h - the 70 wave fights of the ambushes (ambush.h decides where one starts; user 2026-12-23: "We'll use them all", 20:12: ten more, and overlapping waves; 20:55: eight more; 2026-12-24 21:32: "maybe 10 more": 39-48; 2026-12-26 22:16: "overwhelming amount of kappa .. more human oriented and human + yokai mix": 55-70, and how often which sort comes, see WsSort). Developer test
// (Nioh3EnemyAI_dev.ini [Spawns] TestEntrance = 1): TEST 1 .. TEST 70 typed into "Enter A Code" (F10, Enemy AI) starts one in front of you, TEST 0 stops it.
// Up to five waves, never more than WS_LIVE alive at once. The next one comes when half of the last wave would be left, when all are dead, or when the first enemy is hurt enough - and most of them come anyway after some seconds, so a
// fight you drag out gets worse ("consider the flying bolt appearing after a short timer to pressure the player if he hasn't dealt with the kappa yet").
// FIRST wave: in front of the camera, 7-14 m away, everybody at once, no drum and no flash any more (elite.h ElFront; cue.h, off since 2026-12-24). LATER waves: yokai rise close to you with the game's own wave
// entrance (late_tick.h), humans run in from behind ("the second waves always spawn the way I want").
// It ends when you rest, load, or stay 60 m away from everybody for 8 s. Table and trigger rules: tests/ai/wave_show_test.c.
#pragma once
#define WS_N 70
#define WS_LIVE 7        // a wave waits until so many would be alive with it
#define WS_BOSS 1u       // instead of a character: one of the human field bosses (elite.h ElPick), counted by the rule "3 of ours within 100 m"
#define WS_P 6
enum { WS_HALF = 1, WS_ALL = 2, WS_HURT = 3, WS_TIME = 4 };   // WS_HURT: the first enemy has val % of his HP left, or is dead. WS_TIME: only by sec
typedef struct { uint8_t wave, n; uint32_t chr; float dist, ang, step; } WsPart;   // so many of one kind, that far from you (0 = where the dead ones fell), angle from the fight (degrees) and between them. First wave: only dist counts, for yokai
typedef struct { const char *name, *what; struct { uint8_t trig, val, sec; } tr[4]; uint8_t rage; WsPart p[WS_P]; } WsShow;   // sec: comes after so many seconds at the latest, 0 = never by time. rage: % of the attack rate of the later waves, 0 = normal
#define WS_MEN 16
static const WsShow kWs[WS_N] = {
    {"The Grudge", "a Yoki; dead, his twin rises where he fell and attacks faster", {{WS_ALL, 0, 0}}, 200, {{0, 1, 999088, 700}, {1, 1, 999088, 0}}},
    {"Dinner Bell", "4 weak Gaki; half dead, the grown one comes", {{WS_HALF, 0, 15}}, 0, {{0, 4, 3842, 600, 0, 50}, {1, 1, 986563, 700}}},
    {"Two Kings", "a One-eyed Oni; at 35 % HP a Snowclops joins", {{WS_HURT, 35, 20}}, 0, {{0, 1, 243822, 800}, {1, 1, 198204, 800}}},
    {"Funeral March", "3 Skeleton Warriors, 3 more, then the Magatsu Warrior", {{WS_HALF, 0, 15}, {WS_HALF, 0, 25}}, 0, {{0, 3, 561851, 700, 0, 40}, {1, 3, 972465, 700, 0, 60}, {2, 1, 445093, 800}}},
    {"Oil and Fire", "Abura-sumashi; at 70 % HP Oni-bi rise around you", {{WS_HURT, 70, 12}}, 0, {{0, 1, 149808, 800}, {1, 3, 143228, 600, 60, 120}}},
    {"Lullaby", "an Ubume behind 2 Gaki; two of them dead, 2 Konaki-Jiji come", {{WS_HALF, 0, 15}}, 0, {{0, 2, 629808, 600, 0, 60}, {0, 1, 429222, 1400}, {1, 2, 977294, 600, 0, 110}}},
    {"River Kings", "3 Kappa, then 2 Red Kappa who paralyse, then a Garappa", {{WS_HALF, 0, 12}, {WS_HALF, 0, 20}}, 0, {{0, 3, 553568, 700, 0, 45}, {1, 2, 163259, 700, 0, 90}, {2, 1, 272983, 800}}},
    {"Nest", "a big Spider; at half HP small ones come from both sides", {{WS_HURT, 50, 12}}, 0, {{0, 1, 528612, 800}, {1, 2, 17288, 600, 80, 35}, {1, 2, 17288, 600, -80, 35}}},
    {"The Professionals", "3 soldiers; two dead, an alchemist and his Black Knight run in", {{WS_HALF, 0, 15}}, 0, {{0, 3, 278238, 1800, 180, 40}, {1, 1, 766841, 1800, 160}, {1, 1, 955921, 2000, 180}}},
    {"Hell Opens", "4 soldiers; half dead, a Yasha steps out of a yokai pool", {{WS_HALF, 0, 18}}, 0, {{0, 4, 321979, 1800, 180, 30}, {1, 1, 560912, 700}}},
    {"Storm Front", "3 Red Kappa who paralyse; two dead, 2 Flying Bolt strike", {{WS_HALF, 0, 10}}, 0, {{0, 3, 163259, 700, 0, 45}, {1, 2, 663148, 800, 0, 100}}},
    {"The Dead Rise", "3 outlaws; all dead, Skeleton Warriors rise where they fell", {{WS_ALL, 0, 0}}, 0, {{0, 3, 884683, 1800, 180, 40}, {1, 3, 972465, 0}}},
    {"Hold Him Down", "2 Red Kappa who paralyse; one dead, 2 ninjas run in from behind", {{WS_HALF, 0, 10}}, 0, {{0, 2, 163259, 700, 0, 60}, {1, 2, 931704, 1800, 180, 50}}},
    {"The Summoner", "an Onmyo mage and 2 guards; the mage at 60 % HP: an Enki rises", {{WS_HURT, 60, 15}}, 0, {{0, 1, 626769, 2000, 180}, {0, 2, 278238, 1800, 180, 70}, {1, 1, 109203, 700}}},
    {"Bounty Hunters", "3 Thorned Gaki; two dead, 3 ninjas run in", {{WS_HALF, 0, 12}}, 0, {{0, 3, 629808, 700, 0, 45}, {1, 2, 226987, 1800, 180, 60}, {1, 1, 168877, 1900, 180}}},
    {"Mud and Powder", "2 alchemist soldiers; one dead, a Doronyudo rises", {{WS_HALF, 0, 15}}, 0, {{0, 2, 240622, 1900, 180, 60}, {1, 1, 512025, 800}}},
    {"The Duel", "one strong warrior; at 40 % HP 2 ninjas join him", {{WS_HURT, 40, 25}}, 0, {{0, 1, 322604, 1800, 180}, {1, 2, 931704, 1800, 180, 60}}},
    {"Night Parade", "umbrella, imp, Shunobon; Wheelmonk and Yamabiko; the Yagyo Soldier", {{WS_HALF, 0, 15}, {WS_HALF, 0, 20}}, 0, {{0, 1, 26204, 700, -45}, {0, 1, 353832, 700}, {0, 1, 340807, 700, 45}, {1, 1, 460253, 700, -30}, {1, 1, 912932, 800, 40}, {2, 1, 257993, 800}}},
    {"Frozen Court", "a Tsurara-onna and 2 imps; two dead, a Snowclops rises", {{WS_HALF, 0, 18}}, 0, {{0, 2, 353832, 600, 0, 70}, {0, 1, 521334, 1300}, {1, 1, 198204, 800}}},
    {"Plague Cart", "2 Akaname; one dead, a Tesso; then a swarm of wasps", {{WS_HALF, 0, 12}, {WS_HALF, 0, 20}}, 0, {{0, 2, 281442, 700, 0, 60}, {1, 1, 97403, 800}, {2, 4, 270192, 700, 0, 60}}},
    {"Crow and Kappa", "2 Red Kappa who paralyse; a Karasu Tengu dives in", {{WS_HALF, 0, 12}}, 0, {{0, 2, 163259, 750}, {1, 1, 970966, 900}}},
    {"Hammer and Nails", "3 One-eyed Imps; an Ippon-Datara lands among them", {{WS_HALF, 0, 12}}, 0, {{0, 3, 353832, 700}, {1, 1, 27859, 700}}},
    {"Drowned Road", "4 Lesser Umi-bozu; a Nure-onna rises behind them", {{WS_HALF, 0, 15}}, 0, {{0, 4, 112396, 750}, {1, 1, 875240, 900}}},
    {"Thunderhead", "2 Flying Bolts; an Itsumade comes down", {{WS_HALF, 0, 15}}, 0, {{0, 2, 663148, 900}, {1, 1, 433499, 900}}},
    {"Execution Squad", "3 ninjas; a strong warrior comes to finish it", {{WS_HALF, 0, 15}}, 0, {{0, 1, 226987, 1300}, {0, 1, 931704, 1300}, {0, 1, 317568, 1300}, {1, 1, 322604, 1800, 180}}},
    {"Cursed Patrol", "3 soldiers; 2 Wheelmonks crash into the fight", {{WS_HALF, 0, 12}}, 0, {{0, 3, 874309, 1300}, {1, 2, 460253, 800, 0, 120}}},
    {"Iron Wall", "a Black Knight and a mage behind him; the second knight", {{WS_HALF, 0, 18}}, 0, {{0, 1, 743166, 1200}, {0, 1, 626769, 1400}, {1, 1, 766841, 1800, 180}}},
    {"Hunger", "3 weak Gaki; 3 Thorned Gaki; then a Nozuchi", {{WS_HALF, 0, 10}, {WS_HALF, 0, 25}}, 0, {{0, 3, 3842, 700}, {1, 3, 629808, 700, 0, 70}, {2, 1, 572983, 800}}},
    {"Black Ice", "a Snowclops; at 60 % HP a Tsurara-onna and an imp", {{WS_HURT, 60, 20}}, 0, {{0, 1, 198204, 850}, {1, 1, 521334, 1300}, {1, 1, 353832, 700, 90}}},
    {"Three Demons", "a Yasha; at 60 % HP a Yoki; both dead, a One-eyed Oni", {{WS_HURT, 60, 25}, {WS_HALF, 0, 40}}, 0, {{0, 1, 560912, 800}, {1, 1, 999088, 800}, {2, 1, 243822, 900}}},
    {"Time Rift", "3 Yamatai Soldiers; 3 Kamakura Warriors; 3 Shinsengumi", {{WS_HALF, 0, 12}, {WS_HALF, 0, 18}}, 0, {{0, 3, 98643, 1200}, {1, 3, 309651, 1800, 180, 45}, {2, 3, 97634, 1800, 180, 45}}},
    {"Turncoats", "3 ninjas; all dead, Ninja Yoki rise where they fell", {{WS_ALL, 0, 0}}, 0, {{0, 1, 226987, 1300}, {0, 1, 931704, 1300}, {0, 1, 317568, 1300}, {1, 3, 530144, 0}}},
    {"Wild Hunt", "3 Yamainu; a Waira comes at your side", {{WS_HALF, 0, 15}}, 0, {{0, 3, 410613, 900}, {1, 1, 115893, 800, 110}}},
    {"Two Hags", "a Yamanba in your face; a Sunakake-baba joins from range", {{WS_HURT, 70, 12}}, 0, {{0, 1, 863061, 700}, {1, 1, 697167, 1300}}},
    {"Shell Wall", "2 Bakegani block the way; a Kyokotsu slips in", {{WS_HALF, 0, 12}}, 0, {{0, 2, 315139, 900}, {1, 1, 536709, 700}}},
    {"The Tall One", "3 Dwellers; a Mikoshi Nyudo", {{WS_HALF, 0, 18}}, 0, {{0, 3, 929389, 900}, {1, 1, 365788, 900}}},
    {"Named Hunter", "2 ninja scouts; one of the human field bosses comes for you", {{WS_HALF, 0, 15}}, 0, {{0, 1, 931704, 1300}, {0, 1, 226987, 1300}, {1, 1, WS_BOSS, 1800, 180}}},
    {"Hold the Line", "5 small waves, one every 8 seconds", {{WS_TIME, 0, 8}, {WS_TIME, 0, 8}, {WS_TIME, 0, 8}, {WS_TIME, 0, 8}}, 0, {{0, 3, 3842, 800}, {1, 3, 884683, 1800, 180, 40}, {2, 3, 353832, 700, 0, 60}, {3, 3, 972465, 700, 0, 60}, {4, 2, 931704, 1800, 180, 60}}},
    {"Lantern Procession", "2 Takurobi; 3 Oni-bi flare up around you; then Abura-sumashi", {{WS_HALF, 0, 12}, {WS_HALF, 0, 20}}, 0, {{0, 2, 766716, 900}, {1, 3, 143228, 600, 60, 120}, {2, 1, 149808, 800}}},
    {"Hired Blades", "3 Rogues; two dead, their captain and an Onmyo mage run in", {{WS_HALF, 0, 15}}, 0, {{0, 2, 47997, 1800}, {0, 1, 56972, 1800}, {1, 1, 268425, 1800, 160}, {1, 1, 192469, 2000, 180}}},
    {"The Offering", "3 Takeda Soldiers; two dead, the Nure-onna they fed rises", {{WS_HALF, 0, 18}}, 0, {{0, 2, 874309, 1200}, {0, 1, 321979, 1200}, {1, 1, 875240, 900}}},
    {"Blood Rite", "2 Onmyo mages behind 2 Skeleton Warriors; two dead, a Yasha answers", {{WS_HALF, 0, 18}}, 0, {{0, 2, 972465, 800}, {0, 2, 60140, 1400}, {1, 1, 560912, 800}}},
    {"Sky and Soil", "a Karasu Tengu; at 60 % HP a Waira breaks out of the ground", {{WS_HURT, 60, 18}}, 0, {{0, 1, 970966, 900}, {1, 1, 115893, 600, 110}}},
    {"Runaway Wheels", "2 Wheelmonks; 2 more from the sides; then an Ippon-Datara", {{WS_HALF, 0, 12}, {WS_HALF, 0, 25}}, 0, {{0, 2, 460253, 1200}, {1, 2, 460253, 1000, 0, 160}, {2, 1, 27859, 700}}},
    {"The Laboratory", "2 Aberrant Soldiers; one dead, their alchemist brings the third", {{WS_HALF, 0, 15}}, 0, {{0, 2, 714984, 900}, {1, 1, 714984, 800, 90}, {1, 1, 829851, 2000, 180}}},
    {"Shogun's Justice", "4 Shogunate Soldiers; half dead, their captain and a ninja", {{WS_HALF, 0, 18}}, 0, {{0, 2, 125223, 1200}, {0, 2, 271157, 1200}, {1, 1, 193768, 1800, 180}, {1, 1, 226987, 1800, 120}}},
    {"Wolves of Mibu", "2 Shinsengumi; 2 more behind you; then their captain", {{WS_HALF, 0, 10}, {WS_HALF, 0, 15}}, 0, {{0, 2, 97634, 1200}, {1, 2, 375229, 1800, 180, 50}, {2, 1, 42179, 1800, 180}}},
    {"The Pincer", "2 outlaws in front, 2 behind you, then one from each side", {{WS_HALF, 0, 10}, {WS_HALF, 0, 10}}, 0, {{0, 2, 884683, 1200}, {1, 2, 871444, 1800, 180, 40}, {2, 1, 47997, 1800, 90}, {2, 1, 47997, 1800, -90}}},
    // 2026-12-26: more of the DLCs for the whole game
    {"Rats in the Walls", "3 Dwellers; two dead, a Tesso breaks through", {{WS_HALF, 0, 15}}, 0, {{0, 3, 929389, 850}, {1, 1, 97403, 800}}},
    {"Toad Court", "2 Gamatsuki; one dead, 2 ninjas run in from behind; then another toad", {{WS_HALF, 0, 12}, {WS_HALF, 0, 20}}, 0, {{0, 2, 859974, 800}, {1, 1, 931704, 1800, 160}, {1, 1, 646459, 1800, -160}, {2, 1, 859974, 900}}},
    {"Buried Field", "3 Skeleton Warriors; two dead, the field itself rises: a Doronyudo", {{WS_HALF, 0, 18}}, 0, {{0, 3, 972465, 750}, {1, 1, 279367, 900}}},
    {"Smoke Screen", "2 umbrellas in front of a Takurobi; two dead, 2 Shunobon out of the smoke", {{WS_HALF, 0, 15}}, 0, {{0, 2, 26204, 700}, {0, 1, 766716, 1300}, {1, 2, 340807, 700, 0, 120}}},
    {"Oath of the Rebels", "3 Rebel Ronin; two dead, a Black Knight and a ninja run in", {{WS_HALF, 0, 15}}, 0, {{0, 3, 562295, 1300}, {1, 1, 743166, 1800, 180}, {1, 1, 931704, 1800, 120}}},
    {"What They Made", "2 Thorned Gaki and an Aberrant Soldier; two dead, 2 more of him", {{WS_HALF, 0, 15}}, 0, {{0, 2, 629808, 700}, {0, 1, 714984, 900}, {1, 2, 714984, 800, 0, 120}}},
    // 2026-12-26 22:16: humans
    {"Takeda Charge", "3 Takeda Soldiers; 2 more from the sides; then their captain", {{WS_HALF, 0, 12}, {WS_HALF, 0, 18}}, 0, {{0, 2, 874309, 1200}, {0, 1, 970350, 1200}, {1, 1, 970802, 1800, 90}, {1, 1, 939630, 1800, -90}, {2, 1, 314729, 1800, 180}}},
    {"Contract Killers", "a Rogue captain and 2 ninjas; one dead, 2 more ninjas from behind", {{WS_HALF, 0, 15}}, 0, {{0, 1, 268425, 1200}, {0, 1, 226987, 1300}, {0, 1, 317568, 1300}, {1, 1, 646459, 1800, 150}, {1, 1, 952527, 1800, -150}}},
    {"Powder Keg", "2 Rebel Members in front of their alchemist; one dead, 2 Alchemist Soldiers", {{WS_HALF, 0, 18}}, 0, {{0, 2, 278238, 1200}, {0, 1, 955921, 1400}, {1, 2, 240622, 1800, 180, 60}}},
    {"Kamakura Honour", "a Kamakura captain alone; at 60 % HP 2 of his men, then 2 more", {{WS_HURT, 60, 18}, {WS_HALF, 0, 18}}, 0, {{0, 1, 457404, 1200}, {1, 2, 324626, 1800, 180, 60}, {2, 1, 870037, 1800, 90}, {2, 1, 277309, 1800, -90}}},
    {"Shadow Court", "2 ninjas in front of an Onmyo mage; two dead, a second mage and a Rebel Ronin", {{WS_HALF, 0, 18}}, 0, {{0, 1, 931704, 1200}, {0, 1, 952527, 1200}, {0, 1, 60140, 1400}, {1, 1, 192469, 2000, 180}, {1, 1, 562295, 1800, 150}}},
    {"Changing Sides", "3 Rebel Ronin; two dead, 3 Shogunate Soldiers run in", {{WS_HALF, 0, 15}}, 0, {{0, 2, 412903, 1200}, {0, 1, 123232, 1200}, {1, 2, 262925, 1800, 180, 50}, {1, 1, 912389, 1900, 180}}},
    {"Black Company", "2 Black Knights; one half dead, an alchemist and a ninja join", {{WS_HURT, 50, 20}}, 0, {{0, 1, 743166, 1200}, {0, 1, 766841, 1200}, {1, 1, 829851, 2000, 180}, {1, 1, 931704, 1800, 140}}},
    // humans and yokai together
    {"The Raising", "2 Rebel Members in front of an Onmyo mage; one dead, 3 Skeleton Warriors rise", {{WS_HALF, 0, 15}}, 0, {{0, 2, 682946, 1200}, {0, 1, 626769, 1400}, {1, 3, 972465, 700, 0, 60}}},
    {"The Hunter", "a Rogue captain and 2 Yamainu; one dead, 2 more Rogues", {{WS_HALF, 0, 18}}, 0, {{0, 1, 344876, 1200}, {0, 2, 410613, 900}, {1, 2, 279619, 1800, 180, 60}}},
    {"Smoke and Steel", "a Takurobi and 2 ninjas out of its smoke; two dead, 2 Shunobon", {{WS_HALF, 0, 15}}, 0, {{0, 1, 766716, 1300}, {0, 1, 226987, 1200}, {0, 1, 931704, 1200}, {1, 2, 340807, 700, 0, 120}}},
    {"Bad Company", "3 Outlaws; two dead, the One-eyed Oni they pay comes", {{WS_HALF, 0, 20}}, 0, {{0, 2, 871444, 1200}, {0, 1, 352443, 1200}, {1, 1, 243822, 900}}},
    {"Sword and Storm", "2 Rebel Ronin; 2 Flying Bolts strike in; then their captain", {{WS_HALF, 0, 12}, {WS_HALF, 0, 25}}, 0, {{0, 2, 412903, 1200}, {1, 2, 663148, 900, 0, 100}, {2, 1, 316202, 1800, 180}}},
    {"Masks Off", "3 Rebel Members; two dead, a Yoki steps out from among them", {{WS_HALF, 0, 20}}, 0, {{0, 2, 604933, 1200}, {0, 1, 39022, 1200}, {1, 1, 999088, 700}}},
    {"Frost Guard", "2 Kamakura Warriors in front of a Tsurara-onna; two dead, a Snowclops", {{WS_HALF, 0, 25}}, 0, {{0, 2, 324626, 1200}, {0, 1, 521334, 1300}, {1, 1, 198204, 900}}},
    {"Mountain Toll", "an Enki and 2 Rogues; two dead, a Karasu Tengu", {{WS_HALF, 0, 22}}, 0, {{0, 1, 109203, 800}, {0, 2, 881539, 1200}, {1, 1, 970966, 900}}},
    {"Grave Robbers", "3 Outlaws; two dead, 3 Dwellers claw their way out; then the Yagyo Soldier", {{WS_HALF, 0, 12}, {WS_HALF, 0, 22}}, 0, {{0, 2, 89951, 1200}, {0, 1, 775966, 1200}, {1, 3, 929389, 700, 0, 70}, {2, 1, 257993, 900}}}};
static int WsWaves(const WsShow* s) { int n = 1; while (n <= 4 && s->tr[n - 1].trig) ++n; return n; }
static int WsCount(const WsShow* s, int wave) { int n = 0; for (int i = 0; i < WS_P; ++i) if (s->p[i].n && (wave < 0 || s->p[i].wave == wave)) n += s->p[i].n; return n; }
// What sort of fight: humans alone, humans and yokai, yokai alone. The sort is chosen first (WS_PCT_*), then who belongs to the place (ambush.h): until 2026-12-26 it was the place alone, and 13 of 24 ambushes of an evening
// were yokai alone, 5 of them round Kappa ("this feels like too many")
enum { WS_S_MEN = 0, WS_S_MIX = 1, WS_S_YOKAI = 2, WS_PCT_MEN = 40, WS_PCT_MIX = 35 };   // of a hundred; the rest: yokai alone
static int WsSort(const WsShow* s) { int h = 0, y = 0; for (int i = 0; i < WS_P; ++i) if (s->p[i].n) { const int t = s->p[i].chr == WS_BOSS ? -1 : PlFind(s->p[i].chr); if (t < 0 || kPlType[t].human) ++h; else ++y; } return !y ? WS_S_MEN : h ? WS_S_MIX : WS_S_YOKAI; }
#define WS_KAPPA_GAP 10   // so many other fights between two of these: Kappa, Red Kappa, Fuku Kappa, Garappa are half of it or more
static int WsKappa(const WsShow* s) { int k = 0, n = 0; for (int i = 0; i < WS_P; ++i) if (s->p[i].n) { const int t = s->p[i].chr == WS_BOSS ? -1 : PlFind(s->p[i].chr); n += s->p[i].n; if (t >= 0 && (strstr(kPlName[kPlType[t].name], "Kappa") || strstr(kPlName[kPlType[t].name], "Garappa"))) k += s->p[i].n; } return k * 2 >= n; }
static int WsSortFor(uint32_t r) { r %= 100u; return r < WS_PCT_MEN ? WS_S_MEN : r < WS_PCT_MEN + WS_PCT_MIX ? WS_S_MIX : WS_S_YOKAI; }
static const uint8_t* WsSorts(void) { static uint8_t v[WS_N]; static int done; if (!done) { for (int i = 0; i < WS_N; ++i) v[i] = (uint8_t)(WsSort(&kWs[i]) | (WsKappa(&kWs[i]) ? 4 : 0)); done = 1; } return v; }   // the sort | 4 = round Kappa
// so many of them live at the same time at the most: a wave and what may be left of the one before it
static int WsMost(const WsShow* s) { int m = WsCount(s, 0), left = m; for (int w = 1; w < WsWaves(s); ++w) { const int t = s->tr[w - 1].trig, n = WsCount(s, w), stay = s->tr[w - 1].sec ? left : t == WS_HALF ? left / 2 : t == WS_ALL ? 0 : left; left = stay + n; if (left > m) m = left; } return m > WS_LIVE ? WS_LIVE : m; }
// sec / since: the next wave comes that long after the last one stood there, whatever is left of it
static int WsDue(int trig, int val, int all, int dead, int hp, int last, int sec, uint64_t since) { if (sec && all > 0 && since >= (uint64_t)sec * 1000u) return 1; return trig == WS_HALF ? dead > 0 && (all - dead) * 2 <= last : trig == WS_ALL ? all > 0 && dead >= all : trig == WS_HURT ? hp <= val : trig == WS_TIME ? all > 0 && dead >= all && !since : 0; }   // WS_TIME without a clock: nobody of the last wave ever stood
// the first wave: the k-th of n stands so many degrees off the middle of the picture, and that far away
static void WsFront(int k, int n, int human, float dist, float* ang, float* d) {
    const float step = n > 4 ? 72.0f / (float)(n - 1) : 20.0f; *ang = step * ((float)k - (float)(n - 1) * 0.5f); *d = human ? (dist > 1300.0f && dist < 1500.0f ? 1700.0f : 1500.0f)   /* a man simply stands there: 12 and 14.5 m until 2027-01-01 ("ninjas just appeared 3m in front of me": he ran at 9.8 m/s) */ : dist < 700.0f ? 700.0f : dist > 1400.0f ? 1400.0f : dist; }
// 1..WS_N = that show, 0 = stop, -1 = not for us
static int WsWhich(const char* s) { while (*s == ' ') ++s; if (_strnicmp(s, "TEST", 4)) return -1; s += 4; while (*s == ' ') ++s; if (*s < '0' || *s > '9') return -1; int v = 0; while (*s >= '0' && *s <= '9' && v < 100) v = v * 10 + (*s++ - '0'); while (*s == ' ') ++s; return *s || v > WS_N ? -1 : v; }
static int WsBlocked(const WsShow* s) { for (int i = 0; i < WS_P; ++i) if (s->p[i].n && (AddBlocked(s->p[i].chr) || DlcShut(s->p[i].chr))) return 1; return 0; }   // somebody of the blacklist is in it: the fight is left out
#ifndef RX_PURE_ONLY
static struct { int on, wave, nm, amb, no; ULONGLONG t, left, stood, look, held; int due, warned, cue; uint32_t boss; struct { uint32_t h, chr; uint64_t c; uint8_t st, wave, seen, fell, knows; float p[3]; ULONGLONG t, miss, came, woke; } m[WS_MEN]; } g_ws;   // on = show + 1; amb = a real ambush, no test; stood = since when the last wave stands; st 0 ordered, 1 alive, 2 dead or never came
static void AbEnded(void); static int AbStillHere(const float* pp); static int AbForbid(uint64_t me, const float* pp); static const char* AbWhy(int f);   // ambush.h: may one be here?
static int g_ws_rest, g_ws_want = -1;   // g_ws_want: the fight of the armed zone ahead (ambush.h), -1 = none
static int g_ws_rage; static uint64_t g_ws_rc[8]; static int g_am_state;   // ai_master.h
static int WsRage(uint64_t chr) { if (g_ws_rage) for (int i = 0; i < 8; ++i) if (g_ws_rc[i] == chr) return g_ws_rage; return 100; }
static int AiRagePct(uint64_t chr) { return SwRagePct(chr) * WsRage(chr) / 100; }
static const char* WsTag(void) { return g_ws.amb ? "AMBUSH fight" : "WAVES test"; }
static void WsStop(const char* why) { if (g_ws.on) for (int q = g_elq_n - 1; q >= 0; --q) if (g_elqa[q].camp == GV_CAMP + 1) { memmove(&g_elqa[q], &g_elqa[q + 1], sizeof g_elqa[0] * (size_t)(g_elq_n - 1 - q)); --g_elq_n; }   // who has not appeared yet stays away
    if (g_ws.on && g_ws.amb) AbEnded(); if (g_ws.on) Log("%s %d (%s) over: %s", WsTag(), g_ws.on, kWs[g_ws.on - 1].name, why); memset(&g_ws, 0, sizeof g_ws); g_ws_rage = 0; memset(g_ws_rc, 0, sizeof g_ws_rc); }
static int g_ws_ready; static uint64_t g_ws_seed;   // g_ws_seed: the ambush comes from a code: the same boss for everybody (ambush.h); 0 = random
static uint32_t WsChr(const WsPart* p) { return p->chr == WS_BOSS ? g_ws.on ? g_ws.boss : 0 : p->chr; }
static void WsPreload(int v) {   // everybody of this fight is loaded from now on (summon_abi.h enemy_preload); -1 = nobody. Asked every frame: g_ws_ready = all of them are there
    uint32_t c[N3_EN_PRELOAD]; int n = 0; if (v >= 0) for (int i = 0; i < WS_P; ++i) { const WsPart* p = &kWs[v].p[i]; const uint32_t q = WsChr(p); int dup = !p->n || !q; for (int k = 0; k < n; ++k) dup |= c[k] == q; if (!dup && n < N3_EN_PRELOAD) c[n++] = q; }
    const N3SummonApi* s = AiSummon(); g_ws_ready = !N3_SVC_HAS(s, N3SummonApi, enemy_preload) || s->enemy_preload(AI_TAG, c, n) >= n; }
static void WsStart(int v, int amb, ULONGLONG t) { WsStop("another one starts"); g_ws.on = v; g_ws.amb = amb; g_ws.t = t; g_ws.due = 1; Log("%s %d: %s - %s", WsTag(), v, kWs[v - 1].name, kWs[v - 1].what);
    const int row = ElPick((uint32_t)(SdMix(g_ws_seed ? g_ws_seed : SdNewSeed()) >> 16), 0); g_ws_seed = 0; g_ws.boss = kEl[row].chr; for (int i = 0; i < WS_P; ++i) if (kWs[v - 1].p[i].chr == WS_BOSS && kWs[v - 1].p[i].n) Log("WAVES the hunter is %s", kEl[row].name); }
static int WsTyped(const char* s) {
    const int v = WsWhich(s); if (v < 0) return 0; char r[160]; if (!v) { WsStop("TEST 0"); SdStore("CodeResult", "Test stopped"); return 1; }
    if (WsBlocked(&kWs[v - 1])) { SdStore("CodeResult", "This fight has an enemy of AddBlacklist, or of a DLC you do not own"); return 1; }
    WsStart(v, 0, GetTickCount64() + 4000); snprintf(r, sizeof r, "Test %d %s  starts when the menu is closed", v, kWs[v - 1].name); SdStore("CodeResult", r); return 1;
}
static int WsDone(uint32_t h) { if (!g_ws.on) return 0; for (int i = 0; i < g_ws.nm; ++i) if (!g_ws.m[i].h && !g_ws.m[i].st && g_ws.m[i].chr == g_el_cur_chr) { g_ws.m[i].h = h; if (!h) g_ws.m[i].st = 2; Log("WAVES wave %d: character %u %s (0x%X)", g_ws.m[i].wave + 1, g_el_cur_chr, h ? "ordered" : "was refused by the game", h); break; } return 1; }
static void WsFell(uint32_t h, const float at[3]) {   // he fell through the floor (elite.h ElFell): at once again, four times at the most, somebody else of his kind; a field boss stays himself
    if (!g_ws.on) return; for (int i = 0; i < g_ws.nm; ++i) { __typeof__(g_ws.m[0])* m = &g_ws.m[i]; if (m->h != h) continue; if (m->fell++ >= 4 || g_elq_n >= EL_QMAX) { m->st = 2; return; }
        const int boss = m->chr == g_ws.boss; if (!boss) { const uint32_t o = PlInstead(m->chr, ElRnd()); if (o) m->chr = o; } m->h = 0; m->st = 0; m->seen = 0; m->miss = 0; m->t = GetTickCount64();
        __typeof__(g_elqa[0])* e = &g_elqa[g_elq_n++]; memset(e, 0, sizeof *e); e->chr = m->chr; memcpy(e->p, at, 12); e->camp = GV_CAMP + 1; e->add = !boss; e->hp = !boss ? LW_HP : ElEnt(m->chr) ? EL_RISE + g_el_hp : g_el_hp; if (!m->wave) { e->front = 1; const int ty = PlFind(m->chr); WsFront(0, 1, ty >= 0 && kPlType[ty].human, 900.0f, &e->ang, &e->dist); }
        Log("WAVES wave %d: he fell through the floor, %u comes instead", m->wave + 1, m->chr); return; }
}
static int WsOrder(const float* pp, uint64_t me, ULONGLONG now) {   // the next wave into the spawn queue. 0 = no room yet
    const WsShow* s = &kWs[g_ws.on - 1]; if (!ElQueueFor(GV_CAMP + 1, WsCount(s, g_ws.wave)) || g_ws.nm + WsCount(s, g_ws.wave) > WS_MEN) return 0;
    float cx = 0, cz = 0, fx = 0, fz = 0; int alive = 0; for (int i = 0; i < g_ws.nm; ++i) { float p[2]; if (g_ws.m[i].st == 1 && RxRdF(g_ws.m[i].c + 0x110, &p[0]) && RxRdF(g_ws.m[i].c + 0x118, &p[1])) { cx += p[0]; cz += p[1]; ++alive; } }
    if (alive) { fx = cx / (float)alive - pp[0]; fz = cz / (float)alive - pp[2]; } if (fx * fx + fz * fz < 1.0f && (!RxRdF(me + 0x140, &fx) || !RxRdF(me + 0x148, &fz))) fx = 1.0f;
    const float base = atan2f(fx, fz) * 57.2957795f; const int first = !g_ws.wave, all = WsCount(s, g_ws.wave); int nth = 0;
    for (int i = 0; i < WS_P; ++i) { const WsPart* p = &s->p[i]; if (!p->n || p->wave != g_ws.wave) continue;
        for (int k = 0; k < p->n; ++k) { __typeof__(g_elqa[0])* e = &g_elqa[g_elq_n]; memset(e, 0, sizeof *e); const float a = (base + p->ang + p->step * ((float)k - (float)(p->n - 1) * 0.5f)) / 57.2957795f; float ox = pp[0] + sinf(a) * p->dist, oz = pp[2] + cosf(a) * p->dist, y = pp[1];
            if (p->dist <= 0) for (int q = 0, d = 0; q < g_ws.nm; ++q) if (g_ws.m[q].st == 2 && g_ws.m[q].seen && d++ == k) { ox = g_ws.m[q].p[0]; y = g_ws.m[q].p[1]; oz = g_ws.m[q].p[2]; break; }
            e->chr = p->chr; e->p[1] = ElSnapNear(&ox, &oz, y, 1)   /* the plan itself, not the nearest known ground: that can lie right in front of you */; e->p[0] = ox; e->p[2] = oz; e->yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; e->camp = GV_CAMP + 1; e->add = 1; e->hp = LW_HP;
            if (p->chr == WS_BOSS) { if (ElBossRoom(pp[0], pp[2]) > 0) { e->chr = g_ws.boss; e->add = 0; e->hp = g_el_hp; ElBossAdd(ox, oz, now); } else { e->chr = 322604; Log("WAVES 3 bosses of ours are within 100 m already: a strong warrior comes instead"); } }
            if (first) { const int ty = PlFind(p->chr); e->front = 1; WsFront(nth++, all, ty >= 0 && kPlType[ty].human, p->dist, &e->ang, &e->dist); } ++g_elq_n;
            __typeof__(g_ws.m[0])* m = &g_ws.m[g_ws.nm++]; memset(m, 0, sizeof *m); m->chr = e->chr; m->wave = (uint8_t)g_ws.wave; m->t = now; } }
    if (g_ws.wave && s->rage) g_ws_rage = s->rage;
    Log("%s %d, wave %d of %d: %d called", WsTag(), g_ws.on, g_ws.wave + 1, WsWaves(s), WsCount(s, g_ws.wave)); return 1;
}
static void WsSpeed(const float* pp, ULONGLONG now) {   // how fast you run, over a fifth of a second (elite.h ElFront)
    static float p0[3]; static ULONGLONG t0; if (now - t0 < 200) return; const float dt = (float)(now - t0) / 1000.0f; if (now - t0 < 1000) { g_el_vel[0] = (pp[0] - p0[0]) / dt; g_el_vel[1] = (pp[2] - p0[2]) / dt; } else g_el_vel[0] = g_el_vel[1] = 0; memcpy(p0, pp, 12); t0 = now; }
// an ambush knows you from its first moment and comes for you (user 2026-12-24 11:22: "should target us aggressively immediately upon spawning"). Lost sight of you: told again, as long as you are within 40 m
static void WsWake(int i, uint64_t c, const float* pp, ULONGLONG now) {
    __typeof__(g_ws.m[0])* m = &g_ws.m[i]; if (now - m->woke < (m->knows ? 500u : 50u) || (m->seen && ScD2(m->p, pp) > 4000.0f * 4000.0f)) return; m->woke = now;
    const int was = RxAwareRead(c), is = was == 1 || RxWake(c); if (is && !m->knows) { m->knows = 1; const int t = PlFind(m->chr); Log("WAVES %s knows you after %d ms%s", t >= 0 ? kPlName[kPlType[t].name] : "somebody", (int)(now - m->came), was == 1 ? " by himself" : ""); } }
static void WsTick(void) {
    const int rest = RestNew(&g_ws_rest); { float q[4]; if (PlayerChar() && PlayerPos(q)) WsSpeed(q, GetTickCount64()); }
    { static int have = -1; const int w = g_ws.on ? g_ws.on - 1 : g_ws_want; if (w != have || w >= 0) { have = w; WsPreload(w); } }
    if (!g_ws.on) return; const ULONGLONG now = GetTickCount64(); const uint64_t me = PlayerChar(); float pp[4];
    { static ULONGLONG lt; const ULONGLONG dt = lt && now - lt < 60000 ? now - lt : 0; lt = now; if (AiStop() > 0 && dt) { if (g_ws.stood) g_ws.stood += dt; if (g_ws.left) g_ws.left += dt; if (g_ws.held) g_ws.held += dt; g_ws.t += dt; for (int i = 0; i < g_ws.nm; ++i) if (!g_ws.m[i].st) g_ws.m[i].t += dt; } }   // the menu is open: the clock of the next wave stands still too (21:54: it ran out in there, and 2 ninjas stood beside him when he came back)
    if (rest || AiLoading()) { if (g_ws.nm || g_ws.amb) WsStop(rest ? "you rested" : "a load"); else g_ws.t = now + 4000; return; } if (!me || !PlayerPos(pp)) return;
    const WsShow* s = &kWs[g_ws.on - 1];
    if (!g_el_camps || !g_am_state) { WsStop("the AI overhaul or its spawns are off"); return; }
    int gone = 0, live = 0;   // taken away while they lived / still here
    for (int i = 0; i < g_ws.nm; ++i) { __typeof__(g_ws.m[0])* m = &g_ws.m[i]; if (m->st == 2) continue; const uint64_t c = m->h ? ActorByHandle(m->h) : 0;
        if (c && BxExtraAlive(c, me)) { ++live; if (!m->st) { m->st = 1; m->came = now; g_ws.stood = now; if (!g_ws.cue) { g_ws.cue = 1; CuePlay(); } m->c = c; if (m->wave && s->rage) for (int k = 0; k < 8; ++k) if (!g_ws_rc[k]) { g_ws_rc[k] = c; break; } } if (RxRdF(c + 0x110, &m->p[0]) && RxRdF(c + 0x114, &m->p[1]) && RxRdF(c + 0x118, &m->p[2])) m->seen = 1; WsWake(i, c, pp, now); continue; }
        if (m->st == 1 && !c) { if (!m->miss) m->miss = now; if (now - m->miss < 400) { ++live; continue; } }   // he may have fallen through the floor: somebody else is on his way (WsFell)
        if (m->st == 1) { gone += !c; m->st = 2; for (int k = 0; k < 8; ++k) if (g_ws_rc[k] == m->c) g_ws_rc[k] = 0; continue; }
        if (now - m->t > 30000) { m->st = 2; Log("WAVES wave %d: character %u never came", m->wave + 1, m->chr); } }
    if (gone && !live) { WsStop("the game took everybody away"); return; }   // nobody died: no next wave (a rest we did not see, a place that was unloaded)
    int all = g_ws.nm, dead = 0, hp = 100; for (int i = 0; i < g_ws.nm; ++i) dead += g_ws.m[i].st == 2; if (g_ws.nm) hp = g_ws.m[0].st == 2 ? 0 : g_ws.m[0].st == 1 ? SqHpPct(g_ws.m[0].c) : 100;
    if (g_ws.amb && g_ws.nm && dead < all) { float b = 1e30f; for (int i = 0; i < g_ws.nm; ++i) if (g_ws.m[i].st != 2) { const float d = g_ws.m[i].seen ? ScD2(g_ws.m[i].p, pp) : 0; if (d < b) b = d; } if (b < 6000.0f * 6000.0f) g_ws.left = 0; else if (!g_ws.left) g_ws.left = now; else if (now - g_ws.left > 8000) { WsStop("you left"); return; } }
    int no = 0; if (g_ws.amb && now - g_ws.look >= 250) { g_ws.look = now; g_ws.no = AbForbid(me, pp); } if (g_ws.amb) no = g_ws.no; if ((no == 11 || no == 13 || no == 15) && AbStillHere(pp)) no = 0;   /* where it began it may be fought to its end */ if (no && no < 10) { WsStop(AbWhy(no)); return; }
    if (g_ws.due) { if (now < g_ws.t || AiStop() != 0) return;
        if (no && g_ws.wave) { if (!g_ws.held) { g_ws.held = now; Log("%s %d: wave %d waits, too near to %s", WsTag(), g_ws.on, g_ws.wave + 1, AbWhy(no)); } if (now - g_ws.held > 30000) WsStop("you stayed where none may come"); return; } g_ws.held = 0; if (!g_ws.wave && !g_ws_ready && now < g_ws.t + 4000) return; if (WsOrder(pp, me, now)) { g_ws.due = 0; ++g_ws.wave; g_ws.stood = 0; } return; }
    if (g_ws.wave >= WsWaves(s)) { if (dead >= all) WsStop("all dead"); return; }
    if (all - dead + WsCount(s, g_ws.wave) > WS_LIVE) return;   // too many alive: the wave waits for you
    if (WsDue(s->tr[g_ws.wave - 1].trig, s->tr[g_ws.wave - 1].val, all, dead, hp, WsCount(s, g_ws.wave - 1), s->tr[g_ws.wave - 1].sec, g_ws.stood && !g_ws.left ? now - g_ws.stood : 0)) { g_ws.due = 1; g_ws.t = now + 1500; Log("%s %d: %d of %d dead, the first one at %d %% -> wave %d comes", WsTag(), g_ws.on, dead, all, hp, g_ws.wave + 1); }
}
#endif

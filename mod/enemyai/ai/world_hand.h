// world_hand.h - THE MASTER WORLD BY HAND (user 2026-12-29 17:39: "iterate on the existing master seed and make all compositions across all adds in open field, battle scroll missions, main story missions, camps more
// interesting .. similar approach" as the lesser Crucibles; "integrate all dlcs stuff and later level stuff thematically too"). Every group outside of the Crucibles: who of ours answers to whom the game put there, and the idea of it.
// Made from a book of 828 scenes (whom the game put there -> who comes, one line of idea each), 41 scenes of soldiers by weapon, and a cast for each of 94 stretches of the world (whom you must watch, who makes it worse, who helps them).
// Rules, checked by tests/ai/world_hand_test.c:
//   - three kinds of yokai at most, the game's own counted; where the game has three itself, more of those. Never three of one name. One big one of ours at most, a giant only where three or more stand
//   - somebody is always a threat (kPlTier 2 and 3), his or ours, but for the few groups of three kinds of helpers. Who only helps comes twice only where that is the idea
//   - the same idea not twice within 250 m; the same first man as rarely as can be; the cast of the stretch comes first
//   - soldiers: one faction, or who they hire; ninjas never alone; a caster only where there is none
//   - as many as the limits of SdWorld leave (3 to 5 in the field since 2026-12-31, 2 to 4 in a mission, 2 to 6 in a camp), in the order of kSdGroup
//   - 2026-12-31 (user 18:45: "undo enemy adds being lowered"): one or two more at the end of the rows of the open field, by the same rules: another kind where there is room for one, else a second one of a dangerous pair, somebody of
//     that stretch, nobody of a DLC, rather not one who is everywhere already. Whoever was there stays, in the same order
// Only the master world (and so everything KeepFixed keeps). Other worlds roll theirs. A row is found by table and group; who is on the player's own list of enemies that never come is left out. Rows may be changed by hand.
#pragma once
#define WH_MEN 6
typedef struct { uint8_t tab; uint16_t owner; uint32_t k[WH_MEN]; const char* idea; } WhRow;
#define WH_N 1633
static const WhRow kWh[WH_N] = {
    // Battle scroll F, the riot
    {0, 335, {188177u, 306199u}, "The seal master"},   // 1 Fuku Kappa, 1 Outlaw: + Onmyo Mage, Rogue
    {0, 340, {482715u, 977294u}, "The giant's purse"},   // 1 Fuku Kappa: + One-eyed Oni, Konaki-Jiji
    {0, 342, {344876u, 478292u}, "One long, two short"},   // 1 Fuku Kappa, 1 Outlaw: + Rogue, Rogue
    {0, 0, {168877u, 646459u, 478292u}, "Three quick ones"},   // 1 Fuku Kappa, 1 Onmyo Mage, 1 Rogue: + Ninja, Ninja, Rogue
    {0, 11, {836952u, 478292u, 871444u}, "Slow blade, fast blades"},   // 1 Outlaw, 1 Rogue: + Rebel Ronin, Rogue, Outlaw
    {0, 13, {314729u, 939630u}, "The officer and his axe"},   // 1 Onmyo Mage: + Takeda Soldier, Takeda Soldier
    {0, 14, {279619u, 881539u, 306199u}, "Drill line"},   // 2 Onmyo Mage, 2 Rogue: + Rogue, Rogue, Rogue
    {0, 18, {479718u, 47997u}, "Fast hands, heavy hands"},   // 2 Onmyo Mage: + Rogue, Rogue
    {0, 19, {742079u, 56972u}, "He sits behind them"},   // 1 Outlaw, 1 Rogue: + Onmyo Mage, Rogue
    {0, 41, {314729u, 314729u}, "He has fought before"},   // 1 Onmyo Mage: + Takeda Soldier, Takeda Soldier
    {0, 266, {766716u, 386349u}, "The burnt pawnshop"},   // 1 Fuku Kappa: + Takurobi, Shunobon
    {0, 333, {698145u, 931704u, 646459u}, "Look at the odachi, die by the knives"},   // 1 Onmyo Mage, 1 Outlaw: + Rebel Ronin, Ninja, Ninja
    {0, 334, {479718u, 56972u}, "Pressed from the front, stabbed from the side"},   // 1 Onmyo Mage, 1 Outlaw: + Rogue, Rogue
    {0, 337, {269224u, 168877u, 931704u}, "A door breaker and two thieves"},   // 1 Onmyo Mage, 1 Outlaw: + Rogue, Ninja, Ninja
    {0, 338, {698145u, 188177u, 306199u}, "The general and his seer"},   // 1 Rogue: + Rebel Ronin, Onmyo Mage, Rogue
    {0, 345, {707465u}, "One left the parade"},   // 1 Fuku Kappa, 2 Onmyo Mage: + Yagyo Soldier
    {0, 346, {269224u, 619563u}, "The butcher and his boys"},   // 1 Onmyo Mage: + Rogue, Rogue
    {0, 607, {84246u}, "The great sword"},   // 2 Onmyo Mage: + Takeda Soldier
    // Heian south, the mountain of the ape
    {1, 2, {226987u, 12014u, 277309u, 870037u}, "Two you did not count"},   // 1 Ippon-Datara, 1 Karakasa Umbrella, 11 Kamakura Warrior: + Ninja, Ninja, Kamakura Warrior, Kamakura Warrior
    {1, 16, {192469u, 870037u, 309651u, 277309u}, "The ritual and its axe"},   // 1 Ippon-Datara, 1 Karakasa Umbrella, 11 Kamakura Warrior: + Onmyo Mage, Kamakura Warrior, Kamakura Warrior, Kamakura Warrior
    {1, 149, {870037u, 457404u, 309651u}, "Two axes, no guard holds"},   // 1 Ippon-Datara, 8 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior, Kamakura Warrior
    {1, 397, {83158u, 83158u, 871539u, 530144u}, "Bones in the snow"},   // 3 Snowclops, 2 Ninja Yoki, 2 Thorned Gaki, 1 Gaki: + Thorned Gaki, Thorned Gaki, Snowclops, Ninja Yoki
    {1, 402, {168877u, 931704u, 854502u, 870037u}, "He binds you, they cut"},   // 1 Ippon-Datara, 1 Kappa, 10 Kamakura Warrior: + Ninja, Ninja, Onmyo Mage, Kamakura Warrior
    {1, 407, {530144u, 530144u, 536709u}, "Behind you, both of them"},   // 2 Ninja Yoki, 1 Dweller, 1 Gaki, 1 Kyokotsu: + Ninja Yoki, Ninja Yoki, Kyokotsu
    {1, 1, {698145u, 12014u, 268122u, 646459u}, "Look at the odachi, die by the knives"},   // 1 Enki, 1 One-eyed Oni, 3 Kamakura Warrior, 2 Outlaw: + Rebel Ronin, Ninja, Ninja, Ninja
    {1, 5, {272983u, 859974u, 553568u}, "Everything in this pond"},   // 1 Kappa: + Garappa, Gamatsuki, Kappa
    {1, 6, {6837u, 143228u, 403097u}, "The wall"},   // 8 Bakegani, 4 Oni-bi, 2 Dweller: + Bakegani, Oni-bi, Dweller
    {1, 146, {859974u, 859974u, 929389u}, "Drowned in the pond"},   // 5 Dweller, 2 Grudge Spirit: + Gamatsuki, Gamatsuki, Dweller
    // Heian south, the mines
    {1, 147, {534403u, 109203u, 534403u}, "One more digs"},   // 8 Dweller, 4 Grudge Spirit, 2 Enki: + Dweller, Enki, Dweller
    {1, 148, {97403u, 528612u, 403097u}, "Something eats the miners"},   // 1 Dweller: + Tesso, Spider, Dweller
    // Heian south, the mountain of the ape
    {1, 152, {27700u, 324626u, 479721u}, "The officer behind his spears"},   // 1 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior, Kamakura Warrior
    // Heian south, the mines
    {1, 269, {403097u, 403097u, 352684u}, "The rats are not alone"},   // 2 Wild Dog, 1 Dweller, 1 Ippon-Datara: + Dweller, Dweller, Ippon-Datara
    {1, 291, {999088u, 578081u, 663148u}, "Hammer and anvil"},   // 1 Flying Bolt: + Yoki, Oni-bi, Flying Bolt
    // Heian south, the mountain of the ape
    {1, 299, {149808u, 383854u, 929389u}, "Oil on the ladder"},   // 2 Dweller: + Abura-sumashi, Ninja Yoki, Dweller
    // Heian south, the mines
    {1, 312, {115893u, 528612u, 553568u}, "The false clearing"},   // nobody the tables know: + Waira, Spider, Kappa
    {1, 315, {149808u, 877853u, 757531u}, "Lightning finds the oil"},   // 1 Flying Bolt, 1 Kappa: + Abura-sumashi, Oni-bi, Kappa
    {1, 327, {97403u, 281442u, 929389u}, "The court of the rat king"},   // 1 Dweller, 1 Flying Bolt: + Tesso, Akaname, Dweller
    // Heian south, the mountain of the ape
    {1, 328, {109203u, 621270u, 196792u}, "Dogs and ape"},   // 2 Wild Dog: + Enki, Shunobon, Shunobon
    // Heian south, the mines
    {1, 394, {115893u, 536709u, 536709u}, "What they dug up"},   // 4 Wild Dog: + Waira, Kyokotsu, Kyokotsu
    {1, 395, {243822u, 553568u, 553568u, 403097u}, "The giant wades in"},   // 1 Dweller, 1 Kappa, 1 Lesser Umi-bozu: + One-eyed Oni, Kappa, Kappa, Dweller
    {1, 396, {163259u, 163259u, 196792u}, "The flooded shaft"},   // 2 Dweller, 1 Shunobon: + Red Kappa, Red Kappa, Shunobon
    {1, 398, {97403u, 697167u, 403097u}, "Rats in the dune"},   // 1 Dweller, 1 Sunakake-baba: + Tesso, Sunakake-baba, Dweller
    // Heian south, the mountain of the ape
    {1, 399, {168877u, 931704u, 277309u}, "Night attack: two shadows and a door breaker"},   // 2 Gaki, 1 Enki, 1 Kappa, 3 Kamakura Warrior, 2 Outlaw: + Ninja, Ninja, Kamakura Warrior
    {1, 400, {774101u, 859974u, 183574u}, "The mountain lake"},   // 1 Thorned Gaki, 1 Yamabiko: + Garappa, Gamatsuki, Thorned Gaki
    {1, 401, {931704u, 952527u, 226987u}, "A shadow"},   // 1 Enki, 1 Wild Dog, 3 Kamakura Warrior: + Ninja, Ninja, Ninja
    // Heian south, the mines
    {1, 403, {714984u, 528612u, 528612u, 929389u}, "The shaft the alchemists closed"},   // 4 Dweller: + Aberrant Soldier, Spider, Spider, Dweller
    // Heian south, the mountain of the ape
    {1, 404, {521334u, 521334u, 109203u}, "The ape in the snow"},   // 3 Thorned Gaki, 1 Enki: + Tsurara-onna, Tsurara-onna, Enki
    // Heian south, the mines
    {1, 405, {115893u, 912932u, 912932u}, "The tunnel comes down"},   // 5 Dweller: + Waira, Yamabiko, Yamabiko
    // Heian south, the mountain of the ape
    {1, 406, {109203u, 340807u, 920500u}, "The court of the ape king"},   // 1 Thorned Gaki, 1 Tsurara-onna: + Enki, Shunobon, Shunobon
    {1, 408, {149808u, 383854u, 597530u}, "Slippery stones, sharp teeth"},   // 2 Thorned Gaki: + Abura-sumashi, Ninja Yoki, Ninja Yoki
    {1, 409, {27700u, 12014u, 646459u}, "The duel is a trap"},   // 1 Enki, 1 One-eyed Imp, 2 Kamakura Warrior: + Kamakura Warrior, Ninja, Ninja
    // Heian south, the mines
    {1, 410, {536709u, 766716u, 536709u}, "One more in the ground"},   // 2 Shunobon: + Kyokotsu, Takurobi, Kyokotsu
    {1, 411, {410613u, 863061u, 863061u}, "Who feeds the dogs"},   // 3 Wild Dog: + Yamainu, Yamanba, Yamanba
    // Heian south, the mountain of the ape
    {1, 412, {97403u, 356127u, 281442u}, "What sits in the storeroom"},   // 1 Shunobon, 1 Thorned Gaki: + Tesso, Akaname, Akaname
    // Heian south, the mines
    {1, 460, {572983u, 690227u}, "The hollow log"},   // nobody the tables know: + Nozuchi, Bakegani
    // Heian south, the mountain of the ape
    {1, 483, {410613u, 863061u, 863061u}, "The winter hunt"},   // 1 Tsurara-onna: + Yamainu, Yamanba, Yamanba
    {1, 484, {912932u, 163259u}, "He leaps where the stones land"},   // 1 Enki, 1 Thorned Gaki, 1 Yamabiko: + Yamabiko, Red Kappa
    // Heian south, the mines
    {1, 500, {149808u, 143228u, 929389u}, "Lamp oil"},   // 1 Dweller: + Abura-sumashi, Oni-bi, Dweller
    {1, 504, {766716u, 578081u}, "Smoke in the shaft"},   // 1 Dweller: + Takurobi, Oni-bi
    {1, 508, {272983u, 163259u}, "The father of the river"},   // 1 Dweller, 1 Kappa: + Garappa, Red Kappa
    {1, 584, {457404u, 277309u}, "The axe"},   // 1 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior
    {1, 588, {445093u, 434889u, 242572u}, "They found a grave"},   // 1 Wild Dog: + Magatsu Warrior, Skeleton Warrior, Skeleton Warrior
    // Heian south, the mountain of the ape
    {1, 594, {970966u, 530144u, 403097u}, "Nobody works under the crows"},   // 1 Dweller: + Karasu Tengu, Ninja Yoki, Dweller
    {1, 609, {521334u, 521334u, 553568u}, "Thin ice"},   // 2 Gaki, 1 Enki, 1 Kappa, 1 Outlaw: + Tsurara-onna, Tsurara-onna, Kappa
    // Heian south, the mines
    {1, 1073, {109203u, 929389u, 929389u}, "He jumps in from the side"},   // 2 Dweller, 2 Enki, 2 Grudge Spirit: + Enki, Dweller, Dweller
    {1, 1240, {257993u, 460253u}, "The old soldier"},   // 1 Shunobon: + Yagyo Soldier, Wheelmonk
    {1, 1242, {714984u, 757531u}, "It should not be alive"},   // 1 Ippon-Datara: + Aberrant Soldier, Kappa
    // Shimabara, the coast
    {3, 779, {629808u, 553568u, 553568u}, "The hungry follow"},   // 2 Thorned Gaki, 1 Dweller, 1 Kappa, 1 Alchemist Soldier: + Thorned Gaki, Kappa, Kappa
    {3, 829, {97403u, 356127u, 929389u}, "The court of the rat king"},   // 2 Dweller: + Tesso, Akaname, Dweller
    {3, 830, {403097u, 357327u, 445093u}, "Cursed miners"},   // 1 Dweller, 1 Magatsu Warrior, 1 One-eyed Imp, 3 Alchemist: + Dweller, One-eyed Imp, Magatsu Warrior
    {3, 831, {536709u, 536709u, 553568u}, "Bones for the furnace"},   // 2 Dweller, 1 Kappa, 1 Kyokotsu, 2 Alchemist Soldier: + Kyokotsu, Kyokotsu, Kappa
    {3, 832, {553568u, 553568u}, "Out of the water"},   // 2 Thorned Gaki, 1 Dweller, 1 Kappa, 4 Alchemist Soldier, 3 Alchemist: + Kappa, Kappa
    {3, 833, {536709u, 553568u}, "The deepest shaft"},   // 1 Dweller, 1 Kappa, 1 Kyokotsu: + Kyokotsu, Kappa
    {3, 834, {250251u, 553568u, 553568u}, "Look up"},   // 2 Thorned Gaki, 1 Kappa, 1 Karasu Tengu, 3 Alchemist Soldier, 2 Alchemist: + Karasu Tengu, Kappa, Kappa
    {3, 835, {597530u, 875240u}, "Bad air"},   // 2 Dweller, 1 Ninja Yoki, 1 Nure-onna: + Ninja Yoki, Nure-onna
    {3, 836, {970966u, 83158u, 83158u}, "A shadow over all of them"},   // 3 Dweller, 1 Karasu Tengu, 1 Thorned Gaki, 1 Alchemist: + Karasu Tengu, Thorned Gaki, Thorned Gaki
    {3, 837, {774101u, 859974u, 859974u, 929389u}, "He poisoned the river"},   // 3 Dweller, 1 Alchemist: + Garappa, Gamatsuki, Gamatsuki, Dweller
    // Shimabara, the shore camps
    {5, 778, {240622u, 604933u, 31978u}, "Fire from the hip"},   // 6 Rebel Member: + Alchemist Soldier, Rebel Member, Rebel Member
    {5, 779, {410613u, 863061u, 429222u}, "The hermitage"},   // nobody the tables know: + Yamainu, Yamanba, Ubume
    {5, 780, {345505u, 604933u, 521423u}, "The swordmaster teaches"},   // 2 Rebel Member: + Yagyo Soldier, Rebel Member, Rebel Member
    {5, 781, {766841u, 278238u}, "The knight and his squires"},   // 2 Alchemist: + Black Knight, Rebel Member
    {5, 782, {65438u, 60469u}, "Steel twice"},   // 3 Alchemist: + Black Knight, Rebel Member
    {5, 783, {65438u, 931704u, 168877u}, "The knight draws your eyes"},   // 6 Rebel Member: + Black Knight, Ninja, Ninja
    {5, 784, {512025u, 859974u, 859974u}, "The bottomless pond"},   // 6 Lesser Umi-bozu: + Doronyudo, Gamatsuki, Gamatsuki
    {5, 785, {512025u, 766716u, 766716u}, "The buried village"},   // 4 Grudge Spirit: + Doronyudo, Takurobi, Takurobi
    {5, 786, {240622u, 743166u, 604933u, 521423u}, "Gun and shield"},   // 2 Yagyo Soldier, 1 Doronyudo, 4 Rebel Member: + Alchemist Soldier, Black Knight, Rebel Member, Rebel Member
    {5, 787, {521423u, 271960u}, "One good swordsman"},   // 1 Yamainu, 3 Rebel Member: + Rebel Member, Rebel Member
    {5, 788, {445093u, 52104u}, "The captain is still here"},   // 4 Lesser Umi-bozu, 1 Rebel Member: + Magatsu Warrior, Bakegani
    {5, 869, {240622u, 604933u, 521423u}, "Fire from the hip"},   // 1 Rebel Member: + Alchemist Soldier, Rebel Member, Rebel Member
    // Side mission: the parade by the lake
    {6, 457, {439646u, 26204u}, "The parade march"},   // 2 Yagyo Soldier: + Karakasa Umbrella, Karakasa Umbrella
    {6, 506, {530144u, 26204u}, "The quick one"},   // 1 Yagyo Soldier: + Ninja Yoki, Karakasa Umbrella
    {6, 20, {445093u, 536709u}, "Called by a dead captain"},   // 1 Thorned Gaki: + Magatsu Warrior, Kyokotsu
    {6, 232, {714984u, 572468u, 443136u}, "Dug up and used again"},   // 2 Skeleton Warrior: + Aberrant Soldier, Koroka, Koroka
    {6, 237, {859974u, 859974u, 875240u}, "The shrine pond"},   // 3 Nure-onna, 3 Skeleton Warrior: + Gamatsuki, Gamatsuki, Nure-onna
    {6, 395, {429222u, 536709u}, "She screams, they rise"},   // 1 Skeleton Warrior, 1 Yagyo Soldier: + Ubume, Kyokotsu
    {6, 454, {97403u, 356127u}, "Gnawed bones"},   // 6 Skeleton Warrior: + Tesso, Akaname
    {6, 455, {774101u, 875240u, 328716u}, "He rules the water"},   // 5 Skeleton Warrior, 1 Nure-onna: + Garappa, Nure-onna, Skeleton Warrior
    {6, 456, {859974u, 859974u, 773211u}, "Thirsty dogs"},   // 2 Skeleton Warrior, 2 Wild Dog: + Gamatsuki, Gamatsuki, Skeleton Warrior
    {6, 458, {970966u, 26204u}, "Up, down, gone"},   // 1 Ninja Yoki, 1 Thorned Gaki: + Karasu Tengu, Karakasa Umbrella
    {6, 459, {257993u, 663148u}, "The parade and its strays"},   // 1 Thorned Gaki: + Yagyo Soldier, Flying Bolt
    {6, 460, {250251u, 530144u}, "Crows over the field"},   // 1 Skeleton Warrior, 1 Thorned Gaki: + Karasu Tengu, Ninja Yoki
    {6, 1089, {27859u, 439646u}, "Held down for the hammer"},   // 1 Thorned Gaki: + Ippon-Datara, Karakasa Umbrella
    // The first steps
    {7, 132, {697167u}, "The hag of the wind"},   // 3 Skeleton Warrior, 2 Gaki: + Sunakake-baba
    // Kiyomizu, the temple of ghosts
    {8, 4, {257993u, 439646u}, "The parade takes everybody"},   // 3 Grudge Spirit: + Yagyo Soldier, Karakasa Umbrella
    {8, 605, {560912u, 597530u}, "The warlord, his runner and his light"},   // nobody the tables know: + Yasha, Ninja Yoki
    {8, 611, {663148u, 536709u}, "The seance"},   // 2 Grudge Spirit: + Flying Bolt, Kyokotsu
    {8, 702, {560912u, 143228u, 578081u}, "He made these ghosts"},   // 3 Grudge Spirit: + Yasha, Oni-bi, Oni-bi
    {8, 703, {439646u, 26204u, 970966u}, "The tengu's wind"},   // 5 Grudge Spirit, 1 Karasu Tengu: + Karakasa Umbrella, Karakasa Umbrella, Karasu Tengu
    {8, 704, {595316u, 340807u, 386349u}, "The face above, the teeth below"},   // 8 Thorned Gaki: + Mikoshi Nyudo, Shunobon, Shunobon
    {8, 705, {27859u, 439646u, 26204u}, "Held down for the hammer"},   // 6 Thorned Gaki: + Ippon-Datara, Karakasa Umbrella, Karakasa Umbrella
    {8, 706, {597530u, 383854u, 663148u}, "Fast, faster"},   // 4 Thorned Gaki: + Ninja Yoki, Ninja Yoki, Flying Bolt
    {8, 707, {439646u, 439646u, 83158u, 83158u}, "A tongue out of nowhere"},   // 6 Grudge Spirit, 2 Karakasa Umbrella, 2 Thorned Gaki: + Karakasa Umbrella, Karakasa Umbrella, Thorned Gaki, Thorned Gaki
    {8, 708, {977294u, 977294u}, "Leave the child alone"},   // 8 Grudge Spirit, 1 Biwa Boku-boku: + Konaki-Jiji, Konaki-Jiji
    {8, 709, {977294u, 977294u, 970966u}, "He drops them on you"},   // 2 Grudge Spirit, 1 Karasu Tengu: + Konaki-Jiji, Konaki-Jiji, Karasu Tengu
    {8, 710, {521334u, 521334u}, "Slow steps from here"},   // 6 Grudge Spirit, 2 Thorned Gaki: + Tsurara-onna, Tsurara-onna
    {8, 711, {521334u, 521334u, 83158u}, "It gets cold"},   // 4 Thorned Gaki, 3 Grudge Spirit: + Tsurara-onna, Tsurara-onna, Thorned Gaki
    {8, 712, {429222u, 536709u, 536709u, 429222u}, "The mourners"},   // 11 Grudge Spirit: + Ubume, Kyokotsu, Kyokotsu, Ubume
    {8, 713, {97403u}, "The king of the rats"},   // 10 Grudge Spirit: + Tesso
    {8, 714, {663148u, 970966u, 83158u}, "A clear sky, then not"},   // 2 Flying Bolt, 2 Karasu Tengu, 2 Thorned Gaki: + Flying Bolt, Karasu Tengu, Thorned Gaki
    {8, 715, {149808u}, "Slippery ground"},   // 3 Thorned Gaki, 2 Grudge Spirit: + Abura-sumashi
    {8, 716, {970966u, 597530u}, "Everything comes from above"},   // 1 Flying Bolt: + Karasu Tengu, Ninja Yoki
    // Side mission: the outlaws' ravine
    {9, 2, {243822u, 977294u}, "The giant shepherd"},   // 4 Thorned Gaki: + One-eyed Oni, Konaki-Jiji
    {9, 17, {560912u, 383854u}, "The warlord and his runner"},   // 3 Thorned Gaki: + Yasha, Ninja Yoki
    {9, 402, {97403u, 281442u}, "Vermin of one cellar"},   // 4 Thorned Gaki: + Tesso, Akaname
    {9, 501, {482715u, 340807u}, "The giant's leftovers"},   // 1 Kyokotsu: + One-eyed Oni, Shunobon
    {9, 512, {269224u, 168877u, 226987u}, "A door breaker and two thieves"},   // 1 Kyokotsu, 3 Outlaw: + Rogue, Ninja, Ninja
    {9, 513, {560912u, 597530u}, "The warlord collects skulls"},   // 1 Kyokotsu: + Yasha, Ninja Yoki
    {9, 517, {536709u, 536709u}, "He digs for bones"},   // 2 Kyokotsu, 2 Thorned Gaki, 1 Enki: + Kyokotsu, Kyokotsu
    {9, 518, {97403u, 356127u}, "The drain below the bath"},   // 1 Red Kappa: + Tesso, Akaname
    {9, 519, {977294u, 977294u, 164356u}, "He throws, they cling"},   // 1 Enki, 1 Skeleton Warrior: + Konaki-Jiji, Konaki-Jiji, Skeleton Warrior
    {9, 520, {149808u, 383854u}, "Slippery stones, sharp teeth"},   // 2 Thorned Gaki: + Abura-sumashi, Ninja Yoki
    {9, 521, {854502u, 306199u, 478292u}, "The rite is guarded"},   // 1 Mikoshi Nyudo, 4 Outlaw: + Onmyo Mage, Rogue, Rogue
    {9, 522, {479718u}, "Two blades, no pause"},   // 4 Outlaw: + Rogue
    {9, 523, {479718u, 306199u, 871444u}, "Pressed from the front, stabbed from the side"},   // 4 Outlaw: + Rogue, Rogue, Outlaw
    {9, 524, {460253u, 460253u, 83158u}, "Wheels through the pack"},   // 1 Biwa Boku-boku, 1 Thorned Gaki: + Wheelmonk, Wheelmonk, Thorned Gaki
    {9, 525, {698145u}, "The great sword"},   // 1 Mikoshi Nyudo, 4 Outlaw: + Rebel Ronin
    {9, 526, {560912u, 143228u}, "The warlord's chariots"},   // 1 Thorned Gaki, 1 Wheelmonk: + Yasha, Oni-bi
    {9, 949, {115893u, 682367u, 340807u}, "Teeth on the ground, claws under it"},   // 2 Thorned Gaki: + Waira, Shunobon, Shunobon
    // Kyoto, the oni bridge
    {10, 299, {386349u, 621270u}, "The mountain king"},   // 2 Enki, 2 Karasu Tengu: + Shunobon, Shunobon
    {10, 396, {977294u, 977294u, 482715u}, "Two weights, one hammer"},   // 2 Ippon-Datara, 2 Konaki-Jiji, 2 One-eyed Oni: + Konaki-Jiji, Konaki-Jiji, One-eyed Oni
    {10, 410, {977294u, 977294u, 482715u}, "Stones that cry for the giant"},   // 2 Ippon-Datara, 2 Konaki-Jiji, 2 One-eyed Oni: + Konaki-Jiji, Konaki-Jiji, One-eyed Oni
    {10, 577, {955921u, 271157u, 193768u, 505853u, 717003u, 262925u}, "Powder behind the spears"},   // 4 Ninja Yoki, 6 Ninja, 6 Shogunate Soldier: + Alchemist, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    // Kyoto west, the closed quarter
    {10, 580, {854502u, 380413u, 717003u, 271157u, 262925u, 505853u}, "The seal and the great sword"},   // 3 Wild Dog, 1 Skeleton Warrior, 9 Shogunate Soldier: + Onmyo Mage, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the oni bridge
    {10, 585, {271157u, 193768u}, "A long reach"},   // 2 Ninja Yoki, 2 Thorned Gaki, 6 Ninja, 4 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier
    // Kyoto west, the closed quarter
    {10, 596, {168877u, 268122u}, "A knife"},   // 3 Wild Dog, 6 Shogunate Soldier: + Ninja, Ninja
    // Kyoto, the sinking field
    {10, 148, {977294u, 977294u, 352684u, 929389u}, "A child cries in the mine"},   // 4 Ippon-Datara, 2 Dweller, 2 Konaki-Jiji: + Konaki-Jiji, Konaki-Jiji, Ippon-Datara, Dweller
    // Kyoto, the oni bridge
    {10, 152, {482715u, 977294u, 977294u}, "The giant shepherd"},   // 2 Gaki: + One-eyed Oni, Konaki-Jiji, Konaki-Jiji
    // Kyoto, the sinking field
    {10, 159, {149808u, 460253u, 460253u}, "Fire over the oiled field"},   // 1 Skeleton Warrior, 1 Yagyo Soldier: + Abura-sumashi, Wheelmonk, Wheelmonk
    {10, 269, {714984u, 572468u, 929389u}, "Escaped from the workshop"},   // 1 Dweller, 1 Ninja Yoki: + Aberrant Soldier, Koroka, Dweller
    {10, 275, {429222u, 536709u, 536709u}, "A voice in the mine"},   // 3 Dweller: + Ubume, Kyokotsu, Kyokotsu
    {10, 278, {512025u, 859974u, 534403u, 403097u}, "The wall of mud"},   // 5 Dweller: + Doronyudo, Gamatsuki, Dweller, Dweller
    {10, 281, {774101u, 859974u, 112396u}, "The lake looks back"},   // 1 Lesser Umi-bozu: + Garappa, Gamatsuki, Lesser Umi-bozu
    // Kyoto west, the closed quarter
    {10, 282, {97403u, 281442u, 403097u}, "The cellar"},   // nobody the tables know: + Tesso, Akaname, Dweller
    // Kyoto, the oni bridge
    {10, 291, {697167u, 863061u, 863061u}, "The hag's strays"},   // 2 Wild Dog: + Sunakake-baba, Yamanba, Yamanba
    {10, 294, {859974u, 859974u, 553568u, 757531u}, "Thirsty dogs"},   // 2 Wild Dog, 1 Kappa: + Gamatsuki, Gamatsuki, Kappa, Kappa
    // Kyoto west, the closed quarter
    {10, 300, {109203u, 682367u, 340807u}, "The court of the ape king"},   // 5 Gaki: + Enki, Shunobon, Shunobon
    {10, 303, {149808u, 460253u, 257993u}, "Fire and oil"},   // nobody the tables know: + Abura-sumashi, Wheelmonk, Yagyo Soldier
    // Kyoto, the oni bridge
    {10, 306, {999088u, 163259u, 690227u}, "Slow fists, numb legs, burning air"},   // nobody the tables know: + Yoki, Red Kappa, Bakegani
    // Kyoto, the sinking field
    {10, 372, {707465u, 26204u, 977294u}, "The front of the parade"},   // 1 Konaki-Jiji, 1 Shunobon: + Yagyo Soldier, Karakasa Umbrella, Konaki-Jiji
    {10, 375, {460253u, 460253u, 977294u}, "Try to dodge with him on your back"},   // 2 Gaki, 1 Konaki-Jiji, 1 One-eyed Imp: + Wheelmonk, Wheelmonk, Konaki-Jiji
    // Kyoto, the oni bridge
    {10, 394, {163259u, 163259u, 999088u, 784697u}, "Slow fists, numb legs"},   // 1 Gaki, 1 Yoki: + Red Kappa, Red Kappa, Yoki, Thorned Gaki
    // Kyoto, the sinking field
    {10, 395, {149808u, 460253u, 621270u}, "The lantern seller"},   // 2 Shunobon: + Abura-sumashi, Wheelmonk, Shunobon
    // Kyoto, the oni bridge
    {10, 398, {482715u, 340807u, 403097u}, "Too big for the tunnel"},   // 1 Dweller: + One-eyed Oni, Shunobon, Dweller
    // Kyoto west, the closed quarter
    {10, 400, {955921u, 168877u, 268122u, 226987u}, "Bombs from the back, knives from the side"},   // 1 Gaki, 1 Yagyo Soldier, 2 Shinsengumi Member: + Alchemist, Ninja, Ninja, Ninja
    {10, 404, {149808u, 383854u, 597530u}, "Slippery stones, sharp teeth"},   // 2 Gaki: + Abura-sumashi, Ninja Yoki, Ninja Yoki
    {10, 406, {345505u, 931704u, 268122u, 226987u}, "The master and his shadows"},   // 5 Shinsengumi Member: + Yagyo Soldier, Ninja, Ninja, Ninja
    {10, 408, {714984u, 572468u, 443136u, 242572u}, "Dug up and used again"},   // 2 Skeleton Warrior: + Aberrant Soldier, Koroka, Koroka, Skeleton Warrior
    {10, 412, {766716u, 682367u}, "Smoke first"},   // 2 Shunobon, 1 Gaki, 1 Ippon-Datara: + Takurobi, Shunobon
    // Kyoto, the sinking field
    {10, 460, {429222u, 112396u}, "Her scream covers the steps"},   // 1 Dweller, 1 Ninja Yoki: + Ubume, Lesser Umi-bozu
    // Kyoto, the oni bridge
    {10, 480, {999088u, 597530u, 690227u}, "The ambush of the brothers"},   // nobody the tables know: + Yoki, Ninja Yoki, Bakegani
    // Kyoto west, the closed quarter
    {10, 482, {97403u, 534403u, 403097u}, "Rats and the starving"},   // 2 Gaki: + Tesso, Dweller, Dweller
    {10, 484, {109203u, 784697u}, "The fair is over"},   // 2 Shunobon, 1 Gaki: + Enki, Thorned Gaki
    {10, 487, {410613u, 863061u, 863061u}, "Dogs of the battlefield"},   // 2 Skeleton Warrior, 1 Shogunate Soldier: + Yamainu, Yamanba, Yamanba
    // Kyoto, the sinking field
    {10, 497, {929389u, 977294u, 977294u, 352684u}, "One more digs"},   // 4 Ippon-Datara, 2 Dweller, 2 Konaki-Jiji: + Dweller, Konaki-Jiji, Konaki-Jiji, Ippon-Datara
    {10, 498, {27859u, 403097u}, "One leg, one blow"},   // 2 Dweller, 2 Ippon-Datara, 2 One-eyed Oni: + Ippon-Datara, Dweller
    {10, 499, {439646u, 26204u, 553568u}, "The snare"},   // 1 Ippon-Datara: + Karakasa Umbrella, Karakasa Umbrella, Kappa
    {10, 500, {149808u, 553568u}, "One spark is enough"},   // 1 Ippon-Datara, 1 Ubume: + Abura-sumashi, Kappa
    {10, 502, {970966u, 26204u, 439646u}, "Up, down, gone"},   // 1 Ninja Yoki: + Karasu Tengu, Karakasa Umbrella, Karakasa Umbrella
    {10, 505, {163259u, 757531u}, "Watch the numb hands"},   // 1 Ippon-Datara, 1 Ubume: + Red Kappa, Kappa
    {10, 509, {97403u, 460253u}, "Even the rats run"},   // 5 Dweller, 2 Wheelmonk: + Tesso, Wheelmonk
    // Kyoto west, the closed quarter
    {10, 551, {955921u, 268425u, 871444u}, "He pays them"},   // 1 Yasha, 1 Outlaw: + Alchemist, Rogue, Outlaw
    {10, 558, {97403u, 534403u, 534403u}, "Filth"},   // 2 Akaname: + Tesso, Dweller, Dweller
    // Kyoto, the sinking field
    {10, 570, {774101u, 163259u, 163259u}, "Drowned soldiers"},   // 1 Skeleton Warrior: + Garappa, Red Kappa, Red Kappa
    // Kyoto west, the closed quarter
    {10, 578, {831642u, 831642u, 357327u, 27859u}, "He forged their swords"},   // 6 Skeleton Warrior, 4 One-eyed Imp, 2 Ippon-Datara, 1 Shinsengumi Member: + Skeleton Warrior, Skeleton Warrior, One-eyed Imp, Ippon-Datara
    {10, 581, {955921u, 912389u, 505853u, 271157u}, "Smoke, and an axe comes out of it"},   // 2 Gaki, 2 Wild Dog, 1 Ippon-Datara, 5 Shogunate Soldier: + Alchemist, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the oni bridge
    {10, 582, {243822u, 682367u, 629808u}, "The giant is the bait"},   // 1 Ninja Yoki, 1 Thorned Gaki: + One-eyed Oni, Shunobon, Thorned Gaki
    // Kyoto west, the closed quarter
    {10, 583, {931704u, 646459u, 192469u, 993311u, 97634u}, "He binds you, they cut"},   // 1 Enki, 1 Ninja Yoki, 7 Shinsengumi Member: + Ninja, Ninja, Onmyo Mage, Shinsengumi Member, Shinsengumi Member
    // Kyoto, the oni bridge
    {10, 584, {597530u, 383854u, 663148u}, "Fast, faster"},   // 4 Gaki: + Ninja Yoki, Ninja Yoki, Flying Bolt
    // Kyoto west, the closed quarter
    {10, 586, {534403u, 109203u}, "One more digs"},   // 1 Dweller, 1 Enki, 1 Kappa: + Dweller, Enki
    // Kyoto, the sinking field
    {10, 587, {429222u, 163259u, 163259u}, "The drowned mother"},   // 1 Lesser Umi-bozu, 1 Yagyo Soldier: + Ubume, Red Kappa, Red Kappa
    // Kyoto, the oni bridge
    {10, 588, {999088u, 429222u}, "Something heavy comes"},   // 2 Gaki: + Yoki, Ubume
    // Kyoto, the sinking field
    {10, 589, {955921u, 993311u, 160943u, 375229u}, "Smoke, and an axe comes out of it"},   // 3 Shinsengumi Member, 2 Shogunate Soldier: + Alchemist, Shinsengumi Member, Shinsengumi Member, Shinsengumi Member
    // Kyoto west, the closed quarter
    {10, 590, {854502u, 912389u, 125223u, 717003u}, "The ritual and its axe"},   // 1 Lesser Umi-bozu, 2 Shogunate Soldier: + Onmyo Mage, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the oni bridge
    {10, 591, {530144u, 243822u}, "Out of the reeds"},   // 1 Kappa, 1 Ninja Yoki, 1 One-eyed Oni: + Ninja Yoki, One-eyed Oni
    {10, 593, {970966u, 597530u, 383854u, 784697u}, "Look up, and they bite"},   // 1 Thorned Gaki: + Karasu Tengu, Ninja Yoki, Ninja Yoki, Thorned Gaki
    {10, 594, {272983u, 163259u, 163259u}, "Who lives on the drowned"},   // 3 Gaki: + Garappa, Red Kappa, Red Kappa
    // Kyoto, the sinking field
    {10, 595, {646459u, 226987u, 160943u}, "Three quick ones"},   // 1 Lesser Umi-bozu, 1 Yagyo Soldier, 3 Shinsengumi Member: + Ninja, Ninja, Shinsengumi Member
    // Kyoto, the oni bridge
    {10, 598, {149808u, 578081u, 877853u}, "Oil, sparks and hungry mouths"},   // 2 Thorned Gaki: + Abura-sumashi, Oni-bi, Oni-bi
    // Kyoto, the sinking field
    {10, 655, {149808u, 460253u, 977294u}, "Fire and oil"},   // nobody the tables know: + Abura-sumashi, Wheelmonk, Konaki-Jiji
    // Kyoto west, the closed quarter
    {10, 678, {352684u, 26204u, 553568u}, "The forge"},   // nobody the tables know: + Ippon-Datara, Karakasa Umbrella, Kappa
    // Kyoto, the oni bridge
    {10, 899, {257993u, 663148u, 929389u}, "The parade rests here"},   // nobody the tables know: + Yagyo Soldier, Flying Bolt, Dweller
    // Kyoto west, the closed quarter
    {10, 905, {742079u, 375229u, 160943u}, "The rite is guarded"},   // 1 Dweller, 1 Shinsengumi Member: + Onmyo Mage, Shinsengumi Member, Shinsengumi Member
    {10, 906, {345505u, 717003u}, "The Yagyu guest"},   // 1 Lesser Umi-bozu, 1 Wild Dog, 4 Shogunate Soldier: + Yagyo Soldier, Shogunate Soldier
    {10, 1201, {999088u, 383854u, 530144u}, "The unpaid bill"},   // 1 Akaname: + Yoki, Ninja Yoki, Ninja Yoki
    {10, 1202, {345505u, 271157u, 193768u}, "The Yagyu school"},   // 1 Shogunate Soldier: + Yagyo Soldier, Shogunate Soldier, Shogunate Soldier
    {10, 1204, {912389u, 271157u, 193768u}, "They hold you, he breaks you"},   // 1 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    {10, 1205, {97403u, 281442u, 281442u}, "Vermin of one cellar"},   // 1 Gaki: + Tesso, Akaname, Akaname
    {10, 1206, {193768u, 125223u}, "The line and its sergeant"},   // 1 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier
    {10, 1207, {188177u, 306199u, 47997u}, "He sits behind them"},   // 1 Kappa, 1 Outlaw, 1 Shogunate Soldier: + Onmyo Mage, Rogue, Rogue
    {10, 1215, {27859u, 521334u}, "One leg, one blow"},   // 2 Gaki: + Ippon-Datara, Tsurara-onna
    // Kyoto, the oni bridge
    {10, 1222, {999088u, 530144u, 597530u}, "Two brothers and their dogs"},   // 1 Gaki: + Yoki, Ninja Yoki, Ninja Yoki
    {10, 1228, {663148u, 621270u, 663148u}, "A flash, then the blade"},   // 1 Ninja Yoki: + Flying Bolt, Shunobon, Flying Bolt
    // Kyoto, the sinking field
    {10, 1241, {859974u, 163259u}, "Water in the pit"},   // 2 Dweller: + Gamatsuki, Red Kappa
    {10, 1242, {272983u, 163259u, 163259u}, "The old river god"},   // 1 Lesser Umi-bozu, 1 Ubume: + Garappa, Red Kappa, Red Kappa
    {10, 1243, {560912u, 163259u}, "The lord of the ferry"},   // 1 Lesser Umi-bozu, 1 Ubume: + Yasha, Red Kappa
    {10, 1246, {766716u, 536709u, 536709u}, "The warlord behind the smoke"},   // 1 Shunobon, 1 Yasha: + Takurobi, Kyokotsu, Kyokotsu
    // Kyoto west, the closed quarter
    {10, 1333, {240622u, 79485u}, "Fire from behind"},   // 1 Shinsengumi Member: + Alchemist Soldier, Shinsengumi Member
    // Heian, the river of shells
    {11, 335, {646459u, 268122u, 416882u, 479721u, 277309u, 27700u}, "He binds you, they cut"},   // 3 Oni-bi, 2 One-eyed Oni, 2 Shunobon, 11 Kamakura Warrior: + Ninja, Ninja, Onmyo Mage, Kamakura Warrior, Kamakura Warrior, Kamakura Warrior
    {11, 340, {457404u, 309651u}, "The butcher and his boys"},   // 2 Enki, 2 One-eyed Oni, 1 Gaki, 1 Karakasa Umbrella, 9 Kamakura Warrior, 7 Onmyo Mage: + Kamakura Warrior, Kamakura Warrior
    {11, 0, {149808u, 578081u, 460253u}, "Oil on the axle"},   // 1 Wheelmonk: + Abura-sumashi, Oni-bi, Wheelmonk
    {11, 9, {52104u, 875240u, 875240u, 553568u}, "Shell, shot and grip"},   // 2 Bakegani, 1 Kappa: + Bakegani, Nure-onna, Nure-onna, Kappa
    {11, 10, {109203u, 340807u, 621270u}, "The ape's fools"},   // 1 One-eyed Imp: + Enki, Shunobon, Shunobon
    {11, 11, {707465u, 26204u, 460253u}, "Children run ahead of the parade"},   // 1 One-eyed Imp, 1 Wheelmonk: + Yagyo Soldier, Karakasa Umbrella, Wheelmonk
    {11, 13, {859974u, 859974u}, "The giant's soup"},   // 2 One-eyed Oni, 1 Mikoshi Nyudo: + Gamatsuki, Gamatsuki
    {11, 14, {653829u, 530144u, 143228u, 530144u}, "The joker"},   // 4 One-eyed Imp, 2 Ninja Yoki, 2 Oni-bi: + One-eyed Imp, Ninja Yoki, Oni-bi, Ninja Yoki
    {11, 17, {272983u, 859974u, 690227u}, "The old harbour"},   // 2 Bakegani: + Garappa, Gamatsuki, Bakegani
    {11, 18, {482715u, 653829u}, "The ground shakes"},   // 2 One-eyed Imp, 2 Oni-bi, 1 One-eyed Oni: + One-eyed Oni, One-eyed Imp
    {11, 19, {553568u, 553568u}, "The river is near"},   // 2 One-eyed Imp, 1 Kappa, 1 One-eyed Oni: + Kappa, Kappa
    {11, 211, {512025u, 859974u, 859974u, 6837u}, "The mud flat"},   // 4 Bakegani: + Doronyudo, Gamatsuki, Gamatsuki, Bakegani
    {11, 266, {324626u, 324626u, 416882u}, "Spears under seals"},   // 1 Enki, 1 Shunobon, 6 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior, Onmyo Mage
    {11, 333, {168877u, 931704u, 277309u, 179841u}, "Night attack: two shadows and a door breaker"},   // 1 Enki, 1 Shunobon, 4 Kamakura Warrior: + Ninja, Ninja, Kamakura Warrior, Kamakura Warrior
    {11, 334, {163259u, 163259u, 553568u}, "Numb below the giant"},   // 1 Bakegani, 1 Kappa, 1 One-eyed Oni: + Red Kappa, Red Kappa, Kappa
    {11, 336, {315139u, 270192u, 621270u, 315139u}, "The wall"},   // 3 Bakegani, 3 Crucible Wasp, 2 Shunobon, 2 Kamakura Warrior: + Bakegani, Crucible Wasp, Shunobon, Bakegani
    {11, 337, {386349u, 270192u, 386349u, 315139u}, "A face at the wrong moment"},   // 9 Crucible Wasp, 8 Shunobon, 7 Bakegani: + Shunobon, Crucible Wasp, Shunobon, Bakegani
    {11, 338, {163259u, 163259u, 315139u}, "You wait at the shell, they numb you"},   // 3 Crucible Wasp, 2 Bakegani: + Red Kappa, Red Kappa, Bakegani
    {11, 339, {83158u, 83158u}, "One more mouth"},   // 5 Bakegani, 3 Crucible Wasp, 3 Thorned Gaki: + Thorned Gaki, Thorned Gaki
    {11, 341, {272983u, 859974u, 553568u}, "Everything in this pond"},   // 1 Bakegani, 1 Kappa: + Garappa, Gamatsuki, Kappa
    {11, 343, {272983u, 875240u, 553568u}, "The lord of the river and his singer"},   // 1 Kappa: + Garappa, Nure-onna, Kappa
    {11, 344, {270192u, 315139u, 83158u}, "A few stings"},   // 3 Bakegani, 2 Crucible Wasp, 2 Thorned Gaki: + Crucible Wasp, Bakegani, Thorned Gaki
    {11, 345, {530144u, 112396u}, "Jokers, then knives"},   // 2 One-eyed Imp, 1 Lesser Umi-bozu, 1 Ninja Yoki: + Ninja Yoki, Lesser Umi-bozu
    {11, 346, {766716u, 621270u, 386349u}, "The smoke has a face"},   // 1 Mikoshi Nyudo, 1 One-eyed Oni: + Takurobi, Shunobon, Shunobon
    {11, 607, {875240u, 929389u}, "She shoots from the back"},   // 1 Lesser Umi-bozu, 1 One-eyed Oni: + Nure-onna, Dweller
    {11, 1252, {149808u, 482715u}, "He knocked the lamp over"},   // 2 Oni-bi, 1 One-eyed Oni: + Abura-sumashi, One-eyed Oni
    {11, 1266, {272983u, 553568u}, "He rules the water"},   // 1 Crucible Wasp, 1 Shunobon: + Garappa, Kappa
    // Side mission: the hound's grave
    {13, 54, {521334u, 863061u, 863061u, 521334u}, "The frozen village"},   // 29 Grudge Spirit: + Tsurara-onna, Yamanba, Yamanba, Tsurara-onna
    {13, 271, {859974u, 859974u, 163259u, 163259u}, "Drowned in the pond"},   // 19 Grudge Spirit: + Gamatsuki, Gamatsuki, Red Kappa, Red Kappa
    {13, 272, {863061u, 697167u}, "The hag of the place"},   // 2 Yamainu: + Yamanba, Sunakake-baba
    {13, 273, {279367u, 766716u, 766716u}, "The buried village"},   // 7 Grudge Spirit: + Doronyudo, Takurobi, Takurobi
    {13, 274, {410613u, 863061u, 863061u}, "Who feeds the dogs"},   // 3 Wild Dog: + Yamainu, Yamanba, Yamanba
    {13, 279, {970966u}, "Look up"},   // 1 Grudge Spirit, 1 Nure-onna: + Karasu Tengu
    {13, 280, {530144u, 597530u}, "Dogs first, blades after"},   // 3 Wild Dog, 1 Grudge Spirit: + Ninja Yoki, Ninja Yoki
    {13, 663, {512025u}, "The mud stands up"},   // 10 Grudge Spirit: + Doronyudo
    {13, 1196, {445093u}, "He gives the orders"},   // 1 Grudge Spirit: + Magatsu Warrior
    // Battle scroll F, the court
    {14, 665, {27700u, 870037u}, "The officer and his axe"},   // 1 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior
    {14, 166, {27700u, 952527u, 226987u}, "The duel is a trap"},   // 1 Fuku Kappa, 1 Kamakura Warrior: + Kamakura Warrior, Ninja, Ninja
    {14, 179, {774101u, 553568u}, "The father looks after him"},   // 1 Fuku Kappa: + Garappa, Kappa
    {14, 189, {457404u, 268122u, 646459u}, "A door breaker and two thieves"},   // 1 Kamakura Warrior: + Kamakura Warrior, Ninja, Ninja
    {14, 348, {324626u, 870037u, 479721u}, "Reach first, then weight"},   // 2 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior, Kamakura Warrior
    {14, 349, {931704u, 12014u, 416882u}, "He binds you, they cut"},   // 1 Kamakura Warrior: + Ninja, Ninja, Onmyo Mage
    {14, 350, {698145u, 646459u, 952527u}, "Look at the odachi, die by the knives"},   // 1 Outlaw, 1 Rogue: + Rebel Ronin, Ninja, Ninja
    {14, 351, {344876u, 478292u, 47997u}, "One long, two short"},   // 1 Fuku Kappa, 1 Outlaw: + Rogue, Rogue, Rogue
    {14, 353, {836952u, 48041u, 478292u}, "Two great swords, one narrow road"},   // 1 Fuku Kappa, 1 Kamakura Warrior, 1 Rogue: + Rebel Ronin, Rebel Ronin, Rogue
    {14, 354, {192469u, 47997u, 871444u}, "The ritual and its axe"},   // 1 Outlaw, 1 Rogue: + Onmyo Mage, Rogue, Outlaw
    {14, 356, {226987u, 268122u}, "A knife"},   // 1 Outlaw, 1 Rogue: + Ninja, Ninja
    {14, 359, {324626u, 479721u}, "A long reach"},   // 1 Fuku Kappa, 2 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior
    {14, 360, {478292u, 479718u, 56972u}, "Two pairs of blades, one spear that holds you"},   // 1 Fuku Kappa, 2 Kamakura Warrior, 2 Rogue: + Rogue, Rogue, Rogue
    {14, 362, {479718u, 47997u}, "Fast hands, heavy hands"},   // 1 Fuku Kappa, 1 Outlaw: + Rogue, Rogue
    {14, 364, {457404u}, "The door breaker"},   // 1 Fuku Kappa, 2 Kamakura Warrior: + Kamakura Warrior
    {14, 366, {416882u, 306199u}, "The seal master"},   // 1 Outlaw: + Onmyo Mage, Rogue
    {14, 369, {268122u, 646459u, 277309u}, "Night attack: two shadows and a door breaker"},   // 2 Kamakura Warrior: + Ninja, Ninja, Kamakura Warrior
    {14, 373, {457404u, 324626u, 479721u}, "They hold you, he breaks you"},   // 1 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior, Kamakura Warrior
    {14, 377, {27700u}, "A clean cut"},   // 1 Fuku Kappa, 2 Kamakura Warrior: + Kamakura Warrior
    {14, 378, {698145u}, "The great sword"},   // 2 Kamakura Warrior, 2 Rogue: + Rebel Ronin
    {14, 685, {560912u, 597530u}, "The warlord wants it too"},   // 1 Fuku Kappa: + Yasha, Ninja Yoki
    {14, 688, {27700u, 324626u, 479721u}, "The officer behind his spears"},   // 1 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior, Kamakura Warrior
    // Edo Castle, the prison
    {15, 616, {460253u, 460253u, 773211u}, "The burning pyre carts"},   // 4 Jailer Oni, 4 Skeleton Warrior: + Wheelmonk, Wheelmonk, Skeleton Warrior
    {15, 617, {773211u, 773211u, 536709u, 536709u}, "The prison yard"},   // 7 Jailer Oni, 5 Skeleton Warrior: + Skeleton Warrior, Skeleton Warrior, Kyokotsu, Kyokotsu
    {15, 618, {445093u, 536709u}, "The captain of the grave"},   // 1 Jailer Oni, 1 Skeleton Warrior: + Magatsu Warrior, Kyokotsu
    {15, 620, {530144u, 597530u, 773211u}, "Escaped prisoners"},   // 7 Jailer Oni, 5 Skeleton Warrior: + Ninja Yoki, Ninja Yoki, Skeleton Warrior
    // Edo, the toxic hills
    {16, 67, {859974u, 859974u}, "The flooded trench"},   // 2 Magatsu Warrior, 2 Skeleton Warrior: + Gamatsuki, Gamatsuki
    {16, 70, {460253u, 460253u}, "Carts of the oni camp"},   // 2 Magatsu Warrior, 2 Yoki: + Wheelmonk, Wheelmonk
    {16, 88, {149808u, 143228u}, "An oni, a lamp, a puddle of oil"},   // 2 Yoki: + Abura-sumashi, Oni-bi
    {16, 94, {560912u, 597530u}, "Old soldiers, a new warlord"},   // 2 Ninja Yoki, 2 Skeleton Warrior: + Yasha, Ninja Yoki
    {16, 531, {863061u, 863061u, 772215u}, "The spinners"},   // 4 Spider, 2 Biwa Boku-boku: + Yamanba, Yamanba, Spider
    // Edo north, the workshop of hell
    {16, 532, {766841u, 952527u, 268122u, 664083u, 315104u, 863964u}, "The knight draws your eyes"},   // 2 Ippon-Datara, 2 Ninja Yoki, 8 Alchemist, 6 Yagyo Soldier: + Black Knight, Ninja, Ninja, Rebel Ronin, Rebel Ronin, Rebel Ronin
    // Edo, the toxic hills
    {16, 533, {859974u, 859974u}, "The warlord crosses the marsh"},   // 3 Shunobon, 2 Yasha: + Gamatsuki, Gamatsuki
    {16, 538, {528612u, 528612u}, "The web of the warlord"},   // 4 Oni-bi, 4 Yasha: + Spider, Spider
    // Edo north, the workshop of hell
    {16, 539, {714984u, 443136u}, "The laboratory"},   // 4 Ippon-Datara, 8 Alchemist: + Aberrant Soldier, Koroka
    // Edo, the toxic hills
    {16, 544, {977294u, 977294u, 877853u}, "Will-o'-the-wisps and a crying child"},   // 2 Oni-bi, 2 Shunobon: + Konaki-Jiji, Konaki-Jiji, Oni-bi
    {16, 545, {27859u, 877853u}, "Sparks of the forge"},   // 2 Karakasa Umbrella, 2 Oni-bi: + Ippon-Datara, Oni-bi
    {16, 547, {597530u, 383854u}, "The tongue holds you, the blade does not wait"},   // 2 Karakasa Umbrella, 2 Shunobon: + Ninja Yoki, Ninja Yoki
    // Edo north, the workshop of hell
    {16, 71, {536709u, 536709u, 460253u}, "Bones under the wheel"},   // 3 Skeleton Warrior, 3 Wheelmonk: + Kyokotsu, Kyokotsu, Wheelmonk
    {16, 73, {149808u, 877853u, 295344u}, "Stones, oil, fire"},   // 1 Nozuchi, 1 Yamabiko: + Abura-sumashi, Oni-bi, Yamabiko
    {16, 75, {97403u, 356127u, 112396u}, "Below the drain"},   // 2 Lesser Umi-bozu: + Tesso, Akaname, Lesser Umi-bozu
    // Edo, the toxic hills
    {16, 76, {912932u, 109203u, 875240u}, "He leaps where the stones land"},   // 4 Yamabiko, 2 Nure-onna, 1 Enki: + Yamabiko, Enki, Nure-onna
    // Edo north, the workshop of hell
    {16, 77, {383854u, 530144u, 697167u}, "Rolled over, run down"},   // 1 Nozuchi: + Ninja Yoki, Ninja Yoki, Sunakake-baba
    // Edo, the toxic hills
    {16, 78, {970966u, 912932u, 912932u}, "The bird above the pond"},   // 3 Gamatsuki, 1 Alchemist: + Karasu Tengu, Yamabiko, Yamabiko
    // Edo north, the workshop of hell
    {16, 79, {977294u, 977294u, 707465u, 460253u}, "Too heavy to jump"},   // 4 Wheelmonk, 2 Crucible Wasp, 2 Konaki-Jiji, 2 Yagyo Soldier: + Konaki-Jiji, Konaki-Jiji, Yagyo Soldier, Wheelmonk
    // Edo, the toxic hills
    {16, 80, {528612u, 528612u, 553568u}, "The nest in the hollow tree"},   // 2 Nozuchi: + Spider, Spider, Kappa
    {16, 81, {766716u, 766716u, 859974u}, "Fumes and fire"},   // 3 Gamatsuki, 3 Skeleton Warrior, 1 Alchemist: + Takurobi, Takurobi, Gamatsuki
    {16, 82, {410613u, 863061u, 863061u}, "The echo gives you away"},   // 1 Yamabiko: + Yamainu, Yamanba, Yamanba
    {16, 89, {572983u, 863061u, 429222u}, "The green hell"},   // nobody the tables know: + Nozuchi, Yamanba, Ubume
    // Edo north, the workshop of hell
    {16, 90, {279367u, 242572u}, "The mud stands up"},   // 4 Skeleton Warrior, 4 Wheelmonk: + Doronyudo, Skeleton Warrior
    // Edo, the toxic hills
    {16, 92, {536709u, 536709u, 912932u, 343233u}, "Bones on the path"},   // 3 Yamabiko, 1 Crucible Wasp: + Kyokotsu, Kyokotsu, Yamabiko, Crucible Wasp
    {16, 96, {6837u, 875240u, 52104u}, "Two walls and a sling"},   // 1 Tesso, 1 Yamabiko: + Bakegani, Nure-onna, Bakegani
    {16, 97, {115893u, 536709u, 536709u}, "The ground gives them back"},   // 4 Skeleton Warrior: + Waira, Kyokotsu, Kyokotsu
    {16, 100, {97403u, 356127u, 281442u}, "The cellar of the pharmacy"},   // 1 Gamatsuki, 1 Alchemist: + Tesso, Akaname, Akaname
    // Edo north, the workshop of hell
    {16, 101, {143228u, 578081u, 460253u}, "The burning road"},   // 2 Wheelmonk, 1 Kappa: + Oni-bi, Oni-bi, Wheelmonk
    // Edo, the toxic hills
    {16, 103, {774101u, 859974u, 859974u}, "The mountain lake"},   // 4 Yamabiko: + Garappa, Gamatsuki, Gamatsuki
    // Edo north, the workshop of hell
    {16, 104, {149808u, 460253u, 460253u}, "The lantern seller"},   // 1 Crucible Wasp, 1 Shunobon: + Abura-sumashi, Wheelmonk, Wheelmonk
    {16, 131, {352684u, 877853u, 443136u}, "He works for them"},   // 1 Koroka, 1 Alchemist: + Ippon-Datara, Oni-bi, Koroka
    {16, 140, {460253u, 460253u, 773211u}, "The burning pyre carts"},   // 4 Yamainu, 2 Skeleton Warrior: + Wheelmonk, Wheelmonk, Skeleton Warrior
    {16, 142, {149808u, 460253u, 460253u}, "Fire over the oiled field"},   // 2 Skeleton Warrior: + Abura-sumashi, Wheelmonk, Wheelmonk
    {16, 143, {766716u, 383854u, 383854u}, "Something big in the smoke"},   // 1 Yoki: + Takurobi, Ninja Yoki, Ninja Yoki
    {16, 144, {714984u, 572468u, 443136u}, "An oni and a failure"},   // 1 Yoki: + Aberrant Soldier, Koroka, Koroka
    {16, 385, {536709u, 766716u, 536709u}, "Do not turn your back"},   // 1 Koroka, 1 Alchemist: + Kyokotsu, Takurobi, Kyokotsu
    {16, 443, {530144u, 328716u}, "Two brothers, one quick"},   // 4 Skeleton Warrior, 2 Ninja Yoki, 2 Yoki: + Ninja Yoki, Skeleton Warrior
    {16, 446, {714984u, 443136u, 443136u}, "The smith's failure"},   // 1 Akaname, 1 Ippon-Datara: + Aberrant Soldier, Koroka, Koroka
    {16, 450, {460253u, 460253u, 112396u}, "Fire on the water"},   // 1 Crucible Wasp, 1 Enki, 1 Lesser Umi-bozu: + Wheelmonk, Wheelmonk, Lesser Umi-bozu
    // Edo, the toxic hills
    {16, 528, {163259u, 163259u, 912932u}, "The mountain stream"},   // 2 Yamabiko, 1 Bakegani: + Red Kappa, Red Kappa, Yamabiko
    {16, 529, {714984u, 528612u, 17288u}, "The runaway experiment"},   // 1 Itsumade, 1 Alchemist: + Aberrant Soldier, Spider, Spider
    {16, 534, {859974u, 859974u, 97403u}, "They march through the pond"},   // 4 Gamatsuki, 4 Tesso, 3 Itsumade, 4 Yagyo Soldier: + Gamatsuki, Gamatsuki, Tesso
    // Edo north, the workshop of hell
    {16, 536, {316202u, 353008u}, "The line and its sergeant"},   // 2 Alchemist: + Rebel Ronin, Rebel Ronin
    // Edo, the toxic hills
    {16, 537, {250251u, 597530u, 530144u}, "The crow picks the bones"},   // 2 Kyokotsu: + Karasu Tengu, Ninja Yoki, Ninja Yoki
    // Edo north, the workshop of hell
    {16, 540, {279367u, 773211u, 766716u, 773211u}, "The rice field rises"},   // 8 Skeleton Warrior: + Doronyudo, Skeleton Warrior, Takurobi, Skeleton Warrior
    {16, 542, {27859u, 439646u, 439646u}, "Held down for the hammer"},   // 1 Gaki, 1 Lesser Umi-bozu: + Ippon-Datara, Karakasa Umbrella, Karakasa Umbrella
    {16, 543, {429222u, 429222u}, "The hound at the grave"},   // 4 Skeleton Warrior, 4 Yamainu: + Ubume, Ubume
    // Edo, the toxic hills
    {16, 546, {875240u, 572983u}, "She shoots from the back"},   // 1 Gamatsuki, 1 Kyokotsu: + Nure-onna, Nozuchi
    {16, 548, {663148u, 534403u}, "The storm sits here"},   // 1 Itsumade: + Flying Bolt, Dweller
    // Edo north, the workshop of hell
    {16, 1182, {560912u, 383854u, 530144u}, "He has the lamps carried"},   // 1 Koroka: + Yasha, Ninja Yoki, Ninja Yoki
    {16, 1237, {560912u, 530144u, 530144u}, "He has it played for him"},   // 1 Biwa Boku-boku, 1 Crucible Wasp: + Yasha, Ninja Yoki, Ninja Yoki
    {16, 1238, {766716u, 386349u}, "The tea house"},   // 1 Biwa Boku-boku, 1 Enki: + Takurobi, Shunobon
    // Edo, the toxic hills
    {16, 1249, {250251u, 912932u, 295344u}, "He fishes from above"},   // 1 Lesser Umi-bozu: + Karasu Tengu, Yamabiko, Yamabiko
    {16, 1251, {445093u, 553568u}, "The captain is still here"},   // 1 Ubume: + Magatsu Warrior, Kappa
    {16, 1253, {572983u, 460253u}, "He rolls through all of you"},   // 1 Nure-onna, 1 Yamabiko: + Nozuchi, Wheelmonk
    {16, 1254, {863061u, 977294u}, "She was sharpening them"},   // 1 Tesso, 1 Yamabiko: + Yamanba, Konaki-Jiji
    {16, 1256, {999088u, 534403u}, "The oni at the back"},   // 1 Gamatsuki: + Yoki, Dweller
    // Side mission: the burning laboratory
    {17, 107, {48041u, 97344u, 412903u, 39499u}, "Slow blade, fast blades"},   // 2 Gaki, 2 Oni-bi, 2 Alchemist, 2 Rebel Ronin: + Rebel Ronin, Rebel Ronin, Rebel Ronin, Rebel Ronin
    {17, 110, {743166u, 168877u, 268122u, 389942u}, "The knight draws your eyes"},   // 1 Aberrant Soldier, 1 Yoki, 5 Rebel Ronin, 2 Alchemist: + Black Knight, Ninja, Ninja, Rebel Ronin
    {17, 111, {272983u, 572468u, 859974u}, "He poisoned the river"},   // 1 Koroka, 3 Alchemist: + Garappa, Koroka, Gamatsuki
    {17, 114, {345505u}, "The swordmaster"},   // 1 Aberrant Soldier, 1 Gaki, 1 Koroka, 5 Rebel Ronin, 4 Alchemist: + Yagyo Soldier
    {17, 117, {977921u}, "Two blades, no pause"},   // 1 Gaki, 1 Oni-bi, 8 Rebel Ronin: + Rebel Ronin
    {17, 129, {955921u, 12014u, 168877u}, "Bombs from the back, knives from the side"},   // 1 Aberrant Soldier, 1 Koroka, 5 Rebel Ronin: + Alchemist, Ninja, Ninja
    {17, 131, {97344u, 977921u, 315104u}, "Two pairs of blades, one spear that holds you"},   // 2 Yoki, 10 Rebel Ronin: + Rebel Ronin, Rebel Ronin, Rebel Ronin
    {17, 382, {743166u}, "The knight from abroad"},   // 2 Gaki, 2 Oni-bi, 2 Yoki, 9 Rebel Ronin, 3 Alchemist: + Black Knight
    {17, 385, {240622u}, "The gunner"},   // 2 Skeleton Warrior, 1 Koroka, 6 Rebel Ronin: + Alchemist Soldier
    {17, 387, {345505u, 97344u}, "The swordmaster teaches"},   // 1 Alchemist: + Yagyo Soldier, Rebel Ronin
    // The hive below Shimabara
    {18, 798, {863061u, 863061u, 528612u}, "Toad soup"},   // 4 Gamatsuki, 4 Spider: + Yamanba, Yamanba, Spider
    {18, 799, {530144u, 597530u, 772215u, 772215u}, "The reeds have knives"},   // 3 Gamatsuki, 2 Spider: + Ninja Yoki, Ninja Yoki, Spider, Spider
    {18, 801, {410613u, 863061u, 863061u, 17288u}, "Driven into the nets"},   // 5 Spider, 2 Yamatai Soldier: + Yamainu, Yamanba, Yamanba, Spider
    {18, 802, {149808u, 597530u, 772215u, 530144u}, "The oiled thread"},   // 12 Spider, 2 Yamatai Soldier: + Abura-sumashi, Ninja Yoki, Spider, Ninja Yoki
    {18, 803, {536709u, 536709u, 343233u}, "Bones in the web"},   // 5 Spider, 2 Crucible Wasp: + Kyokotsu, Kyokotsu, Crucible Wasp
    {18, 805, {115893u, 977294u}, "It comes from below"},   // 12 Spider, 5 Yamatai Soldier: + Waira, Konaki-Jiji
    {18, 811, {97403u, 281442u, 281442u}, "What the swarm lives on"},   // 1 Crucible Wasp: + Tesso, Akaname, Akaname
    {18, 857, {97403u, 281442u, 356127u, 772215u}, "Eight legs, long tongues"},   // 6 Spider: + Tesso, Akaname, Akaname, Spider
    // The tomb of Himiko
    {19, 55, {912932u, 912932u, 274818u, 183574u}, "Guards of the pass"},   // 13 Sentry, 2 Thorned Gaki, 1 Yamatai Soldier: + Yamabiko, Yamabiko, Sentry, Thorned Gaki
    {19, 56, {183574u, 274818u, 183574u}, "The hungry follow"},   // 4 Sentry, 3 Grudge Spirit, 3 Thorned Gaki, 2 Yamatai Soldier: + Thorned Gaki, Sentry, Thorned Gaki
    {19, 57, {274818u}, "He still has orders"},   // 5 Sentry, 4 Grudge Spirit, 2 Lesser Umi-bozu: + Sentry
    {19, 58, {274818u}, "The stone guard"},   // 4 Grudge Spirit, 4 Sentry, 2 Bakegani: + Sentry
    {19, 59, {163259u, 163259u, 274818u}, "The water temple"},   // 6 Grudge Spirit, 5 Sentry, 1 Yamatai Soldier: + Red Kappa, Red Kappa, Sentry
    {19, 60, {429222u, 434889u, 773211u}, "The priestess and her guard"},   // 6 Sentry: + Ubume, Skeleton Warrior, Skeleton Warrior
    {19, 61, {663148u, 434889u, 773211u}, "The shrine that still fights"},   // 9 Sentry, 4 Yamatai Soldier: + Flying Bolt, Skeleton Warrior, Skeleton Warrior
    {19, 62, {714984u}, "What got away"},   // 3 Grudge Spirit, 3 Sentry, 1 Yamatai Soldier: + Aberrant Soldier
    {19, 63, {714984u}, "It should not be alive"},   // 6 Sentry, 2 Gaki, 5 Yamatai Soldier: + Aberrant Soldier
    {19, 64, {536709u, 536709u, 663148u}, "The tomb watch"},   // 5 Sentry: + Kyokotsu, Kyokotsu, Flying Bolt
    {19, 65, {445093u, 536709u}, "The whole grave"},   // nobody the tables know: + Magatsu Warrior, Kyokotsu
    {19, 628, {429222u}, "She sees you first"},   // 4 Sentry: + Ubume
    {19, 632, {714984u, 528612u}, "They tried to wake him"},   // 2 Sentry: + Aberrant Soldier, Spider
    {19, 635, {445093u, 773211u}, "The tomb of the general"},   // 1 Sentry: + Magatsu Warrior, Skeleton Warrior
    {19, 942, {572468u}, "A lamp nobody lit"},   // 3 Sentry, 2 Grudge Spirit: + Koroka
    // Side mission: the alchemist's forge
    {20, 757, {27859u, 877853u, 877853u}, "He works for them"},   // 2 Doronyudo, 2 Grudge Spirit, 2 Ippon-Datara, 2 Oni-bi, 6 Alchemist: + Ippon-Datara, Oni-bi, Oni-bi
    {20, 758, {766716u, 352684u}, "The bellows"},   // 2 Oni-bi, 1 Ippon-Datara, 4 Alchemist, 3 Alchemist Soldier: + Takurobi, Ippon-Datara
    {20, 808, {512025u, 766716u}, "What he called up"},   // 4 Grudge Spirit, 1 Alchemist: + Doronyudo, Takurobi
    {20, 844, {999088u, 443136u, 572468u}, "The bodyguard"},   // 8 Yoki, 6 Grudge Spirit, 3 Alchemist, 3 Alchemist Soldier: + Yoki, Koroka, Koroka
    {20, 845, {443136u, 572468u, 999088u}, "The night shift"},   // 5 Yoki, 2 Grudge Spirit, 3 Alchemist: + Koroka, Koroka, Yoki
    {20, 846, {766716u}, "He hides them all"},   // 6 Yoki, 5 Grudge Spirit, 2 Alchemist Soldier: + Takurobi
    {20, 866, {714984u, 443136u, 443136u}, "The smith's failure"},   // 1 Ippon-Datara: + Aberrant Soldier, Koroka, Koroka
    // Shimabara, the rebel road
    {21, 789, {743166u, 646459u, 226987u, 226987u}, "The knight draws your eyes"},   // 1 Kappa, 1 Ninja Yoki, 4 Rebel Member: + Black Knight, Ninja, Ninja, Ninja
    {21, 790, {345505u, 604933u, 521423u}, "The swordmaster teaches"},   // 1 Akaname, 1 Ninja Yoki, 5 Rebel Member, 4 Yagyo Soldier: + Yagyo Soldier, Rebel Member, Rebel Member
    {21, 791, {272983u, 859974u, 553568u}, "Everything in this pond"},   // 1 Kappa: + Garappa, Gamatsuki, Kappa
    {21, 838, {65438u, 955921u, 521423u, 25701u}, "The foreign friends"},   // 2 Yamabiko, 2 Yamainu, 1 Dweller, 9 Yagyo Soldier: + Black Knight, Alchemist, Rebel Member, Rebel Member
    {21, 839, {955921u, 226987u, 952527u}, "Bombs from the back, knives from the side"},   // 2 Yoki, 4 Rebel Member, 3 Yagyo Soldier: + Alchemist, Ninja, Ninja
    {21, 840, {240622u}, "The gunner"},   // 1 Kappa, 1 Ninja Yoki, 5 Rebel Member, 3 Yagyo Soldier: + Alchemist Soldier
    {21, 841, {345505u, 952527u, 12014u, 12014u}, "The master and his shadows"},   // 8 Rebel Member: + Yagyo Soldier, Ninja, Ninja, Ninja
    {21, 868, {560912u, 340807u, 340807u}, "The warlord and his runners"},   // 1 Akaname, 1 Ninja Yoki, 1 Rebel Member: + Yasha, Shunobon, Shunobon
    // The forest of Shimabara
    {22, 756, {859974u, 859974u, 774101u}, "The crow and the frogs"},   // 4 Garappa, 4 Karasu Tengu: + Gamatsuki, Gamatsuki, Garappa
    {22, 757, {914005u, 914005u, 403097u, 149808u, 403097u, 149808u}, "He laughs first"},   // 6 Dweller, 4 Abura-sumashi, 4 Shunobon: + Shunobon, Shunobon, Dweller, Abura-sumashi, Dweller, Abura-sumashi
    {22, 758, {403097u, 149808u}, "Oil in the shaft"},   // 4 Abura-sumashi, 4 Dweller, 4 Shunobon: + Dweller, Abura-sumashi
    {22, 792, {97403u, 929389u, 929389u, 773211u}, "Rats in the ossuary"},   // 10 Dweller, 4 Skeleton Warrior: + Tesso, Dweller, Dweller, Skeleton Warrior
    {22, 793, {774101u, 149808u, 859974u}, "He poisoned the river"},   // 2 Abura-sumashi, 7 Alchemist: + Garappa, Abura-sumashi, Gamatsuki
    {22, 794, {97403u, 281442u, 356127u}, "The cellar of the pharmacy"},   // 2 Abura-sumashi, 3 Alchemist: + Tesso, Akaname, Akaname
    {22, 795, {597530u, 383854u, 572468u}, "Behind the lamps"},   // 1 Gaki, 1 Koroka, 22 Alchemist: + Ninja Yoki, Ninja Yoki, Koroka
    {22, 796, {863061u, 863061u}, "The hags feed them"},   // 1 Gaki, 1 Koroka, 7 Alchemist: + Yamanba, Yamanba
    {22, 797, {572983u, 912932u, 912932u, 183574u}, "The stones wake them up"},   // 1 Gaki, 18 Alchemist: + Nozuchi, Yamabiko, Yamabiko, Thorned Gaki
    {22, 798, {766841u, 955921u, 25701u}, "The foreign friends"},   // 1 Nozuchi, 1 Yamabiko, 5 Rebel Member: + Black Knight, Alchemist, Rebel Member
    {22, 799, {345505u, 604933u, 521423u}, "The swordmaster teaches"},   // 1 Kappa, 1 Karasu Tengu, 1 Nozuchi, 6 Rebel Member: + Yagyo Soldier, Rebel Member, Rebel Member
    {22, 800, {766841u, 60469u, 25701u}, "Steel twice"},   // 1 Kappa, 5 Rebel Member: + Black Knight, Rebel Member, Rebel Member
    {22, 801, {743166u, 278238u, 651974u}, "The knight and his squires"},   // 1 Gamatsuki, 1 Nure-onna, 1 Yamabiko, 3 Rebel Member: + Black Knight, Rebel Member, Rebel Member
    {22, 802, {875240u, 859974u, 553568u, 553568u}, "The evening concert"},   // 2 Nure-onna, 1 Gamatsuki, 1 Kappa, 4 Rebel Member: + Nure-onna, Gamatsuki, Kappa, Kappa
    {22, 803, {356127u, 356127u}, "The sewer giant"},   // 2 Akaname, 2 Doronyudo, 2 Itsumade, 3 Rebel Member: + Akaname, Akaname
    {22, 804, {877853u, 877853u, 859974u}, "The giant's lanterns"},   // 6 Oni-bi, 2 Gamatsuki, 2 Mikoshi Nyudo: + Oni-bi, Oni-bi, Gamatsuki
    {22, 805, {572983u, 875240u}, "He rolls through all of you"},   // 1 Garappa, 1 Nozuchi, 1 Nure-onna, 2 Rebel Member: + Nozuchi, Nure-onna
    {22, 806, {863061u, 863061u, 912932u}, "The hags of the ridge"},   // 2 Garappa, 2 Yamabiko: + Yamanba, Yamanba, Yamabiko
    {22, 808, {281442u, 403097u}, "It hangs above you"},   // 3 Dweller, 2 Akaname, 2 Thorned Gaki: + Akaname, Dweller
    {22, 810, {859974u, 859974u, 403097u}, "The oil pond"},   // 8 Dweller, 2 Abura-sumashi: + Gamatsuki, Gamatsuki, Dweller
    {22, 811, {955921u, 47997u, 478292u}, "Smoke, and an axe comes out of it"},   // 2 Rogue: + Alchemist, Rogue, Rogue
    {22, 854, {97403u, 356127u, 64722u}, "The cellar"},   // nobody the tables know: + Tesso, Akaname, Sentry
    {22, 857, {912932u, 912932u, 697167u, 697167u}, "The nest on the cliff"},   // 2 Sunakake-baba, 1 Doronyudo, 1 Itsumade, 1 Rebel Member: + Yamabiko, Yamabiko, Sunakake-baba, Sunakake-baba
    {22, 860, {766716u, 863061u, 863061u}, "Smoke signals"},   // 1 Garappa, 1 Yamabiko: + Takurobi, Yamanba, Yamanba
    {22, 864, {97403u, 534403u, 534403u}, "They share the bones"},   // 1 Kyokotsu: + Tesso, Dweller, Dweller
    {22, 865, {109203u, 682367u, 340807u}, "The ape and the lamps"},   // 1 Koroka: + Enki, Shunobon, Shunobon
    {22, 870, {774101u, 553568u, 553568u}, "The canal"},   // 1 Akaname, 1 Dweller: + Garappa, Kappa, Kappa
    {22, 871, {528612u, 383854u, 383854u}, "The nest above"},   // 1 Nozuchi: + Spider, Ninja Yoki, Ninja Yoki
    // Shimabara, the first battle
    {24, 781, {268122u, 226987u, 604933u, 268122u}, "Three quick ones"},   // 4 Rebel Member: + Ninja, Ninja, Rebel Member, Ninja
    {24, 842, {65438u, 955921u, 604933u}, "The foreign friends"},   // 4 Rebel Member: + Black Knight, Alchemist, Rebel Member
    {24, 843, {707465u, 663148u, 64722u}, "The parade rests here"},   // nobody the tables know: + Yagyo Soldier, Flying Bolt, Sentry
    // Hitokoto, the first mission
    {25, 435, {536709u, 386349u}, "Do not turn your back"},   // 2 Yoki: + Kyokotsu, Shunobon
    {25, 437, {84246u, 416882u, 314729u}, "The general and his seer"},   // 2 Takeda Soldier: + Takeda Soldier, Onmyo Mage, Takeda Soldier
    {25, 438, {597530u, 528612u}, "Webs for the slow one"},   // 1 Yoki: + Ninja Yoki, Spider
    {25, 439, {314729u, 931704u, 12014u}, "The duel is a trap"},   // 3 Takeda Soldier: + Takeda Soldier, Ninja, Ninja
    {25, 441, {970802u, 84246u, 314729u}, "Two great swords, one narrow road"},   // 2 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Takeda Soldier
    {25, 442, {12014u, 646459u}, "A shadow"},   // 2 Takeda Soldier: + Ninja, Ninja
    {25, 1352, {999088u}, "Something heavy comes"},   // nobody the tables know: + Yoki
    // Battle scroll D, the pond of the court
    {26, 2, {457404u, 309651u}, "The butcher and his boys"},   // 2 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior
    {26, 16, {27700u, 870037u}, "The officer and his axe"},   // 1 Fuku Kappa, 1 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior
    {26, 17, {324626u, 870037u}, "Reach first, then weight"},   // 1 Kamakura Warrior, 1 Onmyo Mage: + Kamakura Warrior, Kamakura Warrior
    {26, 149, {774101u, 553568u}, "The father looks after him"},   // 1 Fuku Kappa: + Garappa, Kappa
    {26, 299, {27700u, 324626u}, "The officer behind his spears"},   // 1 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior
    {26, 397, {27700u, 309651u}, "He has fought before"},   // 2 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior
    {26, 402, {12014u, 646459u}, "Two you did not count"},   // 1 Kamakura Warrior, 1 Onmyo Mage: + Ninja, Ninja
    {26, 407, {646459u, 931704u}, "A knife"},   // 2 Kamakura Warrior: + Ninja, Ninja
    {26, 410, {457404u, 324626u}, "They hold you, he breaks you"},   // 1 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior
    {26, 413, {27700u, 309651u}, "He waits for your mistake"},   // 1 Fuku Kappa, 1 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior
    {26, 1, {324626u, 479721u, 192469u}, "Spears under seals"},   // 3 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior, Onmyo Mage
    {26, 152, {324626u, 479721u}, "The spear at the back"},   // 1 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior
    {26, 269, {457404u, 646459u, 931704u}, "A door breaker and two thieves"},   // 1 Kamakura Warrior: + Kamakura Warrior, Ninja, Ninja
    {26, 394, {521334u, 521334u}, "Gold under the ice"},   // 1 Fuku Kappa: + Tsurara-onna, Tsurara-onna
    {26, 398, {27700u, 931704u, 12014u}, "The duel is a trap"},   // 1 Fuku Kappa, 1 Kamakura Warrior, 1 Onmyo Mage: + Kamakura Warrior, Ninja, Ninja
    {26, 399, {226987u, 168877u}, "A shadow"},   // 3 Kamakura Warrior: + Ninja, Ninja
    {26, 401, {870037u, 457404u, 309651u}, "Two axes, no guard holds"},   // 2 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior, Kamakura Warrior
    {26, 409, {27700u, 309651u, 324626u}, "Drill line"},   // 2 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior, Kamakura Warrior
    {26, 411, {324626u, 479721u}, "Three steps too far"},   // 1 Fuku Kappa, 1 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior
    {26, 604, {875240u, 163259u}, "The rich pond"},   // 1 Fuku Kappa: + Nure-onna, Red Kappa
    {26, 1242, {646459u, 931704u, 192469u}, "He binds you, they cut"},   // 1 Kamakura Warrior: + Ninja, Ninja, Onmyo Mage
    // Unzen, the volcano
    {27, 782, {443136u, 572468u, 766716u}, "The night shift"},   // 1 Garappa, 1 Takurobi, 3 Alchemist: + Koroka, Koroka, Takurobi
    {27, 844, {912932u, 572468u, 357327u, 257993u}, "Stones from behind"},   // 5 One-eyed Imp, 5 Yamabiko, 3 Koroka, 3 Alchemist, 2 Yagyo Soldier: + Yamabiko, Koroka, One-eyed Imp, Yagyo Soldier
    {27, 845, {357327u, 97403u, 572468u, 572468u}, "A small eye"},   // 2 Koroka, 2 One-eyed Imp, 2 Tesso, 3 Alchemist: + One-eyed Imp, Tesso, Koroka, Koroka
    {27, 846, {707465u, 357327u}, "One left the parade"},   // 3 Yamabiko, 2 One-eyed Imp, 2 Tesso, 3 Alchemist, 2 Yagyo Soldier: + Yagyo Soldier, One-eyed Imp
    {27, 847, {536709u, 536709u, 879999u, 879999u}, "He keeps the drowned"},   // 5 Crucible Wasp, 4 Garappa: + Kyokotsu, Kyokotsu, Crucible Wasp, Crucible Wasp
    {27, 848, {97403u, 356127u, 281442u}, "The cellar of the pharmacy"},   // 1 Takurobi, 1 Alchemist, 1 Alchemist Soldier: + Tesso, Akaname, Akaname
    {27, 849, {766716u, 766716u}, "Fumes and fire"},   // 3 Crucible Wasp, 1 Enki, 2 Alchemist: + Takurobi, Takurobi
    {27, 850, {714984u, 109203u}, "What got away"},   // 2 Crucible Wasp, 1 Enki, 3 Alchemist: + Aberrant Soldier, Enki
    {27, 867, {560912u, 530144u, 530144u}, "He walks out of the smoke"},   // 1 Takurobi: + Yasha, Ninja Yoki, Ninja Yoki
    // Rajomon, the gate
    {28, 338, {560912u, 163259u}, "Held for the warlord"},   // 1 Thorned Gaki: + Yasha, Red Kappa
    {28, 564, {553568u, 553568u}, "Out of the water"},   // 2 Yagyo Soldier, 1 Gaki, 1 Kappa, 2 Kamakura Warrior: + Kappa, Kappa
    {28, 672, {977294u, 977294u, 772215u, 183574u}, "It cries in the web"},   // 10 Spider, 5 Thorned Gaki, 1 Onmyo Mage: + Konaki-Jiji, Konaki-Jiji, Spider, Thorned Gaki
    {28, 673, {460253u, 460253u, 772215u, 183574u}, "The wheel cuts through"},   // 11 Spider, 3 Thorned Gaki, 1 Onmyo Mage: + Wheelmonk, Wheelmonk, Spider, Thorned Gaki
    {28, 674, {27700u, 268122u, 646459u}, "The duel is a trap"},   // 1 Lesser Umi-bozu, 1 Red Kappa, 1 Wheelmonk, 4 Onmyo Mage: + Kamakura Warrior, Ninja, Ninja
    {28, 675, {97403u}, "The floor moves"},   // 8 Spider, 4 Thorned Gaki, 2 Onmyo Mage: + Tesso
    {28, 716, {324626u, 479721u}, "A long reach"},   // 1 Koroka, 1 Ninja Yoki, 1 Thorned Gaki, 4 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior
    {28, 739, {766716u}, "Smoke first"},   // 5 Thorned Gaki, 1 Onmyo Mage: + Takurobi
    {28, 740, {457404u}, "The axe"},   // 1 Kappa, 1 Thorned Gaki, 1 Wheelmonk, 4 Kamakura Warrior: + Kamakura Warrior
    // Totomi, the fort of the brothers
    {29, 165, {528612u, 528612u, 773211u, 530144u}, "Held for the blade"},   // 8 Skeleton Warrior, 1 Ninja Yoki: + Spider, Spider, Skeleton Warrior, Ninja Yoki
    // Totomi, the dunes
    {29, 653, {536709u, 536709u}, "The smith of the dead"},   // 3 Skeleton Warrior, 1 Ippon-Datara: + Kyokotsu, Kyokotsu
    // Totomi, the fort of the brothers
    {29, 669, {163259u, 773211u}, "Numb hands from the mud"},   // 6 Skeleton Warrior, 1 Dweller, 1 Ninja Yoki, 1 Red Kappa: + Red Kappa, Skeleton Warrior
    {29, 689, {530144u, 773211u}, "Slow dead, fast blades"},   // 8 Skeleton Warrior, 1 Dweller, 1 Lesser Umi-bozu, 1 Ninja Yoki: + Ninja Yoki, Skeleton Warrior
    // Totomi, the lake
    {29, 21, {272983u, 112396u, 875240u, 629808u}, "Two old powers of the lake"},   // 1 Lesser Umi-bozu, 1 Nure-onna, 1 Thorned Gaki: + Garappa, Lesser Umi-bozu, Nure-onna, Thorned Gaki
    {29, 23, {27859u, 578081u, 403097u}, "The forge below"},   // 1 Dweller, 1 Shunobon: + Ippon-Datara, Oni-bi, Dweller
    {29, 24, {939474u, 352684u, 629808u, 629808u}, "It burns to touch"},   // 3 Oni-bi, 3 Thorned Gaki, 2 Ippon-Datara: + Oni-bi, Ippon-Datara, Thorned Gaki, Thorned Gaki
    {29, 25, {445093u, 831642u, 875240u}, "A face at the grave"},   // 1 Nure-onna, 1 Shunobon, 1 Skeleton Warrior: + Magatsu Warrior, Skeleton Warrior, Nure-onna
    {29, 26, {149808u, 460253u, 460253u}, "Fire over the oiled field"},   // 2 Skeleton Warrior: + Abura-sumashi, Wheelmonk, Wheelmonk
    {29, 27, {460253u, 27859u}, "Wheels through the pack"},   // 2 Thorned Gaki, 2 Wheelmonk, 1 Ippon-Datara: + Wheelmonk, Ippon-Datara
    {29, 28, {279367u, 875240u}, "The mud stands up"},   // 3 Thorned Gaki, 2 Nure-onna: + Doronyudo, Nure-onna
    {29, 29, {553568u, 757531u}, "The river is near"},   // 1 Ippon-Datara, 1 Kappa, 1 One-eyed Oni: + Kappa, Kappa
    // Totomi, the dunes
    {29, 348, {999088u, 383854u, 383854u}, "A bather nobody asks"},   // 1 Lesser Umi-bozu: + Yoki, Ninja Yoki, Ninja Yoki
    {29, 350, {970802u, 84246u, 970350u}, "Two great swords, one narrow road"},   // 2 Crucible Wasp, 2 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Takeda Soldier
    {29, 353, {572983u, 912932u, 912932u, 629808u}, "The stones wake them up"},   // 3 Thorned Gaki, 1 Takeda Soldier: + Nozuchi, Yamabiko, Yamabiko, Thorned Gaki
    // Totomi, the fort of the brothers
    {29, 358, {999088u, 877853u, 561851u}, "The strong one and the fast one"},   // 1 Ninja Yoki, 1 Skeleton Warrior: + Yoki, Oni-bi, Skeleton Warrior
    // Totomi, the dunes
    {29, 359, {410613u, 863061u, 863061u}, "The bank belongs to the hounds"},   // 1 Lesser Umi-bozu: + Yamainu, Yamanba, Yamanba
    {29, 360, {115893u, 879999u, 697167u}, "The dune moves"},   // 1 Sunakake-baba, 1 Thorned Gaki: + Waira, Crucible Wasp, Sunakake-baba
    {29, 364, {697167u, 863061u}, "Sand and stings"},   // 2 Crucible Wasp, 1 Sunakake-baba: + Sunakake-baba, Yamanba
    {29, 369, {863061u, 863061u, 697167u}, "Two hags and the sand"},   // 2 Crucible Wasp, 1 Sunakake-baba: + Yamanba, Yamanba, Sunakake-baba
    {29, 370, {109203u, 912932u, 912932u, 831642u}, "The ape robs the dead"},   // 6 Skeleton Warrior: + Enki, Yamabiko, Yamabiko, Skeleton Warrior
    {29, 371, {663148u, 536709u, 536709u}, "Stunned in the middle of the pack"},   // 1 Thorned Gaki: + Flying Bolt, Kyokotsu, Kyokotsu
    {29, 373, {97403u, 281442u, 112396u}, "Below the drain"},   // 1 Lesser Umi-bozu: + Tesso, Akaname, Lesser Umi-bozu
    {29, 377, {572983u, 270192u}, "The hollow log"},   // 2 Crucible Wasp, 1 Sunakake-baba: + Nozuchi, Crucible Wasp
    {29, 378, {109203u, 912932u}, "The ape on the ridge"},   // 1 Sunakake-baba, 1 Thorned Gaki: + Enki, Yamabiko
    // Totomi, the fort of the brothers
    {29, 518, {243822u, 977294u, 977294u}, "The giant shepherd"},   // 2 Thorned Gaki: + One-eyed Oni, Konaki-Jiji, Konaki-Jiji
    {29, 519, {999088u, 597530u, 597530u}, "Two brothers and their dogs"},   // 3 Thorned Gaki: + Yoki, Ninja Yoki, Ninja Yoki
    {29, 521, {149808u, 877853u, 597530u}, "You slip, he does not"},   // 1 Ninja Yoki, 1 One-eyed Oni: + Abura-sumashi, Oni-bi, Ninja Yoki
    {29, 522, {714984u, 528612u}, "What the alchemists threw away"},   // 1 Thorned Gaki: + Aberrant Soldier, Spider
    {29, 525, {766716u, 386349u, 196792u}, "A shadow bigger than the smoke"},   // 1 Ninja Yoki, 1 One-eyed Oni: + Takurobi, Shunobon, Shunobon
    {29, 526, {445093u, 536709u, 536709u}, "Called by a dead captain"},   // 1 Thorned Gaki: + Magatsu Warrior, Kyokotsu, Kyokotsu
    {29, 535, {97403u, 356127u, 281442u}, "Vermin of one cellar"},   // 2 Thorned Gaki: + Tesso, Akaname, Akaname
    // Totomi, the lake
    {29, 582, {460253u, 460253u, 328716u}, "The burning pyre carts"},   // 2 Skeleton Warrior, 2 Thorned Gaki: + Wheelmonk, Wheelmonk, Skeleton Warrior
    // Totomi, the fort of the brothers
    {29, 589, {445093u, 434889u, 242572u}, "Buried army"},   // 1 Sunakake-baba: + Magatsu Warrior, Skeleton Warrior, Skeleton Warrior
    // Totomi, the lake
    {29, 593, {383854u, 528612u, 383854u}, "In the web when they come"},   // 2 Thorned Gaki: + Ninja Yoki, Spider, Ninja Yoki
    {29, 598, {774101u, 553568u, 553568u}, "The river took them"},   // 3 Skeleton Warrior: + Garappa, Kappa, Kappa
    // Totomi, the fort of the brothers
    {29, 654, {416882u, 970802u, 970350u, 939630u}, "The seal and the great sword"},   // 2 Takeda Soldier: + Onmyo Mage, Takeda Soldier, Takeda Soldier, Takeda Soldier
    {29, 655, {977294u, 977294u, 697167u}, "Heavy on the slope"},   // 2 Nozuchi: + Konaki-Jiji, Konaki-Jiji, Sunakake-baba
    // Totomi, the dunes
    {29, 656, {257993u, 663148u, 663148u}, "The march that never ended"},   // 3 Skeleton Warrior: + Yagyo Soldier, Flying Bolt, Flying Bolt
    // Totomi, the fort of the brothers
    {29, 659, {482715u, 536709u}, "Look at one, die by the other"},   // nobody the tables know: + One-eyed Oni, Kyokotsu
    {29, 660, {697167u, 863061u, 863061u}, "Out of the sand"},   // 1 Ninja Yoki, 1 One-eyed Oni: + Sunakake-baba, Yamanba, Yamanba
    // Totomi, the dunes
    {29, 662, {115893u, 429222u}, "It comes from below"},   // 1 Crucible Wasp: + Waira, Ubume
    {29, 666, {97403u, 663148u}, "The king of the rats"},   // 1 Crucible Wasp: + Tesso, Flying Bolt
    {29, 667, {115893u, 697167u}, "The ground opens"},   // 1 Ninja Yoki, 1 Skeleton Warrior, 1 Sunakake-baba, 1 Takeda Soldier: + Waira, Sunakake-baba
    // Totomi, the lake
    {29, 722, {560912u, 875240u, 597530u, 6837u}, "The warlord on the beach"},   // 1 Bakegani, 1 Ninja Yoki, 1 Nure-onna: + Yasha, Nure-onna, Ninja Yoki, Bakegani
    {29, 726, {528612u, 528612u, 328716u, 242572u}, "Nets on the shore"},   // 4 Bakegani, 2 Skeleton Warrior: + Spider, Spider, Skeleton Warrior, Skeleton Warrior
    {29, 734, {149808u, 939474u, 460253u, 460253u}, "One lamp too close"},   // 6 Oni-bi, 4 Wheelmonk: + Abura-sumashi, Oni-bi, Wheelmonk, Wheelmonk
    {29, 735, {774101u, 163259u, 163259u}, "The boatman's bodyguard"},   // 1 Ninja Yoki, 1 Shunobon: + Garappa, Red Kappa, Red Kappa
    // Totomi, the dunes
    {29, 741, {952527u, 268122u, 352443u, 884683u}, "Night attack: two shadows and a door breaker"},   // 1 Kappa, 5 Outlaw, 4 Rogue: + Ninja, Ninja, Outlaw, Outlaw
    {29, 742, {192469u, 47997u, 619563u}, "The ritual and its axe"},   // 2 Rogue: + Onmyo Mage, Rogue, Rogue
    {29, 743, {479718u, 478292u, 478292u}, "The school of two swords"},   // 7 Outlaw: + Rogue, Rogue, Rogue
    // Totomi, the lake
    {29, 744, {859974u, 859974u, 875240u, 354195u}, "The shrine pond"},   // 2 Skeleton Warrior, 1 Nure-onna: + Gamatsuki, Gamatsuki, Nure-onna, Skeleton Warrior
    // Totomi, the dunes
    {29, 745, {698145u, 646459u, 12014u, 775966u}, "Look at the odachi, die by the knives"},   // 6 Outlaw: + Rebel Ronin, Ninja, Ninja, Outlaw
    {29, 746, {698145u, 192469u, 352443u}, "The general and his seer"},   // 4 Outlaw: + Rebel Ronin, Onmyo Mage, Outlaw
    {29, 747, {48041u, 478292u, 352443u, 47997u}, "Slow blade, fast blades"},   // 5 Outlaw: + Rebel Ronin, Rogue, Outlaw, Rogue
    // Totomi, the lake
    {29, 748, {859974u, 859974u, 929389u}, "Toads and hungry mouths"},   // 2 Thorned Gaki, 1 Dweller: + Gamatsuki, Gamatsuki, Dweller
    // Totomi, the fort of the brothers
    {29, 750, {226987u, 646459u, 188177u}, "He binds you, they cut"},   // 2 Takeda Soldier: + Ninja, Ninja, Onmyo Mage
    {29, 751, {530144u, 328716u, 697167u}, "You do not see them coming"},   // 2 Ninja Yoki, 1 Skeleton Warrior, 1 Sunakake-baba, 1 Takeda Soldier: + Ninja Yoki, Skeleton Warrior, Sunakake-baba
    {29, 752, {528612u, 528612u, 270192u}, "The nest in the hollow tree"},   // 2 Crucible Wasp, 2 Nozuchi: + Spider, Spider, Crucible Wasp
    // Totomi, the lake
    {29, 753, {352684u, 242572u, 553568u, 553568u}, "The hammer"},   // 2 Skeleton Warrior, 1 Kappa, 1 Thorned Gaki: + Ippon-Datara, Skeleton Warrior, Kappa, Kappa
    // Totomi, the dunes
    {29, 754, {697167u, 863061u, 863061u}, "Out of the sand"},   // 1 Ninja Yoki, 1 Skeleton Warrior: + Sunakake-baba, Yamanba, Yamanba
    // Totomi, the fort of the brothers
    {29, 755, {766716u, 536709u, 536709u}, "They come out of the smoke"},   // 3 Thorned Gaki: + Takurobi, Kyokotsu, Kyokotsu
    // Totomi, the dunes
    {29, 961, {269224u, 47997u}, "The door breaker"},   // 3 Outlaw, 3 Rogue: + Rogue, Rogue
    // Totomi, the lake
    {29, 1043, {528612u, 597530u, 383854u}, "Mind the threads"},   // 1 Yamainu: + Spider, Ninja Yoki, Ninja Yoki
    {29, 1208, {560912u, 530144u, 530144u}, "The storm brings him"},   // 1 Sunakake-baba: + Yasha, Ninja Yoki, Ninja Yoki
    {29, 1210, {272983u, 859974u, 690227u}, "The old harbour"},   // 1 Bakegani: + Garappa, Gamatsuki, Bakegani
    {29, 1213, {149808u, 460253u, 460253u}, "Oil on the beach"},   // 1 Bakegani, 1 Nure-onna: + Abura-sumashi, Wheelmonk, Wheelmonk
    {29, 1214, {774101u, 553568u, 757531u}, "The river gate"},   // 3 Bakegani: + Garappa, Kappa, Kappa
    // Totomi, the fort of the brothers
    {29, 1229, {999088u, 597530u, 530144u}, "Somebody bigger drinks here"},   // 1 Kappa: + Yoki, Ninja Yoki, Ninja Yoki
    {29, 1236, {243822u, 977294u, 977294u}, "The giant gravedigger"},   // 2 Skeleton Warrior: + One-eyed Oni, Konaki-Jiji, Konaki-Jiji
    {29, 1239, {714984u, 528612u, 773211u}, "She escaped the tank"},   // 1 Nure-onna, 1 Skeleton Warrior: + Aberrant Soldier, Spider, Skeleton Warrior
    // Totomi, the dunes
    {29, 1257, {109203u, 912932u, 553568u}, "Stones across the stream"},   // 1 Kappa: + Enki, Yamabiko, Kappa
    {29, 1259, {97403u, 281442u, 281442u}, "The thieves' cellar"},   // 1 Ninja Yoki, 1 Thorned Gaki: + Tesso, Akaname, Akaname
    // Totomi, the lake
    {29, 1331, {597530u, 528612u}, "Webs between the spears"},   // 2 Skeleton Warrior: + Ninja Yoki, Spider
    // Mikawa, the echo mountains
    {30, 157, {530144u, 597530u, 912932u}, "Bad air"},   // 5 Dweller, 4 Yamabiko: + Ninja Yoki, Ninja Yoki, Yamabiko
    // Mikawa, the Takeda front
    {30, 160, {970802u, 970802u, 970350u, 939630u, 321979u, 314729u}, "Two great swords, one narrow road"},   // 1 Lesser Umi-bozu, 1 Wild Dog, 4 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Takeda Soldier, Takeda Soldier, Takeda Soldier, Takeda Soldier
    // Mikawa, the echo mountains
    {30, 163, {528612u, 528612u}, "He chases, you hang"},   // 2 Yamabiko, 2 Yamainu: + Spider, Spider
    {30, 165, {97403u, 281442u}, "Eight legs, long tongues"},   // 4 Spider: + Tesso, Akaname
    // Mikawa, the Takeda front
    {30, 168, {874309u, 321979u}, "The spear at the back"},   // 1 Lesser Umi-bozu, 1 Wild Dog, 4 Takeda Soldier: + Takeda Soldier, Takeda Soldier
    {30, 30, {854502u, 970802u, 970350u}, "The seal and the great sword"},   // 2 Takeda Soldier: + Onmyo Mage, Takeda Soldier, Takeda Soldier
    {30, 153, {874309u, 321979u, 188177u, 939630u}, "Spears under seals"},   // 4 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Onmyo Mage, Takeda Soldier
    {30, 154, {250251u, 597530u, 530144u}, "Stones and wings"},   // 2 Yamabiko: + Karasu Tengu, Ninja Yoki, Ninja Yoki
    {30, 155, {512025u, 766716u, 766716u, 183574u}, "Mud to the knees"},   // 16 Thorned Gaki: + Doronyudo, Takurobi, Takurobi, Thorned Gaki
    {30, 156, {314729u, 314729u, 874309u}, "Drill line"},   // 2 Yagyo Soldier, 3 Takeda Soldier, 2 Ninja: + Takeda Soldier, Takeda Soldier, Takeda Soldier
    {30, 158, {977294u, 977294u, 270192u, 295344u}, "Heavy stones, crying stones"},   // 11 Crucible Wasp, 4 Yamabiko: + Konaki-Jiji, Konaki-Jiji, Crucible Wasp, Yamabiko
    // Mikawa, the echo mountains
    {30, 159, {97403u, 356127u, 929389u}, "The court of the rat king"},   // 2 Dweller: + Tesso, Akaname, Dweller
    // Mikawa, the Takeda front
    {30, 161, {279367u, 112396u, 561851u}, "The flooded graves"},   // 1 Lesser Umi-bozu, 1 Skeleton Warrior: + Doronyudo, Lesser Umi-bozu, Skeleton Warrior
    {30, 162, {279367u, 766716u, 561851u}, "The rice field rises"},   // 4 Skeleton Warrior: + Doronyudo, Takurobi, Skeleton Warrior
    // Mikawa, the echo mountains
    {30, 164, {97403u, 340807u, 534403u, 534403u}, "It was only a rat, you thought"},   // 16 Shunobon, 13 Dweller: + Tesso, Shunobon, Dweller, Dweller
    {30, 166, {163259u, 163259u, 572983u}, "The wet hollow"},   // 2 Yamabiko, 1 Nozuchi: + Red Kappa, Red Kappa, Nozuchi
    {30, 167, {766716u, 340807u, 682367u}, "The parade comes out of the smoke"},   // 2 Yagyo Soldier, 1 Takeda Soldier: + Takurobi, Shunobon, Shunobon
    // Mikawa, the Takeda front
    {30, 169, {460253u, 460253u, 149808u, 690227u}, "Oil on the beach"},   // 3 Bakegani: + Wheelmonk, Wheelmonk, Abura-sumashi, Bakegani
    {30, 170, {939630u, 939630u, 314729u}, "Two axes, no guard holds"},   // 1 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Takeda Soldier
    // Mikawa, the echo mountains
    {30, 171, {272983u, 163259u, 163259u}, "The father of the river"},   // 1 Kappa, 1 Yagyo Soldier: + Garappa, Red Kappa, Red Kappa
    {30, 172, {163259u, 163259u, 340807u}, "The bath house"},   // 3 Shunobon, 2 Nure-onna: + Red Kappa, Red Kappa, Shunobon
    // Mikawa, the Takeda front
    {30, 173, {84246u, 268122u, 12014u}, "Look at the odachi, die by the knives"},   // 4 Takeda Soldier: + Takeda Soldier, Ninja, Ninja
    {30, 174, {314729u, 314729u, 939630u}, "A clean cut"},   // 3 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Takeda Soldier
    {30, 175, {931704u, 268122u, 188177u, 88040u}, "He binds you, they cut"},   // 5 Takeda Soldier: + Ninja, Ninja, Onmyo Mage, Takeda Soldier
    {30, 177, {445093u, 972465u, 929389u, 972465u}, "What they dug up leads them"},   // 5 Skeleton Warrior, 2 Dweller: + Magatsu Warrior, Skeleton Warrior, Dweller, Skeleton Warrior
    {30, 178, {279367u, 354195u, 536709u, 164356u}, "The swallowed cemetery"},   // 3 Skeleton Warrior, 1 Kyokotsu, 1 Takeda Soldier: + Doronyudo, Skeleton Warrior, Kyokotsu, Skeleton Warrior
    // Mikawa, the echo mountains
    {30, 179, {281442u, 356127u, 295344u}, "The old cellar"},   // 1 Nozuchi, 1 Yamabiko: + Akaname, Akaname, Yamabiko
    {30, 180, {859974u, 859974u, 929389u}, "Voices at the pond"},   // 3 Dweller, 1 Lesser Umi-bozu: + Gamatsuki, Gamatsuki, Dweller
    {30, 181, {84246u, 321979u, 321979u}, "Long sweep, two points"},   // 1 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Takeda Soldier
    // Mikawa, the Takeda front
    {30, 182, {597530u, 383854u, 6837u}, "Swat them and he is on you"},   // 2 Crucible Wasp, 1 Bakegani: + Ninja Yoki, Ninja Yoki, Bakegani
    {30, 183, {931704u, 268122u, 314729u}, "Two you did not count"},   // 2 Yagyo Soldier, 5 Takeda Soldier: + Ninja, Ninja, Takeda Soldier
    {30, 184, {536709u, 536709u, 972465u}, "Bones in the dust"},   // 6 Skeleton Warrior, 2 Dweller: + Kyokotsu, Kyokotsu, Skeleton Warrior
    // Mikawa, the echo mountains
    {30, 185, {84246u, 854502u}, "The general and his seer"},   // 2 Takeda Soldier: + Takeda Soldier, Onmyo Mage
    // Mikawa, the Takeda front
    {30, 186, {874309u, 939630u, 321979u}, "Reach first, then weight"},   // 1 Yamainu, 2 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Takeda Soldier
    {30, 187, {416882u, 939630u, 314729u, 874309u}, "The ritual and its axe"},   // 2 Skeleton Warrior, 2 Takeda Soldier: + Onmyo Mage, Takeda Soldier, Takeda Soldier, Takeda Soldier
    {30, 188, {314729u, 874309u, 939630u}, "The officer behind his spears"},   // 1 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Takeda Soldier
    // Mikawa, the echo mountains
    {30, 189, {863061u, 863061u, 295344u}, "He rolls, they cut"},   // 2 Yamabiko, 1 Nozuchi: + Yamanba, Yamanba, Yamabiko
    {30, 1261, {272983u, 859974u, 295344u}, "The mountain lake"},   // 1 Yamabiko: + Garappa, Gamatsuki, Yamabiko
    {30, 1262, {970966u, 912932u, 553568u}, "Driven out of the water"},   // 1 Kappa: + Karasu Tengu, Yamabiko, Kappa
    {30, 1263, {109203u, 340807u, 682367u}, "The ape leaps where the stones land"},   // 2 Yamabiko: + Enki, Shunobon, Shunobon
    {30, 1264, {97403u, 281442u, 281442u}, "The hollow hill"},   // 2 Yamabiko: + Tesso, Akaname, Akaname
    // Mikawa, the Takeda front
    {30, 1268, {970966u, 912932u, 912932u}, "Shot at from everywhere"},   // 1 Nure-onna: + Karasu Tengu, Yamabiko, Yamabiko
    {30, 1270, {445093u, 773211u, 831642u}, "The garrison of the pass"},   // 2 Yamabiko: + Magatsu Warrior, Skeleton Warrior, Skeleton Warrior
    {30, 1271, {109203u, 534403u}, "Stones across the stream"},   // 1 Kappa, 1 Yamabiko: + Enki, Dweller
    // Mikawa, the echo mountains
    {30, 1272, {314729u, 931704u, 646459u, 939630u}, "The duel is a trap"},   // 1 Kappa, 1 Takeda Soldier: + Takeda Soldier, Ninja, Ninja, Takeda Soldier
    // Mikawa, the Takeda front
    {30, 1275, {445093u, 434889u, 242572u}, "The captain of the wreck"},   // 1 Lesser Umi-bozu: + Magatsu Warrior, Skeleton Warrior, Skeleton Warrior
    {30, 1276, {663148u, 536709u, 536709u}, "Round the back"},   // 1 Bakegani, 1 Nozuchi: + Flying Bolt, Kyokotsu, Kyokotsu
    {30, 1277, {314729u, 939630u, 970350u}, "The officer and his axe"},   // 1 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Takeda Soldier
    {30, 1280, {250251u, 912932u, 553568u}, "Driven out of the water"},   // 1 Kappa: + Karasu Tengu, Yamabiko, Kappa
    {30, 1282, {999088u, 530144u, 343233u}, "Two brothers on the pass"},   // 1 Crucible Wasp, 1 Yamabiko: + Yoki, Ninja Yoki, Crucible Wasp
    {30, 1284, {766716u, 697167u}, "Smoke will not help you"},   // 1 Crucible Wasp, 1 Kappa: + Takurobi, Sunakake-baba
    {30, 1286, {149808u, 877853u}, "Burning water"},   // 1 Kappa, 1 Yamabiko: + Abura-sumashi, Oni-bi
    {30, 1288, {226987u, 952527u, 939630u}, "Night attack: two shadows and a door breaker"},   // 1 Takeda Soldier: + Ninja, Ninja, Takeda Soldier
    {30, 1297, {274818u, 536709u, 64722u}, "The old garrison"},   // 2 Skeleton Warrior: + Sentry, Kyokotsu, Sentry
    {30, 1299, {874309u, 321979u, 939630u}, "Three steps too far"},   // 1 Kappa, 1 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Takeda Soldier
    {30, 1349, {257993u, 663148u}, "One left the parade"},   // nobody the tables know: + Yagyo Soldier, Flying Bolt
    // Side mission: the starving fort
    {31, 416, {536709u, 773211u, 766716u}, "Smoke over the graves"},   // 1 Kyokotsu, 1 One-eyed Imp, 1 Skeleton Warrior: + Kyokotsu, Skeleton Warrior, Takurobi
    {31, 417, {482715u, 977294u, 977294u}, "The giant shepherd"},   // 5 Thorned Gaki: + One-eyed Oni, Konaki-Jiji, Konaki-Jiji
    {31, 418, {977294u, 977294u, 357327u}, "Games nobody wins"},   // 2 One-eyed Imp, 2 Thorned Gaki: + Konaki-Jiji, Konaki-Jiji, One-eyed Imp
    {31, 419, {115893u, 340807u}, "Teeth on the ground, claws under it"},   // 2 Thorned Gaki: + Waira, Shunobon
    {31, 423, {445093u, 112396u, 328716u}, "The captain of the wreck"},   // 3 Skeleton Warrior, 2 Lesser Umi-bozu: + Magatsu Warrior, Lesser Umi-bozu, Skeleton Warrior
    {31, 425, {859974u, 859974u, 572983u}, "The marsh worm"},   // 2 Thorned Gaki, 1 Nozuchi: + Gamatsuki, Gamatsuki, Nozuchi
    {31, 427, {560912u, 773211u}, "The warlord himself"},   // 4 Skeleton Warrior, 4 Thorned Gaki: + Yasha, Skeleton Warrior
    {31, 428, {97403u, 281442u}, "Gnawed bones"},   // 3 Skeleton Warrior: + Tesso, Akaname
    {31, 430, {383854u, 530144u, 773211u}, "Slow dead, fast blades"},   // 5 Thorned Gaki, 4 Skeleton Warrior: + Ninja Yoki, Ninja Yoki, Skeleton Warrior
    {31, 432, {714984u}, "It should not be alive"},   // 4 Thorned Gaki: + Aberrant Soldier
    {31, 434, {766716u}, "He hides them all"},   // 5 Thorned Gaki: + Takurobi
    // Suruga, the great battlefield
    {32, 192, {479718u, 478292u, 478292u, 47997u, 89951u, 881539u}, "The school of two swords"},   // 2 Shunobon, 2 Yoki, 16 Outlaw: + Rogue, Rogue, Rogue, Rogue, Outlaw, Rogue
    // Suruga, the burnt villages
    {32, 202, {742079u, 306199u, 478292u}, "The rite is guarded"},   // 2 Dweller, 3 Outlaw, 2 Rogue: + Onmyo Mage, Rogue, Rogue
    // Suruga, the great battlefield
    {32, 207, {344876u, 478292u}, "One long, two short"},   // 3 Shunobon, 2 Yoki, 19 Outlaw: + Rogue, Rogue
    // Suruga, the wet woods
    {32, 219, {859974u, 859974u, 109203u}, "The ape and the frogs"},   // 3 Thorned Gaki, 2 Enki: + Gamatsuki, Gamatsuki, Enki
    {32, 231, {383854u, 530144u, 682367u}, "Startled for a moment, and they are on you"},   // 6 Thorned Gaki, 4 Shunobon: + Ninja Yoki, Ninja Yoki, Shunobon
    // Suruga, the hills of the hungry
    {32, 238, {682367u, 410613u, 534403u}, "It smells fear"},   // 2 Dweller, 2 Shunobon, 2 Yamainu: + Shunobon, Yamainu, Dweller
    // Suruga, the burnt villages
    {32, 251, {479718u, 47997u, 279619u, 89951u}, "Fast hands, heavy hands"},   // 1 Dweller, 7 Outlaw: + Rogue, Rogue, Rogue, Outlaw
    // Suruga, the hills of the hungry
    {32, 252, {534403u, 682367u, 410613u}, "The rats are not alone"},   // 4 Shunobon, 3 Dweller, 2 Yamainu: + Dweller, Shunobon, Yamainu
    // Suruga, the wet woods
    {32, 259, {512025u, 766716u, 766716u}, "Mud to the knees"},   // 5 Thorned Gaki: + Doronyudo, Takurobi, Takurobi
    // Suruga, the river of the oni
    {32, 9, {999088u, 163259u, 6837u}, "Slow fists, numb legs, burning air"},   // nobody the tables know: + Yoki, Red Kappa, Bakegani
    // Suruga, the rat valley
    {32, 35, {479718u, 56972u, 871444u}, "Pressed from the front, stabbed from the side"},   // 1 Thorned Gaki, 2 Outlaw: + Rogue, Rogue, Outlaw
    // Suruga, the river of the oni
    {32, 40, {340807u, 183574u, 929389u, 183574u}, "A face at the wrong moment"},   // 6 Thorned Gaki, 3 Shunobon, 2 Dweller: + Shunobon, Thorned Gaki, Dweller, Thorned Gaki
    // Suruga, the rat valley
    {32, 44, {149808u, 877853u, 143228u}, "An oni, a lamp, a puddle of oil"},   // 2 Yoki: + Abura-sumashi, Oni-bi, Oni-bi
    {32, 45, {478292u, 479718u, 89951u}, "Two pairs of blades, one spear that holds you"},   // 7 Outlaw, 4 Rogue: + Rogue, Rogue, Outlaw
    // Suruga, the river of the oni
    {32, 46, {977294u, 977294u}, "He clings, they bite"},   // 4 Thorned Gaki, 1 Crucible Wasp: + Konaki-Jiji, Konaki-Jiji
    {32, 47, {344876u, 619563u, 279619u, 268425u}, "The line and its sergeant"},   // 3 Crucible Wasp, 1 Shunobon, 5 Ninja: + Rogue, Rogue, Rogue, Rogue
    {32, 50, {340807u, 164356u}, "He laughs first"},   // 3 Thorned Gaki, 2 Shunobon, 2 Skeleton Warrior: + Shunobon, Skeleton Warrior
    // Suruga, the rat valley
    {32, 51, {97403u, 528612u, 528612u, 534403u}, "Something eats the miners"},   // 4 Dweller: + Tesso, Spider, Spider, Dweller
    {32, 52, {859974u, 859974u, 629808u}, "The marsh hums"},   // 3 Crucible Wasp, 2 Thorned Gaki, 1 Outlaw: + Gamatsuki, Gamatsuki, Thorned Gaki
    // Suruga, the river of the oni
    {32, 53, {854502u, 56972u, 306199u}, "He sits behind them"},   // 1 Crucible Wasp, 1 Dweller, 2 Ninja: + Onmyo Mage, Rogue, Rogue
    // Suruga, the rat valley
    {32, 176, {859974u, 859974u, 929389u, 929389u}, "Voices at the pond"},   // 1 Dweller, 1 Lesser Umi-bozu: + Gamatsuki, Gamatsuki, Dweller, Dweller
    // Suruga, the great battlefield
    {32, 190, {512025u, 766716u, 766716u}, "Mud to the knees"},   // 8 Thorned Gaki: + Doronyudo, Takurobi, Takurobi
    {32, 191, {560912u, 682367u, 784697u}, "The host is hungry"},   // 5 Thorned Gaki, 2 Shunobon: + Yasha, Shunobon, Thorned Gaki
    // Suruga, the rat valley
    {32, 193, {536709u, 536709u, 112396u, 343233u}, "Buzzing over the bones"},   // 12 Crucible Wasp, 8 Lesser Umi-bozu: + Kyokotsu, Kyokotsu, Lesser Umi-bozu, Crucible Wasp
    // Suruga, the burnt villages
    {32, 194, {460253u, 460253u, 328716u}, "Startled in the wheel track"},   // 2 Skeleton Warrior, 1 Dweller, 1 Shunobon: + Wheelmonk, Wheelmonk, Skeleton Warrior
    // Suruga, the wet woods
    {32, 195, {270192u, 183574u, 340807u, 183574u}, "The nest"},   // 8 Shunobon, 8 Thorned Gaki, 4 Crucible Wasp: + Crucible Wasp, Thorned Gaki, Shunobon, Thorned Gaki
    // Suruga, the hills of the hungry
    {32, 196, {328716u, 629808u, 629808u}, "Another one gets up"},   // 2 Crucible Wasp, 2 Skeleton Warrior, 2 Thorned Gaki: + Skeleton Warrior, Thorned Gaki, Thorned Gaki
    {32, 197, {109203u, 340807u, 340807u}, "The court of the ape king"},   // 2 Thorned Gaki: + Enki, Shunobon, Shunobon
    {32, 198, {697167u, 863061u, 863061u}, "Blind among the teeth"},   // 6 Thorned Gaki: + Sunakake-baba, Yamanba, Yamanba
    // Suruga, the river of the oni
    {32, 199, {773211u, 831642u}, "Another one gets up"},   // 7 Thorned Gaki, 3 Shunobon, 2 Skeleton Warrior: + Skeleton Warrior, Skeleton Warrior
    // Suruga, the great battlefield
    {32, 200, {257993u, 663148u, 663148u}, "The parade and its strays"},   // 6 Thorned Gaki: + Yagyo Soldier, Flying Bolt, Flying Bolt
    // Suruga, the hills of the hungry
    {32, 201, {243822u, 977294u, 977294u, 773211u}, "The giant gravedigger"},   // 13 Skeleton Warrior: + One-eyed Oni, Konaki-Jiji, Konaki-Jiji, Skeleton Warrior
    // Suruga, the river of the oni
    {32, 203, {629808u, 629808u, 340807u, 534403u}, "One more mouth"},   // 9 Dweller, 6 Thorned Gaki, 4 Shunobon, 2 Outlaw: + Thorned Gaki, Thorned Gaki, Shunobon, Dweller
    // Suruga, the burnt villages
    {32, 204, {977294u, 977294u, 328716u}, "Cold water, cold weight"},   // 2 Lesser Umi-bozu, 2 Skeleton Warrior: + Konaki-Jiji, Konaki-Jiji, Skeleton Warrior
    // Suruga, the hills of the hungry
    {32, 205, {109203u, 340807u, 386349u}, "The ape took over the mine"},   // 6 Dweller: + Enki, Shunobon, Shunobon
    {32, 206, {243822u, 386349u, 621270u}, "Too big for the tunnel"},   // 6 Dweller: + One-eyed Oni, Shunobon, Shunobon
    // Suruga, the river of the oni
    {32, 208, {698145u, 12014u, 646459u, 478292u, 268122u}, "Look at the odachi, die by the knives"},   // 11 Outlaw: + Rebel Ronin, Ninja, Ninja, Rogue, Ninja
    // Suruga, the hills of the hungry
    {32, 209, {977294u, 977294u, 629808u}, "A crying stone in the graveyard"},   // 3 Thorned Gaki, 2 Skeleton Warrior: + Konaki-Jiji, Konaki-Jiji, Thorned Gaki
    // Suruga, the great battlefield
    {32, 210, {512025u, 340807u, 629808u}, "The field walks"},   // 5 Thorned Gaki, 4 Shunobon: + Doronyudo, Shunobon, Thorned Gaki
    // Suruga, the wet woods
    {32, 212, {410613u, 863061u, 863061u}, "The hound does not mind them"},   // 4 Crucible Wasp: + Yamainu, Yamanba, Yamanba
    // Suruga, the hills of the hungry
    {32, 213, {999088u, 597530u, 597530u}, "Two brothers and their dogs"},   // 2 Thorned Gaki: + Yoki, Ninja Yoki, Ninja Yoki
    // Suruga, the great battlefield
    {32, 214, {931704u, 12014u, 478292u}, "Three quick ones"},   // 3 Thorned Gaki, 3 Outlaw, 3 Rogue: + Ninja, Ninja, Rogue
    // Suruga, the river of the oni
    {32, 215, {269224u, 268122u, 226987u, 269224u}, "A door breaker and two thieves"},   // 8 Outlaw: + Rogue, Ninja, Ninja, Rogue
    // Suruga, the burnt villages
    {32, 216, {149808u, 460253u, 460253u}, "Fire over the oiled field"},   // 4 Skeleton Warrior: + Abura-sumashi, Wheelmonk, Wheelmonk
    // Suruga, the river of the oni
    {32, 218, {977294u, 977294u, 340807u}, "False children"},   // 2 Skeleton Warrior, 1 Shunobon, 1 Thorned Gaki: + Konaki-Jiji, Konaki-Jiji, Shunobon
    // Suruga, the great battlefield
    {32, 220, {707465u, 663148u, 831642u}, "The march that never ended"},   // 4 Skeleton Warrior: + Yagyo Soldier, Flying Bolt, Skeleton Warrior
    // Suruga, the hills of the hungry
    {32, 221, {410613u, 863061u, 773211u, 863061u}, "Dogs of the battlefield"},   // 13 Skeleton Warrior: + Yamainu, Yamanba, Skeleton Warrior, Yamanba
    // Suruga, the great battlefield
    {32, 222, {149808u, 877853u, 939474u}, "Oil, sparks and hungry mouths"},   // 5 Thorned Gaki: + Abura-sumashi, Oni-bi, Oni-bi
    {32, 223, {460253u, 460253u, 270192u}, "Wheels through the pack"},   // 3 Thorned Gaki, 1 Crucible Wasp: + Wheelmonk, Wheelmonk, Crucible Wasp
    // Suruga, the river of the oni
    {32, 224, {629808u, 682367u, 629808u}, "The hungry follow"},   // 6 Thorned Gaki, 2 Shunobon, 2 Skeleton Warrior: + Thorned Gaki, Shunobon, Thorned Gaki
    // Suruga, the burnt villages
    {32, 225, {269224u, 306199u, 56972u, 775966u}, "They hold you, he breaks you"},   // 2 Thorned Gaki, 2 Outlaw: + Rogue, Rogue, Rogue, Outlaw
    // Suruga, the river of the oni
    {32, 226, {859974u, 859974u, 164356u}, "The marsh kept their armour"},   // 3 Skeleton Warrior, 2 Lesser Umi-bozu: + Gamatsuki, Gamatsuki, Skeleton Warrior
    // Suruga, the burnt villages
    {32, 227, {766716u, 766716u, 929389u}, "He hides them all"},   // 4 Dweller, 3 Thorned Gaki: + Takurobi, Takurobi, Dweller
    // Suruga, the great battlefield
    {32, 228, {836952u, 478292u, 47997u}, "Slow blade, fast blades"},   // 1 Skeleton Warrior, 1 Thorned Gaki, 5 Rogue: + Rebel Ronin, Rogue, Rogue
    // Suruga, the river of the oni
    {32, 229, {859974u, 859974u, 328716u}, "Toads and hungry mouths"},   // 3 Thorned Gaki, 2 Skeleton Warrior: + Gamatsuki, Gamatsuki, Skeleton Warrior
    // Suruga, the great battlefield
    {32, 230, {279619u, 881539u, 352443u}, "One good swordsman"},   // 3 Outlaw: + Rogue, Rogue, Outlaw
    // Suruga, the rat valley
    {32, 232, {97403u, 356127u, 460253u}, "The cellar"},   // nobody the tables know: + Tesso, Akaname, Wheelmonk
    {32, 233, {270192u, 112396u, 999088u}, "A few stings"},   // 2 Lesser Umi-bozu, 2 Yoki, 1 Crucible Wasp: + Crucible Wasp, Lesser Umi-bozu, Yoki
    // Suruga, the great battlefield
    {32, 234, {766716u, 536709u, 536709u}, "They come out of the smoke"},   // 3 Thorned Gaki: + Takurobi, Kyokotsu, Kyokotsu
    // Suruga, the burnt villages
    {32, 235, {344876u, 871444u, 884683u, 352443u}, "The line and its sergeant"},   // 2 Thorned Gaki, 2 Outlaw: + Rogue, Outlaw, Outlaw, Outlaw
    {32, 236, {112396u, 328716u}, "They come with the tide"},   // 2 Lesser Umi-bozu, 2 Shunobon, 2 Skeleton Warrior: + Lesser Umi-bozu, Skeleton Warrior
    // Suruga, the wet woods
    {32, 239, {272983u, 163259u, 163259u}, "The old river god"},   // 1 Lesser Umi-bozu, 1 Shunobon: + Garappa, Red Kappa, Red Kappa
    // Suruga, the rat valley
    {32, 240, {281442u, 356127u}, "The tongue in the dark"},   // 4 Dweller, 3 Thorned Gaki: + Akaname, Akaname
    // Suruga, the burnt villages
    {32, 241, {530144u, 597530u, 386349u}, "Startled for a moment, and they are on you"},   // 5 Shunobon, 3 Thorned Gaki: + Ninja Yoki, Ninja Yoki, Shunobon
    // Suruga, the river of the oni
    {32, 242, {512025u, 340807u, 929389u}, "The mud stands up"},   // 5 Shunobon, 2 Dweller: + Doronyudo, Shunobon, Dweller
    // Suruga, the great battlefield
    {32, 243, {536709u, 536709u, 766716u}, "Faces in the smoke"},   // 4 Shunobon: + Kyokotsu, Kyokotsu, Takurobi
    // Suruga, the hills of the hungry
    {32, 244, {977294u, 977294u, 270192u}, "Weight on your back, stings in your face"},   // 3 Skeleton Warrior, 2 Crucible Wasp: + Konaki-Jiji, Konaki-Jiji, Crucible Wasp
    // Suruga, the great battlefield
    {32, 245, {109203u, 340807u, 183574u}, "The fair is over"},   // 5 Thorned Gaki, 2 Shunobon, 1 Rogue: + Enki, Shunobon, Thorned Gaki
    // Suruga, the burnt villages
    {32, 246, {26204u, 439646u, 929389u}, "Do not look up"},   // 1 Lesser Umi-bozu, 1 Mikoshi Nyudo: + Karakasa Umbrella, Karakasa Umbrella, Dweller
    // Suruga, the river of the oni
    {32, 247, {188177u, 836952u, 478292u}, "The seal and the great sword"},   // 8 Outlaw: + Onmyo Mage, Rebel Ronin, Rogue
    // Suruga, the rat valley
    {32, 248, {881539u, 279619u, 306199u}, "He waits for your mistake"},   // 3 Crucible Wasp, 1 Skeleton Warrior, 4 Outlaw: + Rogue, Rogue, Rogue
    // Suruga, the river of the oni
    {32, 249, {774101u, 163259u, 163259u}, "Who lives on the drowned"},   // 2 Thorned Gaki: + Garappa, Red Kappa, Red Kappa
    {32, 250, {279619u, 881539u}, "He has fought before"},   // 5 Outlaw: + Rogue, Rogue
    // Suruga, the wet woods
    {32, 253, {109203u, 912932u, 328716u}, "The ape robs the dead"},   // 1 Crucible Wasp, 1 Skeleton Warrior: + Enki, Yamabiko, Skeleton Warrior
    // Suruga, the hills of the hungry
    {32, 254, {766716u, 871539u}, "The battlefield still burns"},   // 3 Skeleton Warrior: + Takurobi, Snowclops
    // Suruga, the great battlefield
    {32, 255, {859974u, 859974u}, "The laughing pond"},   // 3 Shunobon, 3 Thorned Gaki: + Gamatsuki, Gamatsuki
    // Suruga, the river of the oni
    {32, 256, {328716u, 328716u, 270192u}, "The grave next door"},   // 3 Dweller, 2 Skeleton Warrior, 1 Crucible Wasp, 2 Outlaw: + Skeleton Warrior, Skeleton Warrior, Crucible Wasp
    {32, 257, {115893u, 697167u}, "The ground opens"},   // 4 Thorned Gaki: + Waira, Sunakake-baba
    // Suruga, the burnt villages
    {32, 258, {460253u, 460253u, 831642u}, "The burning pyre carts"},   // 2 Skeleton Warrior, 2 Thorned Gaki: + Wheelmonk, Wheelmonk, Skeleton Warrior
    // Suruga, the hills of the hungry
    {32, 260, {863061u, 863061u, 629808u}, "The hags feed them"},   // 3 Shunobon, 2 Thorned Gaki: + Yamanba, Yamanba, Thorned Gaki
    // Suruga, the great battlefield
    {32, 261, {445093u, 536709u, 536709u}, "Called by a dead captain"},   // 3 Thorned Gaki: + Magatsu Warrior, Kyokotsu, Kyokotsu
    // Suruga, the rat valley
    {32, 262, {97403u, 356127u, 281442u}, "Below the drain"},   // 3 Lesser Umi-bozu: + Tesso, Akaname, Akaname
    // Suruga, the hills of the hungry
    {32, 263, {999088u, 386349u, 386349u}, "The oni at the back"},   // 3 Thorned Gaki: + Yoki, Shunobon, Shunobon
    // Suruga, the river of the oni
    {32, 264, {929389u, 534403u}, "The rats are not alone"},   // 4 Thorned Gaki, 3 Skeleton Warrior, 2 Dweller, 1 Rogue: + Dweller, Dweller
    // Suruga, the rat valley
    {32, 267, {445093u, 383854u, 697167u}, "The night watch of the dead"},   // nobody the tables know: + Magatsu Warrior, Ninja Yoki, Sunakake-baba
    {32, 268, {445093u, 536709u, 536709u}, "The captain of the grave"},   // 1 Skeleton Warrior: + Magatsu Warrior, Kyokotsu, Kyokotsu
    {32, 613, {269224u, 306199u}, "He opens every guard"},   // 1 Dweller, 1 Outlaw: + Rogue, Rogue
    // Suruga, the river of the oni
    {32, 1008, {479718u, 268425u}, "Two blades, no pause"},   // 2 Dweller, 4 Outlaw: + Rogue, Rogue
    {32, 1009, {479718u, 881539u}, "The quick hand"},   // 5 Outlaw: + Rogue, Rogue
    // Suruga, the rat valley
    {32, 1165, {931704u, 168877u}, "A shadow"},   // 1 Outlaw, 1 Rogue: + Ninja, Ninja
    // Suruga, the river of the oni
    {32, 1273, {999088u, 530144u, 530144u}, "The honey thieves"},   // 1 Crucible Wasp, 1 Ninja Yoki, 1 Thorned Gaki, 1 Rogue: + Yoki, Ninja Yoki, Ninja Yoki
    // Suruga, the rat valley
    {32, 1274, {97403u, 356127u, 553568u}, "The mouth of the sewer"},   // 1 Kappa: + Tesso, Akaname, Kappa
    {32, 1278, {281442u, 871539u}, "It hangs above you"},   // 1 Kappa: + Akaname, Snowclops
    // Suruga, the river of the oni
    {32, 1279, {149808u, 143228u}, "It drags the lamp behind it"},   // 1 Crucible Wasp, 1 Yamainu: + Abura-sumashi, Oni-bi
    // Suruga, the rat valley
    {32, 1281, {698145u, 89951u, 775966u}, "Long sweep, two points"},   // 1 Thorned Gaki, 1 Outlaw: + Rebel Ronin, Outlaw, Outlaw
    // Suruga, the river of the oni
    {32, 1283, {875240u, 875240u}, "She sings them ashore"},   // 2 Lesser Umi-bozu, 1 Dweller: + Nure-onna, Nure-onna
    {32, 1285, {774101u, 697167u}, "Flies over the water"},   // 1 Crucible Wasp, 1 Kappa: + Garappa, Sunakake-baba
    {32, 1287, {999088u, 939474u}, "The foreman"},   // 2 Dweller: + Yoki, Oni-bi
    // Suruga, the rat valley
    {32, 1289, {714984u, 528612u, 83158u}, "What the alchemists threw away"},   // 1 Thorned Gaki: + Aberrant Soldier, Spider, Thorned Gaki
    // Suruga, the river of the oni
    {32, 1290, {243822u, 977294u, 977294u}, "The giant shepherd"},   // 2 Thorned Gaki: + One-eyed Oni, Konaki-Jiji, Konaki-Jiji
    {32, 1291, {698145u, 775966u}, "Wait for his swing"},   // 1 Outlaw: + Rebel Ronin, Outlaw
    // Suruga, the rat valley
    {32, 1292, {714984u, 528612u, 534403u}, "The shaft the alchemists closed"},   // 1 Dweller, 1 Thorned Gaki: + Aberrant Soldier, Spider, Dweller
    // Suruga, the wet woods
    {32, 1293, {572983u, 912932u, 912932u}, "The stones wake them up"},   // 1 Thorned Gaki: + Nozuchi, Yamabiko, Yamabiko
    // Suruga, the rat valley
    {32, 1294, {97403u, 356127u, 929389u}, "The court of the rat king"},   // 1 Dweller: + Tesso, Akaname, Dweller
    // Suruga, the river of the oni
    {32, 1295, {115893u, 682367u, 914005u}, "Teeth on the ground, claws under it"},   // 2 Thorned Gaki: + Waira, Shunobon, Shunobon
    // Suruga, the burnt villages
    {32, 1296, {250251u, 597530u}, "Look up, and they bite"},   // 2 Thorned Gaki: + Karasu Tengu, Ninja Yoki
    // Suruga, the great battlefield
    {32, 1298, {698145u, 854502u, 352443u}, "The general and his seer"},   // 1 Outlaw: + Rebel Ronin, Onmyo Mage, Outlaw
    // Suruga, the burnt villages
    {32, 1300, {560912u, 597530u, 597530u}, "The warlord and his runner"},   // 1 Thorned Gaki: + Yasha, Ninja Yoki, Ninja Yoki
    {32, 1301, {774101u, 859974u, 112396u}, "The lake looks back"},   // 1 Lesser Umi-bozu, 1 Skeleton Warrior: + Garappa, Gamatsuki, Lesser Umi-bozu
    // Suruga, the great battlefield
    {32, 1302, {445093u, 434889u, 164356u}, "The sunken patrol"},   // 1 Kappa: + Magatsu Warrior, Skeleton Warrior, Skeleton Warrior
    // Suruga, the burnt villages
    {32, 1303, {250251u, 697167u}, "Look up"},   // 1 Lesser Umi-bozu, 1 Thorned Gaki: + Karasu Tengu, Sunakake-baba
    // Suruga, the great battlefield
    {32, 1304, {429222u, 871539u}, "She sees you first"},   // 1 Thorned Gaki: + Ubume, Snowclops
    {32, 1305, {663148u, 536709u, 536709u}, "Stunned in the middle of the pack"},   // 1 Thorned Gaki: + Flying Bolt, Kyokotsu, Kyokotsu
    // Suruga, the burnt villages
    {32, 1306, {352684u, 26204u, 26204u}, "Held down for the hammer"},   // 2 Thorned Gaki: + Ippon-Datara, Karakasa Umbrella, Karakasa Umbrella
    // Suruga, the great battlefield
    {32, 1307, {766716u, 871539u}, "Smoke first"},   // 2 Thorned Gaki: + Takurobi, Snowclops
    // Suruga, the burnt villages
    {32, 1308, {97403u, 553568u}, "The floor moves"},   // 1 Shunobon: + Tesso, Kappa
    {32, 1309, {560912u, 663148u}, "He takes command"},   // 2 Thorned Gaki, 1 Outlaw: + Yasha, Flying Bolt
    // Suruga, the great battlefield
    {32, 1310, {560912u, 578081u}, "The warlord himself"},   // 2 Thorned Gaki: + Yasha, Oni-bi
    // Suruga, the burnt villages
    {32, 1311, {443136u, 939474u, 443136u}, "Follow the lights"},   // 2 Thorned Gaki: + Koroka, Oni-bi, Koroka
    // Suruga, the great battlefield
    {32, 1312, {115893u, 340807u, 386349u}, "Teeth on the ground, claws under it"},   // 2 Thorned Gaki: + Waira, Shunobon, Shunobon
    // Suruga, the burnt villages
    {32, 1313, {188177u, 56972u, 352443u}, "He sits behind them"},   // 1 Thorned Gaki, 1 Outlaw: + Onmyo Mage, Rogue, Outlaw
    // Suruga, the great battlefield
    {32, 1314, {429222u, 597530u, 429222u}, "Her scream, their teeth"},   // 1 Thorned Gaki: + Ubume, Ninja Yoki, Ubume
    // Suruga, the wet woods
    {32, 1315, {572983u, 912932u, 912932u}, "He rolls through the swarm"},   // 1 Crucible Wasp, 1 Thorned Gaki: + Nozuchi, Yamabiko, Yamabiko
    {32, 1316, {272983u, 163259u, 163259u}, "Drowned soldiers"},   // 1 Skeleton Warrior: + Garappa, Red Kappa, Red Kappa
    {32, 1318, {410613u, 863061u, 863061u}, "The hunt"},   // 2 Thorned Gaki: + Yamainu, Yamanba, Yamanba
    // Suruga, the hills of the hungry
    {32, 1319, {999088u, 340807u, 196792u}, "Something heavy comes"},   // 1 Thorned Gaki: + Yoki, Shunobon, Shunobon
    // Suruga, the wet woods
    {32, 1320, {774101u, 859974u, 553568u}, "Everything in this pond"},   // 1 Kappa: + Garappa, Gamatsuki, Kappa
    {32, 1321, {410613u, 863061u, 863061u}, "Frightened prey"},   // 1 Shunobon, 1 Thorned Gaki: + Yamainu, Yamanba, Yamanba
    // Suruga, the hills of the hungry
    {32, 1322, {97403u, 356127u, 784697u}, "Vermin of one cellar"},   // 2 Thorned Gaki: + Tesso, Akaname, Thorned Gaki
    {32, 1323, {149808u, 597530u, 597530u}, "Slippery stones, sharp teeth"},   // 1 Thorned Gaki: + Abura-sumashi, Ninja Yoki, Ninja Yoki
    {32, 1324, {410613u, 863061u, 863061u}, "The hunters' ford"},   // 2 Kappa: + Yamainu, Yamanba, Yamanba
    {32, 1351, {109203u, 977294u, 439646u}, "The travelling circus"},   // nobody the tables know: + Enki, Konaki-Jiji, Karakasa Umbrella
    // Side mission: the thunder graves
    {33, 550, {328716u, 328716u, 986563u}, "The last battle"},   // 5 Skeleton Warrior, 3 Gaki, 3 Grudge Spirit: + Skeleton Warrior, Skeleton Warrior, Gaki
    {33, 551, {536709u, 536709u}, "Bones and wailing"},   // 5 Gaki, 3 Grudge Spirit: + Kyokotsu, Kyokotsu
    {33, 554, {445093u, 697167u}, "Buried army"},   // 1 Skeleton Warrior, 1 Sunakake-baba: + Magatsu Warrior, Sunakake-baba
    {33, 557, {328716u, 663148u}, "The storm wakes them"},   // 3 Gaki, 2 Skeleton Warrior, 1 Flying Bolt: + Skeleton Warrior, Flying Bolt
    {33, 1122, {766716u}, "The battlefield still burns"},   // 2 Skeleton Warrior: + Takurobi
    // Kurama, the mountain of the tengu
    {34, 71, {707465u, 663148u}, "The night parade"},   // 1 Karakasa Umbrella: + Yagyo Soldier, Flying Bolt
    {34, 73, {774101u, 859974u, 859974u}, "The poison pond"},   // 2 Red Kappa: + Garappa, Gamatsuki, Gamatsuki
    {34, 75, {143228u, 403097u, 250251u}, "Night flight"},   // 3 Oni-bi, 2 Karasu Tengu, 1 Dweller: + Oni-bi, Dweller, Karasu Tengu
    {34, 77, {553568u, 553568u, 163259u}, "The river is near"},   // 2 Red Kappa, 1 Gaki, 1 Kappa: + Kappa, Kappa, Red Kappa
    {34, 79, {863061u, 863061u, 26204u}, "His kitchen"},   // 2 Karakasa Umbrella, 2 Snowclops: + Yamanba, Yamanba, Karakasa Umbrella
    {34, 80, {257993u, 663148u}, "The parade and its strays"},   // 1 Gaki, 1 Kappa: + Yagyo Soldier, Flying Bolt
    {34, 85, {149808u, 383854u}, "Do not step on the wet stones"},   // 1 Gaki, 1 Oni-bi: + Abura-sumashi, Ninja Yoki
    {34, 90, {970966u, 597530u}, "Rain from above"},   // 2 Karakasa Umbrella: + Karasu Tengu, Ninja Yoki
    {34, 91, {536709u, 536709u}, "You look up, he is behind you"},   // 4 Mikoshi Nyudo, 2 Karakasa Umbrella: + Kyokotsu, Kyokotsu
    {34, 99, {766716u}, "He hides them all"},   // 3 Mikoshi Nyudo, 1 Dweller: + Takurobi
    {34, 101, {859974u, 859974u, 26204u}, "Rainy season"},   // 1 Karakasa Umbrella, 1 Red Kappa: + Gamatsuki, Gamatsuki, Karakasa Umbrella
    {34, 102, {26204u, 439646u, 597530u}, "Do not look up"},   // 1 Mikoshi Nyudo, 1 Ninja Yoki, 1 One-eyed Imp: + Karakasa Umbrella, Karakasa Umbrella, Ninja Yoki
    {34, 443, {460253u, 460253u, 163259u, 143228u}, "Numb in the wheel track"},   // 3 Oni-bi, 3 Red Kappa, 2 Wheelmonk: + Wheelmonk, Wheelmonk, Red Kappa, Oni-bi
    {34, 530, {697167u}, "Sand in your eyes"},   // 2 Karakasa Umbrella, 1 Karasu Tengu, 1 Magatsu Warrior: + Sunakake-baba
    {34, 539, {352684u, 877853u}, "Held where he lands"},   // 1 Karakasa Umbrella: + Ippon-Datara, Oni-bi
    {34, 540, {250251u, 383854u}, "From the water, from the sky"},   // 1 Red Kappa, 1 Sunakake-baba: + Karasu Tengu, Ninja Yoki
    {34, 541, {410613u, 863061u}, "Two hags in the rain"},   // 2 Karakasa Umbrella: + Yamainu, Yamanba
    {34, 542, {163259u}, "Watch the numb hands"},   // 3 Oni-bi, 2 One-eyed Imp, 2 Red Kappa: + Red Kappa
    {34, 670, {597530u, 26204u}, "He is the distraction"},   // 4 Mikoshi Nyudo, 2 Karakasa Umbrella, 1 Ninja Yoki: + Ninja Yoki, Karakasa Umbrella
    {34, 671, {163259u}, "Numb, then eaten"},   // 2 Oni-bi, 2 Red Kappa, 1 Gaki: + Red Kappa
    {34, 1250, {109203u}, "He jumps in from the side"},   // 2 Oni-bi: + Enki
    // The training ground
    {35, 389, {874309u, 321979u, 854502u}, "Spears under seals"},   // 1 Jailer Oni, 1 Skeleton Warrior, 1 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Onmyo Mage
    {35, 620, {168877u, 268122u, 939630u}, "Night attack: two shadows and a door breaker"},   // 1 Takeda Soldier: + Ninja, Ninja, Takeda Soldier
    // Side mission: the robbers' tomb
    {36, 21, {429222u, 530144u, 112396u}, "Her scream covers the steps"},   // 1 Lesser Umi-bozu, 1 Ninja Yoki, 1 Rogue: + Ubume, Ninja Yoki, Lesser Umi-bozu
    {36, 22, {416882u, 306199u, 478292u}, "The rite is guarded"},   // 1 Rogue: + Onmyo Mage, Rogue, Rogue
    {36, 23, {274818u, 536709u}, "The sealed tomb"},   // nobody the tables know: + Sentry, Kyokotsu
    {36, 24, {836952u, 478292u, 306199u, 47997u}, "Slow blade, fast blades"},   // 4 Skeleton Warrior, 13 Rogue: + Rebel Ronin, Rogue, Rogue, Rogue
    {36, 25, {97403u, 356127u}, "Gnawed bones"},   // 1 Skeleton Warrior: + Tesso, Akaname
    {36, 26, {766716u, 621270u}, "The parade comes out of the smoke"},   // 1 Yagyo Soldier: + Takurobi, Shunobon
    {36, 27, {698145u}, "Wait for his swing"},   // 4 Skeleton Warrior, 9 Rogue: + Rebel Ronin
    {36, 28, {479718u}, "The quick hand"},   // 2 Skeleton Warrior, 2 Rogue: + Rogue
    {36, 29, {698145u}, "The great sword"},   // 3 Skeleton Warrior, 7 Rogue: + Rebel Ronin
    {36, 749, {269224u}, "He opens every guard"},   // 1 Skeleton Warrior, 1 Rogue: + Rogue
    {36, 1331, {445093u, 536709u}, "The captain of the grave"},   // 1 Skeleton Warrior: + Magatsu Warrior, Kyokotsu
    // A place for tests
    {37, 389, {479718u, 306199u, 619563u}, "Pressed from the front, stabbed from the side"},   // nobody the tables know: + Rogue, Rogue, Rogue
    // Kyoto, the spider quarter
    {38, 665, {772215u, 772215u, 295344u, 115893u}, "You hang there, he digs"},   // 6 Spider, 3 Yamabiko, 2 Waira: + Spider, Spider, Yamabiko, Waira
    // Kyoto east, the river Kamo
    {38, 695, {977294u, 560912u, 530144u}, "He is fast and you are heavy"},   // 2 Konaki-Jiji, 2 Ninja Yoki, 2 Yasha: + Konaki-Jiji, Yasha, Ninja Yoki
    {38, 696, {530144u, 560912u, 863061u}, "Knives everywhere"},   // 2 Ninja Yoki, 2 Yamanba, 2 Yasha: + Ninja Yoki, Yasha, Yamanba
    // Kyoto, the spider quarter
    {38, 699, {530144u, 597530u, 772215u}, "Slowed by the web, and they are quick"},   // 6 Spider, 2 Ippon-Datara: + Ninja Yoki, Ninja Yoki, Spider
    // Kyoto east, the river Kamo
    {38, 125, {345505u, 271157u, 193768u}, "The Yagyu school"},   // 1 Kappa, 1 Shogunate Soldier: + Yagyo Soldier, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the spider quarter
    {38, 159, {955921u, 271157u, 193768u}, "Powder behind the spears"},   // 1 Mikoshi Nyudo, 1 Shunobon, 2 Shogunate Soldier: + Alchemist, Shogunate Soldier, Shogunate Soldier
    // Kyoto east, the river Kamo
    {38, 165, {188177u, 380413u, 717003u, 125223u}, "The seal and the great sword"},   // 7 Shogunate Soldier, 6 Ninja: + Onmyo Mage, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the spider quarter
    {38, 270, {109203u, 977294u, 340807u, 977294u}, "The ape's new toy"},   // 1 Konaki-Jiji, 1 Shunobon, 1 Yamabiko, 2 Shogunate Soldier: + Enki, Konaki-Jiji, Shunobon, Konaki-Jiji
    // Kyoto east, the river Kamo
    {38, 274, {859974u, 859974u, 536709u, 757531u}, "Left at the pond"},   // 1 Kappa, 1 Konaki-Jiji, 1 Kyokotsu: + Gamatsuki, Gamatsuki, Kyokotsu, Kappa
    {38, 280, {977294u, 977294u, 536709u}, "Do not pick it up"},   // 3 Kyokotsu, 1 Kappa, 1 Konaki-Jiji: + Konaki-Jiji, Konaki-Jiji, Kyokotsu
    // Kyoto, the spider quarter
    {38, 350, {109203u, 682367u, 112396u}, "Two leapers"},   // 1 Lesser Umi-bozu, 1 Ninja Yoki: + Enki, Shunobon, Lesser Umi-bozu
    {38, 351, {149808u, 383854u, 530144u, 528612u}, "The oiled thread"},   // 21 Spider: + Abura-sumashi, Ninja Yoki, Ninja Yoki, Spider
    // Kyoto east, the river Kamo
    {38, 358, {345505u, 12014u, 226987u}, "The master and his shadows"},   // 1 Shogunate Soldier: + Yagyo Soldier, Ninja, Ninja
    // Kyoto, the spider quarter
    {38, 359, {97403u, 534403u, 929389u}, "What lives under the webs"},   // 3 Spider: + Tesso, Dweller, Dweller
    {38, 360, {560912u, 621270u, 621270u}, "The warlord and his runners"},   // 1 Ninja Yoki, 1 Spider: + Yasha, Shunobon, Shunobon
    {38, 361, {109203u, 295344u, 772215u, 597530u}, "The ape in the treetops"},   // 2 Spider, 1 Ninja Yoki, 1 Yamabiko: + Enki, Yamabiko, Spider, Ninja Yoki
    {38, 362, {115893u, 536709u}, "From below, while you hang there"},   // 3 Spider: + Waira, Kyokotsu
    // Kyoto east, the river Kamo
    {38, 363, {955921u, 912389u, 505853u, 955262u}, "Smoke, and an axe comes out of it"},   // 1 Yagyo Soldier, 3 Shogunate Soldier, 2 Ninja: + Alchemist, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the spider quarter
    {38, 364, {410613u, 863061u, 863061u}, "Driven into the nets"},   // 2 Spider: + Yamainu, Yamanba, Yamanba
    {38, 366, {97403u, 460253u}, "The king of the rats"},   // 21 Spider: + Tesso, Wheelmonk
    // Kyoto east, the river Kamo
    {38, 367, {875240u, 875240u}, "She sings them ashore"},   // 1 Kappa, 1 Lesser Umi-bozu, 1 Shogunate Soldier: + Nure-onna, Nure-onna
    // Kyoto, the spider quarter
    {38, 368, {977294u, 977294u, 697167u}, "The desert cries"},   // 4 Lesser Umi-bozu, 2 Sunakake-baba: + Konaki-Jiji, Konaki-Jiji, Sunakake-baba
    {38, 369, {560912u, 530144u, 530144u}, "The spider's guest"},   // 1 Spider: + Yasha, Ninja Yoki, Ninja Yoki
    {38, 370, {955921u, 931704u, 646459u}, "Bombs from the back, knives from the side"},   // 2 Shogunate Soldier: + Alchemist, Ninja, Ninja
    {38, 371, {536709u, 766716u, 536709u}, "One more in the ground"},   // 1 Spider: + Kyokotsu, Takurobi, Kyokotsu
    // Kyoto east, the river Kamo
    {38, 374, {429222u, 536709u, 757531u}, "Drowned voices"},   // 1 Kappa, 1 Kyokotsu, 1 Lesser Umi-bozu: + Ubume, Kyokotsu, Kappa
    // Kyoto, the spider quarter
    {38, 376, {112396u, 572983u}, "Cold hands"},   // 4 Lesser Umi-bozu, 1 Nozuchi, 1 Oni-bi: + Lesser Umi-bozu, Nozuchi
    {38, 377, {714984u, 443136u}, "Gone wrong"},   // 1 Ninja Yoki, 1 Spider: + Aberrant Soldier, Koroka
    {38, 378, {482715u, 621270u}, "Webs for a giant"},   // 1 Ninja Yoki, 1 Spider: + One-eyed Oni, Shunobon
    // Kyoto east, the river Kamo
    {38, 380, {912389u, 952527u, 931704u}, "A door breaker and two thieves"},   // 1 Shogunate Soldier: + Shogunate Soldier, Ninja, Ninja
    {38, 381, {859974u, 859974u, 530144u, 597530u}, "Knives in the reeds"},   // 1 Ninja Yoki, 1 Thorned Gaki, 1 Ninja: + Gamatsuki, Gamatsuki, Ninja Yoki, Ninja Yoki
    {38, 384, {271157u, 193768u}, "The spear at the back"},   // 1 Ninja Yoki, 1 Yoki, 2 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier
    {38, 386, {272983u, 697167u}, "He rules the water"},   // 1 Ninja Yoki: + Garappa, Sunakake-baba
    // Kyoto, the spider quarter
    {38, 405, {482715u, 977294u, 977294u}, "Look at him, not at them"},   // 1 Gaki, 1 Shunobon: + One-eyed Oni, Konaki-Jiji, Konaki-Jiji
    {38, 457, {345505u, 271157u, 193768u}, "The Yagyu school"},   // 1 Shogunate Soldier: + Yagyo Soldier, Shogunate Soldier, Shogunate Soldier
    {38, 497, {714984u, 528612u, 528612u}, "What the alchemists threw away"},   // 1 Gaki, 1 Thorned Gaki: + Aberrant Soldier, Spider, Spider
    {38, 503, {271157u, 193768u, 742079u}, "Spears under seals"},   // 1 Ninja Yoki, 1 One-eyed Imp, 5 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Onmyo Mage
    {38, 506, {262925u, 262925u, 717003u}, "One good swordsman"},   // 1 Ninja Yoki, 2 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    {38, 507, {912389u, 125223u, 262925u}, "The butcher and his boys"},   // 1 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    {38, 511, {193768u, 125223u, 717003u}, "The line and its sergeant"},   // 1 Ninja Yoki, 1 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    {38, 514, {646459u, 226987u}, "A knife"},   // 1 Konaki-Jiji, 1 One-eyed Imp, 5 Shogunate Soldier: + Ninja, Ninja
    {38, 515, {354265u, 271157u, 380413u}, "Long sweep, two points"},   // 1 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    {38, 568, {240622u, 262925u}, "Fire from behind"},   // 1 One-eyed Imp, 1 Shunobon, 5 Shogunate Soldier: + Alchemist Soldier, Shogunate Soldier
    {38, 570, {912389u, 931704u, 646459u}, "A door breaker and two thieves"},   // 1 Shogunate Soldier: + Shogunate Soldier, Ninja, Ninja
    {38, 572, {345505u, 226987u, 952527u, 717003u}, "The master and his shadows"},   // 1 Shunobon, 1 Yagyo Soldier, 3 Shogunate Soldier: + Yagyo Soldier, Ninja, Ninja, Shogunate Soldier
    {38, 574, {262925u, 125223u}, "A clean cut"},   // 2 Konaki-Jiji, 2 Yamabiko, 4 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier
    {38, 575, {482715u, 912932u, 977294u}, "The giant throws nothing, he walks"},   // 2 Yamabiko, 1 Kappa, 1 Konaki-Jiji: + One-eyed Oni, Yamabiko, Konaki-Jiji
    // Kyoto east, the river Kamo
    {38, 597, {863061u, 863061u, 410613u}, "Friends of the tengu"},   // 1 Karasu Tengu, 1 Yamainu: + Yamanba, Yamanba, Yamainu
    {38, 654, {262925u, 262925u, 955262u}, "One good swordsman"},   // 1 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the spider quarter
    {38, 657, {240622u, 271157u}, "The gunner"},   // 2 Shogunate Soldier: + Alchemist Soldier, Shogunate Soldier
    // Kyoto east, the river Kamo
    {38, 659, {354265u, 955262u}, "He clears the road"},   // 2 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier
    // Kyoto, the spider quarter
    {38, 661, {97403u, 281442u, 281442u}, "Eight legs, long tongues"},   // 1 Spider: + Tesso, Akaname, Akaname
    {38, 662, {536709u, 536709u, 766716u}, "Smoke in the nest"},   // 10 Spider: + Kyokotsu, Kyokotsu, Takurobi
    {38, 663, {766716u, 536709u, 112396u}, "They come out of the smoke"},   // 2 Kyokotsu, 1 Lesser Umi-bozu, 1 Thorned Gaki: + Takurobi, Kyokotsu, Lesser Umi-bozu
    {38, 664, {977294u, 977294u, 912932u, 530144u}, "Weighed down in front of the fast one"},   // 6 Yamabiko, 4 Konaki-Jiji, 2 Ninja Yoki: + Konaki-Jiji, Konaki-Jiji, Yamabiko, Ninja Yoki
    {38, 666, {410613u, 460253u}, "The hound is loose"},   // 5 Spider: + Yamainu, Wheelmonk
    // Kyoto east, the river Kamo
    {38, 667, {271157u, 193768u, 955262u}, "Three steps too far"},   // 2 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the spider quarter
    {38, 668, {250251u, 439646u, 26204u}, "Webs below, wings above"},   // 8 Spider: + Karasu Tengu, Karakasa Umbrella, Karakasa Umbrella
    // Kyoto east, the river Kamo
    {38, 669, {380413u, 380413u, 505853u}, "Two great swords, one narrow road"},   // 1 Ninja Yoki, 4 Ninja, 4 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the spider quarter
    {38, 685, {115893u, 112396u}, "It comes from below"},   // 4 Spider, 1 Lesser Umi-bozu: + Waira, Lesser Umi-bozu
    {38, 686, {429222u, 536709u, 340807u}, "Who screams first"},   // 1 Shunobon, 1 Sunakake-baba, 1 Ubume: + Ubume, Kyokotsu, Shunobon
    // Kyoto east, the river Kamo
    {38, 687, {240622u, 160943u, 79485u}, "Fire from the hip"},   // 1 Yagyo Soldier, 4 Shogunate Soldier, 3 Shinsengumi Member: + Alchemist Soldier, Shinsengumi Member, Shinsengumi Member
    {38, 689, {240622u, 955262u}, "Fire from behind"},   // 6 Shogunate Soldier, 4 Ninja: + Alchemist Soldier, Shogunate Soldier
    // Kyoto, the spider quarter
    {38, 690, {912389u, 271157u, 955262u}, "They hold you, he breaks you"},   // 1 Konaki-Jiji, 1 Ninja, 1 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    // Kyoto east, the river Kamo
    {38, 691, {863061u, 863061u, 357327u}, "The smith's neighbours"},   // 1 Enki, 1 Ippon-Datara, 1 One-eyed Imp: + Yamanba, Yamanba, One-eyed Imp
    // Kyoto, the spider quarter
    {38, 692, {410613u, 697167u, 697167u}, "Their dog"},   // 1 Kappa, 1 Yamanba: + Yamainu, Sunakake-baba, Sunakake-baba
    // Kyoto east, the river Kamo
    {38, 693, {707465u, 429222u, 757531u}, "The old soldier"},   // 1 Kappa, 1 One-eyed Imp, 1 Ubume: + Yagyo Soldier, Ubume, Kappa
    {38, 694, {912389u, 717003u, 125223u}, "Two axes, no guard holds"},   // 1 Yagyo Soldier, 2 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    {38, 697, {192469u, 375229u}, "The seal master"},   // 2 Shinsengumi Member, 2 Shogunate Soldier: + Onmyo Mage, Shinsengumi Member
    {38, 698, {272983u, 859974u, 112396u}, "The lake looks back"},   // 1 Lesser Umi-bozu: + Garappa, Gamatsuki, Lesser Umi-bozu
    // Kyoto, the spider quarter
    {38, 700, {970966u, 977294u}, "He fishes from above"},   // 1 Konaki-Jiji, 1 Lesser Umi-bozu, 1 Yamabiko: + Karasu Tengu, Konaki-Jiji
    {38, 701, {445093u, 772215u, 773211u}, "They hang where they fell"},   // 5 Spider: + Magatsu Warrior, Spider, Skeleton Warrior
    {38, 913, {912389u, 505853u}, "The axe"},   // 1 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier
    // Kyoto east, the river Kamo
    {38, 1024, {955921u, 97634u}, "He throws from the back"},   // 3 Shinsengumi Member: + Alchemist, Shinsengumi Member
    {38, 1032, {955921u, 271157u, 193768u}, "Powder behind the spears"},   // 2 Shogunate Soldier: + Alchemist, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the spider quarter
    {38, 1141, {109203u, 977294u}, "The ape watches"},   // 1 Spider: + Enki, Konaki-Jiji
    // Kyoto east, the river Kamo
    {38, 1196, {97403u, 697167u}, "The floor moves"},   // 1 Konaki-Jiji, 1 Kyokotsu: + Tesso, Sunakake-baba
    {38, 1212, {149808u, 877853u, 939474u}, "The warlord burns the road"},   // 1 Yasha: + Abura-sumashi, Oni-bi, Oni-bi
    {38, 1221, {272983u, 163259u, 163259u}, "Lights on the river"},   // 2 Oni-bi: + Garappa, Red Kappa, Red Kappa
    {38, 1223, {97403u, 356127u, 281442u}, "The hollow hill"},   // 1 Yamabiko: + Tesso, Akaname, Akaname
    // Kyoto, the watch
    {38, 1224, {955921u, 128461u, 128461u}, "He pays them"},   // 1 Ninja: + Alchemist, Shinsengumi Member, Shinsengumi Member
    // Kyoto east, the river Kamo
    {38, 1225, {560912u, 163259u, 163259u}, "The lord of the ferry"},   // 1 Lesser Umi-bozu: + Yasha, Red Kappa, Red Kappa
    {38, 1227, {149808u, 27859u}, "Slippery ground"},   // 1 Kappa: + Abura-sumashi, Ippon-Datara
    // Mibudera
    {39, 723, {375229u, 375229u}, "Three steps too far"},   // 2 Shinsengumi Member: + Shinsengumi Member, Shinsengumi Member
    {39, 724, {97634u, 79485u}, "He has fought before"},   // 1 Shinsengumi Member: + Shinsengumi Member, Shinsengumi Member
    {39, 22, {955921u, 646459u, 931704u, 993311u}, "Bombs from the back, knives from the side"},   // 8 Shinsengumi Member: + Alchemist, Ninja, Ninja, Shinsengumi Member
    {39, 24, {149808u, 578081u}, "The lamp carriers"},   // 1 Yagyo Soldier: + Abura-sumashi, Oni-bi
    {39, 27, {955921u, 128461u}, "He pays them"},   // 1 Yagyo Soldier, 1 Ninja: + Alchemist, Shinsengumi Member
    {39, 559, {240622u, 160943u, 79485u, 993311u}, "Fire from the hip"},   // 1 Wild Dog, 7 Shinsengumi Member: + Alchemist Soldier, Shinsengumi Member, Shinsengumi Member, Shinsengumi Member
    {39, 560, {345505u, 268122u, 226987u}, "The master and his shadows"},   // 1 Yagyo Soldier, 3 Shinsengumi Member: + Yagyo Soldier, Ninja, Ninja
    {39, 561, {12014u, 646459u, 160943u}, "Three quick ones"},   // 1 Wild Dog, 5 Shinsengumi Member: + Ninja, Ninja, Shinsengumi Member
    {39, 1042, {854502u, 375229u}, "The seal master"},   // 5 Shinsengumi Member: + Onmyo Mage, Shinsengumi Member
    // Battle scroll G, the canal
    {40, 723, {375229u, 375229u}, "A long reach"},   // 2 Shinsengumi Member: + Shinsengumi Member, Shinsengumi Member
    {40, 725, {97403u, 281442u}, "Thieves from the cellar"},   // 1 Fuku Kappa: + Tesso, Akaname
    {40, 21, {345505u, 160943u, 79485u}, "The swordmaster teaches"},   // 1 Shinsengumi Member: + Yagyo Soldier, Shinsengumi Member, Shinsengumi Member
    {40, 24, {128461u, 993311u, 375229u}, "The officer and his axe"},   // 3 Shinsengumi Member: + Shinsengumi Member, Shinsengumi Member, Shinsengumi Member
    {40, 25, {955921u, 128461u, 79485u}, "He pays them"},   // 2 Shinsengumi Member: + Alchemist, Shinsengumi Member, Shinsengumi Member
    {40, 27, {742079u, 375229u}, "He sits behind them"},   // 1 Shinsengumi Member: + Onmyo Mage, Shinsengumi Member
    {40, 28, {42179u}, "He opens every guard"},   // 2 Shinsengumi Member: + Shinsengumi Member
    {40, 29, {345505u}, "The swordmaster"},   // 1 Shinsengumi Member: + Yagyo Soldier
    {40, 691, {375229u, 993311u, 375229u}, "Reach first, then weight"},   // 3 Shinsengumi Member: + Shinsengumi Member, Shinsengumi Member, Shinsengumi Member
    {40, 722, {774101u, 553568u}, "The father looks after him"},   // 1 Fuku Kappa: + Garappa, Kappa
    {40, 727, {345505u, 12014u, 646459u}, "The master and his shadows"},   // 1 Shinsengumi Member: + Yagyo Soldier, Ninja, Ninja
    {40, 728, {160943u, 160943u, 375229u}, "Two pairs of blades, one spear that holds you"},   // 1 Fuku Kappa, 2 Shinsengumi Member: + Shinsengumi Member, Shinsengumi Member, Shinsengumi Member
    {40, 729, {240622u, 160943u, 79485u}, "Fire from the hip"},   // 2 Shinsengumi Member: + Alchemist Soldier, Shinsengumi Member, Shinsengumi Member
    {40, 730, {416882u, 375229u, 160943u}, "The rite is guarded"},   // 1 Shinsengumi Member: + Onmyo Mage, Shinsengumi Member, Shinsengumi Member
    {40, 733, {742079u, 993311u, 79485u}, "The ritual and its axe"},   // 1 Shinsengumi Member: + Onmyo Mage, Shinsengumi Member, Shinsengumi Member
    {40, 735, {955921u, 268122u, 226987u}, "Bombs from the back, knives from the side"},   // 2 Shinsengumi Member: + Alchemist, Ninja, Ninja
    {40, 737, {859974u, 163259u}, "Something croaks"},   // 1 Fuku Kappa: + Gamatsuki, Red Kappa
    {40, 1112, {97634u, 128461u}, "He has fought before"},   // 3 Shinsengumi Member: + Shinsengumi Member, Shinsengumi Member
    {40, 1212, {429222u, 112396u}, "Her dowry"},   // 1 Fuku Kappa: + Ubume, Lesser Umi-bozu
    {40, 1217, {999088u, 597530u}, "The tax collectors"},   // 1 Fuku Kappa: + Yoki, Ninja Yoki
    // The sword school
    {41, 159, {560912u, 530144u}, "His hounds"},   // 1 Crucible Wasp, 1 Wild Dog: + Yasha, Ninja Yoki
    {41, 565, {530144u, 530144u, 270192u}, "Swat them and he is on you"},   // 2 Crucible Wasp, 1 Kappa, 1 Ninja Yoki, 2 Outlaw: + Ninja Yoki, Ninja Yoki, Crucible Wasp
    {41, 567, {859974u, 383854u}, "Knives in the reeds"},   // 2 Gamatsuki, 2 Kappa, 2 Ninja Yoki: + Gamatsuki, Ninja Yoki
    {41, 570, {955921u}, "The powder maker"},   // 2 Crucible Wasp, 5 Outlaw, 5 Rogue: + Alchemist
    {41, 682, {836952u, 48041u, 871444u, 478292u}, "Two great swords, one narrow road"},   // 1 Gamatsuki, 1 Wild Dog, 6 Outlaw, 4 Rogue: + Rebel Ronin, Rebel Ronin, Outlaw, Rogue
    {41, 683, {999088u, 530144u}, "Oni at the waterhole"},   // 2 Gamatsuki: + Yoki, Ninja Yoki
    {41, 684, {460253u, 877853u}, "Everything here is fast"},   // 1 Magatsu Warrior, 1 Ninja Yoki: + Wheelmonk, Oni-bi
    {41, 1261, {163259u, 163259u}, "Marsh war"},   // 1 Magatsu Warrior: + Red Kappa, Red Kappa
    {41, 1345, {250251u}, "From the water, from the sky"},   // 1 Ninja Yoki, 1 Red Kappa: + Karasu Tengu
    // Side mission: the burning gate
    {42, 0, {183574u, 243822u, 386349u}, "The ogre feast"},   // 3 Thorned Gaki, 1 One-eyed Oni: + Thorned Gaki, One-eyed Oni, Shunobon
    {42, 11, {143228u, 27859u}, "Sparks round the anvil"},   // 3 Thorned Gaki, 2 Oni-bi, 1 Ippon-Datara, 1 Kamakura Warrior: + Oni-bi, Ippon-Datara
    {42, 341, {352684u, 183574u}, "One leg, one blow"},   // 2 Oni-bi, 2 Thorned Gaki, 1 Ippon-Datara, 2 Kamakura Warrior: + Ippon-Datara, Thorned Gaki
    {42, 672, {168877u, 12014u, 27700u, 277309u}, "Two you did not count"},   // 3 Oni-bi, 3 Thorned Gaki, 4 Kamakura Warrior: + Ninja, Ninja, Kamakura Warrior, Kamakura Warrior
    {42, 673, {243822u, 183574u, 143228u, 183574u}, "The big one wakes up"},   // 3 Thorned Gaki, 2 Oni-bi, 1 One-eyed Oni, 2 Kamakura Warrior: + One-eyed Oni, Thorned Gaki, Oni-bi, Thorned Gaki
    {42, 674, {27700u, 268122u, 646459u}, "The duel is a trap"},   // 1 Lesser Umi-bozu, 1 One-eyed Oni, 2 Kamakura Warrior, 2 Onmyo Mage: + Kamakura Warrior, Ninja, Ninja
    {42, 675, {457404u}, "The door breaker"},   // 3 Thorned Gaki, 2 Oni-bi, 1 One-eyed Oni, 6 Kamakura Warrior: + Kamakura Warrior
    {42, 739, {27700u}, "He waits for your mistake"},   // 1 Oni-bi, 1 Wheelmonk, 2 Kamakura Warrior: + Kamakura Warrior
    {42, 740, {457404u}, "He opens every guard"},   // 2 Thorned Gaki, 2 Kamakura Warrior: + Kamakura Warrior
    // Hara Castle
    {43, 780, {240622u, 65438u, 521423u, 278238u}, "Gun and shield"},   // 1 Magatsu Warrior, 11 Rebel Member: + Alchemist Soldier, Black Knight, Rebel Member, Rebel Member
    {43, 814, {743166u, 646459u, 952527u, 60469u}, "The knight draws your eyes"},   // 1 Abura-sumashi, 1 Magatsu Warrior, 11 Rebel Member: + Black Knight, Ninja, Ninja, Rebel Member
    {43, 815, {512025u, 553568u, 766716u, 553568u}, "What he called up"},   // 1 Kappa, 1 Takurobi, 7 Alchemist: + Doronyudo, Kappa, Takurobi, Kappa
    {43, 816, {766716u, 766716u, 281442u, 281442u}, "The siege"},   // 2 Akaname, 2 Doronyudo, 6 Alchemist: + Takurobi, Takurobi, Akaname, Akaname
    {43, 817, {445093u, 773211u, 281442u}, "He paid for the bodies"},   // 1 Akaname, 3 Alchemist: + Magatsu Warrior, Skeleton Warrior, Akaname
    {43, 818, {204634u, 64722u}, "The wings over the field"},   // 4 Takurobi, 7 Alchemist: + Itsumade, Sentry
    {43, 819, {955921u, 271960u}, "He pays them"},   // 1 Yagyo Soldier: + Alchemist, Rebel Member
    {43, 820, {955921u}, "The powder maker"},   // 7 Rebel Member: + Alchemist
    {43, 824, {743166u}, "Steel from head to foot"},   // 1 Rebel Member: + Black Knight
    {43, 827, {766716u, 530144u, 530144u}, "Something big in the smoke"},   // 2 Yoki, 1 Alchemist: + Takurobi, Ninja Yoki, Ninja Yoki
    {43, 828, {714984u, 572468u, 443136u}, "An oni and a failure"},   // 1 Yoki, 2 Alchemist: + Aberrant Soldier, Koroka, Koroka
    {43, 838, {77891u, 604933u, 576149u, 521423u}, "One long, two short"},   // 4 Spider, 3 Abura-sumashi, 1 Gaki, 15 Black Knight, 9 Alchemist: + Rebel Member, Rebel Member, Rebel Member, Rebel Member
    {43, 851, {326026u, 60469u, 521423u, 651974u}, "Fast hands, heavy hands"},   // 5 Spider, 3 Abura-sumashi, 2 Tesso, 12 Black Knight, 11 Alchemist: + Rebel Member, Rebel Member, Rebel Member, Rebel Member
    {43, 852, {345505u, 226987u, 268122u}, "The master and his shadows"},   // 1 Ubume, 3 Rebel Member: + Yagyo Soldier, Ninja, Ninja
    {43, 853, {534403u, 766716u, 534403u}, "One more digs"},   // 4 Takurobi, 1 Doronyudo, 1 Dweller, 6 Alchemist: + Dweller, Takurobi, Dweller
    {43, 854, {714984u, 443136u, 443136u}, "Two experiments"},   // 1 Kappa, 1 Magatsu Warrior, 1 Rebel Member: + Aberrant Soldier, Koroka, Koroka
    {43, 855, {766841u, 278238u, 651974u}, "The knight and his squires"},   // 2 Black Knight, 2 Rebel Member: + Black Knight, Rebel Member, Rebel Member
    {43, 856, {345505u}, "The Yagyu guest"},   // 2 Abura-sumashi, 1 Kappa, 1 Karasu Tengu, 11 Alchemist, 9 Black Knight: + Yagyo Soldier
    {43, 863, {65438u, 955921u, 25701u}, "The foreign friends"},   // 4 Rebel Member: + Black Knight, Alchemist, Rebel Member
    {43, 869, {955921u}, "He throws from the back"},   // 3 Rebel Member: + Alchemist
    // Edo, the ronin uprising
    {44, 16, {240622u, 65438u}, "Gun and shield"},   // 1 Rebel Ronin: + Alchemist Soldier, Black Knight
    {44, 149, {766841u, 952527u, 268122u, 353008u, 315104u, 389942u}, "The knight draws your eyes"},   // 1 Wild Dog, 17 Rebel Ronin: + Black Knight, Ninja, Ninja, Rebel Ronin, Rebel Ronin, Rebel Ronin
    {44, 6, {766841u, 705732u, 389942u}, "Steel twice"},   // 1 Rebel Ronin: + Black Knight, Rebel Ronin, Rebel Ronin
    {44, 7, {955921u, 705732u, 389942u}, "Smoke, and an axe comes out of it"},   // 1 Rebel Ronin: + Alchemist, Rebel Ronin, Rebel Ronin
    {44, 8, {766841u, 955921u, 664083u}, "The foreign friends"},   // 4 Rebel Ronin: + Black Knight, Alchemist, Rebel Ronin
    {44, 146, {39499u, 863964u, 412903u, 389942u}, "Drill line"},   // 3 Grudge Spirit, 13 Rebel Ronin: + Rebel Ronin, Rebel Ronin, Rebel Ronin, Rebel Ronin
    {44, 147, {345505u}, "The Yagyu guest"},   // 1 Wild Dog, 9 Rebel Ronin: + Yagyo Soldier
    {44, 152, {240622u, 97344u, 353008u}, "Fire from the hip"},   // 1 Wild Dog, 5 Rebel Ronin: + Alchemist Soldier, Rebel Ronin, Rebel Ronin
    // A place for tests
    {45, 389, {149808u, 578081u, 877853u}, "Oil for the torture chamber"},   // 4 Jailer Oni: + Abura-sumashi, Oni-bi, Oni-bi
    // Ryotanji, the temple of echoes
    {46, 133, {597530u, 597530u, 295344u}, "While you look for the thrower"},   // 2 Yamabiko, 1 Biwa Boku-boku, 1 Ninja Yoki: + Ninja Yoki, Ninja Yoki, Yamabiko
    {46, 134, {970966u, 597530u, 697167u}, "Wings in the sandstorm"},   // 1 Ninja Yoki, 1 Sunakake-baba, 1 Thorned Gaki: + Karasu Tengu, Ninja Yoki, Sunakake-baba
    {46, 135, {183574u, 553568u, 553568u, 183574u}, "One more mouth"},   // 6 Thorned Gaki, 1 Biwa Boku-boku, 1 Kappa: + Thorned Gaki, Kappa, Kappa, Thorned Gaki
    {46, 136, {536709u, 536709u, 112396u}, "The song wakes them"},   // 6 Lesser Umi-bozu, 1 Biwa Boku-boku: + Kyokotsu, Kyokotsu, Lesser Umi-bozu
    {46, 137, {597530u, 295344u}, "They wait for the last note"},   // 2 Ninja Yoki, 2 Yamabiko, 1 Biwa Boku-boku: + Ninja Yoki, Yamabiko
    {46, 138, {999088u, 597530u, 939474u}, "The strong one and the fast one"},   // 2 Ninja Yoki, 2 Oni-bi, 2 Yoki: + Yoki, Ninja Yoki, Oni-bi
    {46, 139, {939474u, 929389u}, "A light too many"},   // 3 Lesser Umi-bozu, 1 Dweller, 1 Oni-bi: + Oni-bi, Dweller
    {46, 140, {912932u, 912932u, 183574u, 183574u}, "Somebody throws"},   // 4 Thorned Gaki, 3 Yamabiko, 1 Biwa Boku-boku: + Yamabiko, Yamabiko, Thorned Gaki, Thorned Gaki
    {46, 142, {977294u, 977294u, 912932u}, "Heavy stones, crying stones"},   // 2 Yamabiko, 1 Thorned Gaki: + Konaki-Jiji, Konaki-Jiji, Yamabiko
    {46, 143, {243822u}, "The ground shakes"},   // 2 Yamabiko: + One-eyed Oni
    {46, 543, {912932u}, "Stones from behind"},   // 2 Thorned Gaki, 2 Yamabiko, 1 Lesser Umi-bozu: + Yamabiko
    // Edo Castle, the first night
    {47, 616, {445093u, 328716u}, "Two wardens"},   // 2 Jailer Oni, 2 Skeleton Warrior: + Magatsu Warrior, Skeleton Warrior
    {47, 617, {536709u, 536709u, 328716u}, "The jailer's bones"},   // 5 Jailer Oni, 3 Skeleton Warrior: + Kyokotsu, Kyokotsu, Skeleton Warrior
    {47, 618, {663148u, 536709u}, "Stunned, and the bones behind you"},   // 1 Jailer Oni, 1 Skeleton Warrior: + Flying Bolt, Kyokotsu
    {47, 620, {383854u, 530144u, 328716u}, "Escaped prisoners"},   // 5 Jailer Oni, 3 Skeleton Warrior: + Ninja Yoki, Ninja Yoki, Skeleton Warrior
    // Battle scroll H, the bath houses
    {48, 17, {262925u, 262925u}, "He waits for your mistake"},   // 2 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier
    {48, 503, {345505u, 271157u}, "The Yagyu school"},   // 1 Fuku Kappa, 2 Shogunate Soldier: + Yagyo Soldier, Shogunate Soldier
    {48, 514, {354265u, 188177u}, "The general and his seer"},   // 2 Shogunate Soldier: + Shogunate Soldier, Onmyo Mage
    {48, 515, {766716u, 621270u}, "The burnt pawnshop"},   // 1 Fuku Kappa: + Takurobi, Shunobon
    {48, 13, {168877u, 226987u, 416882u}, "He binds you, they cut"},   // 2 Shogunate Soldier: + Ninja, Ninja, Onmyo Mage
    {48, 20, {354265u, 931704u, 226987u}, "Look at the odachi, die by the knives"},   // 1 Shogunate Soldier: + Shogunate Soldier, Ninja, Ninja
    {48, 159, {193768u, 125223u, 262925u}, "The line and its sergeant"},   // 1 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    {48, 232, {97403u, 356127u}, "Thieves from the cellar"},   // 1 Fuku Kappa: + Tesso, Akaname
    {48, 346, {955921u, 912389u, 505853u}, "Smoke, and an axe comes out of it"},   // 2 Shogunate Soldier: + Alchemist, Shogunate Soldier, Shogunate Soldier
    {48, 456, {109203u, 621270u}, "The ape has seen the gold"},   // 1 Fuku Kappa: + Enki, Shunobon
    {48, 458, {188177u, 380413u, 912389u}, "The seal and the great sword"},   // 1 Shogunate Soldier: + Onmyo Mage, Shogunate Soldier, Shogunate Soldier
    {48, 459, {345505u, 931704u, 226987u}, "The master and his shadows"},   // 1 Shogunate Soldier: + Yagyo Soldier, Ninja, Ninja
    {48, 569, {26204u, 439646u}, "The curiosity shop"},   // 1 Fuku Kappa: + Karakasa Umbrella, Karakasa Umbrella
    {48, 573, {859974u, 163259u}, "The toad behind them"},   // 1 Fuku Kappa: + Gamatsuki, Red Kappa
    {48, 576, {714984u, 528612u}, "The alchemists' purse"},   // 1 Fuku Kappa: + Aberrant Soldier, Spider
    {48, 602, {271157u, 193768u}, "A long reach"},   // 1 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier
    {48, 610, {912389u, 717003u, 125223u}, "Two axes, no guard holds"},   // 1 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    {48, 686, {262925u, 125223u, 271157u}, "Drill line"},   // 1 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    {48, 692, {955921u, 952527u, 646459u}, "Bombs from the back, knives from the side"},   // 2 Shogunate Soldier: + Alchemist, Ninja, Ninja
    {48, 700, {952527u, 646459u}, "A knife"},   // 1 Shogunate Soldier: + Ninja, Ninja
    {48, 1344, {955921u}, "The powder maker"},   // 1 Fuku Kappa, 2 Shogunate Soldier: + Alchemist
    // Battle scroll C, the smugglers' coast
    {49, 302, {192469u, 306199u}, "The seal master"},   // 1 Outlaw: + Onmyo Mage, Rogue
    {49, 30, {479718u, 47997u}, "Fast hands, heavy hands"},   // 1 Fuku Kappa, 1 Ninja: + Rogue, Rogue
    {49, 153, {479718u, 56972u, 884683u}, "Pressed from the front, stabbed from the side"},   // 1 Fuku Kappa, 1 Ninja, 1 Outlaw: + Rogue, Rogue, Outlaw
    {49, 164, {479718u, 478292u, 478292u}, "The school of two swords"},   // 1 Outlaw: + Rogue, Rogue, Rogue
    {49, 167, {314729u, 874309u}, "The officer behind his spears"},   // 1 Fuku Kappa, 1 Ninja: + Takeda Soldier, Takeda Soldier
    {49, 171, {344876u, 478292u}, "One long, two short"},   // 1 Ninja: + Rogue, Rogue
    {49, 172, {774101u, 553568u}, "The father looks after him"},   // 1 Fuku Kappa: + Garappa, Kappa
    {49, 174, {315139u, 875240u}, "The pearl and its shells"},   // 1 Fuku Kappa: + Bakegani, Nure-onna
    {49, 175, {188177u, 306199u, 478292u}, "The rite is guarded"},   // 1 Fuku Kappa, 3 Outlaw: + Onmyo Mage, Rogue, Rogue
    {49, 177, {344876u, 619563u}, "The line and its sergeant"},   // 1 Fuku Kappa, 1 Ninja: + Rogue, Rogue
    {49, 180, {478292u, 479718u, 56972u}, "Two pairs of blades, one spear that holds you"},   // 1 Rogue: + Rogue, Rogue, Rogue
    {49, 184, {774101u, 163259u}, "River court"},   // nobody the tables know: + Garappa, Red Kappa
    {49, 185, {269224u, 931704u, 268122u}, "A door breaker and two thieves"},   // 1 Fuku Kappa, 2 Outlaw: + Rogue, Ninja, Ninja
    {49, 186, {698145u, 268122u, 952527u}, "Look at the odachi, die by the knives"},   // 2 Outlaw: + Rebel Ronin, Ninja, Ninja
    {49, 1272, {952527u, 646459u}, "A shadow"},   // 1 Fuku Kappa, 1 Outlaw: + Ninja, Ninja
    {49, 1277, {698145u, 89951u}, "Long sweep, two points"},   // 1 Outlaw: + Rebel Ronin, Outlaw
    {49, 1297, {269224u, 619563u}, "The butcher and his boys"},   // 1 Ninja: + Rogue, Rogue
    // Battle scroll I, the poisoned well
    {50, 358, {316202u, 353008u}, "The line and its sergeant"},   // 2 Rebel Ronin: + Rebel Ronin, Rebel Ronin
    {50, 653, {240622u, 743166u}, "Gun and shield"},   // 1 Fuku Kappa, 1 Rebel Ronin: + Alchemist Soldier, Black Knight
    {50, 659, {65438u, 705732u}, "Steel twice"},   // 1 Fuku Kappa, 1 Rebel Ronin: + Black Knight, Rebel Ronin
    {50, 669, {977921u, 705732u}, "Fast hands, heavy hands"},   // 1 Alchemist, 1 Rebel Ronin: + Rebel Ronin, Rebel Ronin
    {50, 274, {766841u, 931704u, 268122u}, "The knight draws your eyes"},   // 1 Rebel Ronin: + Black Knight, Ninja, Ninja
    {50, 280, {977921u, 412903u, 353008u}, "Pressed from the front, stabbed from the side"},   // 1 Rebel Ronin: + Rebel Ronin, Rebel Ronin, Rebel Ronin
    {50, 348, {977921u, 389942u, 97344u}, "The school of two swords"},   // 3 Rebel Ronin, 1 Alchemist: + Rebel Ronin, Rebel Ronin, Rebel Ronin
    {50, 350, {97403u, 356127u}, "Thieves from the cellar"},   // 1 Fuku Kappa: + Tesso, Akaname
    {50, 355, {123232u, 412903u}, "The officer behind his spears"},   // 1 Alchemist: + Rebel Ronin, Rebel Ronin
    {50, 359, {345505u, 97344u, 353008u}, "The swordmaster teaches"},   // 1 Alchemist Soldier, 1 Rebel Ronin: + Yagyo Soldier, Rebel Ronin, Rebel Ronin
    {50, 360, {743166u, 955921u, 664083u}, "The foreign friends"},   // 1 Rebel Ronin: + Black Knight, Alchemist, Rebel Ronin
    {50, 362, {714984u, 528612u}, "The alchemists' purse"},   // 1 Fuku Kappa: + Aberrant Soldier, Spider
    {50, 363, {955921u, 123232u, 353008u}, "He pays them"},   // 2 Rebel Ronin: + Alchemist, Rebel Ronin, Rebel Ronin
    {50, 364, {859974u, 859974u}, "Toads round the treasure"},   // 1 Fuku Kappa: + Gamatsuki, Gamatsuki
    {50, 369, {766716u, 621270u}, "The burnt pawnshop"},   // 1 Fuku Kappa: + Takurobi, Shunobon
    {50, 370, {149808u, 143228u}, "The oil merchant's chest"},   // 1 Fuku Kappa: + Abura-sumashi, Oni-bi
    {50, 374, {345505u, 412903u, 316202u}, "The Yagyu school"},   // 2 Rebel Ronin: + Yagyo Soldier, Rebel Ronin, Rebel Ronin
    {50, 377, {149808u}, "Slippery ground"},   // 1 Fuku Kappa: + Abura-sumashi
    {50, 378, {316202u, 97344u}, "One long, two short"},   // 1 Rebel Ronin: + Rebel Ronin, Rebel Ronin
    {50, 507, {698145u, 315104u}, "Long sweep, two points"},   // 1 Alchemist, 1 Rebel Ronin: + Rebel Ronin, Rebel Ronin
    {50, 657, {714984u}, "It should not be alive"},   // 1 Fuku Kappa: + Aberrant Soldier
    {50, 662, {39499u, 863964u}, "A clean cut"},   // 1 Rebel Ronin: + Rebel Ronin, Rebel Ronin
    {50, 668, {955921u, 412903u, 316202u}, "Powder behind the spears"},   // 1 Rebel Ronin: + Alchemist, Rebel Ronin, Rebel Ronin
    {50, 742, {65438u, 412903u, 315104u}, "The knight and his squires"},   // 1 Fuku Kappa, 1 Rebel Ronin: + Black Knight, Rebel Ronin, Rebel Ronin
    {50, 1145, {859974u, 163259u}, "Something croaks"},   // 1 Fuku Kappa: + Gamatsuki, Red Kappa
    // The shrine of the frozen seals
    {53, 332, {443136u, 357327u, 403097u}, "Bound by seals"},   // 2 One-eyed Imp, 1 Dweller, 1 Koroka, 5 Onmyo Mage: + Koroka, One-eyed Imp, Dweller
    {53, 306, {410613u, 863061u}, "The winter hunt"},   // 1 Tsurara-onna: + Yamainu, Yamanba
    {53, 323, {521334u, 521334u}, "No way round, no way out"},   // 1 Snowclops: + Tsurara-onna, Tsurara-onna
    {53, 330, {257993u, 357327u, 439646u}, "Music for the parade"},   // 2 Karakasa Umbrella, 1 Biwa Boku-boku, 1 One-eyed Imp: + Yagyo Soldier, One-eyed Imp, Karakasa Umbrella
    {53, 400, {27700u, 870037u, 324626u, 479721u}, "The officer and his axe"},   // 3 Karakasa Umbrella, 2 Koroka, 2 Kyokotsu, 7 Onmyo Mage: + Kamakura Warrior, Kamakura Warrior, Kamakura Warrior, Kamakura Warrior
    {53, 404, {521334u, 521334u, 109203u}, "The ape in the snow"},   // 2 Enki, 1 Koroka, 3 Onmyo Mage: + Tsurara-onna, Tsurara-onna, Enki
    {53, 406, {439646u, 439646u, 443136u, 242104u}, "His servants"},   // 4 Bakegani, 3 Karakasa Umbrella, 2 Koroka, 2 Onmyo Mage: + Karakasa Umbrella, Karakasa Umbrella, Koroka, Bakegani
    {53, 412, {457404u, 309651u, 309651u}, "The butcher and his boys"},   // 1 Dweller, 1 Kyokotsu, 1 One-eyed Imp, 6 Onmyo Mage: + Kamakura Warrior, Kamakura Warrior, Kamakura Warrior
    {53, 480, {97403u, 281442u}, "The drain below the bath"},   // 1 Red Kappa, 1 Tsurara-onna: + Tesso, Akaname
    {53, 481, {521334u, 521334u, 443136u}, "Slow you, cut you"},   // 1 Gaki, 1 Koroka, 1 Ninja Yoki: + Tsurara-onna, Tsurara-onna, Koroka
    {53, 482, {875240u, 875240u, 163259u}, "Two ways to stop you"},   // 1 Dweller, 1 Red Kappa, 2 Onmyo Mage: + Nure-onna, Nure-onna, Red Kappa
    {53, 483, {410613u, 6837u, 863061u, 863061u}, "The hound drives you against the shell"},   // 7 Bakegani: + Yamainu, Bakegani, Yamanba, Yamanba
    {53, 484, {766716u, 536709u}, "Incense"},   // 1 Enki, 1 Koroka, 1 Onmyo Mage: + Takurobi, Kyokotsu
    {53, 486, {439646u}, "The haunted storeroom"},   // 5 Karakasa Umbrella, 3 One-eyed Imp, 2 Koroka: + Karakasa Umbrella
    {53, 487, {149808u, 443136u}, "One spark is enough"},   // 1 Kappa, 1 Koroka, 1 Snowclops: + Abura-sumashi, Koroka
    {53, 899, {871539u, 357327u}, "The snow giant's bride"},   // 1 Tsurara-onna: + Snowclops, One-eyed Imp
    {53, 1333, {457404u}, "The axe"},   // 1 Enki, 1 Gaki, 1 Kyokotsu, 3 Onmyo Mage: + Kamakura Warrior
    // Side mission: the tide caves
    {54, 463, {6837u, 929389u}, "A shell in the way"},   // 4 Dweller, 3 Bakegani, 2 Skeleton Warrior: + Bakegani, Dweller
    {54, 467, {553568u, 757531u, 875240u}, "Her choir"},   // 2 Bakegani, 1 Nure-onna: + Kappa, Kappa, Nure-onna
    {54, 468, {859974u, 859974u, 831642u}, "The marsh kept their armour"},   // 2 Dweller, 2 Skeleton Warrior: + Gamatsuki, Gamatsuki, Skeleton Warrior
    {54, 469, {774101u, 52104u, 875240u}, "Two old powers of the lake"},   // 2 Lesser Umi-bozu, 1 Bakegani, 1 Nure-onna: + Garappa, Bakegani, Nure-onna
    {54, 470, {163259u, 163259u, 6837u}, "You wait at the shell, they numb you"},   // 2 Bakegani, 2 Lesser Umi-bozu: + Red Kappa, Red Kappa, Bakegani
    {54, 472, {774101u, 859974u}, "The old harbour"},   // 2 Bakegani: + Garappa, Gamatsuki
    {54, 473, {429222u, 52104u}, "Voices from the tide pool"},   // 1 Bakegani, 1 Dweller, 1 Lesser Umi-bozu: + Ubume, Bakegani
    {54, 474, {149808u}, "Fire on the shell"},   // 2 Oni-bi, 1 Bakegani, 1 Dweller: + Abura-sumashi
    {54, 1340, {482715u, 621270u}, "Too big for the tunnel"},   // 1 Dweller: + One-eyed Oni, Shunobon
    // Battle scroll B, the hunters' river
    {55, 282, {314729u, 314729u}, "One good swordsman"},   // 1 Fuku Kappa, 2 Takeda Soldier: + Takeda Soldier, Takeda Soldier
    {55, 287, {410613u, 863061u}, "The hermitage"},   // nobody the tables know: + Yamainu, Yamanba
    {55, 295, {874309u, 321979u}, "The spear at the back"},   // 2 Takeda Soldier: + Takeda Soldier, Takeda Soldier
    {55, 310, {84246u, 742079u}, "The general and his seer"},   // 1 Takeda Soldier: + Takeda Soldier, Onmyo Mage
    {55, 289, {774101u, 163259u}, "River court"},   // nobody the tables know: + Garappa, Red Kappa
    {55, 301, {572983u, 863061u}, "The green hell"},   // nobody the tables know: + Nozuchi, Yamanba
    {55, 307, {268122u, 226987u, 939630u}, "Night attack: two shadows and a door breaker"},   // 1 Takeda Soldier: + Ninja, Ninja, Takeda Soldier
    {55, 311, {272983u, 757531u}, "The father looks after him"},   // 1 Fuku Kappa: + Garappa, Kappa
    {55, 316, {697167u, 863061u}, "Gold dust"},   // 1 Fuku Kappa: + Sunakake-baba, Yamanba
    {55, 318, {774101u, 875240u}, "The old one of the river"},   // nobody the tables know: + Garappa, Nure-onna
    {55, 319, {84246u, 321979u, 874309u}, "Long sweep, two points"},   // 1 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Takeda Soldier
    {55, 324, {410613u, 697167u}, "You cannot outrun him"},   // nobody the tables know: + Yamainu, Sunakake-baba
    {55, 326, {874309u, 321979u, 854502u}, "Spears under seals"},   // 1 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Onmyo Mage
    // Kyoto, the ruins
    {56, 2, {115893u, 536709u, 536709u, 773211u, 773211u}, "The ground gives them back"},   // 11 Skeleton Warrior: + Waira, Kyokotsu, Kyokotsu, Skeleton Warrior, Skeleton Warrior
    // Kyoto, the old town at war
    {56, 17, {707465u, 663148u, 773211u}, "He leads the parade"},   // 11 Skeleton Warrior, 1 Onmyo Mage: + Yagyo Soldier, Flying Bolt, Skeleton Warrior
    // Kyoto, the ruins
    {56, 149, {109203u, 386349u}, "He plays with the bones"},   // 2 Grudge Spirit: + Enki, Shunobon
    {56, 1, {879999u, 879999u}, "A few stings"},   // 4 Grudge Spirit, 2 Crucible Wasp, 1 Biwa Boku-boku: + Crucible Wasp, Crucible Wasp
    {56, 3, {663148u, 536709u, 536709u}, "The storm caller"},   // 1 One-eyed Oni, 6 Onmyo Mage: + Flying Bolt, Kyokotsu, Kyokotsu
    // Kyoto, the old town at war
    {56, 4, {149808u, 257993u, 578081u, 578081u}, "The lamp carriers"},   // 3 Yagyo Soldier, 2 Shogunate Soldier: + Abura-sumashi, Yagyo Soldier, Oni-bi, Oni-bi
    // Kyoto, the ruins
    {56, 6, {774101u, 875240u, 553568u}, "The lord of the river and his singer"},   // 1 Gaki, 1 Kappa: + Garappa, Nure-onna, Kappa
    // Kyoto, the old town at war
    {56, 9, {429222u, 530144u, 597530u}, "Her scream, their teeth"},   // 3 Gaki: + Ubume, Ninja Yoki, Ninja Yoki
    {56, 13, {445093u, 242572u, 242572u, 383854u}, "Scouts of a dead army"},   // 6 Skeleton Warrior, 2 Ninja Yoki: + Magatsu Warrior, Skeleton Warrior, Skeleton Warrior, Ninja Yoki
    {56, 14, {460253u, 460253u, 445093u, 553568u}, "Fire at the water's edge"},   // 1 Gaki, 1 Kappa, 1 Magatsu Warrior: + Wheelmonk, Wheelmonk, Magatsu Warrior, Kappa
    {56, 18, {859974u, 859974u}, "The flooded trench"},   // 1 Gaki, 1 Kappa, 1 Magatsu Warrior: + Gamatsuki, Gamatsuki
    {56, 19, {243822u, 386349u, 863061u}, "They cook for the giant"},   // 1 Yamanba: + One-eyed Oni, Shunobon, Yamanba
    // Kyoto, the ruins
    {56, 20, {999088u, 597530u, 597530u}, "Two brothers on the pass"},   // 1 Yamabiko: + Yoki, Ninja Yoki, Ninja Yoki
    {56, 146, {766716u, 536709u, 536709u}, "The burnt village"},   // 1 Grudge Spirit: + Takurobi, Kyokotsu, Kyokotsu
    {56, 152, {714984u, 443136u, 443136u}, "Two experiments"},   // 1 Magatsu Warrior: + Aberrant Soldier, Koroka, Koroka
    {56, 232, {536709u, 536709u, 912932u}, "Bones on the path"},   // 2 Yamabiko, 1 Biwa Boku-boku: + Kyokotsu, Kyokotsu, Yamabiko
    {56, 283, {560912u, 597530u, 383854u, 270192u}, "The warlord's hunting ground"},   // 16 Crucible Wasp: + Yasha, Ninja Yoki, Ninja Yoki, Crucible Wasp
    {56, 290, {536709u, 536709u, 343233u, 773211u}, "Buzzing over the bones"},   // 6 Crucible Wasp, 6 Skeleton Warrior: + Kyokotsu, Kyokotsu, Crucible Wasp, Skeleton Warrior
    {56, 343, {383854u, 528612u, 772215u}, "The giant's nets"},   // 1 One-eyed Oni, 7 Onmyo Mage: + Ninja Yoki, Spider, Spider
    // Kyoto, the old town at war
    {56, 345, {663148u, 553568u}, "The storm sits here"},   // 1 Kappa, 1 Magatsu Warrior, 1 Shunobon: + Flying Bolt, Kappa
    {56, 346, {939474u, 143228u, 242572u, 149808u}, "Grave oil"},   // 10 Skeleton Warrior: + Oni-bi, Oni-bi, Skeleton Warrior, Abura-sumashi
    // Kyoto, the ruins
    {56, 399, {97403u, 281442u, 356127u}, "What the swarm lives on"},   // 6 Crucible Wasp: + Tesso, Akaname, Akaname
    {56, 401, {240622u, 478292u, 619563u}, "Fire from the hip"},   // 1 Grudge Spirit, 1 Rogue: + Alchemist Soldier, Rogue, Rogue
    {56, 407, {836952u, 478292u, 306199u}, "Slow blade, fast blades"},   // 1 Rogue: + Rebel Ronin, Rogue, Rogue
    {56, 409, {572983u, 912932u, 912932u}, "He rolls through the swarm"},   // 3 Crucible Wasp: + Nozuchi, Yamabiko, Yamabiko
    {56, 414, {955921u, 56972u, 306199u, 47997u}, "Powder behind the spears"},   // 1 Lesser Umi-bozu, 3 Outlaw, 2 Rogue: + Alchemist, Rogue, Rogue, Rogue
    {56, 454, {560912u, 530144u, 597530u}, "The warlord's umbrella bearers"},   // 1 Karakasa Umbrella: + Yasha, Ninja Yoki, Ninja Yoki
    {56, 456, {26204u, 26204u, 912932u}, "His servants"},   // 2 Yamabiko, 1 Biwa Boku-boku, 1 Karakasa Umbrella, 4 Onmyo Mage: + Karakasa Umbrella, Karakasa Umbrella, Yamabiko
    // Kyoto, the old town at war
    {56, 457, {149808u, 939474u, 939474u}, "He knocked the lamp over"},   // 1 One-eyed Oni: + Abura-sumashi, Oni-bi, Oni-bi
    // Kyoto, the ruins
    {56, 458, {97403u, 356127u, 553568u}, "What sits in the storeroom"},   // 1 Kappa, 1 Shunobon: + Tesso, Akaname, Kappa
    // Kyoto, the old town at war
    {56, 459, {429222u, 163259u, 163259u}, "The drowned mother"},   // 1 Itsumade, 1 Lesser Umi-bozu, 1 Rogue: + Ubume, Red Kappa, Red Kappa
    // Kyoto, the ruins
    {56, 480, {560912u, 163259u, 663148u}, "Three ways to be stopped"},   // nobody the tables know: + Yasha, Red Kappa, Flying Bolt
    // Kyoto, the old town at war
    {56, 506, {766716u, 621270u, 386349u}, "A shadow bigger than the smoke"},   // 1 One-eyed Oni: + Takurobi, Shunobon, Shunobon
    {56, 569, {970966u, 912932u, 553568u}, "Driven out of the water"},   // 1 Kappa: + Karasu Tengu, Yamabiko, Kappa
    {56, 576, {272983u, 859974u, 553568u}, "Everything in this pond"},   // 1 Kappa: + Garappa, Gamatsuki, Kappa
    // Kyoto, the ruins
    {56, 584, {536709u, 663148u, 536709u}, "Do not turn your back"},   // 1 Magatsu Warrior: + Kyokotsu, Flying Bolt, Kyokotsu
    // Kyoto, the old town at war
    {56, 600, {112396u, 986563u, 578081u}, "They come with the tide"},   // 3 Oni-bi, 1 Gaki, 1 Lesser Umi-bozu: + Lesser Umi-bozu, Gaki, Oni-bi
    // Kyoto, the ruins
    {56, 601, {854502u, 306199u, 47997u}, "He sits behind them"},   // 1 Kappa, 4 Rogue: + Onmyo Mage, Rogue, Rogue
    // Kyoto, the old town at war
    {56, 603, {859974u, 859974u, 163259u}, "The poison brewer"},   // 1 One-eyed Oni, 4 Onmyo Mage: + Gamatsuki, Gamatsuki, Red Kappa
    // Kyoto, the ruins
    {56, 604, {955921u, 881539u}, "He throws from the back"},   // 3 Rogue: + Alchemist, Rogue
    // Kyoto, the old town at war
    {56, 605, {536709u, 536709u, 766716u}, "Bones and wailing"},   // 3 Grudge Spirit: + Kyokotsu, Kyokotsu, Takurobi
    // Kyoto, the ruins
    {56, 606, {226987u, 168877u, 478292u}, "Three quick ones"},   // 1 Lesser Umi-bozu, 5 Outlaw, 4 Rogue: + Ninja, Ninja, Rogue
    // Kyoto, the old town at war
    {56, 607, {766716u, 429222u}, "A cry in the smoke"},   // 1 Magatsu Warrior, 1 Shunobon, 1 Ubume: + Takurobi, Ubume
    // Kyoto, the ruins
    {56, 608, {56972u, 306199u, 47997u}, "The spear at the back"},   // 1 Lesser Umi-bozu, 3 Outlaw, 3 Rogue: + Rogue, Rogue, Rogue
    {56, 609, {875240u, 875240u, 553568u}, "She sings, they swim"},   // 3 Crucible Wasp, 1 Kappa: + Nure-onna, Nure-onna, Kappa
    // Kyoto, the old town at war
    {56, 610, {257993u, 663148u, 460253u}, "The parade and its strays"},   // 1 Gaki, 1 Wheelmonk: + Yagyo Soldier, Flying Bolt, Wheelmonk
    {56, 611, {257993u, 986563u}, "One left the parade"},   // 3 Yagyo Soldier, 2 Gaki, 2 Grudge Spirit, 2 Shogunate Soldier: + Yagyo Soldier, Gaki
    // Kyoto, the ruins
    {56, 899, {429222u, 536709u, 663148u}, "Mourning"},   // nobody the tables know: + Ubume, Kyokotsu, Flying Bolt
    {56, 1058, {149808u, 434889u}, "He burns his dead"},   // 1 Magatsu Warrior: + Abura-sumashi, Skeleton Warrior
    // Kyoto, the old town at war
    {56, 1252, {250251u, 697167u}, "A shadow over all of them"},   // 2 Gaki: + Karasu Tengu, Sunakake-baba
    // Kyoto, the ruins
    {56, 1337, {560912u, 597530u, 597530u}, "The warlord's hunting ground"},   // 1 Crucible Wasp: + Yasha, Ninja Yoki, Ninja Yoki
    {56, 1339, {999088u, 383854u, 383854u}, "The honey thieves"},   // 1 Crucible Wasp: + Yoki, Ninja Yoki, Ninja Yoki
    // Kyoto, the old town at war
    {56, 1343, {445093u, 434889u, 773211u}, "They fell here"},   // 2 Grudge Spirit: + Magatsu Warrior, Skeleton Warrior, Skeleton Warrior
    // Side mission: the wailing woods
    {57, 503, {512025u, 766716u}, "The buried village"},   // 10 Grudge Spirit: + Doronyudo, Takurobi
    {57, 506, {272983u, 163259u}, "The ferry that sank"},   // 3 Grudge Spirit: + Garappa, Red Kappa
    {57, 511, {663148u, 536709u}, "The seance"},   // 3 Grudge Spirit: + Flying Bolt, Kyokotsu
    {57, 515, {243822u, 977294u}, "The village the giant ate"},   // 5 Grudge Spirit: + One-eyed Oni, Konaki-Jiji
    {57, 148, {143228u, 143228u, 6837u}, "A light too many"},   // 6 Grudge Spirit, 3 Oni-bi, 2 Bakegani: + Oni-bi, Oni-bi, Bakegani
    {57, 291, {774101u, 163259u, 163259u}, "Drowned soldiers"},   // 1 Red Kappa, 1 Shunobon, 1 Skeleton Warrior: + Garappa, Red Kappa, Red Kappa
    {57, 294, {163259u, 163259u, 859974u}, "The bath house"},   // 1 Red Kappa, 1 Shunobon, 1 Skeleton Warrior: + Red Kappa, Red Kappa, Gamatsuki
    {57, 312, {482715u, 977294u}, "He carries the lamp"},   // 1 Nure-onna, 1 Oni-bi: + One-eyed Oni, Konaki-Jiji
    {57, 315, {530144u, 597530u, 143228u}, "Moths and spiders"},   // 4 Gamatsuki, 2 Oni-bi: + Ninja Yoki, Ninja Yoki, Oni-bi
    {57, 327, {97403u, 356127u}, "Lanterns in the sewer"},   // 1 Gamatsuki, 1 Oni-bi: + Tesso, Akaname
    {57, 398, {536709u, 536709u, 663148u}, "Struck, stabbed"},   // 3 Grudge Spirit, 1 Flying Bolt: + Kyokotsu, Kyokotsu, Flying Bolt
    {57, 403, {774101u, 163259u}, "She and the river god"},   // 2 Nure-onna: + Garappa, Red Kappa
    {57, 405, {766716u, 536709u}, "The burnt village"},   // 2 Grudge Spirit: + Takurobi, Kyokotsu
    {57, 460, {429222u, 536709u}, "The mourners"},   // 1 Grudge Spirit: + Ubume, Kyokotsu
    {57, 495, {977294u, 977294u, 281442u}, "Nobody came back for them"},   // 2 Grudge Spirit, 1 Akaname, 1 Bakegani: + Konaki-Jiji, Konaki-Jiji, Akaname
    {57, 497, {279367u}, "The field walks"},   // 5 Grudge Spirit, 3 Oni-bi: + Doronyudo
    {57, 498, {204634u}, "The death bird"},   // 5 Grudge Spirit, 1 Akaname: + Itsumade
    {57, 499, {714984u, 443136u}, "The first patients"},   // 1 Grudge Spirit, 1 Nozuchi: + Aberrant Soldier, Koroka
    {57, 501, {356127u, 281442u, 572983u}, "The old cellar"},   // 3 Nozuchi, 2 Grudge Spirit: + Akaname, Akaname, Nozuchi
    {57, 508, {365788u}, "The monk gets taller"},   // 4 Gamatsuki, 2 Oni-bi: + Mikoshi Nyudo
    {57, 509, {774101u, 163259u}, "The ferry that sank"},   // 1 Grudge Spirit: + Garappa, Red Kappa
    {57, 513, {859974u, 859974u}, "The marsh worm"},   // 2 Nozuchi: + Gamatsuki, Gamatsuki
    {57, 892, {977294u, 977294u}, "Heavy on the slope"},   // 1 Nozuchi: + Konaki-Jiji, Konaki-Jiji
    {57, 1086, {27859u}, "The hammer"},   // 1 Bakegani, 1 Oni-bi: + Ippon-Datara
    // The first steps
    {58, 132, {445093u}, "He gives the orders"},   // nobody the tables know: + Magatsu Warrior
    // The first kingdom
    {59, 488, {97403u, 343233u, 163259u}, "The floor moves"},   // 2 Crucible Wasp, 2 Red Kappa: + Tesso, Crucible Wasp, Red Kappa
    {59, 489, {429222u, 274818u, 434889u, 773211u}, "The priestess and her guard"},   // 11 Sentry: + Ubume, Sentry, Skeleton Warrior, Skeleton Warrior
    {59, 490, {742079u, 890939u, 660021u}, "The seal and the great sword"},   // 2 Sentry, 1 Waira, 5 Yamatai Soldier: + Onmyo Mage, Yamatai Soldier, Yamatai Soldier
    {59, 491, {163259u, 163259u, 274818u}, "The water temple"},   // 2 Red Kappa, 2 Sentry, 2 Wild Dog, 4 Yamatai Soldier: + Red Kappa, Red Kappa, Sentry
    {59, 492, {863061u, 863061u, 912932u, 274818u}, "The hags of the ridge"},   // 4 Sentry, 4 Yamabiko: + Yamanba, Yamanba, Yamabiko, Sentry
    {59, 493, {912932u}, "Guards of the pass"},   // 2 Sentry, 2 Yamabiko, 1 Crucible Wasp: + Yamabiko
    {59, 494, {646459u, 12014u, 660021u}, "Three quick ones"},   // 2 Wild Dog, 2 Yamatai Soldier: + Ninja, Ninja, Yamatai Soldier
    {59, 1080, {697167u, 863061u}, "The hag's strays"},   // 1 Sentry, 1 Wild Dog, 1 Yamatai Soldier: + Sunakake-baba, Yamanba
    {59, 1327, {890939u}, "He clears the road"},   // 3 Yamatai Soldier: + Yamatai Soldier
    {59, 1328, {766716u, 863061u}, "Smoke signals"},   // 1 Nozuchi, 1 Yamabiko: + Takurobi, Yamanba
    {59, 1329, {859974u}, "Something croaks"},   // 1 Crucible Wasp, 1 Waira: + Gamatsuki
    // Edo, the fields of the crow
    {61, 457, {163259u, 163259u, 875240u}, "He drives you into the pond"},   // 2 Karasu Tengu, 2 Nure-onna, 2 Alchemist: + Red Kappa, Red Kappa, Nure-onna
    {61, 503, {410613u, 863061u}, "The echo gives you away"},   // 4 Yamabiko, 2 Alchemist: + Yamainu, Yamanba
    {61, 506, {528612u, 528612u}, "Venom milking"},   // 4 Yamabiko, 2 Karasu Tengu, 2 Alchemist: + Spider, Spider
    {61, 511, {970966u, 597530u}, "Stones and wings"},   // 4 Yamabiko: + Karasu Tengu, Ninja Yoki
    {61, 514, {697167u, 863061u}, "Wings and sand"},   // 2 Karasu Tengu: + Sunakake-baba, Yamanba
    {61, 515, {970966u, 875240u}, "Shot at from everywhere"},   // 2 Nure-onna, 2 Yamabiko: + Karasu Tengu, Nure-onna
    {61, 568, {714984u, 528612u}, "The runaway experiment"},   // 2 Itsumade, 2 Alchemist: + Aberrant Soldier, Spider
    // Edo, the thousand toads
    {61, 148, {597530u, 383854u, 112396u, 859974u}, "Wet feet, quick knives"},   // 7 Gamatsuki, 4 Lesser Umi-bozu: + Ninja Yoki, Ninja Yoki, Lesser Umi-bozu, Gamatsuki
    {61, 275, {859974u, 859974u, 164356u, 831642u}, "Song at the pond"},   // 2 Skeleton Warrior, 1 Biwa Boku-boku: + Gamatsuki, Gamatsuki, Skeleton Warrior, Skeleton Warrior
    {61, 276, {714984u, 443136u, 443136u}, "The first patients"},   // 1 Grudge Spirit, 1 Skeleton Warrior: + Aberrant Soldier, Koroka, Koroka
    {61, 278, {163259u, 163259u, 429222u, 429222u}, "Numb hands from the mud"},   // 4 Skeleton Warrior: + Red Kappa, Red Kappa, Ubume, Ubume
    {61, 281, {112396u, 143228u, 112396u}, "Cold hands"},   // 3 Oni-bi, 2 Lesser Umi-bozu, 1 Biwa Boku-boku: + Lesser Umi-bozu, Oni-bi, Lesser Umi-bozu
    {61, 291, {743166u, 168877u, 268122u}, "The knight draws your eyes"},   // 5 Rebel Ronin: + Black Knight, Ninja, Ninja
    {61, 294, {240622u, 65438u, 412903u}, "Gun and shield"},   // 5 Rebel Ronin: + Alchemist Soldier, Black Knight, Rebel Ronin
    {61, 312, {445093u, 773211u, 354195u}, "The whole grave"},   // 1 Gamatsuki, 1 Kyokotsu: + Magatsu Warrior, Skeleton Warrior, Skeleton Warrior
    {61, 315, {429222u, 536709u, 859974u}, "Orphans"},   // 1 Gamatsuki, 1 Kyokotsu, 1 One-eyed Imp: + Ubume, Kyokotsu, Gamatsuki
    // Edo, the fields of the crow
    {61, 355, {766841u, 705732u, 389942u}, "Steel twice"},   // 3 Rebel Ronin: + Black Knight, Rebel Ronin, Rebel Ronin
    // Edo, the thousand toads
    {61, 395, {774101u, 553568u, 553568u}, "The keeper of the pond"},   // 1 Gamatsuki: + Garappa, Kappa, Kappa
    {61, 403, {560912u, 597530u, 597530u}, "The warlord's jesters"},   // 1 One-eyed Imp, 1 Shunobon: + Yasha, Ninja Yoki, Ninja Yoki
    {61, 405, {912932u, 912932u, 243822u}, "Dive and stone"},   // 2 One-eyed Oni, 1 Karasu Tengu: + Yamabiko, Yamabiko, One-eyed Oni
    // Edo, the fields of the crow
    {61, 495, {439646u, 859974u, 112396u, 439646u}, "The odd one"},   // 5 Lesser Umi-bozu, 3 Karakasa Umbrella, 1 Gamatsuki: + Karakasa Umbrella, Gamatsuki, Lesser Umi-bozu, Karakasa Umbrella
    {61, 496, {663148u, 663148u, 970966u, 879999u}, "A clear sky, then not"},   // 5 Karasu Tengu, 4 Crucible Wasp, 4 Flying Bolt: + Flying Bolt, Flying Bolt, Karasu Tengu, Crucible Wasp
    // Edo, the thousand toads
    {61, 497, {774101u, 112396u}, "The lake looks back"},   // 5 Gamatsuki, 3 Lesser Umi-bozu: + Garappa, Lesser Umi-bozu
    // Edo, the fields of the crow
    {61, 498, {439646u, 112396u}, "A tongue out of nowhere"},   // 3 Lesser Umi-bozu, 2 Gamatsuki, 2 Karakasa Umbrella: + Karakasa Umbrella, Lesser Umi-bozu
    // Edo, the thousand toads
    {61, 499, {460253u, 460253u, 357327u}, "The hell cart"},   // 2 Grudge Spirit, 2 One-eyed Imp: + Wheelmonk, Wheelmonk, One-eyed Imp
    {61, 500, {143228u, 143228u}, "Night flight"},   // 4 Oni-bi, 2 Karasu Tengu, 1 Biwa Boku-boku: + Oni-bi, Oni-bi
    {61, 501, {977294u, 977294u, 443136u}, "Nobody came back for them"},   // 5 Grudge Spirit, 4 Koroka: + Konaki-Jiji, Konaki-Jiji, Koroka
    // Edo, the fields of the crow
    {61, 502, {863061u, 863061u, 439646u}, "The ape and the hags"},   // 1 Enki, 1 Karakasa Umbrella, 1 One-eyed Imp: + Yamanba, Yamanba, Karakasa Umbrella
    // Edo, the thousand toads
    {61, 504, {774101u, 553568u}, "The old one of the river"},   // 1 Gamatsuki: + Garappa, Kappa
    // Edo, the fields of the crow
    {61, 505, {766716u, 250251u}, "The burning cedar"},   // 3 Oni-bi, 1 Karasu Tengu: + Takurobi, Karasu Tengu
    {61, 507, {65438u, 955921u, 315104u}, "The foreign friends"},   // 1 Rebel Ronin: + Black Knight, Alchemist, Rebel Ronin
    // Edo, the thousand toads
    {61, 508, {714984u, 572468u, 443136u}, "The breeding pond"},   // 1 Gamatsuki, 1 Kyokotsu: + Aberrant Soldier, Koroka, Koroka
    {61, 509, {243822u, 521334u}, "The big one wakes up"},   // 4 Skeleton Warrior: + One-eyed Oni, Tsurara-onna
    // Edo, the fields of the crow
    {61, 510, {109203u, 163259u, 163259u}, "He jumps in from the side"},   // 2 Kyokotsu, 2 Red Kappa: + Enki, Red Kappa, Red Kappa
    // Edo, the thousand toads
    {61, 512, {875240u, 163259u, 163259u}, "Lost at sea"},   // 2 Grudge Spirit: + Nure-onna, Red Kappa, Red Kappa
    {61, 513, {536709u, 536709u, 443136u}, "Lamps for the dead"},   // 3 Koroka, 1 Grudge Spirit: + Kyokotsu, Kyokotsu, Koroka
    {61, 523, {445093u, 434889u, 972465u}, "They fell here"},   // 1 Grudge Spirit: + Magatsu Warrior, Skeleton Warrior, Skeleton Warrior
    {61, 1086, {243822u, 112396u}, "The ground shakes"},   // 4 Lesser Umi-bozu, 2 Gamatsuki: + One-eyed Oni, Lesser Umi-bozu
    {61, 1240, {65438u, 412903u}, "The knight and his squires"},   // 1 Rebel Ronin: + Black Knight, Rebel Ronin
    // Edo, the fields of the crow
    {61, 1246, {410613u, 460253u}, "The hound is loose"},   // 1 Gamatsuki: + Yamainu, Wheelmonk
    {61, 1341, {714984u, 528612u, 163259u}, "The river below the workshop"},   // 1 Red Kappa: + Aberrant Soldier, Spider, Red Kappa
    // Kyoto, the smiths' hill
    {63, 719, {328716u, 27859u, 328716u}, "The grave next door"},   // 6 Ippon-Datara, 4 Mikoshi Nyudo, 4 Skeleton Warrior: + Skeleton Warrior, Ippon-Datara, Skeleton Warrior
    // Kyoto, the river gate
    {63, 723, {970966u, 802805u, 295344u, 295344u, 802805u}, "The sky and the wall"},   // 6 Bakegani, 4 Karasu Tengu, 4 Yamabiko: + Karasu Tengu, Bakegani, Yamabiko, Yamabiko, Bakegani
    {63, 724, {955921u, 168877u, 646459u, 97634u, 993311u}, "Bombs from the back, knives from the side"},   // 2 Karasu Tengu, 12 Shinsengumi Member: + Alchemist, Ninja, Ninja, Shinsengumi Member, Shinsengumi Member
    // Kyoto, the smiths' hill
    {63, 725, {383854u, 999088u, 536709u, 383854u, 536709u}, "He was not there a moment ago"},   // 5 Yoki, 1 Ippon-Datara, 1 Kyokotsu, 1 Ninja Yoki: + Ninja Yoki, Yoki, Kyokotsu, Ninja Yoki, Kyokotsu
    // Kyoto, the river gate
    {63, 734, {854502u, 375229u}, "The seal master"},   // 2 Ninja Yoki, 2 Shinsengumi Member: + Onmyo Mage, Shinsengumi Member
    {63, 21, {149808u, 383854u, 383854u}, "Do not step on the wet stones"},   // 1 Karasu Tengu, 1 Oni-bi: + Abura-sumashi, Ninja Yoki, Ninja Yoki
    {63, 23, {859974u, 859974u, 163259u}, "Toads and hungry mouths"},   // 4 Gaki: + Gamatsuki, Gamatsuki, Red Kappa
    {63, 24, {149808u, 578081u, 553568u}, "Burning water"},   // 2 Oni-bi, 1 Kappa: + Abura-sumashi, Oni-bi, Kappa
    {63, 25, {164356u, 164356u, 879999u}, "Another one gets up"},   // 4 Gaki, 2 Crucible Wasp, 2 Skeleton Warrior: + Skeleton Warrior, Skeleton Warrior, Crucible Wasp
    {63, 27, {257993u, 536709u, 757531u}, "The old soldier"},   // 2 Kappa, 1 Gaki, 1 Kyokotsu: + Yagyo Soldier, Kyokotsu, Kappa
    {63, 28, {766716u, 871539u}, "The battlefield still burns"},   // 2 Skeleton Warrior: + Takurobi, Snowclops
    {63, 29, {272983u, 553568u}, "Flies over the water"},   // 1 Crucible Wasp, 1 Gaki, 1 Kappa: + Garappa, Kappa
    // Kyoto, the smiths' hill
    {63, 615, {271157u, 193768u, 854502u}, "Spears under seals"},   // 3 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Onmyo Mage
    // Kyoto, the river gate
    {63, 717, {955921u, 128461u, 79485u}, "He pays them"},   // 1 Mikoshi Nyudo, 3 Ninja: + Alchemist, Shinsengumi Member, Shinsengumi Member
    {63, 718, {774101u, 553568u, 757531u}, "The river gate"},   // 4 Bakegani: + Garappa, Kappa, Kappa
    // Kyoto, the smiths' hill
    {63, 720, {955921u, 271157u, 193768u, 717003u}, "Powder behind the spears"},   // 5 Shogunate Soldier: + Alchemist, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the river gate
    {63, 721, {250251u, 597530u, 383854u}, "Everything that flies"},   // 3 Crucible Wasp: + Karasu Tengu, Ninja Yoki, Ninja Yoki
    // Kyoto, the smiths' hill
    {63, 722, {345505u, 160943u, 79485u, 375229u}, "The swordmaster teaches"},   // 2 Yamabiko, 1 Dweller, 1 Enki, 5 Ninja: + Yagyo Soldier, Shinsengumi Member, Shinsengumi Member, Shinsengumi Member
    {63, 726, {439646u, 26204u, 912932u}, "The trained ape"},   // 3 Yamabiko, 1 Enki, 1 Ninja: + Karakasa Umbrella, Karakasa Umbrella, Yamabiko
    // Kyoto, the river gate
    {63, 727, {240622u, 160943u, 79485u, 128461u}, "Fire from the hip"},   // 2 Crucible Wasp, 5 Shinsengumi Member: + Alchemist Soldier, Shinsengumi Member, Shinsengumi Member, Shinsengumi Member
    // Kyoto, the smiths' hill
    {63, 728, {955921u, 912389u, 505853u, 717003u}, "Smoke, and an axe comes out of it"},   // 1 Kappa, 1 Mikoshi Nyudo, 2 Shogunate Soldier: + Alchemist, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    {63, 729, {12014u, 268122u}, "A knife"},   // 3 Shinsengumi Member: + Ninja, Ninja
    // Kyoto, the river gate
    {63, 730, {859974u, 859974u, 553568u}, "Under the pond"},   // 1 Itsumade, 1 Kappa, 1 Waira: + Gamatsuki, Gamatsuki, Kappa
    {63, 731, {646459u, 268122u, 993311u, 97634u}, "Two you did not count"},   // 1 Kappa, 1 Nozuchi, 6 Shinsengumi Member: + Ninja, Ninja, Shinsengumi Member, Shinsengumi Member
    {63, 732, {474027u, 875240u, 875240u, 757531u}, "Shell, shot and grip"},   // 2 Bakegani, 1 Kappa: + Bakegani, Nure-onna, Nure-onna, Kappa
    // Kyoto, the smiths' hill
    {63, 733, {714984u, 443136u, 572468u, 383854u}, "Escaped from the workshop"},   // 2 Ninja Yoki: + Aberrant Soldier, Koroka, Koroka, Ninja Yoki
    {63, 735, {912389u, 717003u, 125223u, 727023u}, "Two axes, no guard holds"},   // 1 Wild Dog, 6 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    {63, 736, {912389u, 271157u}, "They hold you, he breaks you"},   // 1 Ippon-Datara, 3 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier
    {63, 737, {12014u, 268122u, 717003u}, "Night attack: two shadows and a door breaker"},   // 5 Shogunate Soldier: + Ninja, Ninja, Shogunate Soldier
    {63, 738, {345505u, 271157u, 717003u}, "The Yagyu school"},   // 3 Shogunate Soldier: + Yagyo Soldier, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the river gate
    {63, 1043, {774101u, 875240u, 875240u}, "The lord of the river and his singer"},   // 1 Kappa, 1 Ninja Yoki: + Garappa, Nure-onna, Nure-onna
    // Kyoto, the smiths' hill
    {63, 1110, {345505u, 717003u}, "The swordmaster"},   // 3 Shogunate Soldier: + Yagyo Soldier, Shogunate Soldier
    // Kyoto, the river gate
    {63, 1112, {160943u, 160943u, 375229u}, "Two pairs of blades, one spear that holds you"},   // 5 Shinsengumi Member: + Shinsengumi Member, Shinsengumi Member, Shinsengumi Member
    {63, 1119, {646459u, 268122u, 226987u}, "A shadow"},   // 2 Shogunate Soldier: + Ninja, Ninja, Ninja
    {63, 1200, {875240u, 163259u, 163259u}, "She shoots over the shell"},   // 1 Bakegani: + Nure-onna, Red Kappa, Red Kappa
    // Kyoto, the smiths' hill
    {63, 1209, {109203u, 912932u}, "Stones across the stream"},   // 1 Kappa: + Enki, Yamabiko
    {63, 1212, {109203u, 912932u, 295344u}, "He shakes them out of the ground"},   // 1 Kyokotsu: + Enki, Yamabiko, Yamabiko
    {63, 1216, {26204u, 439646u, 460253u}, "The snare"},   // 1 Ippon-Datara, 1 Kappa: + Karakasa Umbrella, Karakasa Umbrella, Wheelmonk
    {63, 1217, {262925u, 262925u, 717003u}, "He waits for your mistake"},   // 1 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    {63, 1332, {352684u, 26204u, 460253u}, "The forge"},   // nobody the tables know: + Ippon-Datara, Karakasa Umbrella, Wheelmonk
    // Shimabara, the pleasure quarter
    {64, 550, {345505u, 168877u, 931704u, 993311u}, "The master and his shadows"},   // 5 Gaki, 5 Shunobon, 4 Skeleton Warrior, 15 Shinsengumi Member: + Yagyo Soldier, Ninja, Ninja, Shinsengumi Member
    {64, 551, {386349u, 929389u, 986563u, 929389u}, "A face at the wrong moment"},   // 4 Gaki, 2 Dweller, 2 Shunobon, 6 Shinsengumi Member: + Shunobon, Dweller, Gaki, Dweller
    {64, 552, {929389u, 621270u, 929389u}, "The rats are not alone"},   // 3 Gaki, 2 Shunobon, 1 Dweller: + Dweller, Shunobon, Dweller
    {64, 553, {183574u, 183574u, 340807u, 439646u}, "One more mouth"},   // 5 Shunobon, 4 Gaki, 2 Karakasa Umbrella, 1 Shinsengumi Member: + Thorned Gaki, Thorned Gaki, Shunobon, Karakasa Umbrella
    {64, 554, {183574u}, "The hungry follow"},   // 4 Shunobon, 3 Gaki, 3 Ubume, 7 Shinsengumi Member: + Thorned Gaki
    {64, 555, {977294u, 977294u, 340807u}, "He clings, they bite"},   // 2 Gaki, 2 Shunobon: + Konaki-Jiji, Konaki-Jiji, Shunobon
    {64, 557, {773211u, 986563u, 773211u, 621270u}, "The grave next door"},   // 4 Gaki, 3 Skeleton Warrior, 2 Shunobon, 5 Shinsengumi Member: + Skeleton Warrior, Gaki, Skeleton Warrior, Shunobon
    {64, 558, {97403u, 929389u}, "Rats and the starving"},   // 2 Gaki, 1 Dweller: + Tesso, Dweller
    {64, 1122, {429222u}, "She sees you first"},   // 4 Shunobon, 2 Gaki, 2 Ubume, 2 Shinsengumi Member: + Ubume
    {64, 1201, {257993u, 663148u}, "The parade rests here"},   // nobody the tables know: + Yagyo Soldier, Flying Bolt
    {64, 1330, {560912u}, "The warlord himself"},   // 1 Flying Bolt, 1 Gaki: + Yasha
    // Heian north, the quarter of the mages
    {65, 166, {163259u, 163259u, 143228u, 534403u, 429222u}, "Blood pond"},   // 2 Dweller, 2 Oni-bi, 2 Red Kappa, 2 Ubume, 2 Onmyo Mage: + Red Kappa, Red Kappa, Oni-bi, Dweller, Ubume
    {65, 179, {536709u, 536709u, 553568u}, "He calls them by name"},   // 2 Dweller, 1 Gaki, 1 Kappa, 1 Kyokotsu, 4 Onmyo Mage: + Kyokotsu, Kyokotsu, Kappa
    // Heian north, the snow
    {65, 357, {653829u, 534403u, 109203u}, "The joker"},   // 3 One-eyed Imp, 1 Dweller, 1 Enki, 1 Gaki: + One-eyed Imp, Dweller, Enki
    {65, 279, {163259u, 163259u, 112396u, 530144u}, "Numbed for the runner"},   // 2 Lesser Umi-bozu, 2 Ninja Yoki, 2 Red Kappa: + Red Kappa, Red Kappa, Lesser Umi-bozu, Ninja Yoki
    {65, 280, {97403u, 528612u, 460253u}, "Something eats the miners"},   // 1 Dweller, 1 Wheelmonk: + Tesso, Spider, Wheelmonk
    {65, 347, {530144u, 163259u}, "Numb for a moment is enough"},   // 2 Lesser Umi-bozu, 2 Ninja Yoki, 2 Red Kappa: + Ninja Yoki, Red Kappa
    // Heian north, the quarter of the mages
    {65, 348, {553568u, 553568u}, "Out of the water"},   // 2 One-eyed Imp, 1 Gaki, 1 Kappa: + Kappa, Kappa
    {65, 349, {521334u, 521334u, 183574u, 653829u, 183574u}, "It gets cold"},   // 28 Thorned Gaki, 10 One-eyed Imp: + Tsurara-onna, Tsurara-onna, Thorned Gaki, One-eyed Imp, Thorned Gaki
    {65, 350, {774101u, 163259u, 163259u}, "The old river god"},   // 1 Lesser Umi-bozu, 5 Onmyo Mage: + Garappa, Red Kappa, Red Kappa
    {65, 351, {443136u, 572468u, 243822u}, "Bound by seals"},   // 1 Kyokotsu, 1 One-eyed Oni, 3 Onmyo Mage: + Koroka, Koroka, One-eyed Oni
    // Heian north, the snow
    {65, 352, {410613u, 863061u, 863061u, 879999u}, "The hound does not mind them"},   // 3 Crucible Wasp: + Yamainu, Yamanba, Yamanba, Crucible Wasp
    // Heian north, the quarter of the mages
    {65, 353, {766716u, 536709u, 536709u}, "Incense"},   // 1 Dweller, 3 Onmyo Mage: + Takurobi, Kyokotsu, Kyokotsu
    // Heian north, the snow
    {65, 354, {196792u, 653829u, 653829u, 143228u}, "He laughs first"},   // 5 One-eyed Imp, 2 Oni-bi, 2 Shunobon: + Shunobon, One-eyed Imp, One-eyed Imp, Oni-bi
    {65, 356, {653829u, 183574u, 929389u, 183574u}, "A small eye"},   // 5 One-eyed Imp, 4 Thorned Gaki, 2 Dweller: + One-eyed Imp, Thorned Gaki, Dweller, Thorned Gaki
    {65, 358, {97403u, 281442u, 757531u}, "The leaking roof"},   // 1 Kappa, 1 Karakasa Umbrella: + Tesso, Akaname, Kappa
    // Heian north, the quarter of the mages
    {65, 359, {460253u, 460253u, 143228u}, "The burning road"},   // 2 One-eyed Imp, 2 Oni-bi: + Wheelmonk, Wheelmonk, Oni-bi
    {65, 360, {109203u, 682367u, 621270u}, "The court of the ape king"},   // 2 Thorned Gaki: + Enki, Shunobon, Shunobon
    // Heian north, the snow
    {65, 361, {766716u, 386349u, 757531u}, "He jumps out of the smoke"},   // 1 Enki, 1 Kappa: + Takurobi, Shunobon, Kappa
    // Heian north, the quarter of the mages
    {65, 362, {553568u, 553568u}, "The river is near"},   // 2 Thorned Gaki, 1 Dweller, 1 Kappa, 3 Onmyo Mage: + Kappa, Kappa
    {65, 364, {97403u, 929389u}, "The ape against the rats"},   // 1 Dweller, 1 Enki, 3 Onmyo Mage: + Tesso, Dweller
    {65, 366, {257993u, 663148u}, "He leads the parade"},   // 2 Thorned Gaki, 3 Onmyo Mage: + Yagyo Soldier, Flying Bolt
    // Heian north, the snow
    {65, 367, {198204u, 521334u, 521334u}, "Cold welcome"},   // 1 Dweller, 1 One-eyed Imp: + Snowclops, Tsurara-onna, Tsurara-onna
    {65, 368, {198204u, 521334u, 521334u}, "Frozen ground, quick teeth"},   // 1 Crucible Wasp, 1 Gaki: + Snowclops, Tsurara-onna, Tsurara-onna
    // Heian north, the quarter of the mages
    {65, 369, {521334u, 521334u, 109203u}, "The ape in the snow"},   // 1 Dweller, 1 Enki, 4 Onmyo Mage: + Tsurara-onna, Tsurara-onna, Enki
    // Heian north, the snow
    {65, 370, {560912u, 439646u, 439646u}, "He takes command"},   // 4 Thorned Gaki: + Yasha, Karakasa Umbrella, Karakasa Umbrella
    // Heian north, the quarter of the mages
    {65, 371, {429222u, 530144u, 597530u}, "Her scream, their teeth"},   // 2 Thorned Gaki: + Ubume, Ninja Yoki, Ninja Yoki
    // Heian north, the snow
    {65, 372, {521334u, 521334u, 871539u}, "No way round, no way out"},   // 1 Crucible Wasp, 1 Dweller, 1 Snowclops: + Tsurara-onna, Tsurara-onna, Snowclops
    {65, 373, {521334u, 521334u, 460253u}, "The frozen court"},   // 1 One-eyed Imp, 1 Yamainu: + Tsurara-onna, Tsurara-onna, Wheelmonk
    {65, 374, {149808u, 528612u, 534403u}, "Oil and fire"},   // 1 Dweller, 1 Oni-bi: + Abura-sumashi, Spider, Dweller
    {65, 375, {977294u, 977294u, 198204u}, "The snowed-in shrine"},   // 2 Crucible Wasp, 1 Dweller, 1 Snowclops: + Konaki-Jiji, Konaki-Jiji, Snowclops
    {65, 376, {97403u, 281442u, 270192u}, "What the swarm lives on"},   // 1 Crucible Wasp: + Tesso, Akaname, Crucible Wasp
    // Heian north, the quarter of the mages
    {65, 377, {149808u, 64722u}, "Slippery ground"},   // 1 Enki, 1 Thorned Gaki, 1 Onmyo Mage: + Abura-sumashi, Sentry
    {65, 378, {149808u, 143228u}, "The ape found the lamp oil"},   // 1 Enki: + Abura-sumashi, Oni-bi
    // Heian north, the snow
    {65, 656, {977294u, 521334u, 977294u}, "The heavy one"},   // 1 Snowclops: + Konaki-Jiji, Tsurara-onna, Konaki-Jiji
    // Heian north, the quarter of the mages
    {65, 666, {457404u, 457404u}, "The axe"},   // 1 Onmyo Mage: + Kamakura Warrior, Kamakura Warrior
    // Heian north, the snow
    {65, 685, {198204u, 295344u}, "The wall of snow"},   // nobody the tables know: + Snowclops, Yamabiko
    {65, 700, {560912u, 163259u, 163259u}, "Held for the warlord"},   // 1 Thorned Gaki: + Yasha, Red Kappa, Red Kappa
    {65, 1145, {295344u, 929389u}, "Somebody throws"},   // 2 Dweller, 2 Gaki, 2 Yamabiko: + Yamabiko, Dweller
    {65, 1341, {243822u, 977294u}, "The big eye and the small ones"},   // 1 One-eyed Imp: + One-eyed Oni, Konaki-Jiji
    {65, 1342, {714984u, 528612u, 403097u}, "Bred in a jar"},   // 1 Crucible Wasp, 1 Dweller: + Aberrant Soldier, Spider, Dweller
    // Edo, the houses of the rats
    {66, 358, {240622u, 65438u, 389942u, 412903u, 664083u, 863964u}, "Gun and shield"},   // 4 Karasu Tengu, 15 Rebel Ronin: + Alchemist Soldier, Black Knight, Rebel Ronin, Rebel Ronin, Rebel Ronin, Rebel Ronin
    {66, 659, {528612u, 528612u, 597530u}, "Caught, and he dives"},   // 4 Karasu Tengu, 2 Rebel Ronin: + Spider, Spider, Ninja Yoki
    // Edo, the rich quarter
    {66, 78, {410613u, 863061u, 863061u}, "Two hunters, one shore"},   // 2 Nure-onna: + Yamainu, Yamanba, Yamanba
    {66, 81, {272983u, 163259u, 163259u}, "She and the river god"},   // 3 Nure-onna: + Garappa, Red Kappa, Red Kappa
    {66, 96, {560912u, 163259u, 163259u}, "She sings for the warlord"},   // 1 Nure-onna: + Yasha, Red Kappa, Red Kappa
    // Edo, the houses of the rats
    {66, 271, {999088u, 597530u, 553568u}, "Somebody bigger drinks here"},   // 1 Kappa: + Yoki, Ninja Yoki, Kappa
    {66, 272, {743166u, 587292u}, "Steel twice"},   // 1 Ninja: + Black Knight, Rebel Ronin
    {66, 273, {460253u, 460253u, 356127u}, "The street sweepers"},   // 2 Akaname, 1 Karakasa Umbrella: + Wheelmonk, Wheelmonk, Akaname
    {66, 274, {97403u, 534403u, 534403u}, "Rats and the starving"},   // 2 Thorned Gaki: + Tesso, Dweller, Dweller
    {66, 277, {345505u, 97344u, 353008u}, "The swordmaster teaches"},   // 1 Ninja Yoki, 1 Spider, 4 Ninja: + Yagyo Soldier, Rebel Ronin, Rebel Ronin
    {66, 279, {383854u, 530144u, 315139u}, "The bath house killers"},   // 4 Bakegani, 2 Akaname: + Ninja Yoki, Ninja Yoki, Bakegani
    {66, 280, {443136u, 572468u, 183574u}, "Toys and lamps"},   // 3 Thorned Gaki, 1 Karakasa Umbrella: + Koroka, Koroka, Thorned Gaki
    {66, 347, {272983u, 757531u, 553568u}, "The river gate"},   // 7 Bakegani: + Garappa, Kappa, Kappa
    // Edo, the rich quarter
    {66, 348, {410613u, 863061u, 863061u}, "The hound at the pond"},   // 1 Gamatsuki, 1 Thorned Gaki: + Yamainu, Yamanba, Yamanba
    {66, 350, {859974u, 163259u, 163259u}, "The toad behind them"},   // 2 Wheelmonk: + Gamatsuki, Red Kappa, Red Kappa
    {66, 353, {743166u, 646459u, 952527u}, "The knight draws your eyes"},   // 5 Rebel Ronin: + Black Knight, Ninja, Ninja
    {66, 354, {536709u, 536709u}, "You watch the lights, he comes from behind"},   // 2 Oni-bi, 1 Bakegani, 1 Kyokotsu: + Kyokotsu, Kyokotsu
    // Edo, the houses of the rats
    {66, 355, {26204u, 281442u, 578081u, 26204u}, "The odd one"},   // 4 Akaname, 3 Oni-bi, 2 Karakasa Umbrella: + Karakasa Umbrella, Akaname, Oni-bi, Karakasa Umbrella
    {66, 356, {578081u, 52104u, 112396u, 52104u}, "It burns to touch"},   // 3 Lesser Umi-bozu, 2 Oni-bi, 1 Bakegani, 2 Alchemist: + Oni-bi, Bakegani, Lesser Umi-bozu, Bakegani
    {66, 357, {149808u, 198204u, 536709u}, "The lamp oil of the dead"},   // 1 Kyokotsu, 1 Oni-bi: + Abura-sumashi, Snowclops, Kyokotsu
    // Edo, the rich quarter
    {66, 359, {460253u, 460253u, 697167u}, "You hear the wheel first"},   // 2 Sunakake-baba, 1 Biwa Boku-boku, 1 Mikoshi Nyudo, 1 Alchemist: + Wheelmonk, Wheelmonk, Sunakake-baba
    {66, 360, {412903u, 705732u, 315104u}, "Reach first, then weight"},   // 1 Kappa, 1 Wild Dog, 3 Rebel Ronin: + Rebel Ronin, Rebel Ronin, Rebel Ronin
    {66, 362, {766716u, 766716u, 27859u}, "Fumes and fire"},   // 1 Ippon-Datara, 1 Mikoshi Nyudo, 1 Alchemist: + Takurobi, Takurobi, Ippon-Datara
    // Edo, the houses of the rats
    {66, 363, {149808u, 939474u, 183574u}, "Oil, sparks and hungry mouths"},   // 2 Thorned Gaki: + Abura-sumashi, Oni-bi, Thorned Gaki
    // Edo, the rich quarter
    {66, 364, {65438u}, "Steel from head to foot"},   // 2 Wheelmonk, 1 Ippon-Datara, 4 Rebel Ronin: + Black Knight
    {66, 366, {663148u, 340807u, 663148u}, "Struck while you look up"},   // 1 Mikoshi Nyudo, 1 Alchemist: + Flying Bolt, Shunobon, Flying Bolt
    {66, 369, {955921u, 646459u, 952527u, 389942u}, "Bombs from the back, knives from the side"},   // 1 Ippon-Datara, 7 Rebel Ronin: + Alchemist, Ninja, Ninja, Rebel Ronin
    // Edo, the houses of the rats
    {66, 370, {97403u, 356127u, 939474u}, "Lanterns in the sewer"},   // 2 Oni-bi, 1 Akaname: + Tesso, Akaname, Oni-bi
    {66, 372, {977294u, 977294u, 690227u}, "Two stones and a shell"},   // 4 Bakegani, 3 Yamabiko: + Konaki-Jiji, Konaki-Jiji, Bakegani
    {66, 374, {528612u, 528612u, 52104u}, "Nets on the shore"},   // 3 Thorned Gaki, 1 Bakegani: + Spider, Spider, Bakegani
    // Edo, the rich quarter
    {66, 377, {977921u}, "Two blades, no pause"},   // 1 Biwa Boku-boku, 1 Sunakake-baba, 7 Rebel Ronin: + Rebel Ronin
    {66, 378, {345505u}, "The Yagyu guest"},   // 1 Kappa, 1 Wild Dog, 6 Rebel Ronin: + Yagyo Soldier
    // Edo, the houses of the rats
    {66, 507, {863061u, 863061u, 281442u, 97403u}, "The hag of the place"},   // 4 Akaname, 4 Tesso, 4 Yamanba: + Yamanba, Yamanba, Akaname, Tesso
    {66, 516, {272983u, 578081u, 281442u, 281442u}, "The old one of the river"},   // 5 Akaname, 3 Oni-bi: + Garappa, Oni-bi, Akaname, Akaname
    {66, 525, {97403u, 534403u, 534403u}, "What lives under the webs"},   // 1 Spider: + Tesso, Dweller, Dweller
    // Edo, the rich quarter
    {66, 528, {250251u, 597530u, 530144u}, "Everything comes from above"},   // 1 Flying Bolt, 1 Nure-onna: + Karasu Tengu, Ninja Yoki, Ninja Yoki
    {66, 529, {460253u, 460253u, 875240u}, "The hell cart"},   // 3 Nure-onna, 2 Grudge Spirit: + Wheelmonk, Wheelmonk, Nure-onna
    {66, 546, {530144u, 597530u, 572983u}, "You run from her shots into the blades"},   // 2 Nure-onna: + Ninja Yoki, Ninja Yoki, Nozuchi
    {66, 548, {977294u, 859974u, 977294u}, "Leave the child alone"},   // 2 Nure-onna: + Konaki-Jiji, Gamatsuki, Konaki-Jiji
    // Edo, the houses of the rats
    {66, 587, {65438u, 412903u, 315104u}, "The knight and his squires"},   // 1 Ninja Yoki, 6 Ninja: + Black Knight, Rebel Ronin, Rebel Ronin
    {66, 589, {149808u, 528612u, 530144u, 597530u}, "The oiled thread"},   // 4 Spider: + Abura-sumashi, Spider, Ninja Yoki, Ninja Yoki
    {66, 595, {123232u, 412903u}, "The officer behind his spears"},   // 1 Ninja Yoki, 4 Ninja: + Rebel Ronin, Rebel Ronin
    // Edo, the rich quarter
    {66, 653, {530144u, 27859u}, "The hammer is slow, his guests are not"},   // 2 Ippon-Datara, 2 Magatsu Warrior, 1 Ninja Yoki, 2 Rebel Ronin: + Ninja Yoki, Ippon-Datara
    // Edo, the houses of the rats
    {66, 655, {97403u, 281442u, 281442u}, "Eight legs, long tongues"},   // 3 Spider: + Tesso, Akaname, Akaname
    // Edo, the rich quarter
    {66, 656, {198204u, 859974u, 875240u, 875240u}, "The snow has an eye"},   // 4 Snowclops, 2 Gamatsuki, 2 Nure-onna: + Snowclops, Gamatsuki, Nure-onna, Nure-onna
    // Edo, the houses of the rats
    {66, 657, {356127u, 863061u}, "The king of the cellar"},   // 5 Tesso, 2 Yamanba, 1 Akaname: + Akaname, Yamanba
    {66, 658, {460253u, 460253u, 6837u}, "Fire on the water"},   // 3 Bakegani, 1 Lesser Umi-bozu: + Wheelmonk, Wheelmonk, Bakegani
    {66, 660, {560912u, 772215u}, "The spider's guest"},   // 3 Spider, 2 Ninja Yoki: + Yasha, Spider
    // Edo, the rich quarter
    {66, 661, {697167u, 863061u, 863061u}, "Blind among the teeth"},   // 1 Nozuchi, 1 Thorned Gaki: + Sunakake-baba, Yamanba, Yamanba
    {66, 662, {240622u}, "The gunner"},   // 6 Rebel Ronin: + Alchemist Soldier
    // Edo, the houses of the rats
    {66, 663, {774101u, 460253u}, "The rain feeds the river"},   // 1 Kappa, 1 Karakasa Umbrella: + Garappa, Wheelmonk
    // Edo, the rich quarter
    {66, 664, {999088u, 597530u, 597530u}, "Oni at the waterhole"},   // 1 Gamatsuki: + Yoki, Ninja Yoki, Ninja Yoki
    {66, 665, {560912u, 530144u, 597530u}, "He has the lamps carried"},   // 1 Koroka: + Yasha, Ninja Yoki, Ninja Yoki
    {66, 666, {240622u}, "Fire from behind"},   // 2 Sunakake-baba, 1 Biwa Boku-boku, 1 Mikoshi Nyudo, 4 Rebel Ronin: + Alchemist Soldier
    {66, 668, {863964u, 39499u}, "A clean cut"},   // 1 Sunakake-baba, 1 Rebel Ronin: + Rebel Ronin, Rebel Ronin
    // Edo, the houses of the rats
    {66, 750, {97403u, 281442u, 553568u}, "The mouth of the sewer"},   // 1 Kappa: + Tesso, Akaname, Kappa
    {66, 1145, {977294u, 977294u, 356127u}, "Cold water, cold weight"},   // 1 Akaname, 1 Lesser Umi-bozu, 2 Alchemist: + Konaki-Jiji, Konaki-Jiji, Akaname
    {66, 1196, {714984u, 243822u}, "What got away"},   // 1 Kappa, 1 Thorned Gaki: + Aberrant Soldier, One-eyed Oni
    {66, 1233, {955921u, 367292u}, "He pays them"},   // 2 Ninja: + Alchemist, Rebel Ronin
    // Edo, the rich quarter
    {66, 1250, {560912u, 530144u, 530144u}, "The warlord rides the storm"},   // 1 Flying Bolt: + Yasha, Ninja Yoki, Ninja Yoki
    // The first steps
    {67, 132, {479718u}, "The quick hand"},   // nobody the tables know: + Rogue
    // Totomi, the south coast
    {68, 282, {268122u, 952527u, 478292u, 47997u, 56972u, 279619u}, "Three quick ones"},   // 4 Skeleton Warrior, 2 Wild Dog, 12 Rogue: + Ninja, Ninja, Rogue, Rogue, Rogue, Rogue
    {68, 287, {163259u, 112396u}, "A visitor from the water"},   // 2 Nozuchi, 1 Lesser Umi-bozu, 1 Shunobon: + Red Kappa, Lesser Umi-bozu
    {68, 295, {999088u, 597530u}, "Two brothers and their dogs"},   // 5 Thorned Gaki: + Yoki, Ninja Yoki
    {68, 302, {742079u, 836952u, 352443u}, "The seal and the great sword"},   // 1 Skeleton Warrior, 4 Outlaw, 4 Rogue: + Onmyo Mage, Rebel Ronin, Outlaw
    {68, 310, {863061u, 863061u, 621270u}, "Dust, and somebody in it"},   // 3 Dweller, 2 Shunobon: + Yamanba, Yamanba, Shunobon
    {68, 320, {479718u, 478292u, 478292u}, "The school of two swords"},   // 2 Skeleton Warrior, 3 Rogue, 2 Outlaw: + Rogue, Rogue, Rogue
    {68, 332, {306199u, 56972u}, "A long reach"},   // 2 Outlaw, 2 Rogue: + Rogue, Rogue
    // Totomi, the crab beach
    {68, 283, {460253u, 460253u, 340807u, 784697u}, "Startled in the wheel track"},   // 3 Thorned Gaki, 2 Shunobon: + Wheelmonk, Wheelmonk, Shunobon, Thorned Gaki
    // Totomi, the south coast
    {68, 284, {97403u, 534403u, 534403u}, "Nobody buried them"},   // 4 Dweller, 4 Grudge Spirit: + Tesso, Dweller, Dweller
    // Totomi, the crab beach
    {68, 285, {149808u, 597530u, 597530u}, "Oil on the ladder"},   // 4 Dweller: + Abura-sumashi, Ninja Yoki, Ninja Yoki
    // Totomi, the south coast
    {68, 286, {112396u, 879999u, 315139u}, "They come with the tide"},   // 6 Lesser Umi-bozu, 5 Bakegani, 4 Crucible Wasp: + Lesser Umi-bozu, Crucible Wasp, Bakegani
    // Totomi, the crab beach
    {68, 288, {939474u, 183574u, 386349u, 183574u}, "A light too many"},   // 8 Oni-bi, 5 Shunobon, 4 Thorned Gaki: + Oni-bi, Thorned Gaki, Shunobon, Thorned Gaki
    // Totomi, the south coast
    {68, 289, {859974u, 859974u, 629808u, 343233u}, "The marsh hums"},   // 2 Crucible Wasp, 2 Thorned Gaki: + Gamatsuki, Gamatsuki, Thorned Gaki, Crucible Wasp
    // Totomi, the crab beach
    {68, 290, {859974u, 859974u, 340807u}, "The laughing pond"},   // 2 Shunobon, 1 Dweller: + Gamatsuki, Gamatsuki, Shunobon
    // Totomi, the outlaws' woods
    {68, 291, {863061u, 863061u, 6837u, 343233u}, "The hags behind the wall"},   // 6 Bakegani, 3 Crucible Wasp: + Yamanba, Yamanba, Bakegani, Crucible Wasp
    {68, 292, {109203u, 386349u, 403097u}, "The ape and his hives"},   // 1 Crucible Wasp, 1 Dweller: + Enki, Shunobon, Dweller
    // Totomi, the crab beach
    {68, 293, {112396u, 315139u, 929389u}, "Cold hands"},   // 3 Dweller, 3 Lesser Umi-bozu, 2 Bakegani: + Lesser Umi-bozu, Bakegani, Dweller
    // Totomi, the outlaws' woods
    {68, 294, {977294u, 977294u, 879999u}, "Two stones and a shell"},   // 2 Bakegani, 2 Crucible Wasp: + Konaki-Jiji, Konaki-Jiji, Crucible Wasp
    // Totomi, the crab beach
    {68, 296, {698145u, 168877u, 268122u, 775966u}, "Look at the odachi, die by the knives"},   // 2 Wild Dog, 6 Outlaw: + Rebel Ronin, Ninja, Ninja, Outlaw
    {68, 297, {553568u, 553568u, 875240u}, "Her choir"},   // 2 Nure-onna, 2 Shunobon, 1 Kappa: + Kappa, Kappa, Nure-onna
    // Totomi, the outlaws' woods
    {68, 299, {410613u, 863061u, 863061u, 690227u}, "The hound drives you against the shell"},   // 5 Bakegani: + Yamainu, Yamanba, Yamanba, Bakegani
    // Totomi, the south coast
    {68, 300, {272983u, 875240u, 553568u}, "The lord of the river and his singer"},   // 1 Kappa: + Garappa, Nure-onna, Kappa
    {68, 301, {192469u, 306199u, 478292u, 47997u}, "The rite is guarded"},   // 1 Wild Dog, 6 Rogue: + Onmyo Mage, Rogue, Rogue, Rogue
    // Totomi, the crab beach
    {68, 304, {315139u, 682367u}, "The wall"},   // 2 Lesser Umi-bozu, 2 Shunobon, 1 Bakegani, 2 Outlaw: + Bakegani, Shunobon
    // Totomi, the south coast
    {68, 305, {875240u, 875240u, 553568u}, "She sings, they swim"},   // 2 Thorned Gaki, 1 Dweller, 1 Kappa: + Nure-onna, Nure-onna, Kappa
    // Totomi, the outlaws' woods
    {68, 306, {269224u, 268122u, 952527u}, "A door breaker and two thieves"},   // 2 Outlaw: + Rogue, Ninja, Ninja
    // Totomi, the crab beach
    {68, 307, {149808u, 939474u, 879999u}, "Burn the nest, burn yourself"},   // 1 Crucible Wasp, 1 Nozuchi: + Abura-sumashi, Oni-bi, Crucible Wasp
    // Totomi, the south coast
    {68, 308, {279367u, 766716u, 766716u}, "The buried village"},   // 6 Grudge Spirit: + Doronyudo, Takurobi, Takurobi
    // Totomi, the crab beach
    {68, 309, {163259u, 163259u, 875240u, 183574u}, "Numb, then eaten"},   // 3 Thorned Gaki, 1 Nure-onna: + Red Kappa, Red Kappa, Nure-onna, Thorned Gaki
    // Totomi, the south coast
    {68, 311, {188177u, 47997u, 871444u, 733597u}, "The ritual and its axe"},   // 3 Outlaw, 3 Rogue: + Onmyo Mage, Rogue, Outlaw, Outlaw
    // Totomi, the outlaws' woods
    {68, 312, {149808u, 460253u, 460253u, 6837u}, "Oil on the beach"},   // 5 Bakegani: + Abura-sumashi, Wheelmonk, Wheelmonk, Bakegani
    // Totomi, the south coast
    {68, 313, {859974u, 859974u, 26204u}, "Rainy season"},   // 2 Karakasa Umbrella, 2 Thorned Gaki: + Gamatsuki, Gamatsuki, Karakasa Umbrella
    // Totomi, the crab beach
    {68, 314, {536709u, 536709u, 112396u, 920500u}, "The boatman's bones"},   // 3 Lesser Umi-bozu, 2 Shunobon: + Kyokotsu, Kyokotsu, Lesser Umi-bozu, Shunobon
    // Totomi, the outlaws' woods
    {68, 315, {272983u, 859974u}, "The old harbour"},   // 4 Bakegani: + Garappa, Gamatsuki
    // Totomi, the south coast
    {68, 316, {272983u, 757531u}, "Flies over the water"},   // 2 Crucible Wasp: + Garappa, Kappa
    // Totomi, the crab beach
    {68, 317, {875240u, 875240u, 553568u}, "She sings them ashore"},   // 2 Lesser Umi-bozu, 1 Kappa: + Nure-onna, Nure-onna, Kappa
    // Totomi, the south coast
    {68, 318, {410613u, 929389u, 929389u}, "You cannot outrun him"},   // 4 Crucible Wasp, 2 Yamainu, 1 Dweller: + Yamainu, Dweller, Dweller
    // Totomi, the crab beach
    {68, 319, {970966u, 597530u, 383854u}, "Everything that flies"},   // 3 Crucible Wasp: + Karasu Tengu, Ninja Yoki, Ninja Yoki
    // Totomi, the outlaws' woods
    {68, 322, {48041u, 478292u, 279619u, 47997u}, "Slow blade, fast blades"},   // 3 Outlaw, 3 Rogue: + Rebel Ronin, Rogue, Rogue, Rogue
    {68, 323, {479718u, 47997u, 89951u, 667790u}, "Fast hands, heavy hands"},   // 1 Wild Dog, 3 Outlaw: + Rogue, Rogue, Outlaw, Outlaw
    // Totomi, the south coast
    {68, 324, {863061u, 863061u, 26204u}, "Hag and hound"},   // 2 Yamainu, 1 Dweller, 1 Karakasa Umbrella: + Yamanba, Yamanba, Karakasa Umbrella
    {68, 326, {698145u, 89951u, 89951u}, "Long sweep, two points"},   // 1 Wild Dog, 2 Outlaw: + Rebel Ronin, Outlaw, Outlaw
    // Totomi, the outlaws' woods
    {68, 327, {528612u, 528612u, 383854u}, "Nets on the shore"},   // 4 Bakegani: + Spider, Spider, Ninja Yoki
    {68, 328, {597530u, 383854u, 52104u}, "Past the shell, and they are on you"},   // 3 Bakegani, 1 Crucible Wasp: + Ninja Yoki, Ninja Yoki, Bakegani
    // Totomi, the crab beach
    {68, 329, {272983u, 163259u, 163259u}, "Who lives on the drowned"},   // 2 Thorned Gaki: + Garappa, Red Kappa, Red Kappa
    // Totomi, the outlaws' woods
    {68, 331, {188177u, 56972u, 47997u}, "The seal master"},   // 3 Rogue: + Onmyo Mage, Rogue, Rogue
    {68, 396, {560912u, 597530u}, "The warlord on the beach"},   // 1 Bakegani: + Yasha, Ninja Yoki
    {68, 411, {863061u, 697167u, 863061u}, "She was sharpening them"},   // 1 Bakegani: + Yamanba, Sunakake-baba, Yamanba
    {68, 508, {410613u, 64722u}, "The hound is loose"},   // 4 Bakegani: + Yamainu, Sentry
    // Totomi, the south coast
    {68, 681, {999088u, 690227u}, "Something heavy comes"},   // 2 Dweller: + Yoki, Bakegani
    // Totomi, the crab beach
    {68, 1153, {479718u, 306199u}, "Pressed from the front, stabbed from the side"},   // 2 Wild Dog, 4 Outlaw: + Rogue, Rogue
    // Totomi, the south coast
    {68, 1211, {272983u, 859974u, 553568u}, "Everything in this pond"},   // 1 Kappa: + Garappa, Gamatsuki, Kappa
    {68, 1218, {802805u, 875240u, 6837u}, "Shells at the waterline"},   // 1 Kappa, 1 Lesser Umi-bozu: + Bakegani, Nure-onna, Bakegani
    {68, 1220, {272983u, 757531u, 757531u}, "The river joker"},   // 1 Nure-onna, 1 Shunobon: + Garappa, Kappa, Kappa
    // Totomi, the crab beach
    {68, 1230, {572983u, 912932u, 912932u}, "The stones wake them up"},   // 2 Thorned Gaki: + Nozuchi, Yamabiko, Yamabiko
    // Totomi, the outlaws' woods
    {68, 1231, {97403u, 281442u, 553568u}, "The mouth of the sewer"},   // 1 Kappa: + Tesso, Akaname, Kappa
    // Totomi, the crab beach
    {68, 1232, {774101u, 553568u, 553568u}, "The river gate"},   // 2 Bakegani: + Garappa, Kappa, Kappa
    {68, 1235, {272983u, 859974u, 929389u}, "The old harbour"},   // 1 Bakegani, 1 Dweller: + Garappa, Gamatsuki, Dweller
    // Totomi, the outlaws' woods
    {68, 1240, {410613u, 242572u}, "You cannot outrun him"},   // 1 Bakegani: + Yamainu, Skeleton Warrior
    // Totomi, the crab beach
    {68, 1244, {875240u, 163259u, 163259u}, "She shoots over the shell"},   // 1 Bakegani: + Nure-onna, Red Kappa, Red Kappa
    {68, 1245, {970966u, 530144u, 530144u}, "Wings in the sandstorm"},   // 1 Sunakake-baba: + Karasu Tengu, Ninja Yoki, Ninja Yoki
    {68, 1247, {970966u, 383854u, 597530u}, "Nobody works under the crows"},   // 2 Dweller: + Karasu Tengu, Ninja Yoki, Ninja Yoki
    {68, 1248, {115893u, 912932u, 534403u}, "The tunnel comes down"},   // 2 Dweller: + Waira, Yamabiko, Dweller
    // Shimabara, the empty villages
    {69, 758, {714984u, 572468u}, "The laboratory"},   // 1 Mikoshi Nyudo, 1 Alchemist, 1 Alchemist Soldier: + Aberrant Soldier, Koroka
    {69, 759, {279367u, 766716u, 434889u, 773211u}, "The siege"},   // 4 Takurobi, 6 Alchemist Soldier: + Doronyudo, Takurobi, Skeleton Warrior, Skeleton Warrior
    {69, 760, {97403u, 356127u, 281442u}, "The cellar of the pharmacy"},   // 2 Takurobi, 6 Alchemist Soldier: + Tesso, Akaname, Akaname
    {69, 780, {766841u, 955921u, 39499u}, "The foreign friends"},   // 1 Koroka, 1 Magatsu Warrior, 2 Rebel Ronin: + Black Knight, Alchemist, Rebel Ronin
    {69, 793, {149808u, 530144u, 530144u}, "Slippery stones, sharp teeth"},   // 3 Gaki: + Abura-sumashi, Ninja Yoki, Ninja Yoki
    {69, 794, {97403u, 281442u, 356127u}, "Vermin of one cellar"},   // 3 Gaki: + Tesso, Akaname, Akaname
    {69, 795, {445093u, 434889u, 328716u}, "The widow of the captain"},   // 1 Gaki, 1 Ubume: + Magatsu Warrior, Skeleton Warrior, Skeleton Warrior
    {69, 796, {766716u, 536709u, 536709u}, "They come out of the smoke"},   // 1 Gaki, 1 Ubume: + Takurobi, Kyokotsu, Kyokotsu
    {69, 812, {773211u, 773211u, 403097u}, "The rice field dead"},   // 7 Skeleton Warrior, 1 Doronyudo, 1 Dweller: + Skeleton Warrior, Skeleton Warrior, Dweller
    {69, 813, {443136u, 572468u, 773211u, 714984u}, "Dug up and used again"},   // 9 Skeleton Warrior: + Koroka, Koroka, Skeleton Warrior, Aberrant Soldier
    {69, 814, {429222u, 434889u, 434889u}, "She mourns his soldiers"},   // 1 Koroka, 1 Magatsu Warrior, 1 Rebel Ronin: + Ubume, Skeleton Warrior, Skeleton Warrior
    {69, 815, {65438u, 705732u, 39499u}, "Steel twice"},   // 1 Rebel Ronin: + Black Knight, Rebel Ronin, Rebel Ronin
    {69, 816, {240622u, 743166u, 97344u}, "Gun and shield"},   // 2 Rebel Ronin: + Alchemist Soldier, Black Knight, Rebel Ronin
    {69, 817, {345505u, 412903u}, "The Yagyu school"},   // 1 Rebel Ronin: + Yagyo Soldier, Rebel Ronin
    {69, 818, {316202u, 97344u}, "One long, two short"},   // 2 Rebel Ronin: + Rebel Ronin, Rebel Ronin
    {69, 819, {281442u, 356127u, 64722u}, "The king of the cellar"},   // 1 Tesso: + Akaname, Akaname, Sentry
    {69, 820, {977921u, 705732u}, "Fast hands, heavy hands"},   // 2 Rebel Ronin: + Rebel Ronin, Rebel Ronin
    {69, 821, {553568u, 553568u, 773211u}, "Out of the water"},   // 4 Skeleton Warrior, 1 Doronyudo, 1 Kappa, 2 Alchemist: + Kappa, Kappa, Skeleton Warrior
    {69, 822, {536709u, 536709u, 766716u}, "Do not breathe, do not turn round"},   // 2 Gaki, 1 Takurobi: + Kyokotsu, Kyokotsu, Takurobi
    {69, 823, {774101u, 553568u, 553568u}, "The river joker"},   // 2 Gaki, 1 Kappa, 1 Shunobon: + Garappa, Kappa, Kappa
    {69, 824, {766841u}, "The knight from abroad"},   // 4 Skeleton Warrior, 10 Rebel Member: + Black Knight
    {69, 825, {766716u, 534403u}, "The battlefield still burns"},   // 5 Skeleton Warrior, 2 Takurobi, 1 Dweller: + Takurobi, Dweller
    {69, 826, {149808u, 773211u}, "One spark is enough"},   // 8 Skeleton Warrior, 2 Doronyudo, 2 Alchemist: + Abura-sumashi, Skeleton Warrior
    {69, 827, {714984u, 443136u, 443136u}, "An oni and a failure"},   // 2 Yoki: + Aberrant Soldier, Koroka, Koroka
    {69, 828, {439646u, 26204u, 383854u}, "Held for the fist"},   // 2 Ninja Yoki, 2 Yoki: + Karakasa Umbrella, Karakasa Umbrella, Ninja Yoki
    {69, 853, {743166u, 412903u, 315104u}, "The knight and his squires"},   // 1 Rebel Ronin: + Black Knight, Rebel Ronin, Rebel Ronin
    {69, 861, {530144u, 597530u, 315139u}, "One below, two around"},   // 1 Waira: + Ninja Yoki, Ninja Yoki, Bakegani
    {69, 862, {281442u, 356127u, 553568u, 553568u}, "The sewer giant"},   // 2 Gaki, 1 Doronyudo, 1 Kappa: + Akaname, Akaname, Kappa, Kappa
    {69, 863, {714984u, 572468u, 443136u}, "The smith's failure"},   // 1 Ippon-Datara, 1 Karasu Tengu: + Aberrant Soldier, Koroka, Koroka
    {69, 869, {345505u, 97344u, 353008u}, "The swordmaster teaches"},   // 1 Rebel Ronin: + Yagyo Soldier, Rebel Ronin, Rebel Ronin
    // Heian, the spiders' forest
    {70, 31, {482715u, 534403u, 697167u, 521334u, 534403u}, "The big one wakes up"},   // 2 One-eyed Oni, 2 Sunakake-baba, 2 Tsurara-onna, 1 Dweller: + One-eyed Oni, Dweller, Sunakake-baba, Tsurara-onna, Dweller
    {70, 32, {697167u, 663148u, 521334u}, "Sand in your eyes"},   // 2 Sunakake-baba, 2 Tsurara-onna, 1 Dweller, 1 Flying Bolt: + Sunakake-baba, Flying Bolt, Tsurara-onna
    {70, 43, {410613u, 863061u, 863061u}, "Driven into the nets"},   // 7 Spider: + Yamainu, Yamanba, Yamanba
    {70, 33, {26204u, 403097u, 112396u}, "A tongue out of nowhere"},   // 2 Karakasa Umbrella, 1 Dweller, 1 Lesser Umi-bozu: + Karakasa Umbrella, Dweller, Lesser Umi-bozu
    {70, 34, {403097u, 3842u, 772215u, 403097u}, "One more digs"},   // 8 Spider, 1 Dweller, 1 Gaki: + Dweller, Gaki, Spider, Dweller
    {70, 35, {528612u, 528612u, 653829u, 109203u}, "The canopy"},   // 9 Spider, 2 Enki, 2 One-eyed Imp: + Spider, Spider, One-eyed Imp, Enki
    {70, 36, {97403u, 653829u, 17288u, 17288u}, "The floor moves"},   // 8 Spider, 2 One-eyed Imp: + Tesso, One-eyed Imp, Spider, Spider
    {70, 37, {536709u, 536709u, 439646u}, "Umbrellas in a graveyard"},   // 2 Bakegani, 2 Karakasa Umbrella: + Kyokotsu, Kyokotsu, Karakasa Umbrella
    {70, 39, {521334u, 521334u, 772215u, 352684u}, "Cold iron"},   // 13 Spider, 2 Ippon-Datara: + Tsurara-onna, Tsurara-onna, Spider, Ippon-Datara
    {70, 40, {530144u, 597530u, 26204u}, "The tongue holds you, the blade does not wait"},   // 1 Gaki, 1 Karakasa Umbrella: + Ninja Yoki, Ninja Yoki, Karakasa Umbrella
    {70, 41, {443136u, 572468u, 445093u, 164356u}, "Light behind them"},   // 3 Skeleton Warrior, 1 Magatsu Warrior: + Koroka, Koroka, Magatsu Warrior, Skeleton Warrior
    {70, 42, {27859u, 112396u}, "The hammer"},   // 2 Ippon-Datara, 1 Dweller, 1 Lesser Umi-bozu: + Ippon-Datara, Lesser Umi-bozu
    {70, 44, {115893u, 536709u, 536709u}, "From below, while you hang there"},   // 2 Spider: + Waira, Kyokotsu, Kyokotsu
    {70, 45, {149808u, 383854u, 383854u}, "The oiled thread"},   // 2 Spider: + Abura-sumashi, Ninja Yoki, Ninja Yoki
    {70, 46, {521334u, 521334u, 26204u, 653829u}, "The frozen court"},   // 1 Enki, 1 Karakasa Umbrella, 1 One-eyed Imp: + Tsurara-onna, Tsurara-onna, Karakasa Umbrella, One-eyed Imp
    {70, 47, {863061u, 863061u, 653829u}, "The hags' children"},   // 1 Lesser Umi-bozu, 1 One-eyed Imp: + Yamanba, Yamanba, One-eyed Imp
    {70, 48, {410613u, 863061u, 863061u}, "Two hags in the rain"},   // 1 Karakasa Umbrella, 1 One-eyed Imp: + Yamainu, Yamanba, Yamanba
    {70, 49, {17288u, 929389u, 27859u}, "Fixed to the anvil"},   // 7 Spider, 2 Ippon-Datara, 1 Dweller: + Spider, Dweller, Ippon-Datara
    {70, 50, {115893u, 528612u, 534403u}, "The false clearing"},   // nobody the tables know: + Waira, Spider, Dweller
    {70, 52, {521334u, 521334u, 534403u}, "No way round, no way out"},   // 1 Snowclops: + Tsurara-onna, Tsurara-onna, Dweller
    {70, 53, {714984u, 528612u, 17288u}, "What the alchemists threw away"},   // 1 Kappa, 1 Thorned Gaki: + Aberrant Soldier, Spider, Spider
    {70, 199, {97403u, 697167u}, "The king of the rats"},   // nobody the tables know: + Tesso, Sunakake-baba
    {70, 264, {27859u, 439646u}, "The forge"},   // nobody the tables know: + Ippon-Datara, Karakasa Umbrella
    {70, 1265, {774101u, 690227u}, "The river took them"},   // 1 Kappa, 1 Skeleton Warrior: + Garappa, Bakegani
    {70, 1267, {115893u, 553568u, 553568u}, "The ground opens"},   // 4 Spider: + Waira, Kappa, Kappa
    // Battle scroll A, the bandits' ferry
    {71, 192, {344876u, 478292u}, "One long, two short"},   // 1 Outlaw: + Rogue, Rogue
    {71, 207, {479718u, 478292u}, "The school of two swords"},   // 1 Outlaw: + Rogue, Rogue
    {71, 217, {742079u, 306199u}, "He sits behind them"},   // 1 Outlaw: + Onmyo Mage, Rogue
    {71, 35, {279619u, 881539u, 56972u}, "Drill line"},   // 1 Fuku Kappa, 1 Rogue: + Rogue, Rogue, Rogue
    {71, 40, {56972u, 47997u, 89951u}, "Reach first, then weight"},   // 1 Outlaw, 1 Rogue: + Rogue, Rogue, Outlaw
    {71, 45, {47997u, 269224u, 619563u}, "Two axes, no guard holds"},   // 1 Rogue: + Rogue, Rogue, Rogue
    {71, 50, {168877u, 931704u, 742079u}, "He binds you, they cut"},   // 1 Outlaw, 1 Rogue: + Ninja, Ninja, Onmyo Mage
    {71, 52, {268425u, 931704u, 952527u}, "The duel is a trap"},   // 1 Outlaw: + Rogue, Ninja, Ninja
    {71, 176, {48041u, 836952u, 279619u}, "Two great swords, one narrow road"},   // 2 Rogue: + Rebel Ronin, Rebel Ronin, Rogue
    {71, 203, {970966u, 863061u}, "The three of the ridge"},   // nobody the tables know: + Karasu Tengu, Yamanba
    {71, 208, {479718u, 306199u, 619563u}, "Pressed from the front, stabbed from the side"},   // 1 Fuku Kappa, 1 Rogue: + Rogue, Rogue, Rogue
    {71, 211, {646459u, 268122u, 47997u}, "Night attack: two shadows and a door breaker"},   // 1 Rogue: + Ninja, Ninja, Rogue
    {71, 229, {279619u, 881539u}, "One good swordsman"},   // 1 Outlaw, 1 Rogue: + Rogue, Rogue
    {71, 247, {999088u, 530144u}, "The tax collectors"},   // 1 Fuku Kappa: + Yoki, Ninja Yoki
    {71, 248, {269224u, 871444u}, "The butcher and his boys"},   // 1 Outlaw: + Rogue, Outlaw
    {71, 250, {697167u, 863061u}, "Gold dust"},   // 1 Fuku Kappa: + Sunakake-baba, Yamanba
    {71, 257, {774101u, 163259u}, "River court"},   // nobody the tables know: + Garappa, Red Kappa
    {71, 258, {970966u, 597530u}, "The thief and the crow"},   // 1 Fuku Kappa: + Karasu Tengu, Ninja Yoki
    {71, 267, {268122u, 226987u}, "A knife"},   // 2 Rogue: + Ninja, Ninja
    {71, 613, {836952u, 478292u}, "Slow blade, fast blades"},   // 2 Rogue: + Rebel Ronin, Rogue
    {71, 1008, {269224u, 306199u}, "They hold you, he breaks you"},   // 1 Fuku Kappa, 1 Rogue: + Rogue, Rogue
    {71, 1165, {479718u}, "The quick hand"},   // 2 Rogue: + Rogue
    {71, 1283, {698145u, 188177u}, "The general and his seer"},   // 1 Outlaw, 1 Rogue: + Rebel Ronin, Onmyo Mage
    {71, 1294, {268425u, 47997u}, "The officer and his axe"},   // 1 Outlaw: + Rogue, Rogue
    {71, 1296, {269224u, 12014u, 646459u}, "A door breaker and two thieves"},   // 1 Outlaw: + Rogue, Ninja, Ninja
    // Kai, the hills of the oni
    {72, 74, {854502u, 836952u, 306199u, 478292u, 279619u, 47997u}, "The seal and the great sword"},   // 7 Wild Dog, 12 Rogue: + Onmyo Mage, Rebel Ronin, Rogue, Rogue, Rogue, Rogue
    {72, 87, {646459u, 931704u}, "A shadow"},   // 4 Wild Dog, 6 Rogue: + Ninja, Ninja
    {72, 93, {56972u, 306199u}, "The spear at the back"},   // 1 Magatsu Warrior, 3 Rogue: + Rogue, Rogue
    // Kai, the graves of the pass
    {72, 67, {343233u, 773211u, 534403u, 534403u}, "The nest"},   // 7 Dweller, 7 Skeleton Warrior, 6 Crucible Wasp: + Crucible Wasp, Skeleton Warrior, Dweller, Dweller
    {72, 68, {460253u, 460253u, 929389u, 773211u}, "The runaway carts"},   // 5 Dweller, 4 Skeleton Warrior: + Wheelmonk, Wheelmonk, Dweller, Skeleton Warrior
    {72, 69, {802805u, 343233u, 939474u}, "A shell in the way"},   // 6 Crucible Wasp, 4 Oni-bi, 2 Bakegani: + Bakegani, Crucible Wasp, Oni-bi
    {72, 70, {445093u, 929389u}, "The captain likes music"},   // 2 Skeleton Warrior, 1 Biwa Boku-boku, 1 Dweller: + Magatsu Warrior, Dweller
    // Kai, the hills of the oni
    {72, 71, {528612u, 528612u, 410613u}, "He chases, you hang"},   // 6 Dweller, 2 Yamainu: + Spider, Spider, Yamainu
    {72, 73, {977294u, 977294u, 434889u}, "He takes his time, you cannot"},   // 4 Skeleton Warrior, 3 Yoki: + Konaki-Jiji, Konaki-Jiji, Skeleton Warrior
    {72, 75, {536709u, 536709u, 340807u}, "Faces in the smoke"},   // 3 Shunobon, 2 Skeleton Warrior: + Kyokotsu, Kyokotsu, Shunobon
    // Kai, the graves of the pass
    {72, 76, {429222u, 536709u, 536709u}, "A voice in the mine"},   // 3 Dweller: + Ubume, Kyokotsu, Kyokotsu
    // Kai, the hills of the oni
    {72, 77, {766716u, 578081u, 578081u}, "You hear him, you do not see him"},   // 1 Ninja Yoki, 1 Yoki, 1 Outlaw: + Takurobi, Oni-bi, Oni-bi
    // Kai, the graves of the pass
    {72, 78, {149808u, 939474u, 773211u}, "Grave oil"},   // 4 Oni-bi, 2 Skeleton Warrior: + Abura-sumashi, Oni-bi, Skeleton Warrior
    // Kai, the hills of the oni
    {72, 79, {109203u, 340807u, 386349u}, "The ape took over the mine"},   // 4 Dweller: + Enki, Shunobon, Shunobon
    {72, 80, {698145u, 168877u, 952527u, 89951u, 775966u}, "Look at the odachi, die by the knives"},   // 3 Skeleton Warrior, 1 Kyokotsu, 7 Outlaw: + Rebel Ronin, Ninja, Ninja, Outlaw, Outlaw
    // Kai, the graves of the pass
    {72, 81, {663148u, 536709u}, "The song and the storm"},   // 1 Biwa Boku-boku, 1 Kyokotsu, 1 Lesser Umi-bozu: + Flying Bolt, Kyokotsu
    {72, 82, {479718u, 478292u, 478292u, 47997u}, "The school of two swords"},   // 2 Skeleton Warrior, 1 Kyokotsu, 1 Lesser Umi-bozu, 3 Outlaw: + Rogue, Rogue, Rogue, Rogue
    {72, 83, {149808u, 460253u, 460253u}, "The lantern seller"},   // 4 Shunobon: + Abura-sumashi, Wheelmonk, Wheelmonk
    // Kai, the hills of the oni
    {72, 85, {952527u, 226987u, 89951u, 478292u}, "Two you did not count"},   // 5 Skeleton Warrior, 7 Outlaw: + Ninja, Ninja, Outlaw, Rogue
    // Kai, the graves of the pass
    {72, 86, {115893u, 912932u, 295344u}, "The nest is above, he is below"},   // 2 Crucible Wasp: + Waira, Yamabiko, Yamabiko
    {72, 88, {274818u, 536709u, 64722u}, "The old garrison"},   // 1 Skeleton Warrior, 1 Yamabiko: + Sentry, Kyokotsu, Sentry
    {72, 89, {250251u, 383854u, 530144u, 621270u}, "Do not look at the masks"},   // 4 Shunobon: + Karasu Tengu, Ninja Yoki, Ninja Yoki, Shunobon
    // Kai, the hills of the oni
    {72, 90, {97403u, 528612u, 929389u}, "Something eats the miners"},   // 7 Dweller: + Tesso, Spider, Dweller
    {72, 91, {714984u, 572468u, 443136u}, "An oni and a failure"},   // 1 Yoki: + Aberrant Soldier, Koroka, Koroka
    // Kai, the graves of the pass
    {72, 92, {875240u, 875240u, 842043u, 328716u}, "She sings, they swim"},   // 2 Skeleton Warrior, 1 Kappa: + Nure-onna, Nure-onna, Skeleton Warrior, Skeleton Warrior
    {72, 94, {445093u, 328716u}, "What they dug up leads them"},   // 3 Skeleton Warrior, 1 Dweller: + Magatsu Warrior, Skeleton Warrior
    {72, 95, {97403u, 912932u}, "They hollowed out the hill"},   // 2 Yamabiko, 1 Dweller: + Tesso, Yamabiko
    // Kai, the hills of the oni
    {72, 96, {439646u, 26204u, 999088u}, "Held for the fist"},   // 2 Skeleton Warrior, 2 Yoki: + Karakasa Umbrella, Karakasa Umbrella, Yoki
    // Kai, the graves of the pass
    {72, 97, {429222u, 773211u, 429222u}, "Two voices"},   // 2 Skeleton Warrior, 1 Biwa Boku-boku: + Ubume, Skeleton Warrior, Ubume
    {72, 98, {250251u, 553568u}, "A shadow over all of them"},   // 1 Biwa Boku-boku, 1 Dweller: + Karasu Tengu, Kappa
    // Kai, the hills of the oni
    {72, 99, {999088u, 429222u}, "The oni at the back"},   // 2 Skeleton Warrior: + Yoki, Ubume
    // Kai, the graves of the pass
    {72, 100, {512025u, 939474u, 536709u}, "The field walks"},   // 4 Oni-bi, 1 Kyokotsu: + Doronyudo, Oni-bi, Kyokotsu
    // Kai, the hills of the oni
    {72, 101, {560912u, 530144u, 530144u}, "The owner looks in"},   // 2 Dweller: + Yasha, Ninja Yoki, Ninja Yoki
    {72, 102, {149808u, 143228u, 112396u}, "The burning ferry"},   // 1 Lesser Umi-bozu, 1 Yoki: + Abura-sumashi, Oni-bi, Lesser Umi-bozu
    // Kai, the graves of the pass
    {72, 103, {257993u, 663148u}, "The parade rests here"},   // nobody the tables know: + Yagyo Soldier, Flying Bolt
    // Kai, the hills of the oni
    {72, 104, {560912u, 163259u, 163259u}, "The river has a new lord"},   // 1 Kappa: + Yasha, Red Kappa, Red Kappa
    {72, 528, {766716u, 597530u, 597530u}, "Something big in the smoke"},   // 1 Skeleton Warrior, 1 Yoki: + Takurobi, Ninja Yoki, Ninja Yoki
    {72, 530, {482715u, 553568u}, "The big one wakes up"},   // 2 Shunobon: + One-eyed Oni, Kappa
    // Kai, the graves of the pass
    {72, 534, {460253u, 912932u}, "The road is not safe"},   // 1 Yoki: + Wheelmonk, Yamabiko
    {72, 537, {707465u, 663148u, 663148u}, "The march that never ended"},   // 2 Skeleton Warrior: + Yagyo Soldier, Flying Bolt, Flying Bolt
    {72, 546, {274818u, 434889u, 931689u}, "The gate and its dead"},   // 1 Kyokotsu, 1 Yamabiko: + Sentry, Skeleton Warrior, Skeleton Warrior
    // Kai, the hills of the oni
    {72, 670, {597530u, 528612u}, "Webs for the slow one"},   // 2 Yoki: + Ninja Yoki, Spider
    {72, 671, {698145u, 884683u}, "He clears the road"},   // 3 Skeleton Warrior, 5 Outlaw: + Rebel Ronin, Outlaw
    // Kai, the graves of the pass
    {72, 1161, {149808u, 460253u, 115893u}, "Fire and oil"},   // nobody the tables know: + Abura-sumashi, Wheelmonk, Waira
    // Kai, the hills of the oni
    {72, 1250, {445093u, 929389u}, "A face at the grave"},   // 1 Shunobon, 1 Skeleton Warrior: + Magatsu Warrior, Dweller
    // Kai, the graves of the pass
    {72, 1253, {274818u, 697167u}, "The stone guard"},   // 1 Skeleton Warrior: + Sentry, Sunakake-baba
    {72, 1254, {429222u, 115893u}, "The cry behind them"},   // 1 Skeleton Warrior: + Ubume, Waira
    // Kai, the hills of the oni
    {72, 1255, {97403u, 281442u, 553568u}, "The mouth of the sewer"},   // 1 Kappa: + Tesso, Akaname, Kappa
    // Yasaka, the shrine of the ape
    {73, 40, {970966u, 530144u}, "Rain from above"},   // 1 Karakasa Umbrella: + Karasu Tengu, Ninja Yoki
    {73, 46, {97403u, 356127u}, "The leaking roof"},   // 1 Karakasa Umbrella: + Tesso, Akaname
    {73, 199, {443136u, 572468u, 26204u}, "Toys and lamps"},   // 2 Karakasa Umbrella, 2 Kyokotsu: + Koroka, Koroka, Karakasa Umbrella
    {73, 203, {536709u, 443136u, 439646u}, "Umbrellas in a graveyard"},   // 2 Karakasa Umbrella, 1 Koroka, 1 Kyokotsu, 1 Onmyo Mage: + Kyokotsu, Koroka, Karakasa Umbrella
    {73, 224, {439646u, 26204u}, "Tongues hold you for him"},   // 2 Kyokotsu, 2 One-eyed Oni, 5 Onmyo Mage: + Karakasa Umbrella, Karakasa Umbrella
    {73, 229, {27700u, 324626u, 479721u}, "The officer behind his spears"},   // 1 Enki, 1 Kappa, 3 Onmyo Mage: + Kamakura Warrior, Kamakura Warrior, Kamakura Warrior
    {73, 242, {875240u, 875240u, 163259u}, "Two ways to stop you"},   // 1 Enki, 1 Red Kappa: + Nure-onna, Nure-onna, Red Kappa
    {73, 247, {27700u, 226987u, 268122u}, "The duel is a trap"},   // 1 Enki, 1 Koroka, 2 Onmyo Mage: + Kamakura Warrior, Ninja, Ninja
    {73, 250, {457404u, 309651u, 309651u}, "The butcher and his boys"},   // 1 Enki, 1 Kappa, 2 Onmyo Mage: + Kamakura Warrior, Kamakura Warrior, Kamakura Warrior
    {73, 257, {521334u}, "Slow steps from here"},   // 4 Karakasa Umbrella, 2 Enki, 3 Onmyo Mage: + Tsurara-onna
    {73, 264, {109203u}, "The ape watches"},   // 1 Kyokotsu: + Enki
    {73, 265, {457404u, 324626u, 479721u}, "They hold you, he breaks you"},   // 1 Kamakura Warrior: + Kamakura Warrior, Kamakura Warrior, Kamakura Warrior
    {73, 267, {931704u, 168877u, 870037u, 309651u}, "Two you did not count"},   // 10 Kamakura Warrior: + Ninja, Ninja, Kamakura Warrior, Kamakura Warrior
    {73, 268, {457404u}, "He opens every guard"},   // 3 Kamakura Warrior, 2 Onmyo Mage: + Kamakura Warrior
    {73, 613, {457404u}, "The door breaker"},   // 6 Kamakura Warrior: + Kamakura Warrior
    {73, 1000, {27700u, 309651u}, "He waits for your mistake"},   // 2 Onmyo Mage: + Kamakura Warrior, Kamakura Warrior
    {73, 1006, {766716u, 340807u}, "Bones in the smoke"},   // 1 Kyokotsu: + Takurobi, Shunobon
    {73, 1165, {27700u}, "A clean cut"},   // 5 Kamakura Warrior, 3 Onmyo Mage: + Kamakura Warrior
    {73, 1283, {324626u, 870037u}, "Reach first, then weight"},   // 1 Onmyo Mage: + Kamakura Warrior, Kamakura Warrior
    // Chokodo, the pharmacy
    {74, 107, {536709u, 536709u, 528612u}, "Bones in the web"},   // 3 Spider, 2 Oni-bi, 4 Alchemist: + Kyokotsu, Kyokotsu, Spider
    {74, 110, {460253u, 460253u, 572468u, 528612u}, "The wheel cuts through"},   // 4 Spider, 2 Koroka, 2 Alchemist: + Wheelmonk, Wheelmonk, Koroka, Spider
    {74, 111, {115893u, 536709u, 536709u, 772215u}, "From below, while you hang there"},   // 2 Spider, 1 Alchemist: + Waira, Kyokotsu, Kyokotsu, Spider
    {74, 114, {445093u}, "The captain is still here"},   // 3 Spider, 1 Alchemist: + Magatsu Warrior
    {74, 117, {443136u}, "A lamp nobody lit"},   // 1 Dweller, 1 Itsumade, 4 Alchemist: + Koroka
    {74, 120, {97344u, 977921u, 315104u}, "Two pairs of blades, one spear that holds you"},   // 3 Rebel Ronin: + Rebel Ronin, Rebel Ronin, Rebel Ronin
    {74, 126, {240622u, 766841u, 353008u, 389942u}, "Gun and shield"},   // 12 Rebel Ronin: + Alchemist Soldier, Black Knight, Rebel Ronin, Rebel Ronin
    {74, 129, {97403u, 534403u}, "What lives under the webs"},   // 1 Koroka, 1 Spider: + Tesso, Dweller
    {74, 131, {433499u, 714984u, 528612u}, "The bird he keeps"},   // 3 Spider, 1 Aberrant Soldier, 5 Alchemist: + Itsumade, Aberrant Soldier, Spider
    {74, 379, {714984u, 443136u, 572468u}, "The laboratory"},   // 2 Dweller, 4 Alchemist: + Aberrant Soldier, Koroka, Koroka
    {74, 380, {646459u, 12014u, 389942u, 664083u}, "Two you did not count"},   // 5 Skeleton Warrior, 3 Grudge Spirit, 5 Rebel Ronin: + Ninja, Ninja, Rebel Ronin, Rebel Ronin
    {74, 381, {955921u, 705732u, 389942u}, "Smoke, and an axe comes out of it"},   // 2 Wild Dog, 1 Magatsu Warrior, 4 Rebel Ronin: + Alchemist, Rebel Ronin, Rebel Ronin
    {74, 382, {27859u}, "He works for them"},   // 6 Spider, 2 Oni-bi, 5 Alchemist: + Ippon-Datara
    {74, 383, {345505u}, "The swordmaster"},   // 15 Rebel Ronin: + Yagyo Soldier
    {74, 384, {65438u}, "The knight from abroad"},   // 1 Grudge Spirit, 1 Magatsu Warrior, 1 Skeleton Warrior, 6 Rebel Ronin: + Black Knight
    {74, 385, {433499u}, "The wings over the field"},   // 1 Dweller, 1 Kappa, 4 Alchemist: + Itsumade
    {74, 386, {433499u}, "The death bird"},   // 4 Skeleton Warrior, 1 Rebel Ronin: + Itsumade
    {74, 387, {999088u, 572468u, 443136u}, "The bodyguard"},   // 2 Dweller, 3 Alchemist: + Yoki, Koroka, Koroka
    {74, 452, {445093u, 773211u}, "He paid for the bodies"},   // 1 Koroka, 1 Alchemist: + Magatsu Warrior, Skeleton Warrior
    {74, 694, {707465u, 26204u, 439646u}, "The parade takes everybody"},   // 6 Grudge Spirit: + Yagyo Soldier, Karakasa Umbrella, Karakasa Umbrella
    {74, 697, {429222u, 536709u, 536709u, 429222u}, "The mourners"},   // 6 Grudge Spirit: + Ubume, Kyokotsu, Kyokotsu, Ubume
    {74, 1024, {445093u}, "He gives the orders"},   // 2 Grudge Spirit: + Magatsu Warrior
    {74, 1106, {65438u}, "Steel from head to foot"},   // 3 Rebel Ronin: + Black Knight
    // Futamata Castle
    {76, 415, {84246u, 321979u, 321979u}, "Long sweep, two points"},   // 2 Grudge Spirit, 2 Kyokotsu, 2 Skeleton Warrior, 4 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Takeda Soldier
    {76, 416, {970802u, 970802u, 939630u, 970350u}, "Two great swords, one narrow road"},   // 1 Lesser Umi-bozu, 1 Ninja Yoki, 1 Skeleton Warrior, 11 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Takeda Soldier, Takeda Soldier
    {76, 417, {512025u, 766716u, 972465u}, "The rice field rises"},   // 6 Skeleton Warrior: + Doronyudo, Takurobi, Skeleton Warrior
    {76, 418, {268425u, 47997u, 478292u, 89951u}, "The officer and his axe"},   // 1 Yoki, 2 Outlaw, 2 Takeda Soldier: + Rogue, Rogue, Rogue, Outlaw
    {76, 419, {314729u, 314729u, 874309u}, "Drill line"},   // 1 Skeleton Warrior, 1 Yoki, 3 Takeda Soldier, 2 Ninja: + Takeda Soldier, Takeda Soldier, Takeda Soldier
    {76, 420, {257993u, 663148u}, "The march that never ended"},   // 1 Skeleton Warrior: + Yagyo Soldier, Flying Bolt
    {76, 421, {434889u, 536709u}, "The last battle"},   // 4 Skeleton Warrior, 1 Grudge Spirit, 1 Kyokotsu: + Skeleton Warrior, Kyokotsu
    {76, 422, {274818u, 536709u, 536709u}, "The old garrison"},   // 2 Skeleton Warrior: + Sentry, Kyokotsu, Kyokotsu
    {76, 423, {874309u, 321979u, 188177u, 939630u}, "Spears under seals"},   // 3 Grudge Spirit, 1 Dweller, 1 Lesser Umi-bozu, 4 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Onmyo Mage, Takeda Soldier
    {76, 425, {663148u, 536709u, 536709u}, "Stunned, and the bones behind you"},   // 3 Skeleton Warrior: + Flying Bolt, Kyokotsu, Kyokotsu
    {76, 426, {84246u}, "Wait for his swing"},   // 1 Yagyo Soldier, 3 Takeda Soldier: + Takeda Soldier
    {76, 427, {97403u}, "Rats in the ossuary"},   // 4 Skeleton Warrior, 2 Dweller: + Tesso
    {76, 428, {163259u, 163259u, 553568u}, "Numbing water"},   // 1 Biwa Boku-boku, 1 Kappa: + Red Kappa, Red Kappa, Kappa
    {76, 429, {536709u, 536709u}, "Bones in the dust"},   // 2 Skeleton Warrior, 1 Kappa, 1 Kyokotsu: + Kyokotsu, Kyokotsu
    {76, 430, {445093u, 434889u, 434889u}, "What they dug up leads them"},   // 5 Skeleton Warrior, 2 Dweller: + Magatsu Warrior, Skeleton Warrior, Skeleton Warrior
    {76, 431, {429222u, 163259u}, "The drowned mother"},   // 1 Lesser Umi-bozu: + Ubume, Red Kappa
    {76, 432, {84246u}, "He clears the road"},   // 1 Yoki, 2 Takeda Soldier: + Takeda Soldier
    {76, 433, {383854u, 383854u, 354195u}, "You run from the ghost into the blades"},   // 2 Ninja Yoki, 2 Skeleton Warrior, 1 Grudge Spirit: + Ninja Yoki, Ninja Yoki, Skeleton Warrior
    {76, 434, {999088u}, "Oni lead them now"},   // 5 Skeleton Warrior, 2 Ninja Yoki: + Yoki
    {76, 1193, {314729u, 646459u, 168877u}, "The duel is a trap"},   // 1 Yagyo Soldier, 2 Takeda Soldier: + Takeda Soldier, Ninja, Ninja
    {76, 1350, {84246u}, "The great sword"},   // 2 Grudge Spirit, 4 Takeda Soldier: + Takeda Soldier
    // Saiga, the village of the guns
    {77, 54, {766716u, 766716u, 434889u, 183574u}, "Smoke first"},   // 4 Skeleton Warrior, 3 Thorned Gaki, 4 Ninja: + Takurobi, Takurobi, Skeleton Warrior, Thorned Gaki
    {77, 271, {445093u, 270192u, 972465u, 972465u}, "Flies over the battlefield"},   // 4 Skeleton Warrior, 2 Crucible Wasp: + Magatsu Warrior, Crucible Wasp, Skeleton Warrior, Skeleton Warrior
    {77, 272, {530144u, 597530u, 270192u}, "Wet feet, quick knives"},   // 1 Crucible Wasp, 1 Lesser Umi-bozu: + Ninja Yoki, Ninja Yoki, Crucible Wasp
    {77, 273, {536709u, 536709u, 766716u}, "Smoke over the graves"},   // 4 Skeleton Warrior, 1 Ninja: + Kyokotsu, Kyokotsu, Takurobi
    {77, 274, {528612u, 528612u, 445093u}, "Held for the blade"},   // 1 Magatsu Warrior, 1 Ninja Yoki, 1 Takeda Soldier: + Spider, Spider, Magatsu Warrior
    {77, 275, {646459u, 168877u, 854502u}, "He binds you, they cut"},   // 1 Kappa, 1 Ninja Yoki, 3 Takeda Soldier: + Ninja, Ninja, Onmyo Mage
    {77, 276, {257993u, 663148u}, "The march that never ended"},   // 1 Kappa, 1 Skeleton Warrior: + Yagyo Soldier, Flying Bolt
    {77, 277, {939630u, 939630u, 314729u}, "Two axes, no guard holds"},   // 1 Ninja Yoki, 3 Ninja, 3 Takeda Soldier: + Takeda Soldier, Takeda Soldier, Takeda Soldier
    {77, 278, {84246u, 416882u, 970350u}, "The general and his seer"},   // 2 Skeleton Warrior, 2 Takeda Soldier: + Takeda Soldier, Onmyo Mage, Takeda Soldier
    {77, 279, {149808u}, "One spark is enough"},   // 4 Skeleton Warrior, 1 Ninja: + Abura-sumashi
    {77, 280, {663148u, 434889u}, "Lightning over the last stand"},   // 1 Magatsu Warrior, 1 Ninja Yoki, 1 Takeda Soldier: + Flying Bolt, Skeleton Warrior
    {77, 281, {560912u, 383854u}, "The warlord and his runner"},   // 1 Thorned Gaki: + Yasha, Ninja Yoki
    {77, 509, {445093u}, "The whole grave"},   // 1 Kyokotsu, 1 Skeleton Warrior: + Magatsu Warrior
    {77, 587, {742079u, 939630u, 314729u}, "The ritual and its axe"},   // 1 Takeda Soldier: + Onmyo Mage, Takeda Soldier, Takeda Soldier
    {77, 663, {84246u}, "Wait for his swing"},   // 2 Skeleton Warrior, 1 Ninja, 1 Takeda Soldier: + Takeda Soldier
    {77, 1196, {250251u}, "Look up"},   // 3 Skeleton Warrior, 1 Crucible Wasp: + Karasu Tengu
    // Shichijo, the burning street
    {78, 282, {188177u, 375229u, 160943u}, "The rite is guarded"},   // 2 Skeleton Warrior, 2 Shinsengumi Member, 2 Shogunate Soldier: + Onmyo Mage, Shinsengumi Member, Shinsengumi Member
    {78, 302, {375229u, 375229u}, "Three steps too far"},   // 1 Shinsengumi Member: + Shinsengumi Member, Shinsengumi Member
    {78, 320, {955921u, 271157u, 193768u}, "Powder behind the spears"},   // 1 Yoki, 6 Shogunate Soldier: + Alchemist, Shogunate Soldier, Shogunate Soldier
    {78, 284, {345505u, 168877u, 646459u}, "The master and his shadows"},   // 1 Crucible Wasp, 1 Wheelmonk, 2 Shogunate Soldier: + Yagyo Soldier, Ninja, Ninja
    {78, 311, {268122u, 12014u, 160943u}, "Three quick ones"},   // 1 Konaki-Jiji, 1 Skeleton Warrior, 2 Shinsengumi Member: + Ninja, Ninja, Shinsengumi Member
    {78, 326, {345505u, 271157u, 193768u}, "The Yagyu school"},   // 1 Skeleton Warrior, 5 Shogunate Soldier: + Yagyo Soldier, Shogunate Soldier, Shogunate Soldier
    {78, 482, {999088u, 530144u}, "A bather nobody asks"},   // 1 Lesser Umi-bozu: + Yoki, Ninja Yoki
    {78, 676, {149808u, 773211u, 460253u, 460253u}, "Fire over the oiled field"},   // 6 Skeleton Warrior, 2 Shinsengumi Member, 2 Shogunate Soldier: + Abura-sumashi, Skeleton Warrior, Wheelmonk, Wheelmonk
    {78, 677, {977294u, 977294u, 26204u}, "Weight on your back, stings in your face"},   // 3 Crucible Wasp, 2 Karakasa Umbrella, 1 Konaki-Jiji: + Konaki-Jiji, Konaki-Jiji, Karakasa Umbrella
    {78, 679, {143228u, 521334u, 445093u}, "Candles for the captain"},   // 1 Magatsu Warrior, 1 Oni-bi, 1 Tsurara-onna: + Oni-bi, Tsurara-onna, Magatsu Warrior
    {78, 680, {354265u, 271157u}, "Long sweep, two points"},   // 3 Skeleton Warrior, 6 Shogunate Soldier: + Shogunate Soldier, Shogunate Soldier
    {78, 681, {766716u, 939474u}, "It rolls out of the smoke"},   // 2 Wheelmonk, 1 Shogunate Soldier: + Takurobi, Oni-bi
    {78, 1334, {429222u}, "The cry behind them"},   // 1 Kappa: + Ubume
    // Side mission: the last ghosts
    {79, 564, {3842u, 270192u, 3842u}, "The hungry follow"},   // 4 Grudge Spirit, 3 Crucible Wasp, 1 Gaki: + Gaki, Crucible Wasp, Gaki
    // Yougashidou, the caves of the tide
    {80, 461, {97403u, 536709u}, "They share the bones"},   // 1 Dweller, 1 Kyokotsu: + Tesso, Kyokotsu
    {80, 462, {572983u, 52104u, 534403u}, "He rolls through all of you"},   // 2 Dweller, 1 Bakegani, 1 Crucible Wasp: + Nozuchi, Bakegani, Dweller
    {80, 463, {859974u, 859974u, 929389u}, "The marsh hums"},   // 2 Crucible Wasp, 2 Dweller: + Gamatsuki, Gamatsuki, Dweller
    {80, 464, {536709u, 536709u, 929389u}, "The deepest shaft"},   // 2 Bakegani, 2 Dweller: + Kyokotsu, Kyokotsu, Dweller
    {80, 465, {6837u, 875240u, 875240u, 112396u}, "Shells at the waterline"},   // 4 Bakegani, 2 Lesser Umi-bozu, 2 Nure-onna: + Bakegani, Nure-onna, Nure-onna, Lesser Umi-bozu
    {80, 466, {279367u, 112396u, 859974u}, "The bottomless pond"},   // 5 Lesser Umi-bozu: + Doronyudo, Lesser Umi-bozu, Gamatsuki
    {80, 467, {714984u, 528612u}, "The shaft the alchemists closed"},   // 2 Dweller: + Aberrant Soldier, Spider
    {80, 468, {163259u, 163259u, 6837u}, "Shell and sting"},   // 3 Crucible Wasp, 1 Bakegani: + Red Kappa, Red Kappa, Bakegani
    {80, 469, {512025u, 163259u, 163259u}, "The flood"},   // 5 Lesser Umi-bozu: + Doronyudo, Red Kappa, Red Kappa
    {80, 470, {875240u, 929389u}, "A song from the shore"},   // 2 Nure-onna, 1 Bakegani, 1 Dweller: + Nure-onna, Dweller
    {80, 472, {460253u, 460253u, 534403u}, "The runaway carts"},   // 1 Crucible Wasp, 1 Dweller: + Wheelmonk, Wheelmonk, Dweller
    {80, 473, {774101u, 112396u, 875240u}, "Two old powers of the lake"},   // 1 Dweller, 1 Lesser Umi-bozu, 1 Nure-onna: + Garappa, Lesser Umi-bozu, Nure-onna
    {80, 474, {572983u}, "The hollow log"},   // 2 Nure-onna, 1 Crucible Wasp: + Nozuchi
    {80, 1336, {97403u}, "The king of the rats"},   // 1 Bakegani, 1 Kyokotsu: + Tesso
    {80, 1338, {272983u}, "The old one of the river"},   // 1 Bakegani, 1 Dweller: + Garappa
    {80, 1340, {714984u}, "What got away"},   // 1 Crucible Wasp, 1 Dweller: + Aberrant Soldier
};
// WITHOUT A DLC (user 2026-12-29 18:57 and 19:01: "make sure no dlc is same as dlc but dlc enemies are padded out with good base compositions"): the same row again, with somebody of the base game in the place of each enemy of a DLC, chosen to do
// his job in that scene (a big one of the water for Garappa, whoever holds or blinds you for Takurobi, a sword captain for the swordmaster), by the same rules. Place for place: only whoever is missing is replaced (WhOwn in spawn_seed.h), everybody else stays
// the very same one. On a DLC's own maps and in its missions its own enemies stay. A group without a row here needs none: nobody of a DLC, or the base game has the same enemy too (WhSame). The idea is the one with all of them replaced
#define WH_NB 359
static const WhRow kWhB[WH_NB] = {
    // Battle scroll F, the riot
    {0, 11, {970802u, 478292u, 871444u}, "Slow blade, fast blades"},   // 1 Outlaw, 1 Rogue: + Takeda Soldier, Rogue, Outlaw
    {0, 333, {84246u, 931704u, 646459u}, "Look at the odachi, die by the knives"},   // 1 Onmyo Mage, 1 Outlaw: + Takeda Soldier, Ninja, Ninja
    {0, 338, {84246u, 188177u, 306199u}, "The general and his seer"},   // 1 Rogue: + Takeda Soldier, Onmyo Mage, Rogue
    // Heian south, the mountain of the ape
    {1, 1, {84246u, 12014u, 268122u}, "Look at the odachi, die by the knives"},   // 1 Enki, 1 One-eyed Oni, 3 Kamakura Warrior, 2 Outlaw: + Takeda Soldier, Ninja, Ninja
    {1, 5, {970966u, 912932u}, "Driven out of the water"},   // 1 Kappa: + Karasu Tengu, Yamabiko
    {1, 146, {863061u, 863061u}, "Dust, and somebody in it"},   // 5 Dweller, 2 Grudge Spirit: + Yamanba, Yamanba
    {1, 299, {528612u, 383854u}, "Dark tunnel, quick blade"},   // 2 Dweller: + Spider, Ninja Yoki
    // Heian south, the mines
    {1, 315, {460253u, 877853u}, "The road is not safe"},   // 1 Flying Bolt, 1 Kappa: + Wheelmonk, Oni-bi
    // Heian south, the mountain of the ape
    {1, 400, {115893u, 340807u}, "Teeth on the ground, claws under it"},   // 1 Thorned Gaki, 1 Yamabiko: + Waira, Shunobon
    {1, 408, {970966u, 383854u}, "Look up, and they bite"},   // 2 Thorned Gaki: + Karasu Tengu, Ninja Yoki
    // Heian south, the mines
    {1, 410, {536709u, 429222u}, "Who screams first"},   // 2 Shunobon: + Kyokotsu, Ubume
    {1, 500, {352684u, 143228u}, "The forge below"},   // 1 Dweller: + Ippon-Datara, Oni-bi
    {1, 504, {999088u, 578081u}, "The foreman"},   // 1 Dweller: + Yoki, Oni-bi
    {1, 508, {560912u, 163259u}, "The river has a new lord"},   // 1 Dweller, 1 Kappa: + Yasha, Red Kappa
    // Side mission: the parade by the lake
    {6, 237, {553568u, 757531u, 875240u}, "Her choir"},   // 3 Nure-onna, 3 Skeleton Warrior: + Kappa, Kappa, Nure-onna
    {6, 455, {445093u, 875240u, 328716u}, "He gives the orders"},   // 5 Skeleton Warrior, 1 Nure-onna: + Magatsu Warrior, Nure-onna, Skeleton Warrior
    {6, 456, {875240u, 875240u, 773211u}, "She shoots from the back"},   // 2 Skeleton Warrior, 2 Wild Dog: + Nure-onna, Nure-onna, Skeleton Warrior
    // Kiyomizu, the temple of ghosts
    {8, 715, {663148u}, "The storm sits here"},   // 3 Thorned Gaki, 2 Grudge Spirit: + Flying Bolt
    // Side mission: the outlaws' ravine
    {9, 520, {429222u, 383854u}, "Her scream, their teeth"},   // 2 Thorned Gaki: + Ubume, Ninja Yoki
    {9, 525, {84246u}, "The great sword"},   // 1 Mikoshi Nyudo, 4 Outlaw: + Takeda Soldier
    // Kyoto, the oni bridge
    {10, 577, {742079u, 271157u, 193768u, 505853u, 717003u, 262925u}, "He sits behind them"},   // 4 Ninja Yoki, 6 Ninja, 6 Shogunate Soldier: + Onmyo Mage, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the sinking field
    {10, 159, {429222u, 460253u}, "The cry behind them"},   // 1 Skeleton Warrior, 1 Yagyo Soldier: + Ubume, Wheelmonk
    {10, 278, {109203u, 621270u, 534403u}, "The ape took over the mine"},   // 5 Dweller: + Enki, Shunobon, Dweller
    {10, 281, {115893u, 429222u}, "The ground opens"},   // 1 Lesser Umi-bozu: + Waira, Ubume
    // Kyoto, the oni bridge
    {10, 294, {875240u, 875240u, 553568u}, "She sings, they swim"},   // 2 Wild Dog, 1 Kappa: + Nure-onna, Nure-onna, Kappa
    // Kyoto west, the closed quarter
    {10, 303, {443136u, 460253u}, "A lamp nobody lit"},   // nobody the tables know: + Koroka, Wheelmonk
    // Kyoto, the sinking field
    {10, 395, {460253u, 460253u}, "Startled in the wheel track"},   // 2 Shunobon: + Wheelmonk, Wheelmonk
    // Kyoto west, the closed quarter
    {10, 400, {854502u, 168877u, 268122u}, "He sits behind them"},   // 1 Gaki, 1 Yagyo Soldier, 2 Shinsengumi Member: + Onmyo Mage, Ninja, Ninja
    {10, 404, {528612u, 383854u}, "In the web when they come"},   // 2 Gaki: + Spider, Ninja Yoki
    {10, 406, {128461u, 931704u, 268122u}, "The duel is a trap"},   // 5 Shinsengumi Member: + Shinsengumi Member, Ninja, Ninja
    {10, 412, {697167u, 682367u}, "Sand in your eyes"},   // 2 Shunobon, 1 Gaki, 1 Ippon-Datara: + Sunakake-baba, Shunobon
    // Kyoto, the sinking field
    {10, 500, {443136u}, "Light behind them"},   // 1 Ippon-Datara, 1 Ubume: + Koroka
    // Kyoto west, the closed quarter
    {10, 551, {854502u, 268425u, 871444u}, "The seal master"},   // 1 Yasha, 1 Outlaw: + Onmyo Mage, Rogue, Outlaw
    // Kyoto, the sinking field
    {10, 570, {352684u, 163259u}, "The hammer"},   // 1 Skeleton Warrior: + Ippon-Datara, Red Kappa
    // Kyoto west, the closed quarter
    {10, 581, {188177u, 912389u, 505853u, 271157u}, "The ritual and its axe"},   // 2 Gaki, 2 Wild Dog, 1 Ippon-Datara, 5 Shogunate Soldier: + Onmyo Mage, Shogunate Soldier, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the sinking field
    {10, 589, {416882u, 993311u, 160943u}, "The ritual and its axe"},   // 3 Shinsengumi Member, 2 Shogunate Soldier: + Onmyo Mage, Shinsengumi Member, Shinsengumi Member
    // Kyoto, the oni bridge
    {10, 594, {560912u, 163259u}, "Held for the warlord"},   // 3 Gaki: + Yasha, Red Kappa
    {10, 598, {443136u, 578081u, 877853u}, "Follow the lights"},   // 2 Thorned Gaki: + Koroka, Oni-bi, Oni-bi
    // Kyoto, the sinking field
    {10, 655, {977294u, 460253u}, "Weight and wheels"},   // nobody the tables know: + Konaki-Jiji, Wheelmonk
    // Kyoto west, the closed quarter
    {10, 906, {128461u}, "One good swordsman"},   // 1 Lesser Umi-bozu, 1 Wild Dog, 4 Shogunate Soldier: + Shinsengumi Member
    {10, 1202, {128461u, 271157u, 193768u}, "The officer behind his spears"},   // 1 Shogunate Soldier: + Shinsengumi Member, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the sinking field
    {10, 1241, {875240u, 163259u}, "A song from the shore"},   // 2 Dweller: + Nure-onna, Red Kappa
    {10, 1242, {112396u, 163259u}, "The drowned"},   // 1 Lesser Umi-bozu, 1 Ubume: + Lesser Umi-bozu, Red Kappa
    {10, 1246, {663148u, 536709u}, "One flash is enough for him"},   // 1 Shunobon, 1 Yasha: + Flying Bolt, Kyokotsu
    // Kyoto west, the closed quarter
    {10, 1333, {192469u}, "He sits behind them"},   // 1 Shinsengumi Member: + Onmyo Mage
    // Heian, the river of shells
    {11, 0, {560912u, 578081u}, "The warlord's chariots"},   // 1 Wheelmonk: + Yasha, Oni-bi
    {11, 13, {340807u, 386349u}, "The tall tale"},   // 2 One-eyed Oni, 1 Mikoshi Nyudo: + Shunobon, Shunobon
    {11, 17, {875240u, 163259u}, "She shoots over the shell"},   // 2 Bakegani: + Nure-onna, Red Kappa
    {11, 211, {482715u, 528612u, 528612u}, "Nets on the shore"},   // 4 Bakegani: + One-eyed Oni, Spider, Spider
    {11, 341, {560912u, 163259u}, "The river has a new lord"},   // 1 Bakegani, 1 Kappa: + Yasha, Red Kappa
    {11, 343, {999088u, 875240u}, "Something heavy comes"},   // 1 Kappa: + Yoki, Nure-onna
    {11, 346, {663148u, 621270u}, "Struck while you look up"},   // 1 Mikoshi Nyudo, 1 One-eyed Oni: + Flying Bolt, Shunobon
    {11, 1252, {663148u, 482715u}, "One flash, one fist"},   // 2 Oni-bi, 1 One-eyed Oni: + Flying Bolt, One-eyed Oni
    {11, 1266, {109203u}, "The ape and his hives"},   // 1 Crucible Wasp, 1 Shunobon: + Enki
    // Side mission: the hound's grave
    {13, 271, {875240u, 875240u, 163259u, 163259u}, "Lost at sea"},   // 19 Grudge Spirit: + Nure-onna, Nure-onna, Red Kappa, Red Kappa
    {13, 273, {243822u, 697167u, 697167u}, "The ground shakes"},   // 7 Grudge Spirit: + One-eyed Oni, Sunakake-baba, Sunakake-baba
    {13, 663, {445093u}, "The captain is still here"},   // 10 Grudge Spirit: + Magatsu Warrior
    // Battle scroll F, the court
    {14, 350, {84246u, 646459u, 952527u}, "Look at the odachi, die by the knives"},   // 1 Outlaw, 1 Rogue: + Takeda Soldier, Ninja, Ninja
    {14, 353, {970802u, 380413u, 478292u}, "Two great swords, one narrow road"},   // 1 Fuku Kappa, 1 Kamakura Warrior, 1 Rogue: + Takeda Soldier, Shogunate Soldier, Rogue
    {14, 378, {84246u}, "The great sword"},   // 2 Kamakura Warrior, 2 Rogue: + Takeda Soldier
    // Edo, the toxic hills
    {16, 88, {663148u, 143228u}, "Stand still for him"},   // 2 Yoki: + Flying Bolt, Oni-bi
    // Edo north, the workshop of hell
    {16, 532, {562295u, 952527u, 268122u, 664083u, 315104u, 863964u}, "A door breaker and two thieves"},   // 2 Ippon-Datara, 2 Ninja Yoki, 8 Alchemist, 6 Yagyo Soldier: + Rebel Ronin, Ninja, Ninja, Rebel Ronin, Rebel Ronin, Rebel Ronin
    {16, 73, {460253u, 877853u}, "You hear the wheel first"},   // 1 Nozuchi, 1 Yamabiko: + Wheelmonk, Oni-bi
    // Edo, the toxic hills
    {16, 81, {697167u, 697167u, 859974u}, "Toad poison"},   // 3 Gamatsuki, 3 Skeleton Warrior, 1 Alchemist: + Sunakake-baba, Sunakake-baba, Gamatsuki
    // Edo north, the workshop of hell
    {16, 90, {243822u}, "The big one wakes up"},   // 4 Skeleton Warrior, 4 Wheelmonk: + One-eyed Oni
    // Edo, the toxic hills
    {16, 103, {109203u, 859974u, 859974u}, "The ape watches"},   // 4 Yamabiko: + Enki, Gamatsuki, Gamatsuki
    // Edo north, the workshop of hell
    {16, 104, {109203u, 460253u}, "The ape and his hives"},   // 1 Crucible Wasp, 1 Shunobon: + Enki, Wheelmonk
    {16, 142, {443136u, 460253u, 460253u}, "The burning pyre carts"},   // 2 Skeleton Warrior: + Koroka, Wheelmonk, Wheelmonk
    {16, 143, {528612u, 383854u}, "Webs for the slow one"},   // 1 Yoki: + Spider, Ninja Yoki
    {16, 385, {536709u, 572468u}, "The night shift"},   // 1 Koroka, 1 Alchemist: + Kyokotsu, Koroka
    {16, 540, {445093u, 773211u, 536709u, 773211u}, "The captain of the grave"},   // 8 Skeleton Warrior: + Magatsu Warrior, Skeleton Warrior, Kyokotsu, Skeleton Warrior
    {16, 1238, {340807u, 386349u}, "The mountain king"},   // 1 Biwa Boku-boku, 1 Enki: + Shunobon, Shunobon
    // Side mission: the burning laboratory
    {17, 110, {562295u, 168877u, 268122u, 389942u}, "Two axes, no guard holds"},   // 1 Aberrant Soldier, 1 Yoki, 5 Rebel Ronin, 2 Alchemist: + Rebel Ronin, Ninja, Ninja, Rebel Ronin
    {17, 111, {999088u, 572468u, 859974u}, "The bodyguard"},   // 1 Koroka, 3 Alchemist: + Yoki, Koroka, Gamatsuki
    {17, 382, {562295u}, "He opens every guard"},   // 2 Gaki, 2 Oni-bi, 2 Yoki, 9 Rebel Ronin, 3 Alchemist: + Rebel Ronin
    {17, 385, {854502u}, "He sits behind them"},   // 2 Skeleton Warrior, 1 Koroka, 6 Rebel Ronin: + Onmyo Mage
    {17, 387, {345505u, 478292u}, "The swordmaster teaches"},   // 1 Alchemist: + Yagyo Soldier, Rogue
    // Rajomon, the gate
    {28, 739, {386349u}, "A face at the wrong moment"},   // 5 Thorned Gaki, 1 Onmyo Mage: + Shunobon
    // Totomi, the lake
    {29, 21, {999088u, 112396u, 875240u}, "What she drowned"},   // 1 Lesser Umi-bozu, 1 Nure-onna, 1 Thorned Gaki: + Yoki, Lesser Umi-bozu, Nure-onna
    {29, 26, {663148u, 460253u}, "A clear sky, then not"},   // 2 Skeleton Warrior: + Flying Bolt, Wheelmonk
    {29, 28, {243822u}, "The ground shakes"},   // 3 Thorned Gaki, 2 Nure-onna: + One-eyed Oni
    // Totomi, the fort of the brothers
    {29, 521, {460253u, 877853u}, "Everything here is fast"},   // 1 Ninja Yoki, 1 One-eyed Oni: + Wheelmonk, Oni-bi
    {29, 525, {663148u, 386349u}, "A flash, then the blade"},   // 1 Ninja Yoki, 1 One-eyed Oni: + Flying Bolt, Shunobon
    // Totomi, the lake
    {29, 598, {875240u, 553568u}, "She shoots from the back"},   // 3 Skeleton Warrior: + Nure-onna, Kappa
    {29, 734, {443136u, 939474u, 460253u, 460253u}, "The burning road"},   // 6 Oni-bi, 4 Wheelmonk: + Koroka, Oni-bi, Wheelmonk, Wheelmonk
    {29, 735, {970966u, 163259u}, "Do not look at the masks"},   // 1 Ninja Yoki, 1 Shunobon: + Karasu Tengu, Red Kappa
    {29, 744, {553568u, 757531u, 875240u}, "Her choir"},   // 2 Skeleton Warrior, 1 Nure-onna: + Kappa, Kappa, Nure-onna
    // Totomi, the dunes
    {29, 745, {84246u, 646459u, 12014u}, "Look at the odachi, die by the knives"},   // 6 Outlaw: + Takeda Soldier, Ninja, Ninja
    {29, 746, {84246u, 192469u}, "The general and his seer"},   // 4 Outlaw: + Takeda Soldier, Onmyo Mage
    {29, 747, {970802u, 478292u, 352443u}, "Slow blade, fast blades"},   // 5 Outlaw: + Takeda Soldier, Rogue, Outlaw
    // Totomi, the lake
    {29, 748, {163259u, 163259u, 929389u}, "The flooded shaft"},   // 2 Thorned Gaki, 1 Dweller: + Red Kappa, Red Kappa, Dweller
    // Totomi, the fort of the brothers
    {29, 755, {663148u, 536709u}, "Stunned in the middle of the pack"},   // 3 Thorned Gaki: + Flying Bolt, Kyokotsu
    // Totomi, the lake
    {29, 1210, {875240u, 163259u}, "She shoots over the shell"},   // 1 Bakegani: + Nure-onna, Red Kappa
    {29, 1213, {443136u, 460253u}, "Light behind them"},   // 1 Bakegani, 1 Nure-onna: + Koroka, Wheelmonk
    {29, 1214, {115893u, 553568u, 757531u}, "It comes from below"},   // 3 Bakegani: + Waira, Kappa, Kappa
    // Mikawa, the Takeda front
    {30, 155, {707465u, 663148u, 663148u, 183574u}, "The parade and its strays"},   // 16 Thorned Gaki: + Yagyo Soldier, Flying Bolt, Flying Bolt, Thorned Gaki
    {30, 161, {274818u, 112396u, 561851u}, "He still has orders"},   // 1 Lesser Umi-bozu, 1 Skeleton Warrior: + Sentry, Lesser Umi-bozu, Skeleton Warrior
    {30, 162, {257993u, 663148u, 561851u}, "The march that never ended"},   // 4 Skeleton Warrior: + Yagyo Soldier, Flying Bolt, Skeleton Warrior
    // Mikawa, the echo mountains
    {30, 167, {663148u, 340807u}, "Drum and lightning"},   // 2 Yagyo Soldier, 1 Takeda Soldier: + Flying Bolt, Shunobon
    // Mikawa, the Takeda front
    {30, 169, {460253u, 460253u, 663148u}, "You hear the wheel first"},   // 3 Bakegani: + Wheelmonk, Wheelmonk, Flying Bolt
    // Mikawa, the echo mountains
    {30, 171, {560912u, 163259u}, "The river has a new lord"},   // 1 Kappa, 1 Yagyo Soldier: + Yasha, Red Kappa
    // Mikawa, the Takeda front
    {30, 178, {445093u, 354195u, 536709u}, "The whole grave"},   // 3 Skeleton Warrior, 1 Kyokotsu, 1 Takeda Soldier: + Magatsu Warrior, Skeleton Warrior, Kyokotsu
    // Mikawa, the echo mountains
    {30, 180, {875240u, 875240u}, "She sings them ashore"},   // 3 Dweller, 1 Lesser Umi-bozu: + Nure-onna, Nure-onna
    {30, 1261, {970966u, 383854u}, "Stones and wings"},   // 1 Yamabiko: + Karasu Tengu, Ninja Yoki
    // Mikawa, the Takeda front
    {30, 1284, {429222u, 697167u}, "The cry behind them"},   // 1 Crucible Wasp, 1 Kappa: + Ubume, Sunakake-baba
    {30, 1286, {707465u, 877853u}, "The old soldier"},   // 1 Kappa, 1 Yamabiko: + Yagyo Soldier, Oni-bi
    // Side mission: the starving fort
    {31, 416, {536709u, 773211u, 340807u}, "Smoke over the graves"},   // 1 Kyokotsu, 1 One-eyed Imp, 1 Skeleton Warrior: + Kyokotsu, Skeleton Warrior, Shunobon
    {31, 425, {528612u, 528612u, 572983u}, "The nest in the hollow tree"},   // 2 Thorned Gaki, 1 Nozuchi: + Spider, Spider, Nozuchi
    {31, 434, {340807u}, "He laughs first"},   // 5 Thorned Gaki: + Shunobon
    // Suruga, the wet woods
    {32, 219, {528612u, 528612u, 109203u}, "The canopy"},   // 3 Thorned Gaki, 2 Enki: + Spider, Spider, Enki
    {32, 259, {572983u, 697167u, 697167u}, "He rolls through all of you"},   // 5 Thorned Gaki: + Nozuchi, Sunakake-baba, Sunakake-baba
    // Suruga, the rat valley
    {32, 44, {663148u, 877853u}, "Stand still for him"},   // 2 Yoki: + Flying Bolt, Oni-bi
    {32, 52, {163259u, 163259u, 629808u}, "Numb, then eaten"},   // 3 Crucible Wasp, 2 Thorned Gaki, 1 Outlaw: + Red Kappa, Red Kappa, Thorned Gaki
    {32, 176, {875240u, 875240u, 929389u}, "She sings them ashore"},   // 1 Dweller, 1 Lesser Umi-bozu: + Nure-onna, Nure-onna, Dweller
    // Suruga, the great battlefield
    {32, 190, {445093u, 429222u, 429222u}, "The captain is still here"},   // 8 Thorned Gaki: + Magatsu Warrior, Ubume, Ubume
    // Suruga, the river of the oni
    {32, 208, {84246u, 12014u, 646459u, 478292u}, "Look at the odachi, die by the knives"},   // 11 Outlaw: + Takeda Soldier, Ninja, Ninja, Rogue
    // Suruga, the great battlefield
    {32, 210, {572983u, 340807u}, "The hollow log"},   // 5 Thorned Gaki, 4 Shunobon: + Nozuchi, Shunobon
    // Suruga, the burnt villages
    {32, 216, {663148u, 460253u, 460253u}, "The burning pyre carts"},   // 4 Skeleton Warrior: + Flying Bolt, Wheelmonk, Wheelmonk
    // Suruga, the great battlefield
    {32, 222, {443136u, 877853u, 939474u}, "Follow the lights"},   // 5 Thorned Gaki: + Koroka, Oni-bi, Oni-bi
    // Suruga, the river of the oni
    {32, 226, {163259u, 163259u, 164356u}, "Numb hands from the mud"},   // 3 Skeleton Warrior, 2 Lesser Umi-bozu: + Red Kappa, Red Kappa, Skeleton Warrior
    // Suruga, the burnt villages
    {32, 227, {439646u, 26204u, 929389u}, "The odd one"},   // 4 Dweller, 3 Thorned Gaki: + Karakasa Umbrella, Karakasa Umbrella, Dweller
    // Suruga, the great battlefield
    {32, 228, {970802u, 478292u, 47997u}, "Slow blade, fast blades"},   // 1 Skeleton Warrior, 1 Thorned Gaki, 5 Rogue: + Takeda Soldier, Rogue, Rogue
    // Suruga, the river of the oni
    {32, 229, {875240u, 875240u, 328716u}, "A song from the shore"},   // 3 Thorned Gaki, 2 Skeleton Warrior: + Nure-onna, Nure-onna, Skeleton Warrior
    // Suruga, the great battlefield
    {32, 234, {429222u, 536709u, 536709u}, "The cry behind them"},   // 3 Thorned Gaki: + Ubume, Kyokotsu, Kyokotsu
    // Suruga, the wet woods
    {32, 239, {560912u, 163259u}, "The lord of the ferry"},   // 1 Lesser Umi-bozu, 1 Shunobon: + Yasha, Red Kappa
    // Suruga, the river of the oni
    {32, 242, {482715u, 340807u}, "Too big for the tunnel"},   // 5 Shunobon, 2 Dweller: + One-eyed Oni, Shunobon
    // Suruga, the great battlefield
    {32, 243, {536709u, 536709u, 663148u}, "Faces in the smoke"},   // 4 Shunobon: + Kyokotsu, Kyokotsu, Flying Bolt
    // Suruga, the river of the oni
    {32, 247, {188177u, 970802u, 478292u}, "The seal and the great sword"},   // 8 Outlaw: + Onmyo Mage, Takeda Soldier, Rogue
    {32, 249, {560912u, 163259u}, "Held for the warlord"},   // 2 Thorned Gaki: + Yasha, Red Kappa
    // Suruga, the hills of the hungry
    {32, 254, {697167u}, "The hag of the wind"},   // 3 Skeleton Warrior: + Sunakake-baba
    // Suruga, the great battlefield
    {32, 255, {163259u, 163259u}, "The bath house"},   // 3 Shunobon, 3 Thorned Gaki: + Red Kappa, Red Kappa
    // Suruga, the river of the oni
    {32, 1279, {460253u, 143228u}, "The road is not safe"},   // 1 Crucible Wasp, 1 Yamainu: + Wheelmonk, Oni-bi
    // Suruga, the rat valley
    {32, 1281, {84246u, 89951u}, "Long sweep, two points"},   // 1 Thorned Gaki, 1 Outlaw: + Takeda Soldier, Outlaw
    // Suruga, the river of the oni
    {32, 1285, {115893u}, "It comes from below"},   // 1 Crucible Wasp, 1 Kappa: + Waira
    {32, 1291, {84246u}, "Wait for his swing"},   // 1 Outlaw: + Takeda Soldier
    // Suruga, the great battlefield
    {32, 1298, {84246u, 854502u}, "The general and his seer"},   // 1 Outlaw: + Takeda Soldier, Onmyo Mage
    // Suruga, the burnt villages
    {32, 1301, {445093u, 875240u}, "The captain of the wreck"},   // 1 Lesser Umi-bozu, 1 Skeleton Warrior: + Magatsu Warrior, Nure-onna
    // Suruga, the great battlefield
    {32, 1307, {439646u}, "A tongue out of nowhere"},   // 2 Thorned Gaki: + Karakasa Umbrella
    // Suruga, the wet woods
    {32, 1316, {970966u, 163259u}, "A shadow over all of them"},   // 1 Skeleton Warrior: + Karasu Tengu, Red Kappa
    {32, 1320, {109203u, 912932u}, "Stones across the stream"},   // 1 Kappa: + Enki, Yamabiko
    // Suruga, the hills of the hungry
    {32, 1323, {528612u, 597530u}, "In the web when they come"},   // 1 Thorned Gaki: + Spider, Ninja Yoki
    // Side mission: the thunder graves
    {33, 1122, {697167u}, "Sand in your eyes"},   // 2 Skeleton Warrior: + Sunakake-baba
    // Kurama, the mountain of the tengu
    {34, 73, {970966u, 875240u, 875240u}, "Two ways to stop you"},   // 2 Red Kappa: + Karasu Tengu, Nure-onna, Nure-onna
    {34, 85, {443136u, 383854u}, "Follow the lights"},   // 1 Gaki, 1 Oni-bi: + Koroka, Ninja Yoki
    {34, 99, {697167u}, "The hag of the wind"},   // 3 Mikoshi Nyudo, 1 Dweller: + Sunakake-baba
    {34, 101, {443136u, 443136u, 26204u}, "Toys and lamps"},   // 1 Karakasa Umbrella, 1 Red Kappa: + Koroka, Koroka, Karakasa Umbrella
    // Side mission: the robbers' tomb
    {36, 24, {970802u, 478292u, 306199u, 47997u}, "Slow blade, fast blades"},   // 4 Skeleton Warrior, 13 Rogue: + Takeda Soldier, Rogue, Rogue, Rogue
    {36, 26, {663148u, 621270u}, "Drum and lightning"},   // 1 Yagyo Soldier: + Flying Bolt, Shunobon
    {36, 27, {84246u}, "Wait for his swing"},   // 4 Skeleton Warrior, 9 Rogue: + Takeda Soldier
    {36, 29, {84246u}, "The great sword"},   // 3 Skeleton Warrior, 7 Rogue: + Takeda Soldier
    // Kyoto east, the river Kamo
    {38, 125, {128461u, 271157u, 193768u}, "The officer behind his spears"},   // 1 Kappa, 1 Shogunate Soldier: + Shinsengumi Member, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the spider quarter
    {38, 159, {742079u, 271157u, 193768u}, "The seal master"},   // 1 Mikoshi Nyudo, 1 Shunobon, 2 Shogunate Soldier: + Onmyo Mage, Shogunate Soldier, Shogunate Soldier
    // Kyoto east, the river Kamo
    {38, 274, {875240u, 875240u, 536709u}, "She sings, they swim"},   // 1 Kappa, 1 Konaki-Jiji, 1 Kyokotsu: + Nure-onna, Nure-onna, Kyokotsu
    // Kyoto, the spider quarter
    {38, 351, {429222u, 383854u, 530144u, 528612u}, "She calls, you cannot run"},   // 21 Spider: + Ubume, Ninja Yoki, Ninja Yoki, Spider
    // Kyoto east, the river Kamo
    {38, 358, {128461u, 12014u, 226987u}, "The duel is a trap"},   // 1 Shogunate Soldier: + Shinsengumi Member, Ninja, Ninja
    {38, 363, {416882u, 912389u, 505853u}, "The ritual and its axe"},   // 1 Yagyo Soldier, 3 Shogunate Soldier, 2 Ninja: + Onmyo Mage, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the spider quarter
    {38, 370, {742079u, 931704u, 646459u}, "He sits behind them"},   // 2 Shogunate Soldier: + Onmyo Mage, Ninja, Ninja
    {38, 371, {536709u, 697167u}, "One more in the ground"},   // 1 Spider: + Kyokotsu, Sunakake-baba
    // Kyoto east, the river Kamo
    {38, 381, {429222u, 429222u, 530144u}, "Her scream, their teeth"},   // 1 Ninja Yoki, 1 Thorned Gaki, 1 Ninja: + Ubume, Ubume, Ninja Yoki
    {38, 386, {560912u}, "The warlord himself"},   // 1 Ninja Yoki: + Yasha
    // Kyoto, the spider quarter
    {38, 457, {128461u, 271157u, 193768u}, "The officer behind his spears"},   // 1 Shogunate Soldier: + Shinsengumi Member, Shogunate Soldier, Shogunate Soldier
    {38, 568, {188177u}, "The seal master"},   // 1 One-eyed Imp, 1 Shunobon, 5 Shogunate Soldier: + Onmyo Mage
    {38, 572, {128461u, 226987u, 952527u}, "The duel is a trap"},   // 1 Shunobon, 1 Yagyo Soldier, 3 Shogunate Soldier: + Shinsengumi Member, Ninja, Ninja
    {38, 657, {854502u}, "He sits behind them"},   // 2 Shogunate Soldier: + Onmyo Mage
    {38, 662, {536709u, 536709u, 697167u}, "Smoke in the nest"},   // 10 Spider: + Kyokotsu, Kyokotsu, Sunakake-baba
    {38, 663, {386349u, 536709u}, "The boatman's bones"},   // 2 Kyokotsu, 1 Lesser Umi-bozu, 1 Thorned Gaki: + Shunobon, Kyokotsu
    // Kyoto east, the river Kamo
    {38, 687, {416882u, 160943u, 79485u}, "He sits behind them"},   // 1 Yagyo Soldier, 4 Shogunate Soldier, 3 Shinsengumi Member: + Onmyo Mage, Shinsengumi Member, Shinsengumi Member
    {38, 689, {188177u}, "The seal master"},   // 6 Shogunate Soldier, 4 Ninja: + Onmyo Mage
    {38, 698, {163259u, 429222u}, "The drowned mother"},   // 1 Lesser Umi-bozu: + Red Kappa, Ubume
    {38, 1024, {188177u}, "He sits behind them"},   // 3 Shinsengumi Member: + Onmyo Mage
    {38, 1032, {854502u, 271157u, 193768u}, "The seal master"},   // 2 Shogunate Soldier: + Onmyo Mage, Shogunate Soldier, Shogunate Soldier
    {38, 1212, {429222u, 877853u}, "She sees you first"},   // 1 Yasha: + Ubume, Oni-bi
    {38, 1221, {999088u, 163259u}, "Lights that burn, hands that numb"},   // 2 Oni-bi: + Yoki, Red Kappa
    // Kyoto, the watch
    {38, 1224, {188177u, 128461u}, "The seal master"},   // 1 Ninja: + Onmyo Mage, Shinsengumi Member
    // Kyoto east, the river Kamo
    {38, 1227, {663148u}, "The storm sits here"},   // 1 Kappa: + Flying Bolt
    // Mibudera
    {39, 22, {188177u, 646459u, 931704u, 993311u}, "He sits behind them"},   // 8 Shinsengumi Member: + Onmyo Mage, Ninja, Ninja, Shinsengumi Member
    {39, 24, {663148u, 578081u}, "The storm sits here"},   // 1 Yagyo Soldier: + Flying Bolt, Oni-bi
    {39, 27, {742079u, 128461u}, "The seal master"},   // 1 Yagyo Soldier, 1 Ninja: + Onmyo Mage, Shinsengumi Member
    {39, 559, {854502u, 160943u, 79485u, 993311u}, "He sits behind them"},   // 1 Wild Dog, 7 Shinsengumi Member: + Onmyo Mage, Shinsengumi Member, Shinsengumi Member, Shinsengumi Member
    {39, 560, {128461u, 268122u, 226987u}, "The duel is a trap"},   // 1 Yagyo Soldier, 3 Shinsengumi Member: + Shinsengumi Member, Ninja, Ninja
    // Battle scroll G, the canal
    {40, 21, {128461u, 160943u, 79485u}, "He waits for your mistake"},   // 1 Shinsengumi Member: + Shinsengumi Member, Shinsengumi Member, Shinsengumi Member
    {40, 25, {192469u, 128461u, 79485u}, "He sits behind them"},   // 2 Shinsengumi Member: + Onmyo Mage, Shinsengumi Member, Shinsengumi Member
    {40, 29, {128461u}, "One good swordsman"},   // 1 Shinsengumi Member: + Shinsengumi Member
    {40, 727, {128461u, 12014u, 646459u}, "The duel is a trap"},   // 1 Shinsengumi Member: + Shinsengumi Member, Ninja, Ninja
    {40, 729, {188177u, 160943u, 79485u}, "The seal master"},   // 2 Shinsengumi Member: + Onmyo Mage, Shinsengumi Member, Shinsengumi Member
    {40, 735, {188177u, 268122u, 226987u}, "He sits behind them"},   // 2 Shinsengumi Member: + Onmyo Mage, Ninja, Ninja
    // Edo, the ronin uprising
    {44, 16, {742079u, 562295u}, "The ritual and its axe"},   // 1 Rebel Ronin: + Onmyo Mage, Rebel Ronin
    {44, 149, {562295u, 952527u, 268122u, 353008u, 315104u, 389942u}, "A door breaker and two thieves"},   // 1 Wild Dog, 17 Rebel Ronin: + Rebel Ronin, Ninja, Ninja, Rebel Ronin, Rebel Ronin, Rebel Ronin
    {44, 6, {562295u, 705732u, 389942u}, "Two axes, no guard holds"},   // 1 Rebel Ronin: + Rebel Ronin, Rebel Ronin, Rebel Ronin
    {44, 8, {562295u, 955921u, 664083u}, "Two axes, no guard holds"},   // 4 Rebel Ronin: + Rebel Ronin, Alchemist, Rebel Ronin
    {44, 152, {188177u, 97344u, 353008u}, "The seal master"},   // 1 Wild Dog, 5 Rebel Ronin: + Onmyo Mage, Rebel Ronin, Rebel Ronin
    // A place for tests
    {45, 389, {460253u, 578081u, 877853u}, "The gate of hell"},   // 4 Jailer Oni: + Wheelmonk, Oni-bi, Oni-bi
    // Battle scroll H, the bath houses
    {48, 346, {742079u, 912389u, 505853u}, "The ritual and its axe"},   // 2 Shogunate Soldier: + Onmyo Mage, Shogunate Soldier, Shogunate Soldier
    {48, 692, {192469u, 952527u, 646459u}, "He sits behind them"},   // 2 Shogunate Soldier: + Onmyo Mage, Ninja, Ninja
    // Battle scroll C, the smugglers' coast
    {49, 184, {999088u, 163259u}, "Slow fists, numb legs, burning air"},   // nobody the tables know: + Yoki, Red Kappa
    {49, 186, {84246u, 268122u, 952527u}, "Look at the odachi, die by the knives"},   // 2 Outlaw: + Takeda Soldier, Ninja, Ninja
    {49, 1277, {84246u, 89951u}, "Long sweep, two points"},   // 1 Outlaw: + Takeda Soldier, Outlaw
    // Battle scroll I, the poisoned well
    {50, 358, {344876u, 353008u}, "The line and its sergeant"},   // 2 Rebel Ronin: + Rogue, Rebel Ronin
    {50, 659, {65438u, 47997u}, "Steel twice"},   // 1 Fuku Kappa, 1 Rebel Ronin: + Black Knight, Rogue
    {50, 669, {479718u, 47997u}, "Fast hands, heavy hands"},   // 1 Alchemist, 1 Rebel Ronin: + Rogue, Rogue
    {50, 274, {562295u, 931704u, 268122u}, "A door breaker and two thieves"},   // 1 Rebel Ronin: + Rebel Ronin, Ninja, Ninja
    {50, 280, {479718u, 56972u, 353008u}, "Pressed from the front, stabbed from the side"},   // 1 Rebel Ronin: + Rogue, Rogue, Rebel Ronin
    {50, 348, {479718u, 389942u, 505853u}, "The school of two swords"},   // 3 Rebel Ronin, 1 Alchemist: + Rogue, Rebel Ronin, Shogunate Soldier
    {50, 355, {268425u, 306199u}, "The officer behind his spears"},   // 1 Alchemist: + Rogue, Rogue
    {50, 359, {345505u, 478292u, 353008u}, "The swordmaster teaches"},   // 1 Alchemist Soldier, 1 Rebel Ronin: + Yagyo Soldier, Rogue, Rebel Ronin
    {50, 360, {562295u, 955921u, 664083u}, "Two axes, no guard holds"},   // 1 Rebel Ronin: + Rebel Ronin, Alchemist, Rebel Ronin
    {50, 363, {955921u, 268425u, 353008u}, "He pays them"},   // 2 Rebel Ronin: + Alchemist, Rogue, Rebel Ronin
    {50, 374, {345505u, 306199u, 56972u}, "The Yagyu school"},   // 2 Rebel Ronin: + Yagyo Soldier, Rogue, Rogue
    {50, 378, {344876u, 478292u}, "One long, two short"},   // 1 Rebel Ronin: + Rogue, Rogue
    {50, 507, {354265u, 315104u}, "Long sweep, two points"},   // 1 Alchemist, 1 Rebel Ronin: + Shogunate Soldier, Rebel Ronin
    {50, 662, {279619u, 881539u}, "A clean cut"},   // 1 Rebel Ronin: + Rogue, Rogue
    {50, 668, {955921u, 306199u, 56972u}, "Powder behind the spears"},   // 1 Rebel Ronin: + Alchemist, Rogue, Rogue
    {50, 742, {65438u, 56972u, 315104u}, "The knight and his squires"},   // 1 Fuku Kappa, 1 Rebel Ronin: + Black Knight, Rogue, Rebel Ronin
    // The shrine of the frozen seals
    {53, 484, {663148u, 536709u}, "The storm caller"},   // 1 Enki, 1 Koroka, 1 Onmyo Mage: + Flying Bolt, Kyokotsu
    {53, 487, {528612u, 443136u}, "The nest above"},   // 1 Kappa, 1 Koroka, 1 Snowclops: + Spider, Koroka
    // Side mission: the tide caves
    {54, 468, {163259u, 163259u, 831642u}, "The flooded shaft"},   // 2 Dweller, 2 Skeleton Warrior: + Red Kappa, Red Kappa, Skeleton Warrior
    {54, 469, {445093u, 52104u, 875240u}, "Shells at the waterline"},   // 2 Lesser Umi-bozu, 1 Bakegani, 1 Nure-onna: + Magatsu Warrior, Bakegani, Nure-onna
    {54, 472, {875240u, 163259u}, "She shoots over the shell"},   // 2 Bakegani: + Nure-onna, Red Kappa
    {54, 474, {27859u}, "The forge below"},   // 2 Oni-bi, 1 Bakegani, 1 Dweller: + Ippon-Datara
    // Battle scroll B, the hunters' river
    {55, 289, {999088u, 163259u}, "Slow fists, numb legs, burning air"},   // nobody the tables know: + Yoki, Red Kappa
    {55, 318, {115893u, 875240u}, "The ground opens"},   // nobody the tables know: + Waira, Nure-onna
    // Kyoto, the old town at war
    {56, 4, {443136u, 257993u, 578081u}, "A lamp nobody lit"},   // 3 Yagyo Soldier, 2 Shogunate Soldier: + Koroka, Yagyo Soldier, Oni-bi
    // Kyoto, the ruins
    {56, 6, {560912u, 875240u}, "The warlord himself"},   // 1 Gaki, 1 Kappa: + Yasha, Nure-onna
    // Kyoto, the old town at war
    {56, 18, {163259u, 163259u}, "Numbing water"},   // 1 Gaki, 1 Kappa, 1 Magatsu Warrior: + Red Kappa, Red Kappa
    // Kyoto, the ruins
    {56, 146, {663148u, 536709u}, "The seance"},   // 1 Grudge Spirit: + Flying Bolt, Kyokotsu
    // Kyoto, the old town at war
    {56, 346, {939474u, 143228u, 242572u, 663148u}, "It burns to touch"},   // 10 Skeleton Warrior: + Oni-bi, Oni-bi, Skeleton Warrior, Flying Bolt
    // Kyoto, the ruins
    {56, 401, {188177u, 478292u, 619563u}, "He sits behind them"},   // 1 Grudge Spirit, 1 Rogue: + Onmyo Mage, Rogue, Rogue
    {56, 407, {380413u, 478292u, 306199u}, "Slow blade, fast blades"},   // 1 Rogue: + Shogunate Soldier, Rogue, Rogue
    {56, 414, {854502u, 56972u, 306199u}, "He sits behind them"},   // 1 Lesser Umi-bozu, 3 Outlaw, 2 Rogue: + Onmyo Mage, Rogue, Rogue
    // Kyoto, the old town at war
    {56, 457, {663148u, 939474u}, "One flash, one fist"},   // 1 One-eyed Oni: + Flying Bolt, Oni-bi
    {56, 506, {697167u, 621270u}, "The hag of the wind"},   // 1 One-eyed Oni: + Sunakake-baba, Shunobon
    {56, 576, {445093u, 429222u}, "He gives the orders"},   // 1 Kappa: + Magatsu Warrior, Ubume
    {56, 603, {528612u, 528612u, 163259u}, "The threads of the rite"},   // 1 One-eyed Oni, 4 Onmyo Mage: + Spider, Spider, Red Kappa
    // Kyoto, the ruins
    {56, 604, {416882u}, "He sits behind them"},   // 3 Rogue: + Onmyo Mage
    // Kyoto, the old town at war
    {56, 605, {536709u, 536709u, 429222u}, "The mourners"},   // 3 Grudge Spirit: + Kyokotsu, Kyokotsu, Ubume
    {56, 607, {439646u}, "The odd one"},   // 1 Magatsu Warrior, 1 Shunobon, 1 Ubume: + Karakasa Umbrella
    // Kyoto, the ruins
    {56, 1058, {663148u, 434889u}, "Lightning over the last stand"},   // 1 Magatsu Warrior: + Flying Bolt, Skeleton Warrior
    // Side mission: the wailing woods
    {57, 503, {257162u, 621270u}, "The laughing monk"},   // 10 Grudge Spirit: + Mikoshi Nyudo, Shunobon
    {57, 506, {999088u, 163259u}, "The oni at the back"},   // 3 Grudge Spirit: + Yoki, Red Kappa
    {57, 291, {445093u, 163259u, 163259u}, "The sunken captain"},   // 1 Red Kappa, 1 Shunobon, 1 Skeleton Warrior: + Magatsu Warrior, Red Kappa, Red Kappa
    {57, 294, {163259u, 163259u, 429222u}, "Numb hands from the mud"},   // 1 Red Kappa, 1 Shunobon, 1 Skeleton Warrior: + Red Kappa, Red Kappa, Ubume
    {57, 403, {560912u, 163259u}, "She sings for the warlord"},   // 2 Nure-onna: + Yasha, Red Kappa
    {57, 405, {443136u, 536709u}, "Light behind them"},   // 2 Grudge Spirit: + Koroka, Kyokotsu
    {57, 497, {572983u}, "The hollow log"},   // 5 Grudge Spirit, 3 Oni-bi: + Nozuchi
    {57, 509, {875240u, 163259u}, "Lost at sea"},   // 1 Grudge Spirit: + Nure-onna, Red Kappa
    {57, 513, {163259u, 163259u}, "The wet hollow"},   // 2 Nozuchi: + Red Kappa, Red Kappa
    // The first kingdom
    {59, 490, {742079u, 970802u, 478292u}, "The seal and the great sword"},   // 2 Sentry, 1 Waira, 5 Yamatai Soldier: + Onmyo Mage, Takeda Soldier, Rogue
    {59, 494, {646459u, 12014u, 478292u}, "Three quick ones"},   // 2 Wild Dog, 2 Yamatai Soldier: + Ninja, Ninja, Rogue
    {59, 1327, {970802u}, "He clears the road"},   // 3 Yamatai Soldier: + Takeda Soldier
    {59, 1328, {912932u, 863061u}, "The echo hunt"},   // 1 Nozuchi, 1 Yamabiko: + Yamabiko, Yamanba
    {59, 1329, {163259u}, "Watch the numb hands"},   // 1 Crucible Wasp, 1 Waira: + Red Kappa
    // Edo, the thousand toads
    {61, 291, {562295u, 168877u, 268122u}, "A door breaker and two thieves"},   // 5 Rebel Ronin: + Rebel Ronin, Ninja, Ninja
    {61, 294, {416882u, 562295u, 412903u}, "The ritual and its axe"},   // 5 Rebel Ronin: + Onmyo Mage, Rebel Ronin, Rebel Ronin
    // Edo, the fields of the crow
    {61, 355, {562295u, 705732u, 389942u}, "Two axes, no guard holds"},   // 3 Rebel Ronin: + Rebel Ronin, Rebel Ronin, Rebel Ronin
    // Edo, the thousand toads
    {61, 395, {875240u, 553568u}, "The evening concert"},   // 1 Gamatsuki: + Nure-onna, Kappa
    {61, 497, {999088u}, "Something heavy comes"},   // 5 Gamatsuki, 3 Lesser Umi-bozu: + Yoki
    {61, 504, {115893u}, "The ground opens"},   // 1 Gamatsuki: + Waira
    // Edo, the fields of the crow
    {61, 505, {697167u, 250251u}, "Sand in your eyes"},   // 3 Oni-bi, 1 Karasu Tengu: + Sunakake-baba, Karasu Tengu
    {61, 507, {562295u, 955921u, 315104u}, "The butcher and his boys"},   // 1 Rebel Ronin: + Rebel Ronin, Alchemist, Rebel Ronin
    // Edo, the thousand toads
    {61, 1240, {562295u, 412903u}, "The butcher and his boys"},   // 1 Rebel Ronin: + Rebel Ronin, Rebel Ronin
    // Kyoto, the river gate
    {63, 724, {416882u, 168877u, 646459u, 97634u, 993311u}, "The seal master"},   // 2 Karasu Tengu, 12 Shinsengumi Member: + Onmyo Mage, Ninja, Ninja, Shinsengumi Member, Shinsengumi Member
    {63, 21, {663148u, 383854u}, "A clear sky, then not"},   // 1 Karasu Tengu, 1 Oni-bi: + Flying Bolt, Ninja Yoki
    {63, 23, {875240u, 875240u, 163259u}, "A song from the shore"},   // 4 Gaki: + Nure-onna, Nure-onna, Red Kappa
    {63, 24, {443136u, 578081u, 553568u}, "Light behind them"},   // 2 Oni-bi, 1 Kappa: + Koroka, Oni-bi, Kappa
    {63, 28, {697167u}, "The hag of the wind"},   // 2 Skeleton Warrior: + Sunakake-baba
    {63, 29, {970966u}, "Look up"},   // 1 Crucible Wasp, 1 Gaki, 1 Kappa: + Karasu Tengu
    {63, 717, {188177u, 128461u}, "The seal master"},   // 1 Mikoshi Nyudo, 3 Ninja: + Onmyo Mage, Shinsengumi Member
    {63, 718, {115893u, 553568u, 757531u}, "It comes from below"},   // 4 Bakegani: + Waira, Kappa, Kappa
    // Kyoto, the smiths' hill
    {63, 720, {742079u, 271157u, 193768u}, "He sits behind them"},   // 5 Shogunate Soldier: + Onmyo Mage, Shogunate Soldier, Shogunate Soldier
    {63, 722, {128461u, 160943u, 79485u, 375229u}, "The officer behind his spears"},   // 2 Yamabiko, 1 Dweller, 1 Enki, 5 Ninja: + Shinsengumi Member, Shinsengumi Member, Shinsengumi Member, Shinsengumi Member
    // Kyoto, the river gate
    {63, 727, {416882u, 160943u, 79485u}, "He sits behind them"},   // 2 Crucible Wasp, 5 Shinsengumi Member: + Onmyo Mage, Shinsengumi Member, Shinsengumi Member
    // Kyoto, the smiths' hill
    {63, 728, {742079u, 912389u, 505853u}, "The ritual and its axe"},   // 1 Kappa, 1 Mikoshi Nyudo, 2 Shogunate Soldier: + Onmyo Mage, Shogunate Soldier, Shogunate Soldier
    // Kyoto, the river gate
    {63, 730, {163259u, 163259u, 553568u}, "Soft ground"},   // 1 Itsumade, 1 Kappa, 1 Waira: + Red Kappa, Red Kappa, Kappa
    // Kyoto, the smiths' hill
    {63, 738, {128461u, 271157u}, "The officer behind his spears"},   // 3 Shogunate Soldier: + Shinsengumi Member, Shogunate Soldier
    // Kyoto, the river gate
    {63, 1043, {999088u, 875240u}, "Somebody bigger drinks here"},   // 1 Kappa, 1 Ninja Yoki: + Yoki, Nure-onna
    // Kyoto, the smiths' hill
    {63, 1110, {128461u}, "A clean cut"},   // 3 Shogunate Soldier: + Shinsengumi Member
    // Shimabara, the pleasure quarter
    {64, 550, {128461u, 168877u, 931704u, 993311u}, "The officer and his axe"},   // 5 Gaki, 5 Shunobon, 4 Skeleton Warrior, 15 Shinsengumi Member: + Shinsengumi Member, Ninja, Ninja, Shinsengumi Member
    // Heian north, the quarter of the mages
    {65, 350, {560912u, 163259u, 163259u}, "The lord of the ferry"},   // 1 Lesser Umi-bozu, 5 Onmyo Mage: + Yasha, Red Kappa, Red Kappa
    {65, 353, {429222u, 536709u, 536709u}, "A voice in the mine"},   // 1 Dweller, 3 Onmyo Mage: + Ubume, Kyokotsu, Kyokotsu
    // Heian north, the snow
    {65, 361, {340807u, 386349u}, "The mountain king"},   // 1 Enki, 1 Kappa: + Shunobon, Shunobon
    {65, 374, {27859u, 528612u}, "The forge below"},   // 1 Dweller, 1 Oni-bi: + Ippon-Datara, Spider
    // Heian north, the quarter of the mages
    {65, 377, {443136u}, "A lamp nobody lit"},   // 1 Enki, 1 Thorned Gaki, 1 Onmyo Mage: + Koroka
    {65, 378, {528612u, 143228u}, "Mind the threads"},   // 1 Enki: + Spider, Oni-bi
    // Edo, the houses of the rats
    {66, 358, {416882u, 562295u, 389942u, 412903u, 664083u, 863964u}, "The ritual and its axe"},   // 4 Karasu Tengu, 15 Rebel Ronin: + Onmyo Mage, Rebel Ronin, Rebel Ronin, Rebel Ronin, Rebel Ronin, Rebel Ronin
    // Edo, the rich quarter
    {66, 81, {999088u, 163259u}, "The oni at the back"},   // 3 Nure-onna: + Yoki, Red Kappa
    // Edo, the houses of the rats
    {66, 272, {562295u, 587292u}, "Two axes, no guard holds"},   // 1 Ninja: + Rebel Ronin, Rebel Ronin
    {66, 347, {109203u, 757531u, 553568u}, "He jumps in from the side"},   // 7 Bakegani: + Enki, Kappa, Kappa
    // Edo, the rich quarter
    {66, 353, {562295u, 646459u, 952527u}, "A door breaker and two thieves"},   // 5 Rebel Ronin: + Rebel Ronin, Ninja, Ninja
    // Edo, the houses of the rats
    {66, 357, {663148u}, "You look up, he is behind you"},   // 1 Kyokotsu, 1 Oni-bi: + Flying Bolt
    // Edo, the rich quarter
    {66, 362, {26204u, 439646u, 27859u}, "The snare"},   // 1 Ippon-Datara, 1 Mikoshi Nyudo, 1 Alchemist: + Karakasa Umbrella, Karakasa Umbrella, Ippon-Datara
    // Edo, the houses of the rats
    {66, 363, {443136u, 939474u}, "Follow the lights"},   // 2 Thorned Gaki: + Koroka, Oni-bi
    // Edo, the rich quarter
    {66, 364, {562295u}, "The axe"},   // 2 Wheelmonk, 1 Ippon-Datara, 4 Rebel Ronin: + Rebel Ronin
    // Edo, the houses of the rats
    {66, 516, {250251u}, "A shadow over all of them"},   // 5 Akaname, 3 Oni-bi: + Karasu Tengu
    {66, 587, {562295u, 412903u, 315104u}, "The butcher and his boys"},   // 1 Ninja Yoki, 6 Ninja: + Rebel Ronin, Rebel Ronin, Rebel Ronin
    {66, 589, {429222u, 528612u, 530144u}, "She calls, you cannot run"},   // 4 Spider: + Ubume, Spider, Ninja Yoki
    // Edo, the rich quarter
    {66, 662, {192469u}, "The seal master"},   // 6 Rebel Ronin: + Onmyo Mage
    // Edo, the houses of the rats
    {66, 663, {115893u}, "It comes from below"},   // 1 Kappa, 1 Karakasa Umbrella: + Waira
    // Edo, the rich quarter
    {66, 666, {192469u}, "The seal master"},   // 2 Sunakake-baba, 1 Biwa Boku-boku, 1 Mikoshi Nyudo, 4 Rebel Ronin: + Onmyo Mage
    // Totomi, the south coast
    {68, 302, {742079u, 970802u, 352443u}, "The seal and the great sword"},   // 1 Skeleton Warrior, 4 Outlaw, 4 Rogue: + Onmyo Mage, Takeda Soldier, Outlaw
    // Totomi, the crab beach
    {68, 285, {528612u, 597530u}, "Dark tunnel, quick blade"},   // 4 Dweller: + Spider, Ninja Yoki
    // Totomi, the south coast
    {68, 289, {163259u, 163259u, 629808u}, "Numb, then eaten"},   // 2 Crucible Wasp, 2 Thorned Gaki: + Red Kappa, Red Kappa, Thorned Gaki
    // Totomi, the crab beach
    {68, 290, {163259u, 163259u, 340807u}, "The flooded shaft"},   // 2 Shunobon, 1 Dweller: + Red Kappa, Red Kappa, Shunobon
    {68, 296, {84246u, 168877u, 268122u}, "Look at the odachi, die by the knives"},   // 2 Wild Dog, 6 Outlaw: + Takeda Soldier, Ninja, Ninja
    // Totomi, the south coast
    {68, 300, {999088u, 875240u}, "The oni at the back"},   // 1 Kappa: + Yoki, Nure-onna
    // Totomi, the crab beach
    {68, 307, {460253u, 939474u}, "The road is not safe"},   // 1 Crucible Wasp, 1 Nozuchi: + Wheelmonk, Oni-bi
    // Totomi, the south coast
    {68, 308, {572983u, 697167u, 697167u}, "He rolls through all of you"},   // 6 Grudge Spirit: + Nozuchi, Sunakake-baba, Sunakake-baba
    // Totomi, the outlaws' woods
    {68, 312, {697167u, 460253u, 460253u}, "Sand in your eyes"},   // 5 Bakegani: + Sunakake-baba, Wheelmonk, Wheelmonk
    // Totomi, the south coast
    {68, 313, {443136u, 443136u}, "Toys and lamps"},   // 2 Karakasa Umbrella, 2 Thorned Gaki: + Koroka, Koroka
    // Totomi, the outlaws' woods
    {68, 315, {109203u, 528612u}, "The ape watches"},   // 4 Bakegani: + Enki, Spider
    // Totomi, the south coast
    {68, 316, {109203u, 757531u}, "He jumps in from the side"},   // 2 Crucible Wasp: + Enki, Kappa
    // Totomi, the outlaws' woods
    {68, 322, {970802u, 478292u, 279619u}, "Slow blade, fast blades"},   // 3 Outlaw, 3 Rogue: + Takeda Soldier, Rogue, Rogue
    // Totomi, the south coast
    {68, 326, {84246u, 89951u, 89951u}, "Long sweep, two points"},   // 1 Wild Dog, 2 Outlaw: + Takeda Soldier, Outlaw, Outlaw
    // Totomi, the crab beach
    {68, 329, {560912u, 163259u}, "Held for the warlord"},   // 2 Thorned Gaki: + Yasha, Red Kappa
    // Totomi, the south coast
    {68, 1211, {560912u, 163259u}, "The river has a new lord"},   // 1 Kappa: + Yasha, Red Kappa
    {68, 1220, {315139u, 757531u}, "The tide wall"},   // 1 Nure-onna, 1 Shunobon: + Bakegani, Kappa
    // Totomi, the crab beach
    {68, 1232, {274818u, 553568u}, "The stone guard"},   // 2 Bakegani: + Sentry, Kappa
    {68, 1235, {970966u, 912932u}, "The sky and the wall"},   // 1 Bakegani, 1 Dweller: + Karasu Tengu, Yamabiko
    // Shimabara, the empty villages
    {69, 780, {766841u, 955921u, 279619u}, "The foreign friends"},   // 1 Koroka, 1 Magatsu Warrior, 2 Rebel Ronin: + Black Knight, Alchemist, Rogue
    {69, 815, {65438u, 47997u, 279619u}, "Steel twice"},   // 1 Rebel Ronin: + Black Knight, Rogue, Rogue
    {69, 816, {240622u, 743166u, 478292u}, "Gun and shield"},   // 2 Rebel Ronin: + Alchemist Soldier, Black Knight, Rogue
    {69, 817, {345505u, 306199u}, "The Yagyu school"},   // 1 Rebel Ronin: + Yagyo Soldier, Rogue
    {69, 818, {344876u, 478292u}, "One long, two short"},   // 2 Rebel Ronin: + Rogue, Rogue
    {69, 820, {479718u, 47997u}, "Fast hands, heavy hands"},   // 2 Rebel Ronin: + Rogue, Rogue
    {69, 853, {743166u, 306199u, 315104u}, "The knight and his squires"},   // 1 Rebel Ronin: + Black Knight, Rogue, Rebel Ronin
    {69, 869, {345505u, 478292u, 353008u}, "The swordmaster teaches"},   // 1 Rebel Ronin: + Yagyo Soldier, Rogue, Rebel Ronin
    // Heian, the spiders' forest
    {70, 45, {429222u, 383854u}, "She calls, you cannot run"},   // 2 Spider: + Ubume, Ninja Yoki
    {70, 1265, {445093u}, "The sunken patrol"},   // 1 Kappa, 1 Skeleton Warrior: + Magatsu Warrior
    // Battle scroll A, the bandits' ferry
    {71, 176, {970802u, 380413u, 279619u}, "Two great swords, one narrow road"},   // 2 Rogue: + Takeda Soldier, Shogunate Soldier, Rogue
    {71, 257, {999088u, 163259u}, "Slow fists, numb legs, burning air"},   // nobody the tables know: + Yoki, Red Kappa
    {71, 613, {970802u, 478292u}, "Slow blade, fast blades"},   // 2 Rogue: + Takeda Soldier, Rogue
    {71, 1283, {84246u, 188177u}, "The general and his seer"},   // 1 Outlaw, 1 Rogue: + Takeda Soldier, Onmyo Mage
    // Kai, the hills of the oni
    {72, 74, {854502u, 970802u, 306199u, 478292u, 279619u, 47997u}, "The seal and the great sword"},   // 7 Wild Dog, 12 Rogue: + Onmyo Mage, Takeda Soldier, Rogue, Rogue, Rogue, Rogue
    {72, 77, {663148u, 578081u}, "Stand still for him"},   // 1 Ninja Yoki, 1 Yoki, 1 Outlaw: + Flying Bolt, Oni-bi
    // Kai, the graves of the pass
    {72, 78, {445093u, 939474u, 773211u}, "Funeral lights"},   // 4 Oni-bi, 2 Skeleton Warrior: + Magatsu Warrior, Oni-bi, Skeleton Warrior
    // Kai, the hills of the oni
    {72, 80, {84246u, 168877u, 952527u, 89951u}, "Look at the odachi, die by the knives"},   // 3 Skeleton Warrior, 1 Kyokotsu, 7 Outlaw: + Takeda Soldier, Ninja, Ninja, Outlaw
    // Kai, the graves of the pass
    {72, 83, {663148u, 460253u, 460253u}, "Startled in the wheel track"},   // 4 Shunobon: + Flying Bolt, Wheelmonk, Wheelmonk
    {72, 100, {482715u, 939474u}, "Watch the lights, not the bones"},   // 4 Oni-bi, 1 Kyokotsu: + One-eyed Oni, Oni-bi
    // Kai, the hills of the oni
    {72, 102, {460253u, 143228u}, "You hear the wheel first"},   // 1 Lesser Umi-bozu, 1 Yoki: + Wheelmonk, Oni-bi
    {72, 528, {340807u, 597530u}, "A face at the wrong moment"},   // 1 Skeleton Warrior, 1 Yoki: + Shunobon, Ninja Yoki
    {72, 671, {84246u}, "He clears the road"},   // 3 Skeleton Warrior, 5 Outlaw: + Takeda Soldier
    // Kai, the graves of the pass
    {72, 1161, {663148u, 460253u}, "The storm sits here"},   // nobody the tables know: + Flying Bolt, Wheelmonk
    // Yasaka, the shrine of the ape
    {73, 1006, {482715u, 340807u}, "The giant's leftovers"},   // 1 Kyokotsu: + One-eyed Oni, Shunobon
    // Chokodo, the pharmacy
    {74, 126, {188177u, 562295u, 353008u, 389942u}, "The ritual and its axe"},   // 12 Rebel Ronin: + Onmyo Mage, Rebel Ronin, Rebel Ronin, Rebel Ronin
    {74, 384, {562295u}, "The axe"},   // 1 Grudge Spirit, 1 Magatsu Warrior, 1 Skeleton Warrior, 6 Rebel Ronin: + Rebel Ronin
    {74, 1106, {562295u}, "The axe"},   // 3 Rebel Ronin: + Rebel Ronin
    // Futamata Castle
    {76, 417, {274818u, 663148u, 972465u}, "He still has orders"},   // 6 Skeleton Warrior: + Sentry, Flying Bolt, Skeleton Warrior
    // Saiga, the village of the guns
    {77, 54, {697167u, 697167u, 434889u, 183574u}, "The hag of the wind"},   // 4 Skeleton Warrior, 3 Thorned Gaki, 4 Ninja: + Sunakake-baba, Sunakake-baba, Skeleton Warrior, Thorned Gaki
    {77, 273, {536709u, 536709u, 663148u}, "Stunned, and the bones behind you"},   // 4 Skeleton Warrior, 1 Ninja: + Kyokotsu, Kyokotsu, Flying Bolt
    {77, 279, {528612u}, "The nest above"},   // 4 Skeleton Warrior, 1 Ninja: + Spider
    // Shichijo, the burning street
    {78, 320, {416882u, 271157u, 193768u}, "He sits behind them"},   // 1 Yoki, 6 Shogunate Soldier: + Onmyo Mage, Shogunate Soldier, Shogunate Soldier
    {78, 284, {128461u, 168877u, 646459u}, "The duel is a trap"},   // 1 Crucible Wasp, 1 Wheelmonk, 2 Shogunate Soldier: + Shinsengumi Member, Ninja, Ninja
    {78, 326, {128461u, 271157u, 193768u}, "The officer behind his spears"},   // 1 Skeleton Warrior, 5 Shogunate Soldier: + Shinsengumi Member, Shogunate Soldier, Shogunate Soldier
    {78, 676, {663148u, 773211u, 460253u, 460253u}, "The burning pyre carts"},   // 6 Skeleton Warrior, 2 Shinsengumi Member, 2 Shogunate Soldier: + Flying Bolt, Skeleton Warrior, Wheelmonk, Wheelmonk
    {78, 681, {560912u, 939474u}, "The warlord's chariots"},   // 2 Wheelmonk, 1 Shogunate Soldier: + Yasha, Oni-bi
    // Yougashidou, the caves of the tide
    {80, 463, {429222u, 429222u, 929389u}, "She sees you first"},   // 2 Crucible Wasp, 2 Dweller: + Ubume, Ubume, Dweller
    {80, 466, {243822u, 112396u, 553568u}, "The giant wades in"},   // 5 Lesser Umi-bozu: + One-eyed Oni, Lesser Umi-bozu, Kappa
    {80, 469, {560912u, 163259u, 163259u}, "The lord of the ferry"},   // 5 Lesser Umi-bozu: + Yasha, Red Kappa, Red Kappa
    {80, 473, {999088u, 112396u, 875240u}, "What she drowned"},   // 1 Dweller, 1 Lesser Umi-bozu, 1 Nure-onna: + Yoki, Lesser Umi-bozu, Nure-onna
    {80, 1338, {970966u}, "Look up"},   // 1 Bakegani, 1 Dweller: + Karasu Tengu
};

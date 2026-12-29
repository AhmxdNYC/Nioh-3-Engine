// greater_hand.h - who of ours stands in the eight greater Crucibles, WRITTEN BY HAND (user 2026-12-29 15:36: "Write all greater crucibles by hand. Keep the same idea as lesser but remember it's not wave based but us progressing
// through a pretty dense and sometimes hard to navigate area"). In a greater Crucible nobody else of ours comes: no camp, no pocket, no found group (greater.h). Edit this file, not a generated one.
// Every group stands with ONE enemy of the game (his placement number, in the comment his name in the game's table): his place and his FLOOR, so the cellar, the hall above it and the gallery are three places. It comes when somebody
// of the game lives there. In the order you meet them. Rules, checked by tests/ai/greater_test.c:
//   - three kinds at most at a place, the game's own counted, also those of a later playthrough (rows _H / HARD) and what our neighbours bring; where the game has more itself, only more of those. Anything else needs a yes from the user
//   - one to three of ours, one idea a place: somebody to watch, or a pair, or somebody who makes them worse (kPlTier in spawn_plan.h). Fillers only where somebody else is the threat
//   - one cast for a whole Crucible, its big ones at the end of a stretch; about a fifth are more of the game's own
//   - nobody within 25 m of a shrine on the same floor, two at most within 50 m of a boss, nobody beside a swapped one (boss_limit.h)
// key: for more of the game's own, his very character; 0 = the strongest of that name that may be added (GhKey)
#pragma once
#include "spawn_seed_gen.h"   // PN_ names
#include "crucible_hand.h"   // CH_NO
typedef struct { uint8_t tab; uint32_t pid; int32_t x, y, z; uint8_t a[3]; uint32_t key[3]; const char *where, *idea; } GhRow;   // tab: index of kSdTable; x, y, z in cm
#define GH_N 190
static const GhRow kGh[GH_N] = {
    // ---- Hamamatsu, the burning castle town: The dead of the castle. Skeletons and bones hold the streets, a quick Ninja Yoki waits beside the slow jailers, and Yasha stands at the end of a stretch, never earlier.
    {52, 75941, 227233, 11824, 249690, {PN_THORNED_GAKI, CH_NO, CH_NO}, {629808u, 0, 0}, "The burning bridge", "Two scouts at the bridge"},   // ENEMY0002: Thorned Gaki
    {52, 77823, 221725, 11762, 247334, {PN_KYOKOTSU, CH_NO, CH_NO}, {0, 0, 0}, "The burning bridge", "The jailer and his bones"},   // ENEMY0005: Jailer Oni
    {52, 75992, 221662, 11821, 245869, {PN_KYOKOTSU, CH_NO, CH_NO}, {0, 0, 0}, "The burning bridge", "The toll at the crossing"},   // ENEMY0008: Skeleton Warrior, Thorned Gaki
    {52, 73253, 221703, 11829, 244245, {PN_SKELETON_WARRIOR, CH_NO, CH_NO}, {0, 0, 0}, "The burning bridge", "Small ones in front, the blade behind"},   // ENEMY0010: Thorned Gaki
    {52, 72235, 215530, 11846, 247740, {PN_YASHA, CH_NO, CH_NO}, {0, 0, 0}, "The market", "The first warlord, behind his pack"},   // ENEMY0013: Thorned Gaki
    {52, 71835, 217869, 11796, 250998, {PN_MAGATSU_WARRIOR, CH_NO, CH_NO}, {0, 0, 0}, "The market", "The captain of the dead"},   // ENEMY0020: Skeleton Warrior
    {52, 73197, 217161, 12652, 254182, {PN_NINJA_YOKI, CH_NO, CH_NO}, {0, 0, 0}, "The market", "The blade on the terrace"},   // ENEMY0022: Oni-bi, Skeleton Warrior
    {52, 79767, 214926, 12224, 251971, {PN_KYOKOTSU, CH_NO, CH_NO}, {0, 0, 0}, "The market", "Bones below the lights"},   // ENEMY0026: Oni-bi
    {52, 79531, 215137, 11905, 250350, {PN_THORNED_GAKI, PN_THORNED_GAKI, CH_NO}, {629808u, 629808u, 0}, "The market", "The square of the hungry"},   // EVENT0001: Jailer Oni, Thorned Gaki
    {52, 79944, 215168, 11673, 245190, {PN_SKELETON_WARRIOR, PN_SKELETON_WARRIOR, CH_NO}, {773211u, 773211u, 0}, "The market", "Three in a row"},   // ENEMY0034: Skeleton Warrior
    {52, 73862, 215424, 12070, 254895, {PN_KYOKOTSU, PN_KYOKOTSU, CH_NO}, {0, 0, 0}, "The market", "Bones in the wailing alley"},   // ENEMY0019: Grudge Spirit
    {52, 76905, 212438, 11815, 247220, {PN_NINJA_YOKI, CH_NO, CH_NO}, {0, 0, 0}, "The market", "He is slow, the other one is not"},   // ENEMY0028: Jailer Oni
    {52, 74200, 213011, 11855, 245553, {PN_SKELETON_WARRIOR, PN_SKELETON_WARRIOR, CH_NO}, {0, 0, 0}, "The market", "The graves in the yard"},   // ENEMY0031: Grudge Spirit
    {52, 76226, 210204, 11766, 247706, {PN_KYOKOTSU, CH_NO, CH_NO}, {536709u, 0, 0}, "Around the shrine", "Hammer and bones"},   // ENEMY0035: Ippon-Datara, Thorned Gaki
    {52, 75624, 211122, 11865, 250011, {PN_NINJA_YOKI, PN_NINJA_YOKI, CH_NO}, {0, 0, 0}, "Around the shrine", "The pack and the fast pair"},   // ENEMY0039: Thorned Gaki
    {52, 75988, 211417, 11835, 251996, {PN_MAGATSU_WARRIOR, CH_NO, CH_NO}, {0, 0, 0}, "Around the shrine", "The keeper of the wailing"},   // ENEMY0036: Grudge Spirit
    {52, 75465, 209633, 11854, 253480, {PN_NINJA_YOKI, CH_NO, CH_NO}, {0, 0, 0}, "Around the shrine", "Past the jailer"},   // ENEMY0044: Jailer Oni, Thorned Gaki
    {52, 70639, 201460, 11856, 255254, {PN_SKELETON_WARRIOR, PN_SKELETON_WARRIOR, CH_NO}, {0, 0, 0}, "The burnt quarter", "They rise under the wasps"},   // ENEMY0049: Crucible Wasp
    {52, 77035, 205978, 12366, 248398, {PN_NINJA_YOKI, CH_NO, CH_NO}, {0, 0, 0}, "The burnt quarter", "Dead below, blade above"},   // ENEMY0047: Kyokotsu, Skeleton Warrior
    {52, 70665, 202039, 12082, 251475, {PN_KYOKOTSU, CH_NO, CH_NO}, {0, 0, 0}, "The burnt quarter", "The cross street"},   // EVENT0002: Jailer Oni
    {52, 71341, 197892, 11691, 254549, {PN_YASHA, CH_NO, CH_NO}, {0, 0, 0}, "The burnt quarter", "The second warlord"},   // ENEMY0051: Crucible Wasp, Thorned Gaki
    {52, 73378, 200285, 11610, 252149, {PN_KYOKOTSU, CH_NO, CH_NO}, {0, 0, 0}, "The burnt quarter", "Bones beside the lights"},   // ENEMY0056: Jailer Oni, Oni-bi
    {52, 78852, 203386, 11610, 247976, {PN_SKELETON_WARRIOR, CH_NO, CH_NO}, {773211u, 0, 0}, "The burnt quarter", "Back to back"},   // ENEMY0061: Skeleton Warrior
    {52, 77026, 201756, 11943, 246257, {PN_KYOKOTSU, CH_NO, CH_NO}, {0, 0, 0}, "The way to the keep", "The narrow gate"},   // ENEMY0073: Crucible Wasp, Jailer Oni
    {52, 77706, 197269, 11886, 247947, {PN_NINJA_YOKI, CH_NO, CH_NO}, {0, 0, 0}, "The way to the keep", "The one who runs in"},   // ENEMY0064: Kyokotsu
    {52, 73267, 197878, 12312, 244589, {PN_SKELETON_WARRIOR, CH_NO, CH_NO}, {931689u, 0, 0}, "The way to the keep", "Two on the wall"},   // ENEMY0067: Skeleton Warrior
    {52, 74790, 197643, 12418, 241769, {PN_SKELETON_WARRIOR, CH_NO, CH_NO}, {242572u, 0, 0}, "The way to the keep", "The jailer's graveyard"},   // ENEMY0070: Jailer Oni, Kyokotsu
    {52, 73393, 201881, 11896, 244693, {PN_YASHA, PN_NINJA_YOKI, CH_NO}, {0, 0, 0}, "The way to the keep", "The warlord and his runner"},   // ENEMY0075: Thorned Gaki
    {52, 78389, 200784, 11925, 241706, {PN_MAGATSU_WARRIOR, PN_KYOKOTSU, CH_NO}, {0, 0, 0}, "The way to the keep", "The last guard"},   // ENEMY0076: Jailer Oni
    // ---- Mikatagahara, from the battlefield into hell: Above, the living fight each other and nobody of ours joins them; ours come only with the dead. Below, hell belongs to the wheels: Wheelmonks in the lanes, One-eyed Oni where it opens.
    {81, 94545, 177183, 14591, 170708, {PN_SKELETON_WARRIOR, CH_NO, CH_NO}, {354195u, 0, 0}, "The battlefield", "The night parade"},   // ENEMY_03: Aberrant Soldier, Skeleton Warrior, Tokugawa Soldier, Yagyo Soldier
    {81, 97428, 173685, 14543, 168747, {PN_SKELETON_WARRIOR, PN_SKELETON_WARRIOR, CH_NO}, {0, 0, 0}, "The battlefield", "His two bearers"},   // ENEMY_21: Yagyo Soldier
    {81, 93172, 175638, 15528, 166786, {PN_KYOKOTSU, CH_NO, CH_NO}, {0, 0, 0}, "The battlefield", "Bones on the rise"},   // ENEMY_19: Skeleton Warrior
    {81, 96018, 176866, 14531, 166460, {PN_SKELETON_WARRIOR, CH_NO, CH_NO}, {354195u, 0, 0}, "The battlefield", "Two in the mud"},   // ENEMY_15: Lesser Umi-bozu, Skeleton Warrior
    {81, 96237, 175876, 14511, 164341, {PN_YAGYO_SOLDIER, CH_NO, CH_NO}, {0, 0, 0}, "The battlefield", "A captain without an army"},   // ENEMY_13: Skeleton Warrior
    {81, 91183, 176698, 14543, 162791, {PN_KYOKOTSU, PN_KYOKOTSU, CH_NO}, {0, 0, 0}, "The battlefield", "What the field gave back"},   // ENEMY_16: Skeleton Warrior
    {81, 91934, 172117, 14830, 162977, {PN_KAPPA, CH_NO, CH_NO}, {553568u, 0, 0}, "The battlefield", "Two at the water"},   // KAPPA_03: Kappa, Skeleton Warrior
    {81, 98659, 171295, 14832, 163855, {PN_YAGYO_SOLDIER, CH_NO, CH_NO}, {0, 0, 0}, "The battlefield", "The one who gives the orders"},   // ENEMY_ADD_03: Kappa, Skeleton Warrior
    {81, 99657, 172602, 15182, 160876, {PN_ONE_EYED_ONI, CH_NO, CH_NO}, {0, 0, 0}, "The battlefield", "The beast and its keeper"},   // ENEMY_27: Aberrant Soldier
    {81, 90162, 162753, 16578, 153197, {PN_WHEELMONK, CH_NO, CH_NO}, {0, 0, 0}, "Into hell", "The first wheels"},   // ENEMY_ADD_11: Jailer Oni
    {81, 90330, 164498, 16437, 151712, {PN_WHEELMONK, CH_NO, CH_NO}, {0, 0, 0}, "Into hell", "A wheel behind the jailer"},   // JIGOKU_ENEMY_02: Aberrant Soldier, Jailer Oni
    {81, 95657, 169025, 16452, 152429, {PN_THORNED_GAKI, PN_THORNED_GAKI, CH_NO}, {0, 0, 0}, "Into hell", "The jailer lets them loose"},   // WHITE_FIRE_00: Jailer Oni
    {81, 92912, 171033, 16726, 150134, {PN_MAGATSU_WARRIOR, CH_NO, CH_NO}, {0, 0, 0}, "Into hell", "Three from one grave, and their captain"},   // JIGOKU_ENEMY_07: Skeleton Warrior
    {81, 94924, 165959, 16918, 149690, {PN_ONE_EYED_ONI, CH_NO, CH_NO}, {0, 0, 0}, "Into hell", "A giant behind the light"},   // JIGOKU_ENEMY_08: Aberrant Soldier, Oni-bi
    {81, 99263, 172433, 18511, 150994, {PN_WHEELMONK, CH_NO, CH_NO}, {460253u, 0, 0}, "Into hell", "A pair of wheels on the ledge"},   // ONRYO_00: Wheelmonk
    {81, 93008, 165486, 17854, 146549, {PN_SKELETON_WARRIOR, CH_NO, CH_NO}, {434889u, 0, 0}, "The climb", "Shoulder to shoulder"},   // JIGOKU_ENEMY_10: Aberrant Soldier, One-eyed Oni, Skeleton Warrior
    {81, 97514, 165881, 18764, 142437, {PN_YASHA, CH_NO, CH_NO}, {0, 0, 0}, "The climb", "The warlord behind his wheels"},   // ENEMY_ADD_14: Wheelmonk
    {81, 93724, 164399, 18521, 141618, {PN_WHEELMONK, CH_NO, CH_NO}, {0, 0, 0}, "The climb", "One wheel, no room"},   // JIGOKU_ENEMY_15: Skeleton Warrior, Yagyo Soldier
    {81, 93388, 163671, 18820, 139710, {PN_ONE_EYED_ONI, CH_NO, CH_NO}, {0, 0, 0}, "The climb", "What they fed it"},   // UNIKYOU_00: Aberrant Soldier
    {81, 95957, 168476, 18527, 143178, {PN_THORNED_GAKI, PN_THORNED_GAKI, CH_NO}, {0, 0, 0}, "The climb", "The pack on the slope"},   // JIGOKU_ENEMY_13: Jailer Oni
    {81, 90776, 169320, 18171, 138813, {PN_YASHA, CH_NO, CH_NO}, {0, 0, 0}, "Before Shingen", "Under the stairs"},   // JIGOKU_ENEMY_17: Jailer Oni
    {81, 91253, 170836, 18912, 139968, {PN_WHEELMONK, CH_NO, CH_NO}, {0, 0, 0}, "Before Shingen", "Stone and fire"},   // JIGOKU_ENEMY_12: Jailer Oni, One-eyed Oni
    {81, 98285, 172777, 19194, 137811, {PN_MAGATSU_WARRIOR, CH_NO, CH_NO}, {0, 0, 0}, "Before Shingen", "The keeper of the wailing"},   // ENEMY_ADD_08: Grudge Spirit, Jailer Oni
    // ---- The palace of Heian, frozen: A cold hell. Tsurara-onna slows you, then somebody uses it: gaki, Yamanba, the ice hound. Snowclops closes a way, and one Yasha guards the pit.
    {12, 377254, 227901, 11119, 222620, {PN_YAMAINU, CH_NO, CH_NO}, {0, 0, 0}, "The snow gardens", "The hound"},   // ABOVE_A_02: Oni-bi, Thorned Gaki
    {12, 372860, 229843, 11258, 221838, {PN_YAMANBA, PN_YAMANBA, CH_NO}, {0, 0, 0}, "The snow gardens", "Frozen first, then the knives"},   // ABOVE_A_10: Tsurara-onna
    {12, 375953, 229827, 10849, 223731, {PN_SNOWCLOPS, CH_NO, CH_NO}, {0, 0, 0}, "The snow gardens", "The wall of snow"},   // ABOVE_A_08: Oni-bi
    {12, 371721, 230395, 11818, 225995, {PN_THORNED_GAKI, PN_THORNED_GAKI, CH_NO}, {0, 0, 0}, "The snow gardens", "The giant and his pack"},   // ABOVE_A_11: Snowclops
    {12, 377163, 226478, 10819, 227880, {PN_TSURARA_ONNA, CH_NO, CH_NO}, {0, 0, 0}, "The snow gardens", "Slowed under the hammer"},   // ABOVE_A_13: Ippon-Datara
    {12, 371173, 230674, 8330, 219440, {PN_TSURARA_ONNA, CH_NO, CH_NO}, {0, 0, 0}, "The eastern vaults", "Cold air from below"},   // UNDER_B_04: Crucible Wasp
    {12, 379508, 228684, 8558, 215834, {PN_THORNED_GAKI, PN_THORNED_GAKI, CH_NO}, {0, 0, 0}, "The eastern vaults", "The pack in the cellar"},   // UNDER_B_02: Crucible Wasp, Jailer Oni
    {12, 372915, 225844, 8380, 215443, {PN_YAMANBA, CH_NO, CH_NO}, {0, 0, 0}, "The eastern vaults", "Behind the jailer"},   // UNDER_B_06: Jailer Oni
    {12, 374529, 225318, 8264, 218876, {PN_TSURARA_ONNA, CH_NO, CH_NO}, {0, 0, 0}, "The eastern vaults", "She waits at the crossing"},   // UNDER_B_00: Jailer Oni
    {12, 375183, 228070, 7778, 219555, {PN_YAMANBA, CH_NO, CH_NO}, {863061u, 0, 0}, "The eastern vaults", "The sisters"},   // UNDER_B_12: Jailer Oni, Mikoshi Nyudo, Yamanba
    {12, 372937, 222053, 8342, 219928, {PN_THORNED_GAKI, CH_NO, CH_NO}, {0, 0, 0}, "The eastern vaults", "One runs, one hammers"},   // UNDER_B_11: Ippon-Datara
    {12, 371840, 224120, 7816, 216998, {PN_YAMANBA, CH_NO, CH_NO}, {863061u, 0, 0}, "The eastern vaults", "Two knives in the wailing"},   // ONIBI_H00: Grudge Spirit, Oni-bi, Yamanba
    {12, 371255, 219456, 7961, 216912, {PN_YAMAINU, CH_NO, CH_NO}, {0, 0, 0}, "The western vaults", "The hound of the prison"},   // UNDER_A_03: Jailer Oni, Oni-bi
    {12, 371553, 217296, 7792, 217164, {PN_YAMANBA, CH_NO, CH_NO}, {863061u, 0, 0}, "The western vaults", "Knives in the lights"},   // UNDER_A_14: Oni-bi
    {12, 377040, 215420, 8201, 217690, {PN_THORNED_GAKI, PN_THORNED_GAKI, CH_NO}, {0, 0, 0}, "The western vaults", "The cells are open"},   // UNDER_A_02: Jailer Oni
    {12, 373762, 213206, 8109, 216549, {PN_SNOWCLOPS, CH_NO, CH_NO}, {0, 0, 0}, "The western vaults", "The frozen court"},   // UNDER_A_13: Jailer Oni, Tsurara-onna
    {12, 373983, 215479, 7849, 222012, {PN_TSURARA_ONNA, CH_NO, CH_NO}, {0, 0, 0}, "The western vaults", "Cold hands in the dark"},   // ONRYO00: Onmyo Mage, Yamanba
    {12, 371132, 212570, 8113, 219294, {PN_YASHA, CH_NO, CH_NO}, {0, 0, 0}, "The western vaults", "The warden of the pit"},   // UNDER_A_00: Jailer Oni, Oni-bi
    {12, 374361, 220735, 11553, 227621, {PN_TSURARA_ONNA, CH_NO, CH_NO}, {0, 0, 0}, "The inner palace", "The gate freezes over"},   // ABOVE_B_00: Jailer Oni
    {12, 379648, 219083, 11225, 227966, {PN_SNOWCLOPS, CH_NO, CH_NO}, {0, 0, 0}, "The inner palace", "The giant of the south gate"},   // ABOVE_B_01: Lesser Umi-bozu, Thorned Gaki
    {12, 370726, 215069, 11664, 227254, {PN_THORNED_GAKI, PN_THORNED_GAKI, CH_NO}, {0, 0, 0}, "The inner palace", "The pack at the steps"},   // ABOVE_B_06: Jailer Oni
    {12, 374891, 216800, 11766, 227478, {PN_THORNED_GAKI, CH_NO, CH_NO}, {83158u, 0, 0}, "The inner palace", "The court of the warlord"},   // ABOVE_B_10: Flying Bolt, Yasha
    {12, 378151, 214178, 11771, 224695, {PN_SNOWCLOPS, CH_NO, CH_NO}, {0, 0, 0}, "The inner palace", "No way round"},   // ABOVE_B_08: Jailer Oni
    {12, 378560, 217077, 12805, 223647, {PN_YAMAINU, CH_NO, CH_NO}, {0, 0, 0}, "The inner palace", "The hound of the inner garden"},   // ABOVE_B_04: Jailer Oni
    {12, 376292, 217630, 11223, 228946, {PN_SNOWCLOPS, CH_NO, CH_NO}, {0, 0, 0}, "Before Yoritomo", "The wall at the south steps"},   // ONRYO09: Thorned Gaki
    {12, 377702, 224241, 12850, 220972, {PN_YAMANBA, PN_YAMANBA, CH_NO}, {863061u, 863061u, 0}, "Before Yoritomo", "Two sisters and a ghost"},   // ONRYO14: Grudge Spirit
    {12, 372998, 221511, 12756, 222863, {PN_YAMAINU, CH_NO, CH_NO}, {0, 0, 0}, "Before Yoritomo", "The hound and the giant"},   // ABOVE_B_09: Snowclops
    {12, 379855, 220881, 12283, 219499, {PN_TSURARA_ONNA, PN_THORNED_GAKI, CH_NO}, {0, 0, 0}, "Before Yoritomo", "Frozen, bitten, crushed"},   // ABOVE_B_07: Jailer Oni
    // ---- Honnoji, still burning: The temple burns and never stops. Wheels in the corridors, sparks around every smith, Konaki-Jiji crying in the smoke, always two. Enki is the big one of each floor.
    {23, 4083410, 172137, 15748, 213785, {PN_ONI_BI, PN_ONI_BI, CH_NO}, {0, 0, 0}, "The foundations", "Sparks at the gate"},   // GOKUSOTSU00: Jailer Oni
    {23, 4082670, 170100, 16905, 213409, {PN_WHEELMONK, CH_NO, CH_NO}, {460253u, 0, 0}, "The foundations", "The first wheel"},   // GOKUSOTSU04: Jailer Oni, Wheelmonk
    {23, 4083566, 169700, 17350, 214744, {PN_WHEELMONK, CH_NO, CH_NO}, {460253u, 0, 0}, "The foundations", "The wheel lane"},   // WANYUDO00: Jailer Oni, Wheelmonk
    {23, 4081861, 170857, 18006, 211565, {PN_KYOKOTSU, CH_NO, CH_NO}, {536709u, 0, 0}, "The lower halls", "Bones under the floor"},   // KYOKOTSU00: Jailer Oni, Kyokotsu
    {23, 4087731, 169878, 18200, 210445, {PN_KONAKI_JIJI, PN_KONAKI_JIJI, CH_NO}, {0, 0, 0}, "The lower halls", "They cry in the smoke"},   // GOKUSOTSU06: Grudge Spirit, Jailer Oni
    {23, 4089468, 167330, 18461, 210232, {PN_ONI_BI, PN_ONI_BI, CH_NO}, {0, 0, 0}, "The lower halls", "The smith and his sparks"},   // GOKUSOTSU07: Ippon-Datara, Jailer Oni
    {23, 4082171, 173546, 17782, 209052, {PN_ENKI, CH_NO, CH_NO}, {0, 0, 0}, "The lower halls", "The ape at the corner"},   // GOKUSOTSU09: Jailer Oni
    {23, 4086844, 174633, 17749, 210568, {PN_WHEELMONK, CH_NO, CH_NO}, {460253u, 0, 0}, "The lower halls", "Two wheels, one corridor"},   // WANYUDO01: Jailer Oni, Wheelmonk
    {23, 4081828, 168928, 20887, 221407, {PN_SHINSENGUMI_MEMBER, CH_NO, CH_NO}, {375229u, 0, 0}, "The courtyard", "What marches with the first squad"},   // ONRYO04: Magatsu Warrior, Shinsengumi Member
    {23, 4086949, 171407, 20836, 221871, {PN_SHINSENGUMI_MEMBER, CH_NO, CH_NO}, {128461u, 0, 0}, "The courtyard", "The third squad"},   // HUMAN03: Grudge Spirit, Shinsengumi Member
    {23, 4087406, 173577, 21134, 219218, {PN_NINJA, CH_NO, CH_NO}, {0, 0, 0}, "The courtyard", "The gate watch and its shadow"},   // HUMAN05: Shinsengumi Member
    {23, 4083035, 170123, 20830, 209232, {PN_YAMANBA, CH_NO, CH_NO}, {863061u, 0, 0}, "The courtyard", "Two hags"},   // YAMANBA01: Yamanba
    {23, 4084691, 171089, 21413, 211250, {PN_KONAKI_JIJI, PN_KONAKI_JIJI, CH_NO}, {0, 0, 0}, "The great hall", "Two cries, one jailer"},   // GOKUSOTSU02: Itsumade, Jailer Oni
    {23, 4085110, 173403, 21406, 210188, {PN_WHEELMONK, CH_NO, CH_NO}, {0, 0, 0}, "The great hall", "Out of the side corridor"},   // GOKUSOTSU03: Jailer Oni
    {23, 4084442, 173712, 21481, 215917, {PN_ENKI, CH_NO, CH_NO}, {0, 0, 0}, "The great hall", "The ape of the great hall"},   // GOKUSOTSU10: Jailer Oni
    {23, 4089600, 176390, 21406, 213399, {PN_WHEELMONK, CH_NO, CH_NO}, {460253u, 0, 0}, "The great hall", "The burning crossing"},   // GOKUSOTSU16: Ippon-Datara, Jailer Oni
    {23, 4081488, 177547, 21429, 216148, {PN_ONI_BI, PN_ONI_BI, CH_NO}, {0, 0, 0}, "The great hall", "Lights at the window"},   // GOKUSOTSU12: Jailer Oni
    {23, 4083665, 177511, 21394, 210164, {PN_KYOKOTSU, CH_NO, CH_NO}, {0, 0, 0}, "The great hall", "The quiet corner"},   // GOKUSOTSU13: Jailer Oni
    {23, 4088591, 175304, 21906, 211179, {PN_KONAKI_JIJI, PN_KONAKI_JIJI, CH_NO}, {0, 0, 0}, "The great hall", "They cry upstairs too"},   // GOKUSOTSU14: Jailer Oni
    {23, 4080158, 175580, 22083, 216792, {PN_KONAKI_JIJI, CH_NO, CH_NO}, {977294u, 0, 0}, "The great hall", "Always two"},   // KONAKI01: Konaki-Jiji, Kyokotsu
    {23, 4089439, 173013, 22983, 214183, {PN_WHEELMONK, CH_NO, CH_NO}, {0, 0, 0}, "Under the roof", "A wheel on the gallery"},   // HACHI05: Crucible Wasp
    {23, 4087909, 175972, 23223, 225465, {PN_ENKI, CH_NO, CH_NO}, {0, 0, 0}, "Under the roof", "The last ape"},   // HACHI04: Crucible Wasp
    {23, 4087335, 173995, 23998, 220059, {PN_KYOKOTSU, PN_KYOKOTSU, CH_NO}, {0, 0, 0}, "Under the roof", "The dead before the roof"},   // HACHI03: Crucible Wasp
    // ---- The imperial palace, starving: The town below is held by men, so men and ninjas join them. Inside, the palace is hungry: Ubume screams, Konaki-Jiji answer in pairs, Dwellers run the corridors, and Waira and Nozuchi come from the walls and the ground.
    {60, 4093310, 177436, 25415, 157648, {PN_NINJA, CH_NO, CH_NO}, {0, 0, 0}, "The town", "One of them did not come for the street"},   // URBAN_02: Shinsengumi Member
    {60, 4094136, 175755, 25442, 157209, {PN_SHINSENGUMI_MEMBER, CH_NO, CH_NO}, {97634u, 0, 0}, "The town", "Cover for the gun"},   // GATLING_03: Shinsengumi Member
    {60, 4092701, 174527, 25442, 157428, {PN_NINJA, PN_NINJA, CH_NO}, {0, 0, 0}, "The town", "While you watch the squad"},   // URBAN_07: Shinsengumi Member
    {60, 4096268, 179242, 25417, 154181, {PN_SHINSENGUMI_MEMBER, CH_NO, CH_NO}, {42179u, 0, 0}, "The town", "The second gun"},   // GATLING_01: Shinsengumi Member
    {60, 4098085, 172706, 25552, 155023, {PN_NINJA, CH_NO, CH_NO}, {0, 0, 0}, "The town", "The back alley"},   // URBAN_11: Shinsengumi Member
    {60, 4096825, 183212, 25646, 153092, {PN_NINJA, CH_NO, CH_NO}, {0, 0, 0}, "The temple", "Behind the guards"},   // TEMPLE05: Shinsengumi Member
    {60, 4098012, 182989, 25008, 151072, {PN_DWELLER, PN_DWELLER, CH_NO}, {0, 0, 0}, "The temple", "Under the altar"},   // TEMPLE03: Magatsu Warrior
    {60, 4098331, 175148, 26126, 152334, {PN_DWELLER, PN_DWELLER, CH_NO}, {0, 0, 0}, "The first hall", "Round the jailer"},   // 1F_05: Jailer Oni
    {60, 4091068, 171827, 26443, 147244, {PN_KONAKI_JIJI, PN_KONAKI_JIJI, CH_NO}, {977294u, 977294u, 0}, "The first hall", "They cry behind the jailers"},   // 1F_07: Jailer Oni
    {60, 4095627, 172919, 27391, 148654, {PN_UBUME, CH_NO, CH_NO}, {0, 0, 0}, "The upper floors", "The mother of the hungry"},   // 2F_09: Gaki
    {60, 4093807, 173310, 28240, 149597, {PN_KONAKI_JIJI, CH_NO, CH_NO}, {977294u, 0, 0}, "The upper floors", "Always two"},   // 2F_02: Jailer Oni, Konaki-Jiji
    {60, 4091666, 171032, 28312, 148737, {PN_WAIRA, CH_NO, CH_NO}, {0, 0, 0}, "The upper floors", "Out of the wall"},   // 3F_03: Jailer Oni
    {60, 4093522, 174514, 29119, 145356, {PN_DWELLER, PN_DWELLER, CH_NO}, {0, 0, 0}, "The upper floors", "The attic"},   // 3F_02: Jailer Oni, Ubume
    {60, 4092508, 169964, 23828, 148349, {PN_NOZUCHI, CH_NO, CH_NO}, {0, 0, 0}, "The caves and vaults", "The ground moves"},   // CAVE01: Jailer Oni
    {60, 4091448, 168656, 24223, 145739, {PN_GAKI, PN_GAKI, CH_NO}, {0, 0, 0}, "The caves and vaults", "The hungry in the dark"},   // CAVE02: Jailer Oni
    {60, 4096700, 177973, 24509, 145729, {PN_GAKI, CH_NO, CH_NO}, {3842u, 0, 0}, "The caves and vaults", "More mouths"},   // UNDER02: Gaki, Waira
    {60, 4095079, 178525, 25381, 146709, {PN_KONAKI_JIJI, PN_KONAKI_JIJI, CH_NO}, {0, 0, 0}, "The caves and vaults", "Two cries in the vault"},   // UNDER04: Jailer Oni
    {60, 4096092, 178945, 25440, 145273, {PN_UBUME, CH_NO, CH_NO}, {0, 0, 0}, "The caves and vaults", "She found the cells"},   // UNDER05: Jailer Oni
    {60, 4092027, 182402, 25395, 145823, {PN_WAIRA, CH_NO, CH_NO}, {0, 0, 0}, "The caves and vaults", "Out of the dead end"},   // UNDER08: Jailer Oni
    {60, 4095998, 176685, 27637, 146286, {PN_WAIRA, CH_NO, CH_NO}, {0, 0, 0}, "The gardens", "From below and from the side"},   // GARDEN01: Nozuchi
    {60, 4092748, 178570, 27556, 145317, {PN_NOZUCHI, CH_NO, CH_NO}, {572983u, 0, 0}, "The gardens", "Two under the grass"},   // GARDEN03: Gaki, Nozuchi
    {60, 4091308, 178947, 27617, 148026, {PN_KONAKI_JIJI, CH_NO, CH_NO}, {977294u, 0, 0}, "The gardens", "The garden cries"},   // GARDEN07: Gaki, Konaki-Jiji
    // ---- Dokanyama, the alchemists' mountain: What they made and what it feeds. Rats: Dwellers in pairs, Tesso as their king. Tongues of Akaname from above, an Aberrant Soldier where they worked, Yoki where it went wrong. With the rebels, ninjas.
    {4, 8066911, 242501, 11372, 124637, {PN_DWELLER, PN_DWELLER, CH_NO}, {0, 0, 0}, "The temple grounds", "The first rats"},   // TEMPLE_AREA_007: Jailer Oni
    {4, 8064636, 239556, 10466, 122966, {PN_AKANAME, CH_NO, CH_NO}, {0, 0, 0}, "The temple grounds", "A tongue in the well"},   // TEMPLE_AREA_013: Jailer Oni, Oni-bi
    {4, 8066683, 238874, 11919, 122410, {PN_ABERRANT_SOLDIER, CH_NO, CH_NO}, {0, 0, 0}, "The temple grounds", "He used to be a guard"},   // TEMPLE_AREA_009: Jailer Oni
    {4, 8061211, 242146, 12092, 120714, {PN_TESSO, CH_NO, CH_NO}, {0, 0, 0}, "The temple grounds", "The king of the rats"},   // TEMPLE_AREA_011: Jailer Oni
    {4, 8066952, 240552, 13091, 119633, {PN_DWELLER, PN_DWELLER, CH_NO}, {0, 0, 0}, "The temple grounds", "They come out of the graves"},   // TEMPLE_AREA_012: Jailer Oni
    {4, 8065413, 236080, 12356, 120175, {PN_ABERRANT_SOLDIER, CH_NO, CH_NO}, {0, 0, 0}, "The temple grounds", "One more they threw away"},   // TEMPLE_AREA_001: Jailer Oni
    {4, 8066158, 236284, 14223, 110621, {PN_NINJA, CH_NO, CH_NO}, {0, 0, 0}, "The rebel post", "The scout of the rebels"},   // TEMPLE_AREA_020: Rebel Ronin
    {4, 8064744, 237153, 11356, 109570, {PN_DWELLER, CH_NO, CH_NO}, {0, 0, 0}, "The rebel post", "Rats on the dead"},   // TEMPLE_AREA_023: Skeleton Warrior, Tesso
    {4, 8061443, 234665, 14199, 109606, {PN_AKANAME, PN_AKANAME, CH_NO}, {0, 0, 0}, "The rebel post", "Two tongues"},   // TEMPLE_AREA_021: Jailer Oni
    {4, 8063939, 235897, 13583, 107117, {PN_DWELLER, PN_DWELLER, CH_NO}, {0, 0, 0}, "The rebel post", "The rat run"},   // MOUNTAIN_051: Tesso
    {4, 8068734, 238960, 19897, 95712, {PN_YOKI, CH_NO, CH_NO}, {0, 0, 0}, "The mine", "It got loose"},   // MOUNTAIN_009: Jailer Oni
    {4, 8067232, 241090, 20020, 96933, {PN_NINJA, CH_NO, CH_NO}, {0, 0, 0}, "The mine", "Not one of the ronin"},   // MOUNTAIN_010: Rebel Ronin
    {4, 8063985, 242072, 20361, 100186, {PN_REBEL_RONIN, CH_NO, CH_NO}, {353008u, 0, 0}, "The mine", "The camp of the rebels"},   // MOUNTAIN_015: Rebel Ronin
    {4, 8064869, 243520, 18812, 98338, {PN_DWELLER, CH_NO, CH_NO}, {534403u, 0, 0}, "The mine", "Two rats at the door"},   // MOUNTAIN_001: Alchemist, Dweller
    {4, 8065560, 247643, 18842, 101419, {PN_TESSO, CH_NO, CH_NO}, {0, 0, 0}, "The mine", "The king and his court"},   // MOUNTAIN_005: Dweller
    {4, 8066066, 247731, 18806, 99610, {PN_ABERRANT_SOLDIER, CH_NO, CH_NO}, {911307u, 0, 0}, "The mine", "Two of the same batch"},   // MOUNTAIN_004: Aberrant Soldier
    {4, 8065499, 248550, 18858, 98072, {PN_AKANAME, CH_NO, CH_NO}, {0, 0, 0}, "The mine", "From the ceiling"},   // MOUNTAIN_053: Dweller
    {4, 8066243, 246029, 19724, 100012, {PN_YOKI, CH_NO, CH_NO}, {0, 0, 0}, "The laboratory", "The guard they made themselves"},   // MOUNTAIN_006: Akaname, Maria, Yagyo Soldier
    {4, 8060075, 244524, 21688, 96101, {PN_ABERRANT_SOLDIER, CH_NO, CH_NO}, {0, 0, 0}, "The laboratory", "The best of the batch"},   // MOUNTAIN_040: Yagyo Soldier
    {4, 8064098, 242970, 22262, 100567, {PN_YOKI, PN_AKANAME, CH_NO}, {0, 0, 0}, "The laboratory", "What went wrong"},   // MOUNTAIN_048: Jailer Oni
    {4, 8061836, 249999, 21384, 95059, {PN_YOKI, CH_NO, CH_NO}, {0, 0, 0}, "The laboratory", "The one the experiment was for"},   // MOUNTAIN_026: Aberrant Soldier
    {4, 8065681, 251019, 21974, 97539, {PN_AKANAME, CH_NO, CH_NO}, {356127u, 0, 0}, "The laboratory", "Tongues in the shaft"},   // MOUNTAIN_034: Akaname
    // ---- The abyss, under the sea: A drowned fortress. Nure-onna shoots over the shells, Red Kappa numb you from two sides, Doronyudo comes out of the mud where a hall opens. The Sentries keep the watch, with Koroka behind them.
    {2, 9084034, 162681, 10285, 168379, {PN_RED_KAPPA, PN_RED_KAPPA, CH_NO}, {0, 0, 0}, "The landing", "Numbed in front of the shell"},   // AREA_00_ENEMY_01: Bakegani, Jailer Oni
    {2, 9087792, 162723, 10401, 170606, {PN_BAKEGANI, CH_NO, CH_NO}, {0, 0, 0}, "The landing", "Behind the shell"},   // AREA_00_ENEMY_03: Jailer Oni
    {2, 9080906, 164149, 10448, 169188, {PN_NURE_ONNA, CH_NO, CH_NO}, {0, 0, 0}, "The landing", "She shoots past the jailers"},   // AREA_00_ENEMY_02: Jailer Oni
    {2, 9081242, 167852, 10919, 170013, {PN_RED_KAPPA, PN_RED_KAPPA, CH_NO}, {0, 0, 0}, "The landing", "From both sides"},   // AREA_01_ENEMY_04: Jailer Oni
    {2, 9086009, 171552, 11264, 166155, {PN_DORONYUDO, CH_NO, CH_NO}, {0, 0, 0}, "The landing", "The mud stands up"},   // AREA_02_ENEMY_01: Jailer Oni
    {2, 9084171, 169342, 11764, 172594, {PN_NURE_ONNA, CH_NO, CH_NO}, {0, 0, 0}, "The landing", "Over the rail"},   // AREA_02_ENEMY_05: Jailer Oni, Oni-bi
    {2, 9089084, 165785, 11155, 172063, {PN_DORONYUDO, CH_NO, CH_NO}, {0, 0, 0}, "The flooded halls", "It was only a puddle"},   // AREA_04_ENEMY_05: Jailer Oni
    {2, 9088582, 164663, 10782, 173700, {PN_RED_KAPPA, PN_RED_KAPPA, CH_NO}, {0, 0, 0}, "The flooded halls", "Out from behind the shell"},   // AREA_04_ENEMY_03: Bakegani
    {2, 9087022, 162621, 10472, 175277, {PN_NURE_ONNA, CH_NO, CH_NO}, {0, 0, 0}, "The flooded halls", "She sings to the tall monk"},   // AREA_04_ENEMY_00: Jailer Oni, Mikoshi Nyudo
    {2, 9085491, 165855, 10427, 178389, {PN_BAKEGANI, CH_NO, CH_NO}, {0, 0, 0}, "The flooded halls", "The shell in the door"},   // AREA_03_ENEMY_04: Jailer Oni
    {2, 9086071, 163894, 10363, 178113, {PN_RED_KAPPA, CH_NO, CH_NO}, {0, 0, 0}, "The flooded halls", "One in the side room"},   // AREA_03_ENEMY_06: Jailer Oni
    {2, 9087552, 166243, 10753, 181353, {PN_BAKEGANI, CH_NO, CH_NO}, {0, 0, 0}, "The flooded halls", "Oil and shell"},   // AREA_05_ENEMY_08: Abura-sumashi
    {2, 9082295, 167535, 10557, 182984, {PN_NURE_ONNA, CH_NO, CH_NO}, {0, 0, 0}, "The flooded halls", "Lights on the water"},   // AREA_05_ENEMY_02: Oni-bi
    {2, 9088457, 170342, 11023, 182419, {PN_SENTRY, CH_NO, CH_NO}, {0, 0, 0}, "The flooded halls", "The first watch"},   // AREA_05_ENEMY_06: Jailer Oni
    {2, 9081684, 174420, 11368, 181788, {PN_KOROKA, CH_NO, CH_NO}, {572468u, 0, 0}, "The watch", "The big eye behind the guard"},   // AREA_06_ENEMY_04: Koroka, Oni-bi, Sentry
    {2, 9080232, 175944, 11476, 181628, {PN_SENTRY, CH_NO, CH_NO}, {64722u, 0, 0}, "The watch", "Three of them"},   // AREA_07_ENEMY_01: Koroka, Sentry
    {2, 9088066, 178390, 11578, 183591, {PN_KOROKA, CH_NO, CH_NO}, {0, 0, 0}, "The watch", "Seen from far"},   // AREA_07_ENEMY_04: Sentry
    {2, 9089310, 180214, 11372, 179183, {PN_RED_KAPPA, PN_RED_KAPPA, CH_NO}, {0, 0, 0}, "The watch", "Out of the basin"},   // AREA_08_ENEMY_02: Sentry
    {2, 9085976, 180058, 10883, 176442, {PN_NURE_ONNA, CH_NO, CH_NO}, {0, 0, 0}, "The watch", "The spring"},   // AREA_08_ENEMY_03: Lesser Umi-bozu
    {2, 9086913, 176996, 11349, 178036, {PN_DORONYUDO, CH_NO, CH_NO}, {0, 0, 0}, "The watch", "Mud and shell"},   // AREA_08_ENEMY_05: Bakegani
    {2, 9087453, 171848, 12976, 175716, {PN_NURE_ONNA, CH_NO, CH_NO}, {0, 0, 0}, "The upper decks", "A song above the jailers"},   // AREA_14_ENEMY_01: Jailer Oni
    {2, 9086358, 173623, 12861, 173401, {PN_KOROKA, CH_NO, CH_NO}, {0, 0, 0}, "The upper decks", "The eye of the gate"},   // AREA_14_ENEMY_03: Jailer Oni, Sentry
    // ---- Edo Castle, the last climb: Everything the castle has left, one kind to a wing: ninjas of the oni in the white wing, the dead in the women's quarters, tengu and rats further in, and Yasha only twice, on the last stairs.
    {62, 573270, 86014, 4146, 61293, {PN_SKELETON_WARRIOR, PN_SKELETON_WARRIOR, CH_NO}, {0, 0, 0}, "The white wing", "They were his men"},   // WHITE_04: Aberrant Soldier
    {62, 579036, 87488, 3593, 59020, {PN_NINJA_YOKI, CH_NO, CH_NO}, {597530u, 0, 0}, "The white wing", "The quick pair"},   // WHITE_05: Ninja Yoki
    {62, 574345, 87007, 3609, 63195, {PN_SKELETON_WARRIOR, PN_SKELETON_WARRIOR, CH_NO}, {0, 0, 0}, "The white wing", "The captain of the wing"},   // WHITE_10: Magatsu Warrior
    {62, 574246, 81838, 3017, 78769, {PN_SKELETON_WARRIOR, CH_NO, CH_NO}, {328716u, 0, 0}, "The women's quarters, outer rooms", "Two in the garden"},   // OOKU_BIGINNING07: Skeleton Warrior
    {62, 575276, 87447, 4604, 83581, {PN_NINJA_YOKI, PN_NINJA_YOKI, CH_NO}, {0, 0, 0}, "The women's quarters, outer rooms", "Round the jailer, fast"},   // OOKU_BIGINNING09: Jailer Oni
    {62, 574212, 83213, 5399, 84580, {PN_SKELETON_WARRIOR, CH_NO, CH_NO}, {831642u, 0, 0}, "The women's quarters, outer rooms", "The dead on the stairs"},   // OOKU_BIGINNING10: Jailer Oni, Skeleton Warrior
    {62, 577178, 83907, 4810, 87132, {PN_DWELLER, PN_DWELLER, CH_NO}, {0, 0, 0}, "The women's quarters, outer rooms", "Rats in the pantry"},   // OOKU_BIGINNING13: Jailer Oni
    {62, 575306, 80279, 6749, 94422, {PN_THORNED_GAKI, PN_THORNED_GAKI, CH_NO}, {83158u, 83158u, 0}, "The inner rooms", "The pack on the mats"},   // OOKU_MIDDLE05: Thorned Gaki
    {62, 578449, 77168, 6997, 92699, {PN_KYOKOTSU, CH_NO, CH_NO}, {536709u, 0, 0}, "The inner rooms", "Bones answer bones"},   // OOKU_MIDDLE06: Grudge Spirit, Kyokotsu, Oni-bi
    {62, 572664, 78779, 7353, 95587, {PN_KARASU_TENGU, CH_NO, CH_NO}, {970966u, 0, 0}, "The inner rooms", "Two in the wind"},   // OOKU_MIDDLE04: Karasu Tengu, Oni-bi
    {62, 575464, 74254, 7006, 95120, {PN_MAGATSU_WARRIOR, CH_NO, CH_NO}, {0, 0, 0}, "The inner rooms", "The captain in the lights"},   // OOKU_MIDDLE09: Oni-bi, Skeleton Warrior
    {62, 578443, 78636, 7513, 99122, {PN_ABERRANT_SOLDIER, CH_NO, CH_NO}, {0, 0, 0}, "The inner rooms", "The last servant"},   // OOKU_FINAL01: Jailer Oni
    {62, 579088, 75216, 7523, 100522, {PN_SKELETON_WARRIOR, PN_SKELETON_WARRIOR, CH_NO}, {328716u, 328716u, 0}, "The inner rooms", "The dead of the passage"},   // OOKU_FINAL04: Jailer Oni
    {62, 571342, 75006, 7997, 103985, {PN_MAGATSU_WARRIOR, CH_NO, CH_NO}, {0, 0, 0}, "The inner rooms", "The captain and the thunder"},   // OOKU_FINAL10: Raiju, Skeleton Warrior
    {62, 576287, 76451, 8174, 102644, {PN_YASHA, CH_NO, CH_NO}, {0, 0, 0}, "The inner rooms", "The guard of the last stair"},   // OOKU_FINAL11: Skeleton Warrior
    {62, 576682, 81187, 9508, 106214, {PN_SKELETON_WARRIOR, PN_SKELETON_WARRIOR, CH_NO}, {0, 0, 0}, "The gate of the keep", "The captain of the gate"},   // TOWER_GATE05: Magatsu Warrior
    {62, 575694, 84225, 9946, 103152, {PN_ABERRANT_SOLDIER, CH_NO, CH_NO}, {304704u, 0, 0}, "The gate of the keep", "One squad, one batch"},   // TOWER_GATE02: Aberrant Soldier, Skeleton Warrior, Yagyo Soldier
    {62, 570802, 86569, 9494, 105180, {PN_NINJA_YOKI, CH_NO, CH_NO}, {597530u, 0, 0}, "The gate of the keep", "The quick pair again"},   // TOWER_GATE04: Ninja Yoki
    {62, 577366, 83694, 16143, 115835, {PN_SKELETON_WARRIOR, CH_NO, CH_NO}, {328716u, 0, 0}, "The keep", "The dead under the roof"},   // TOWER_3F03: Jailer Oni, Skeleton Warrior
    {62, 579086, 82290, 17109, 115679, {PN_DWELLER, CH_NO, CH_NO}, {534403u, 0, 0}, "The keep", "Two in the beams"},   // TOWER_3F08: Dweller
    {62, 578574, 84070, 17558, 118080, {PN_YASHA, PN_NINJA_YOKI, CH_NO}, {0, 0, 0}, "The keep", "The warlord and his runner"},   // TOWER_3F06: Jailer Oni
};

// run_cards_icons_calc.h - the small pictures of a choice (run_cards_draw.h): shapes in a box of 100 x 100, and which one a card has. Pure data, no drawing.
// A shape is a row of words: f = fill, s N = a line N wide, F / S N = the same but cut out; then M x y, L x y, C (6), Q (4), Z, O cx cy r; T n = everything after it turned
// by n degrees round the middle. All places are absolute. common/tests/run_cards_icons_test.cpp reads every one of them.
#pragma once
#include <cstring>

namespace n3run {

enum PickIcon : int {
    kIcNone = 0,
    // the 16 weapons, in the order of the weapon numbers (run_cards_table_calc.h PickCard::weapon)
    kIcSpear, kIcSword, kIcGlaive, kIcDuals, kIcAxe, kIcOdachi, kIcFists, kIcHoko, kIcNinjato, kIcNinjaDuals, kIcKusari, kIcTonfa, kIcHatchets, kIcStaff, kIcTalons, kIcNinjaHoko,
    kIcHeart, kIcDrop, kIcShield, kIcBroken, kIcUp, kIcDown, kIcSkull, kIcMask, kIcDice, kIcScroll, kIcClock, kIcSwap, kIcMoon, kIcWaves, kIcWind, kIcFlame, kIcBolt, kIcWater, kIcSnow, kIcPoison,
    kIcCannon, kIcClub, kIcStar, kIcKunai, kIcSpikes, kIcTrap, kIcSlow, kIcFast, kIcPouch, kIcCup, kIcPulse, kIcCore, kIcPaw, kIcEye, kIcFang, kIcCoins, kIcHelm, kIcChest, kIcGlove, kIcBelt, kIcBoot,
    kIcLeave, kIcGate, kIcFist, kIcIcons
};
inline int PickWeaponIcon(int weapon) { return weapon >= 0 && weapon < 16 ? kIcSpear + weapon : kIcNone; }
inline const char* PickIconShape(int i) {
    static const char* const k[kIcIcons] = {
        "",
        "s 7 M 12 88 L 64 36 f M 56 28 L 94 6 L 72 44 Z",
        "f M 34 62 Q 66 42 84 8 Q 88 8 90 12 Q 76 52 42 72 Z s 7 M 27 55 L 48 80 M 34 71 L 14 90",
        "s 7 M 10 92 L 58 42 f M 50 48 Q 50 12 94 6 Q 98 44 62 60 Q 76 40 78 24 Q 60 28 50 48 Z",
        "f M 14 8 L 24 8 L 74 64 L 64 72 Z M 86 8 L 76 8 L 26 64 L 36 72 Z s 7 M 60 80 L 82 60 M 40 80 L 18 60 M 74 72 L 88 88 M 26 72 L 12 88",
        "s 7 M 26 92 L 62 14 f M 52 12 L 74 22 Q 96 34 90 62 Q 74 44 44 46 Z",
        "f M 24 70 Q 66 46 88 6 L 92 52 L 34 80 Z s 7 M 20 62 L 40 86 M 28 76 L 10 92",
        "f M 20 36 Q 20 24 32 24 L 72 24 Q 84 24 84 38 L 84 58 Q 84 80 62 80 L 42 80 Q 20 80 20 58 Z S 5 M 36 26 L 36 48 M 52 26 L 52 48 M 68 26 L 68 48",
        "f M 50 6 L 84 20 L 84 48 Q 84 78 50 94 Q 16 78 16 48 L 16 20 Z S 7 M 50 22 L 50 78 M 30 42 L 70 42",
        "f M 82 6 L 92 8 L 92 18 L 44 68 L 32 56 Z s 7 M 24 50 L 50 76 M 34 66 L 12 88",
        "f M 58 4 L 68 8 L 36 50 L 26 42 Z M 86 28 L 96 32 L 64 74 L 54 66 Z s 6 M 18 36 L 42 56 M 28 48 L 12 68 M 46 60 L 70 80 M 56 72 L 40 92",
        "s 7 M 30 92 L 42 28 f M 34 34 Q 40 4 92 14 Q 62 20 48 38 Z s 4 O 46 88 5 O 57 83 5 O 67 77 5 f O 84 64 11",
        "s 12 M 30 12 L 30 88 M 70 12 L 70 88 s 9 M 30 34 L 50 34 M 70 66 L 50 66",
        "s 7 M 22 90 L 48 26 M 78 90 L 52 26 f M 42 16 L 8 26 Q 8 48 26 52 L 48 30 Z M 58 16 L 92 26 Q 92 48 74 52 L 52 30 Z",
        "s 10 M 10 90 L 32 68 M 41 59 L 59 41 M 68 32 L 90 10 s 4 M 32 68 L 41 59 M 59 41 L 68 32",
        "s 9 M 22 86 Q 18 42 42 10 M 46 90 Q 42 48 64 18 M 70 90 Q 68 56 88 30",
        "s 6 O 46 54 34 f O 46 54 12 s 7 M 60 40 L 86 14 f M 80 6 L 96 4 L 94 20 Z",
        "f M 50 90 Q 8 58 12 34 Q 18 12 38 16 Q 46 18 50 28 Q 54 18 62 16 Q 82 12 88 34 Q 92 58 50 90 Z",
        "f M 50 6 Q 18 46 18 65 C 18 83 32 97 50 97 C 68 97 82 83 82 65 Q 82 46 50 6 Z S 6 M 33 64 Q 34 78 48 82",
        "f M 50 6 L 86 20 L 86 48 Q 86 78 50 94 Q 14 78 14 48 L 14 20 Z F M 50 20 L 50 80 Q 72 68 73 46 L 73 29 Z",
        "f M 50 6 L 86 20 L 86 48 Q 86 78 50 94 Q 14 78 14 48 L 14 20 Z S 7 M 58 6 L 42 34 L 60 50 L 44 70 L 52 96",
        "f M 50 6 L 90 48 L 66 48 L 66 92 L 34 92 L 34 48 L 10 48 Z",
        "f M 50 94 L 90 52 L 66 52 L 66 8 L 34 8 L 34 52 L 10 52 Z",
        "f M 50 6 C 22 6 10 26 12 46 Q 14 58 26 64 L 28 82 Q 30 92 40 92 L 60 92 Q 70 92 72 82 L 74 64 Q 86 58 88 46 C 90 26 78 6 50 6 Z F O 34 44 9 O 66 44 9 M 50 56 L 57 68 L 43 68 Z",
        "f M 12 18 Q 50 34 88 18 Q 92 62 50 94 Q 8 62 12 18 Z F M 24 42 Q 36 34 44 46 Q 32 52 24 42 Z M 76 42 Q 64 34 56 46 Q 68 52 76 42 Z M 34 68 Q 50 78 66 68 Q 50 60 34 68 Z",
        "s 7 M 22 14 L 78 14 Q 86 14 86 22 L 86 78 Q 86 86 78 86 L 22 86 Q 14 86 14 78 L 14 22 Q 14 14 22 14 Z f O 34 34 7 O 66 66 7 O 50 50 7 O 66 34 7 O 34 66 7",
        "f M 20 18 L 80 18 L 80 82 L 20 82 Z S 5 M 34 36 L 66 36 M 34 50 L 66 50 M 34 64 L 54 64 s 9 M 12 14 L 88 14 M 12 86 L 88 86",
        "s 7 O 50 50 40 M 50 24 L 50 52 L 68 62",
        "s 8 M 14 34 L 80 34 M 62 16 L 82 34 L 62 52 M 86 68 L 20 68 M 38 50 L 18 68 L 38 86",
        "f M 62 8 C 20 10 8 46 22 70 C 36 94 72 96 88 72 C 58 82 36 44 62 8 Z",
        "s 7 M 8 32 Q 22 14 36 32 Q 50 50 64 32 Q 78 14 92 32 M 8 54 Q 22 36 36 54 Q 50 72 64 54 Q 78 36 92 54 M 8 76 Q 22 58 36 76 Q 50 94 64 76 Q 78 58 92 76",
        "s 7 M 8 38 L 62 38 Q 80 38 80 24 Q 78 12 66 12 Q 56 13 56 23 M 8 56 L 80 56 Q 94 58 92 72 Q 89 83 76 81 M 8 74 L 48 74 Q 60 76 58 86",
        "f M 54 4 Q 60 26 74 38 Q 90 54 84 72 Q 76 94 50 95 Q 22 94 16 70 Q 12 50 30 36 Q 32 48 40 50 Q 36 24 54 4 Z F M 52 50 Q 66 64 64 76 Q 60 88 50 88 Q 38 86 38 74 Q 40 62 52 50 Z",
        "f M 56 4 L 22 54 L 44 54 L 36 96 L 78 40 L 54 40 Z",
        "f M 50 6 Q 18 46 18 65 C 18 83 32 97 50 97 C 68 97 82 83 82 65 Q 82 46 50 6 Z S 5 M 28 62 Q 39 52 50 62 Q 61 72 72 62 M 32 78 Q 41 68 50 78 Q 59 88 68 78",
        "s 6 M 50 8 L 50 92 M 14 29 L 86 71 M 86 29 L 14 71 M 38 14 L 50 26 L 62 14 M 38 86 L 50 74 L 62 86",
        "f M 40 6 L 60 6 L 60 34 L 86 78 Q 90 92 76 94 L 24 94 Q 10 92 14 78 L 40 34 Z F O 42 74 6 O 60 66 5 O 56 82 4 s 8 M 34 7 L 66 7",
        "T -24 f M 14 32 L 76 32 L 88 27 L 88 63 L 76 58 L 14 58 Q 5 45 14 32 Z S 4 M 42 30 L 49 41 L 42 47 L 51 60 T 0 F O 40 74 23 s 6 O 40 74 17 s 4 M 40 59 L 40 89 M 25 74 L 55 74",
        "T 42 f M 37 4 L 63 4 L 67 58 L 57 64 L 57 92 Q 50 100 43 92 L 43 64 L 33 58 Z F O 45 16 3.6 O 56 16 3.6 O 44 30 3.6 O 57 30 3.6 O 43 44 3.6 O 58 44 3.6",
        "f M 50 4 L 62 38 L 96 50 L 62 62 L 50 96 L 38 62 L 4 50 L 38 38 Z F O 50 50 8",
        "T 45 f M 50 2 L 64 40 L 54 54 L 54 72 L 46 72 L 46 54 L 36 40 Z s 6 O 50 84 10",
        "f M 6 88 L 24 36 L 42 88 Z M 32 88 L 52 16 L 72 88 Z M 60 88 L 78 42 L 95 88 Z",
        "s 7 M 10 88 L 90 88 M 22 88 L 30 74 L 70 74 L 78 88 f M 52 10 Q 56 26 66 36 Q 74 50 66 66 L 34 66 Q 26 50 38 36 Q 40 44 45 46 Q 42 26 52 10 Z",
        "s 7 M 22 8 L 78 8 M 22 92 L 78 92 M 28 8 Q 28 36 50 50 Q 72 64 72 92 M 72 8 Q 72 36 50 50 Q 28 64 28 92 f M 36 88 Q 42 70 50 66 Q 58 70 64 88 Z",
        "f M 10 14 L 34 14 L 62 50 L 34 86 L 10 86 L 38 50 Z M 46 14 L 66 14 L 94 50 L 66 86 L 46 86 L 74 50 Z",
        "f M 34 30 L 66 30 Q 92 56 84 80 Q 80 94 64 94 L 36 94 Q 20 94 16 80 Q 8 56 34 30 Z M 30 8 Q 50 18 70 8 L 64 22 L 36 22 Z",
        "f M 12 40 L 88 40 Q 86 74 60 82 L 60 90 L 40 90 L 40 82 Q 14 74 12 40 Z s 5 M 36 28 Q 28 18 38 8 M 54 28 Q 46 18 56 8 M 72 28 Q 64 18 74 8",
        "f O 50 50 12 s 6 O 50 50 26 s 4 O 50 50 42",
        "f M 52 8 C 84 6 98 38 84 62 C 72 86 40 96 14 88 C 34 84 46 74 48 62 C 24 62 16 44 22 30 C 26 18 38 9 52 8 Z F O 50 34 9",
        "f M 50 46 Q 78 60 76 80 Q 70 92 50 84 Q 30 92 24 80 Q 22 60 50 46 Z O 18 46 10 O 38 24 11 O 62 24 11 O 82 46 10",
        "f M 4 50 Q 50 2 96 50 Q 50 98 4 50 Z F O 50 50 21 f O 50 50 11",
        "f M 10 12 Q 50 30 90 12 L 90 28 L 80 30 L 72 70 L 62 34 Q 50 36 38 34 L 28 70 L 20 30 L 10 28 Z M 44 60 Q 50 70 56 60 Q 66 84 50 90 Q 34 84 44 60 Z",
        "s 7 O 40 36 27 f O 40 36 9 F O 64 66 31 s 7 O 64 66 25 f O 64 66 8",
        "f M 14 62 Q 12 18 50 18 Q 88 18 86 62 L 96 78 L 72 72 L 72 58 L 28 58 L 28 72 L 4 78 Z s 8 M 50 20 L 30 4 M 50 20 L 70 4",
        "f M 30 10 L 42 20 L 58 20 L 70 10 L 94 28 L 82 46 L 78 42 L 80 92 L 20 92 L 22 42 L 18 46 L 6 28 Z S 5 M 24 58 L 76 58 M 24 74 L 76 74 M 50 24 L 50 90",
        "f M 28 94 L 28 60 L 14 42 Q 14 32 24 36 L 32 46 L 32 14 Q 38 8 43 14 L 43 8 Q 49 2 54 8 L 54 14 Q 60 8 65 14 L 65 22 Q 71 16 76 22 L 76 60 L 70 94 Z S 5 M 28 76 L 74 76",
        "f M 8 14 L 92 14 L 92 30 L 8 30 Z M 14 36 L 46 36 L 42 92 L 8 84 Z M 86 36 L 54 36 L 58 92 L 92 84 Z",
        "f M 34 6 L 64 6 L 62 58 L 90 74 Q 96 92 84 92 L 30 92 Z S 5 M 34 30 L 64 30 M 32 48 L 64 48",
        "s 10 M 22 22 L 78 78 M 78 22 L 22 78",
        "s 8 M 8 26 Q 50 10 92 26 M 18 46 L 82 46 M 28 26 L 28 94 M 72 26 L 72 94",
        "f M 24 40 Q 24 28 36 28 L 70 28 Q 82 28 82 42 L 82 58 Q 82 76 66 78 L 66 96 L 34 96 L 34 78 Q 22 72 22 56 Z S 5 M 38 30 L 38 50 M 53 30 L 53 50 M 68 30 L 68 50 s 5 M 50 4 L 50 18 M 20 10 L 28 22 M 80 10 L 72 22",
    };
    return k[i > 0 && i < kIcIcons ? i : 0];
}
struct PickIconOf { const char* key; int icon; };
inline const PickIconOf* PickIconTable(int* n) {
    static const PickIconOf k[] = {
        {"kibreaker", kIcBroken}, {"sharpedge", kIcSword}, {"ironskin", kIcShield}, {"livingpulse", kIcPulse}, {"deepbreath", kIcWind}, {"firmguard", kIcShield}, {"burstmaster", kIcFist},
        {"lifethief", kIcDrop}, {"heavyair", kIcSlow}, {"readyarts", kIcScroll}, {"openstance", kIcDuals}, {"glasscannon", kIcCannon}, {"bloodbargain", kIcDrop}, {"thinblood", kIcDrop},
        {"allornothing", kIcCoins}, {"nohealing", kIcLeave}, {"fasterfoe", kIcFast}, {"thickhide", kIcHeart}, {"heavyblows", kIcClub}, {"shortbreath", kIcWind}, {"relentless", kIcFang},
        {"snowball", kIcSnow}, {"curseeater", kIcFang}, {"deathsbargain", kIcSkull}, {"perfectionist", kIcEye}, {"twofaces", kIcMask}, {"sealedscroll", kIcScroll}, {"drunkenmonk", kIcCup},
        {"badmedicine", kIcPoison}, {"lonewolf", kIcPaw}, {"fastforward", kIcFast}, {"tides", kIcWaves}, {"loadeddice", kIcDice}, {"paperdoll", kIcScroll}, {"brokenmask", kIcMask}, {"doomclock", kIcClock},
        {"twinsouls", kIcCore}, {"married", kIcOdachi}, {"dulledge", kIcSword}, {"numbhands", kIcGlove}, {"nevertwice", kIcSwap}, {"thousandcuts", kIcTalons}, {"forbiddenart", kIcScroll}, {"bloodarts", kIcDrop},
        {"threemasks", kIcMask}, {"hungrycore", kIcCore}, {"endlesspouch", kIcPouch}, {"roninsvow", kIcOdachi}, {"shadowsvow", kIcStar}, {"restless", kIcSwap}, {"whirlwind", kIcWind},
        {"lastsamurai", kIcOdachi}, {"eclipse", kIcMoon}, {"hungryghost", kIcFang},
        {"secondskin", kIcShield}, {"braceswarm", kIcShield}, {"stoicguard", kIcShield},
        {"shatter", kIcBroken}, {"windtaker", kIcWind}, {"heavyhands", kIcFist},
        {"deeproots", kIcHeart}, {"bloodfeast", kIcHeart}, {"titansheart", kIcHeart},
        {"yokaiecho", kIcCore}, {"soulharvest", kIcCore}, {"corefury", kIcCore},
        {"spiritstart", kIcStar}, {"spiritpulse", kIcPulse}, {"spiritwell", kIcFlame}, {"spiritkill", kIcStar}, {"glasscrown", kIcSkull},
        // the trainings of My build
        {"t_arts", kIcScroll}, {"t_killki", kIcWind}, {"t_killheal", kIcHeart}, {"t_crowd", kIcSkull}, {"t_first", kIcFist}, {"t_swap", kIcSwap}, {"t_low", kIcFang}, {"t_ki", kIcPulse},
    };
    if (n) *n = (int)(sizeof k / sizeof *k);
    return k;
}
inline int PickIconFor(const char* key, int weapon) {  // a card's; the signature of a weapon shows the weapon
    if (weapon >= 0) return PickWeaponIcon(weapon);
    int n; const PickIconOf* const k = PickIconTable(&n);
    for (int i = 0; i < n; ++i) if (!std::strcmp(k[i].key, key)) return k[i].icon;
    return kIcNone;
}

}  // namespace n3run

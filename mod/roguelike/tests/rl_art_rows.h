// rl_art_rows.h - the game's own rows (its skill table) of the 48 Martial Arts of the mode, in the order of ArtAt: weapon number, button, stances High / Mid / Low, Ninja. For the tests.
#pragma once
struct ArtRowReal { int weapon, button; uint8_t page[4]; };
static const ArtRowReal kArtRows[48] = {
    {4, 3, {1, 1, 1, 0}},  // Twisting Spear
    {4, 5, {1, 0, 0, 0}},  // Water Wheel
    {4, 35, {0, 0, 1, 0}},  // Flying Monkey
    {0, 3, {1, 1, 1, 0}},  // Sword Ki
    {0, 29, {1, 1, 1, 0}},  // Thunder Strike
    {0, 40, {1, 0, 1, 0}},  // Heaven Flash
    {10, 5, {0, 0, 1, 0}},  // Skyward Blade
    {10, 3, {1, 0, 0, 0}},  // Infinite Retribution
    {10, 40, {0, 0, 1, 0}},  // Sickle Spin
    {2, 40, {0, 0, 1, 0}},  // Twin Dragons
    {2, 5, {0, 1, 1, 0}},  // God of Wind
    {2, 49, {0, 1, 0, 0}},  // Piercing Wheel
    {5, 3, {1, 1, 1, 0}},  // Rampage
    {5, 3, {1, 1, 1, 0}},  // Rumbling Earth
    {5, 40, {0, 1, 0, 0}},  // Spirit Storm
    {7, 3, {1, 1, 0, 0}},  // Swirling Snow
    {7, 24, {1, 1, 1, 0}},  // Crashing Waves
    {7, 5, {1, 0, 0, 0}},  // Twin Moons
    {12, 6, {1, 1, 0, 0}},  // Battering Ram
    {12, 49, {1, 1, 1, 0}},  // Wolf Claw
    {12, 14, {0, 0, 1, 0}},  // Ocean Zephyr
    {14, 3, {1, 0, 0, 0}},  // Bamboo Split
    {14, 3, {0, 1, 1, 0}},  // Guard Punch
    {14, 3, {1, 1, 1, 0}},  // Thunder Roar
    {1, 53, {0, 0, 0, 1}},  // Sky Rift
    {1, 40, {0, 0, 0, 1}},  // Wagon Kick
    {1, 54, {0, 0, 0, 1}},  // Falcon Kick
    {3, 40, {0, 0, 0, 1}},  // Cloudsplitter
    {3, 49, {0, 0, 0, 1}},  // Wave Slash
    {3, 40, {0, 0, 0, 1}},  // Sudden Strike
    {6, 24, {0, 0, 0, 1}},  // Reedcutter
    {6, 36, {0, 0, 0, 1}},  // Whirlwind
    {6, 6, {0, 0, 0, 1}},  // Serpent Strike
    {8, 60, {0, 0, 0, 1}},  // Demon Dance
    {8, 3, {0, 0, 0, 1}},  // Storm of Strikes
    {8, 40, {0, 0, 0, 1}},  // Mountain Breaker
    {9, 40, {0, 0, 0, 1}},  // Dual Hawks
    {9, 5, {0, 0, 0, 1}},  // Mountain Hawk
    {9, 40, {0, 0, 0, 1}},  // Scaling Waterfall
    {11, 40, {0, 0, 0, 1}},  // Orion's Belt
    {11, 40, {0, 0, 0, 1}},  // Falcon Strike
    {11, 5, {0, 0, 0, 1}},  // Fill the Void
    {13, 6, {0, 0, 0, 1}},  // Mist Slash
    {13, 49, {0, 0, 0, 1}},  // Flying Buck
    {13, 24, {0, 0, 0, 1}},  // Dragonfly Reversal
    {15, 6, {0, 0, 0, 1}},  // Bedrock Breaker
    {15, 6, {0, 0, 0, 1}},  // Roaring Tremor
    {15, 5, {0, 0, 0, 1}},  // Slashing Butterfly
};
inline rl::Combos TestCombos(int show) {  // 1 = a PlayStation controller, 2 = Xbox, 3 = a keyboard with the longest names
    static const char* const k[3][rl::kKeyActs] = {{"Triangle", "Square", "Circle", "L1", "Forward + Triangle", "Back + Triangle", "R1"}, {"Y", "X", "B", "LB", "Forward + Y", "Back + Y", "RB"},
        {"Right Click", "Left Click", "Space", "F", "E + Left Click", "E + Right Click", "Left Shift"}};
    rl::ArtSpot s[48]; rl::Keys key; rl::Combos c;
    for (int i = 0; i < 48; ++i) { s[i].button = (uint16_t)kArtRows[i].button; for (int p = 0; p < 4; ++p) s[i].page[p] = kArtRows[i].page[p]; }
    for (int i = 0; i < rl::kKeyActs; ++i) snprintf(key.of[i], sizeof key.of[i], "%s", k[show - 1][i]);
    rl::CombosFill(s, key, &c);
    return c;
}

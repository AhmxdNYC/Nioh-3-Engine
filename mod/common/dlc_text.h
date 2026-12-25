// dlc_text.h - why a boss is not offered, in one place (C and C++, no game access). Rules: dlc_read.h and boss_catalog.h.
#ifndef N3_DLC_TEXT_H
#define N3_DLC_TEXT_H
#define N3_ERA_MISSING (-2)  // the running game's mission table was read and has no such mission (-1 = could not be read)
#define N3_WHY_BUY "Buy DLC support Team Ninja!"
#define N3_WHY_NOT_IN_GAME "Not in this game version"
enum { N3_BLOCK_NONE = 0, N3_BLOCK_NOT_OWNED = 1, N3_BLOCK_NOT_IN_GAME = 2 };
static inline const char* N3BlockWhy(int block) { return block == N3_BLOCK_NOT_IN_GAME ? N3_WHY_NOT_IN_GAME : block ? N3_WHY_BUY : ""; }
// The Battlefield of Carnage is DLC2 content; floor 5 and up need both DLCs, the game's own rule. FAIL-CLOSED: starting it needs ownership CONFIRMED (1),
// -1 = the game's DLC check could not be read. 0 = allowed.
static inline const char* N3CarnageDlcWhy(int floor, int owns8, int owns9) {
    if (owns9 == 0) return "Battlefield of Carnage needs the DLC2 Bloody Insurrection";
    if (owns9 != 1) return "can't confirm DLC2 ownership right now (the game's DLC check could not be read); nothing started";
    if (floor >= 5 && owns8 == 0) return "floor 5 and up need both DLCs (the game's own rule)";
    if (floor >= 5 && owns8 != 1) return "can't confirm DLC1 ownership right now (floor 5 and up need both DLCs); nothing started";
    return 0;
}
#endif

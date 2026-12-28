// boss_rhythm.h - Boss Rush's way of fighting, the boss rhythm: its one name, its one beta text, and a boss without it. Boss Rush, One boss, Roguelike and Boss Practice
// all take both from here. Default has none of it. When it is no beta any more, only this file changes. Pure; tests/boss_rhythm_test.cpp.
#pragma once
#include "bossrush_difficulty_calc.h"

namespace rhythm {
constexpr const char* kName = "Boss rhythm (Beta)";       // the row of the menu
constexpr const char* kShort = "Rhythm (Beta)";           // HUD, end card, records
constexpr const char* kNote = "Boss rhythm (Beta): still being tuned.";  // the dim line under a difficulty that always has it
#define N3_RHYTHM_BETA "Beta: still being tuned. "        // how its help begins; each mode adds its own sentence
constexpr const char* kHelp = N3_RHYTHM_BETA "Bosses fight in Boss Rush's rhythm: faster and slower stretches with openings to use. Default has none of it.";

// Without it a difficulty only sets damage, health and one speed that stays the same all the time
constexpr int kSpeed[4] = {100, 103, 106, 110};           // Default .. Nightmare, %
inline bool Has(bool on, int tier) { return on && tier > 0; }  // is there anything of it in this fight
inline int SpeedOf(int tier) { return kSpeed[tier < 0 ? 0 : tier > 3 ? 3 : tier]; }
// c as the difficulty made it (brush::BuildRushCfg) -> the game's own moves and choices: no stretches, no pauses, no attacks left early, the game's own Ki.
inline void Off(N3RushCfg& c, int speedPct) {
    c.basePct = speedPct; c.chancePct = c.enrageHpPct = c.enrageAddPct = 0; c.fastW = c.slowW = c.odW = c.tempoW = 0;
    c.recoveryPct = 100; c.cancelChancePct = 100; c.cancelCdMs = 0; c.kiPct = 100;
    c.gapOften = c.gapLen = c.sectionLen = c.attackPace = c.cancelTwice = c.cancelInside = 0;
    N3RushSanitize(&c); c.on = 1;
}
inline N3RushCfg CfgOf(int tier, bool on, uint32_t seed) {  // one of the four difficulties, with or without it
    N3RushCfg c = brush::BuildRushCfg(brush::DiffMods(tier), 0, seed);
    if (!on) Off(c, SpeedOf(tier));
    return c;
}
}  // namespace rhythm

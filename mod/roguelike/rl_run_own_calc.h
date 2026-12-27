// rl_run_own_calc.h - Roguelike: how a run with the player's own character ("My build") begins. Everything after that is rl_run_calc.h, which includes this file at its end.
// Pure; tests: tests/rl_content_test.cpp, rl_sim_test.cpp.
#pragma once

namespace rl {

// "My build": nothing is handed out and nothing taken away. level, stat: what he has; the first room is at his own level
constexpr int kLevelMost = 999;  // the Combat tool takes no higher level
constexpr int kOwnLevelPlus = 0;  // the one number to tune how strong the first room is against him
inline bool RunStartOwn(Run& r, int code, const n3run::PickOwn& own, int level, const int stat[kStats], int levelCap = 0, int power = -1) {
    r = Run{};
    if (code < 1 || code > kCodeMax || level < 1) return false;
    r.code = code; r.cls = kMine; r.levelCap = levelCap; r.own = own;
    r.first = level + kOwnLevelPlus < 1 ? 1 : level + kOwnLevelPlus;
    if (r.first > kLevelMost) r.first = kLevelMost;
    if (levelCap > 0 && r.first > levelCap) r.levelCap = r.first;  // he is above the end of the usual climb: his level from the first room on, and only health and damage grow
    for (int s = 0; s < kStats; ++s) r.stat[s] = stat[s];
    r.power = power >= 0 && power < kPowers ? power : -1; r.powerRank = r.power >= 0;
    r.phase = kPhDoors;
    return RunDoors(r);
}

}  // namespace rl

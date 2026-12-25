// rl_mind_calc.h - Roguelike: how the enemies of a full run fight (service "runmind"): how many attack at once, how often. Pure: tests/rl_driver_calc_test.cpp.
// At once: AttackersOf (rl_hard_calc.h), 3 to 5; from 8 enemies on one more, never above 5 either.
// The attack rate and the speed of the room share one budget of 25 %, so both never grow at the same time; it is used from Demon or from the third act on.
#pragma once
#include "../shared/abi/runmind_abi.h"
#include "rl_rooms_calc.h"
#include "rl_hard_calc.h"
namespace rl {
constexpr int kMindMost = 5, kMindRate = 25;
inline N3RunMind MindOf(int tier, int loop, int speedPct) {  // loop from 0; speedPct: of the room's enemies, 0 = no room yet
    const auto top = [](int v) { return v > kMindMost ? kMindMost : v; };
    const bool hard = tier >= 2 || loop >= 2; const int fast = speedPct > 100 ? speedPct - 100 : 0;
    N3RunMind m{}; m.size = sizeof m; m.on = 1;
    m.attackers = top(AttackersOf(loop, tier)); m.attackersBig = top(m.attackers + 1);
    m.ratePct = hard && fast < kMindRate ? 100 + kMindRate - fast : 100;
    return m;
}
inline const char* MindWhyNot(int state) {  // for the log, nullptr = it works
    return state >= N3RM_READY ? nullptr : state == N3RM_CANNOT ? "no, Enemy AI cannot do it on this game version: normal enemies" : "no, the Enemy AI mod is not on: normal enemies";
}
}  // namespace rl

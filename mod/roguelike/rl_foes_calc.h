// rl_foes_calc.h - Roguelike: what an enemy is, the eight of the first version, and how many fit into a room. Pure. The kinds of the wave fights: rl_ambush_calc.h,
// which also has FoeAt for all of them together. The same rows as rl_enemies.tsv (sources and proof there); tests/rl_content_test.cpp compares the two.
#pragma once
#include "rl_classes_calc.h"

namespace rl {

enum Role : int { kRusher = 0, kFighter, kRanged, kHeavy, kRoles };
struct Foe { uint32_t chr; const char* name; int role; int threat; int hp; int proof; };
constexpr int kFoes = 8;
inline const Foe& FirstFoeAt(int i) {
    static const Foe k[kFoes] = {
        {448668, "Gaki", kRusher, 1, 600, kSeenLive}, {629808, "Thorned Gaki", kRusher, 1, 1000, kSeenLive},
        {884683, "Outlaw", kFighter, 2, 1060, kSeenLive}, {553568, "Kappa", kFighter, 2, 1800, kSeenLive},
        {226987, "Ninja", kRanged, 2, 1320, kFromTable}, {477936, "Onmyo Mage", kRanged, 2, 960, kSeenLive},
        {999088, "Yoki", kHeavy, 4, 3400, kSeenLive}, {482715, "One-eyed Oni", kHeavy, 4, 3620, kFromTable},
    };
    return k[i >= 0 && i < kFoes ? i : 0];
}
constexpr int kAliveMax = 8;   // in one group. How many stand there at once: rl_hard_calc.h
constexpr int kGroupsMax = 12;

}  // namespace rl

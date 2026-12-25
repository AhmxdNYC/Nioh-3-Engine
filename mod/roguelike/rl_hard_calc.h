// rl_hard_calc.h - Roguelike: every number that makes the full run easy or hard, in one place. Change them here; tests/rl_sim_test.cpp prints what they do to a run.
// tier: the difficulty the player chose, 0 .. 3 (Default, Veteran, Demon, Nightmare). act: from 0; step: the room in it, from 0. Pure.
// The boss run and Boss Rush do not use these.
#pragma once
#include "rl_foes_calc.h"

namespace rl {
constexpr int kTierN = 4;

// ---- damage to the player, % of the game's own at that level; bosses too ----
constexpr int kDmgFirst = 120, kDmgRoom = 4, kDmgAct = 20;     // the first room on Default; more for each room of an act; more for each act. It never ends
constexpr int kDmgTier[kTierN] = {0, 20, 40, 65};              // on top. Nightmare: over 205, the boss tier's number, from act 2 on
constexpr int kHitMost[kTierN] = {70, 85, 0, 0};               // one hit of a normal enemy or an elite takes at most this % of the full health, 0 = no limit. Not in boss rooms
// ---- speed, % ----
constexpr int kSpeedAct = 2, kSpeedMost = 125;
constexpr int kSpeedTier[kTierN] = {0, 3, 6, 10};
// ---- how many attack at the same time (the Combat tool, run_attackers) ----
constexpr int kAttackers[kTierN] = {3, 3, 4, 4};
constexpr int kAttackersLate = 2, kAttackersMost = 5;          // one more from this act on
// ---- health, %: it stays the game's own. Harder comes from numbers, damage and speed, not from long health bars ----
constexpr int kHpAct = 4;

// ---- how many come in a room ----
constexpr int kFoesRoom1 = 9;                                  // the very first room
constexpr int kFoesAct1 = 14, kFoesAct1Step = 2;               // the others of act 1: 14 + 2 for each room after the second
constexpr int kFoesLater = 20, kFoesAct = 2, kFoesStep = 2;    // from act 2 on
constexpr int kFoesMost = 30;
constexpr int kFoesElite = 55;                                 // an elite room: this % of them, with the elite
constexpr int kBossHelp = 3, kBossHelpMost = 6;                // a boss calls so many at half health, one more for each act
// ---- how many of them stand there at once. Limits: the Bosses tool holds 96, the Combat tool gives 24 a level, neither the game's list of characters nor its queue of new ones
// has a fixed size (read in its code; what lies behind them is not known). Seen alive in the running game: 6 of ours, and 17 within 5 m of the player with Hennadiy1's mod
// (21 December), whose own wave fights stop at 7. Frame times with this many have not been measured. The rest waits and comes one by one ----
constexpr int kAliveWide = 12, kAliveNarrow = 8;               // in an arena with much room (rl_acts_calc.h kFitWide) / in any other
constexpr int kAliveRoom1 = 6, kAliveAct1 = 9, kAliveAct2 = 11;
// ---- waves ----
constexpr int kWaveMost = 6;                                   // so many in one wave
constexpr int kWaveSeconds = 18;                               // half of a wave is dead or so many seconds are over: the next one comes
constexpr int kWaveElite = 12;                                 // an elite does not stay alone for longer than this
// ---- who comes: what the enemies of a room cost together (Foe::threat, a weak one is 1), % of their number ----
constexpr int kThreatRoom1 = 115, kThreatAct1 = 130, kThreatLater = 145, kThreatAct = 5, kThreatMost = 170;
// ---- the wave fights of the table (rl_ambush_calc.h): behind so many % of the doors; the other doors keep the rooms made of weak ones ----
constexpr int kFightRoom1 = 60, kFightAct1 = 85, kFightLater = 90, kFightElite = 75;
constexpr int kFightThreat1 = 9, kFightThreatStep = 2;         // act 1: no fight that costs more
constexpr int kRiseAct1 = 35, kRiseLater = 60;                 // % of the elites that rise again
// ---- help between the rooms ----
constexpr int kElixirEvery = 1, kElixirElite = 2, kElixirBoss = 3;  // one after every so many normal rooms; so many after an elite and after a boss. A room has three to five times the enemies it had when it was one after every second

inline int Upto(long long v, int most) { return v > most ? most : (int)v; }
inline int TierAt(const int (&t)[kTierN], int tier) { return t[tier < 0 ? 0 : tier >= kTierN ? kTierN - 1 : tier]; }
inline int FoesIn(int act, int step, bool elite) {
    const int n = !act ? step ? kFoesAct1 + kFoesAct1Step * (step - 1) : kFoesRoom1 : Upto(kFoesLater + (long long)kFoesAct * (act - 1) + kFoesStep * step, kFoesMost);
    return elite ? n * kFoesElite / 100 : n;
}
inline int AttackersOf(int act, int tier) { return Upto(TierAt(kAttackers, tier) + (act >= kAttackersLate), kAttackersMost); }
}  // namespace rl

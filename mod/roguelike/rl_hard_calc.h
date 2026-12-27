// rl_hard_calc.h - Roguelike: every number that makes the full run easy or hard, in one place. Change them here; tests/rl_sim_test.cpp prints what they do to a run.
// tier: the difficulty the player chose, 0 .. 3 (Default, Veteran, Demon, Nightmare). act: from 0; step: the room in it, from 0. Pure.
// The boss run and Boss Rush do not use these.
#pragma once
#include "rl_foes_calc.h"

namespace rl {
constexpr int kTierN = 4;

// ---- THE CURVE: one line for each room, on Default. attackers: how many attack at the same time. damage, health: % of the game's own at that level. better: what the enemies cost
// together (Foe::threat, a weak one is 1), % of their number: more = stronger kinds. rises: % of the elites that rise again. alive: how many stand there at once. pauseMs: the next group
// comes only when the last one is dead and this long after it; 0 = in waves (kWaveSeconds). Where the elites are: TypeOf, never in the first two rooms.
struct CurveRow { int foes, attackers, damage, health, better, rises, alive, pauseMs; };
constexpr int kCurveRooms = 10;
constexpr CurveRow kCurve[kCurveRooms] = {
    // foes att  dmg   hp  better rises alive pause
    {   8,  2,  100, 100,  100,    0,   8, 3000},  // room 1: warm-up, all of them there from the start, two attack at a time
    {  10,  2,  100, 100,  100,    0,   9, 3000},  // room 2: warm-up
    {  13,  3,  130, 100,  115,   35,  10,    0},  // room 3
    {  17,  3,  162, 112,  130,   35,  11,    0},  // room 4
    {   4,  3,  174, 108,  100,    0,  11,    0},  // room 5: the boss of act 1; foes = whom he calls at half health
    {  21,  4,  186, 122,  150,   70,  11,    0},  // room 6
    {  23,  4,  194, 122,  155,   70,  11,    0},  // room 7
    {  25,  4,  202, 124,  155,   70,  11,    0},  // room 8
    {  27,  4,  210, 124,  160,   70,  11,    0},  // room 9
    {   4,  4,  216, 115,  100,    0,  11,    0},  // room 10: the boss of act 2
};
constexpr CurveRow kCurveLater = {25, 5, 232, 126, 165, 80, 12, 0};      // the first room of act 3; for a boss: 5 helpers (kBossHelp)
constexpr CurveRow kCurvePerRoom = {2, 0, 8, 0, 2, 0, 0, 0}, kCurvePerAct = {2, 0, 38, 6, 5, 5, 0, 0};  // on top, for each room of an act and for each act after that. The damage never ends
constexpr int kFoesMost = 36, kBetterMost = 200, kRisesMost = 95, kAttackersMost = 5;
// the difficulty, on top of the line: damage at the start and for each act; attackers
constexpr int kDmgTier[kTierN] = {0, 20, 40, 65}, kDmgTierAct[kTierN] = {0, 5, 12, 20};
constexpr int kAttackersTier[kTierN] = {0, 0, 1, 1};
constexpr int kHitMost[kTierN] = {70, 85, 0, 0};               // one hit of a normal enemy or an elite takes at most this % of the full health, 0 = no limit. Not in boss rooms
// ---- speed, % ----
constexpr int kSpeedAct = 2, kSpeedMost = 125;
constexpr int kSpeedTier[kTierN] = {0, 3, 6, 10};
constexpr int kWarmRooms = 2, kNoBigRooms = 3;                 // the first rooms: no rules, slow groups / no big ones
constexpr int kFoesElite = 55;                                 // an elite room: this % of them, with the elite
constexpr int kBossHelp = 3, kBossHelpMost = 6;                // from act 3 on a boss calls so many at half health, one more for each act
// How many stand there at once has limits: the Bosses tool holds 96, the Combat tool gives 24 a level, neither the game's list of characters nor its queue of new ones has a fixed
// size (read in its code; what lies behind them is not known). Seen alive in the running game: 6 of ours, and 17 within 5 m of the player with Hennadiy1's mod (21 December), whose
// own wave fights stop at 7. Frame times with this many have not been measured. The rest waits and comes one by one
constexpr int kAliveWide = 12, kAliveNarrow = 8;               // in an arena with much room (rl_acts_calc.h kFitWide) / in any other
// ---- waves ----
constexpr int kWaveMost = 6;                                   // so many in one wave
constexpr int kWaveFirst = 8;                                  // the first one: a crowd from the start
constexpr int kWaveSeconds = 18;                               // half of a wave is dead or so many seconds are over: the next one comes
constexpr int kWaveElite = 12;                                 // an elite does not stay alone for longer than this
// ---- the wave fights of the table (rl_ambush_calc.h): behind so many % of the doors; the other doors keep the rooms made of weak ones ----
constexpr int kFightRoom1 = 60, kFightAct1 = 85, kFightLater = 90, kFightElite = 75;
constexpr int kFightThreat1 = 9, kFightThreatStep = 2;         // act 1: no fight that costs more
// ---- help between the rooms ----
// nobody drops anything in a run (rl_drops.h), so what the enemies of the game would leave behind comes with the room: elixirs after a normal room, an elite, a boss; three quarters of a full load of ammo
constexpr int kElixirNormal = 1, kElixirElite = 2, kElixirBoss = 4;
inline int AmmoAfter(int full) { return (full * 3 + 3) / 4; }

inline int Upto(long long v, int most) { return v > most ? most : (int)v; }
inline int TierAt(const int (&t)[kTierN], int tier) { return t[tier < 0 ? 0 : tier >= kTierN ? kTierN - 1 : tier]; }
inline CurveRow CurveAt(int act, int step) {  // act from 0, step from 0
    if (act < 0 || step < 0) act = step = 0;
    if (act < 2) return kCurve[act * 5 + (step < 5 ? step : 4)];
    const long long a = act - 2; const CurveRow &l = kCurveLater, &r = kCurvePerRoom, &m = kCurvePerAct;
    const auto at = [&](int CurveRow::*f, int most) { return Upto(l.*f + r.*f * (long long)step + m.*f * a, most); };
    return {at(&CurveRow::foes, kFoesMost), at(&CurveRow::attackers, kAttackersMost), at(&CurveRow::damage, 100000), at(&CurveRow::health, 100000), at(&CurveRow::better, kBetterMost), at(&CurveRow::rises, kRisesMost), l.alive, 0};
}
inline int FoesIn(int act, int step, bool elite) { const int n = CurveAt(act, step).foes; return elite ? n * kFoesElite / 100 : n; }
}  // namespace rl

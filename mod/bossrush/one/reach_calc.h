// reach_calc.h - a boss no mission of the list belongs to (Row::reach), once his trip is under way: when it began, won, lost, over. Pure: numbers in, one
// answer per change out. The trip is the Trips tool's (boss_trip); its state and counters and the Bosses tool's are read by rm_reach.cpp.
// Test: bossrush/tests/reach_test.cpp.
#pragma once
#include <cstdint>
#include "../../shared/abi/trips_abi.h"

namespace reach {
constexpr uint64_t kStartMs = 60000;   // the way there is over, and no fight for this long
constexpr uint64_t kSettleMs = 3000;   // a won fight counts once no next form began for this long (as Boss Rush)
constexpr uint64_t kGoneMs = 3000;     // the player is somewhere else, or not there at all
enum State { kOff, kComing, kFighting, kOver };
enum Event { kNothing, kStarted, kNotStarted, kBossRefused, kWon, kLost, kGone };
struct In {
    int trip;                                      // N3TRIPS_ST_*, -1 = no tool
    int sessions, bossRefused, losses, refusals;   // N3TRIPS_CN_*
    uint32_t begins, ends, deaths;                 // N3_BEV_BOSSMODE_START / BOSSMODE_END / PLAYER_DIED
    bool player, loading, away;                    // away: another world, or a long way from where the fight began
};
struct Run {
    State st = kOff;
    In was = {};         // the counters when he set out, or when the fight began
    uint64_t at = 0;     // since when: no fight yet / not there
    uint64_t endAt = 0;  // a fight ended, not settled yet
    uint32_t beginsAtEnd = 0;
    bool deadBit = false;
};
inline void Begin(Run& r, const In& i) { r = Run{}; r.st = kComing; r.was = i; }
inline Event Over(Run& r, Event e, State next) { r.st = next; r.at = 0; return e; }
inline Event Step(Run& r, const In& i, uint64_t now) {
    if (r.st == kOff) return kNothing;
    const int t = i.trip > 0 ? i.trip : 0;
    const bool busy = (t & (N3TRIPS_ST_PENDING | N3TRIPS_ST_RUNNING)) != 0, dead = (t & N3TRIPS_ST_BOSS_DEAD) != 0;
    const bool deadNow = dead && !r.deadBit;
    r.deadBit = dead;
    if (i.trip < 0 || (t & N3TRIPS_ST_RETURNING)) return Over(r, kGone, kOff);
    if (r.st == kComing) {
        if (i.refusals != r.was.refusals) return Over(r, kNotStarted, kOff);
        if (i.bossRefused != r.was.bossRefused) return Over(r, kBossRefused, kOff);
        if (i.sessions != r.was.sessions) { r.was = i; r.at = 0; r.st = kFighting; return kStarted; }
        if (busy || i.loading) { r.at = 0; return kNothing; }
        if (!r.at) r.at = now ? now : 1;
        return now - r.at >= kStartMs ? Over(r, kNotStarted, kOff) : kNothing;
    }
    if (r.st == kFighting) {  // his death first: a win that settles at the same time does not count
        if (i.losses != r.was.losses || i.deaths != r.was.deaths) return Over(r, kLost, kOver);
        if (deadNow) return Over(r, kWon, kOver);
        if (i.ends != r.was.ends) { r.was.ends = i.ends; r.endAt = now ? now : 1; r.beginsAtEnd = i.begins; }
        if (r.endAt && i.begins != r.beginsAtEnd) r.endAt = 0;  // the next form
        if (r.endAt && now - r.endAt >= kSettleMs) return Over(r, kWon, kOver);
    } else if (busy) {
        return Over(r, kGone, kOff);  // the next trip
    }
    if (busy || (i.player && !i.loading && !i.away)) { r.at = 0; return kNothing; }
    if (i.loading) return kNothing;
    if (!r.at) r.at = now ? now : 1;
    return now - r.at >= kGoneMs ? Over(r, kGone, kOff) : kNothing;
}
}  // namespace reach

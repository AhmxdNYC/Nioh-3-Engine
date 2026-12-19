// bossrush_arena_calc.h - Boss Rush arena: every boss of a run is fought in the ONE arena the player picks (the "Run arena" row; default
// = the run's first boss's arena). Pure: Nioh3BossRematch/tests/boss_rush_test.cpp.
//   The player is sent there with the existing 'Train in this arena' trip (Fight now with no boss), and every boss is summoned there with
//   Training's summon (Nioh3Training_Summon), only once the player is verified in that arena (running mission + position). The arena's
//   own boss, with the player not there yet, is its own Fight now (which lands in that same arena).
//   No fallback to a boss's own arena: a failed trip, a location mismatch or a refused summon is retried once (kArenaTries attempts per
//   boss); then the run ends with "Couldn't summon <boss> in <arena>".
#pragma once
#include <cmath>
#include <cstdint>
#include <string>
#include "../rematch_core.h"

namespace brush {

constexpr int kArenaTries = 2;  // attempts per boss (the first + one retry)
// What the driver does for the next boss of the run.
enum ArenaStep : int {
    kStepFight = 0,    // the run arena's own boss, player not there yet: its Fight now (lands in the run's arena)
    kStepSummon = 1,   // Training's summon: the player is verified in the run's arena
    kStepTravel = 2,   // the 'Train in this arena' trip to the run's arena (no boss); the boss is summoned once the player is there
    kStepBlocked = 3,  // in the arena but Training cannot summon this boss now: one failed attempt (the driver retries after a pause)
    kStepFail = 4,     // out of attempts, or no way to reach the arena: the run ends
};
// fails: failed attempts for this boss. summonOk: Training's summon exports are there and CanSummon accepts this boss. bossIsArena:
// the boss of the run's arena itself. inArena: the player is verified in the run's arena now. canTravel: Boss Matches can make the trip.
inline ArenaStep NextArenaStep(int fails, bool summonOk, bool bossIsArena, bool inArena, bool canTravel) {
    if (fails >= kArenaTries) return kStepFail;
    if (!inArena) return bossIsArena ? kStepFight : canTravel ? kStepTravel : kStepFail;
    return summonOk ? kStepSummon : kStepBlocked;
}
// the end-of-run message
inline std::string SummonFailText(const std::string& boss, const std::string& arena, const char* why) {
    std::string t = "Couldn't summon " + boss + " in " + arena + "'s arena";
    if (why && *why) { t += " ("; t += why; t += ")"; }
    return t;
}

// ---- is the player in this row's arena? (the running mission is the arena's mission, and the position is in its trigger box or
// within kArenaRadiusCm of the catalogue arena point or the boss placement, height within kArenaHeightCm) ----
constexpr float kArenaRadiusCm = 5000.0f;
constexpr float kArenaHeightCm = 1500.0f;
inline bool NearPoint(const float p[3], const float q[3]) {
    const float dx = p[0] - q[0], dz = p[2] - q[2];
    return dx * dx + dz * dz <= kArenaRadiusCm * kArenaRadiusCm && std::fabs(p[1] - q[1]) <= kArenaHeightCm;
}
inline bool InRunArena(const rcore::Row& r, bool missionOk, uint32_t mission, bool posOk, const float p[3]) {
    if (!missionOk || !posOk || !r.missionId || mission != r.missionId) return false;
    return rcore::InTriggerBox(r, p) || (r.arenaOk && NearPoint(p, r.arena)) || (r.bossOk && NearPoint(p, r.boss));
}

// the trip to the run's arena (driver, UI worker): kTripWait until the player is verified there (kArrivedMs in a row), the trip was
// refused, the trip finished somewhere else (kMismatchMs after Fight now's "in the arena"), or kTripTimeoutMs passed.
enum TripResult : int { kTripWait = 0, kTripArrived = 1, kTripRefused = 2, kTripMismatch = 3, kTripTimeout = 4 };
constexpr uint64_t kArrivedMs = 1500, kMismatchMs = 3000, kTripTimeoutMs = 120000;
struct Trip {
    bool on = false;
    uint64_t at = 0, inSince = 0, doneSince = 0;
    void Start(uint64_t now) { on = true; at = now; inSince = doneSince = 0; }
    // refused: the request was refused; inArena: the verified location now; tripDone: Fight now reports the arena-only trip in the arena
    TripResult Step(bool refused, bool inArena, bool tripDone, uint64_t now) {
        if (!on) return kTripWait;
        TripResult res = kTripWait;
        if (refused) res = kTripRefused;
        else if (inArena) {
            if (!inSince) inSince = now;
            if (now - inSince >= kArrivedMs) res = kTripArrived;
        } else {
            inSince = 0;
            if (tripDone) { if (!doneSince) doneSince = now; if (now - doneSince >= kMismatchMs) res = kTripMismatch; }
            else doneSince = 0;
        }
        if (res == kTripWait && now - at >= kTripTimeoutMs) res = kTripTimeout;
        if (res != kTripWait) on = false;
        return res;
    }
};
inline const char* TripText(TripResult t) {
    return t == kTripArrived ? "in the arena" : t == kTripRefused ? "the trip was refused" : t == kTripMismatch ? "the trip ended outside that arena"
         : t == kTripTimeout ? "no arrival within 2 minutes" : "travelling";
}

}  // namespace brush

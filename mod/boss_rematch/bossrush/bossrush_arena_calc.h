// bossrush_arena_calc.h - Boss Rush arena: where each boss of a run is fought. A rush never runs where the player happens to stand: every
// boss is fought in a boss arena Boss Matches travels to. Pure: Nioh3BossRematch/tests/boss_rush_test.cpp.
//   Own (default): each boss in its own arena (Boss Matches' Fight now).
//   One arena for the whole run: the player is sent to the picked arena with the existing 'Train in this arena' trip (Fight now with no
//   boss), and every boss is summoned there with Training's summon (Nioh3Training_Summon), only once the player is verified in that
//   arena (running mission + position). "First boss's arena" is this mode with the run's first boss's arena picked (the default pick).
//   A failed trip, a location mismatch or a refused summon: that boss fights in its own arena.
#pragma once
#include <cmath>
#include <cstdint>
#include <string>
#include "../rematch_core.h"

namespace brush {

enum ArenaMode : int { kArenaOwn = 0, kArenaOne = 1, kArenaCount = 2 };
inline const char* ArenaName(int a) {
    static const char* const n[kArenaCount] = {"Boss's own arena", "One arena for the whole run"};
    return a >= 0 && a < kArenaCount ? n[a] : "?";
}
inline const char* ArenaKey(int a) {
    static const char* const n[kArenaCount] = {"own", "one"};
    return a >= 0 && a < kArenaCount ? n[a] : "own";
}
// the saved arena= value; v2 "first" = one arena (the first boss's), v2 "here" (where the player stands) was removed: own. -1 = unknown.
inline int ArenaParse(const std::string& v) {
    for (int a = 0; a < kArenaCount; ++a) if (v == ArenaKey(a)) return a;
    if (v == "first") return kArenaOne;
    if (v == "here") return kArenaOwn;
    return -1;
}

// What the driver does for the next boss of the run.
enum ArenaStep : int {
    kStepOwn = 0,     // Boss Matches' Fight now: the boss in its own arena
    kStepSummon = 1,  // Training's summon: the player is verified in the run's arena
    kStepTravel = 2,  // the 'Train in this arena' trip to the run's arena (no boss); the boss is summoned once the player is there
};
// oneArena: the mode is One and the run's arena resolved. ownOnly: this boss already fell back (refused summon). summonOk: Training's
// summon exports are there and CanSummon accepts this boss. bossIsArena: the boss of the run's arena itself (its Fight now lands there).
// inArena: the player is verified in the run's arena now. travelTried: the trip already ran for this boss. canTravel: Boss Matches can
// make the trip to that arena.
inline ArenaStep NextArenaStep(bool oneArena, bool ownOnly, bool summonOk, bool bossIsArena, bool inArena, bool travelTried, bool canTravel) {
    if (!oneArena || ownOnly || !summonOk) return kStepOwn;
    if (inArena) return kStepSummon;
    if (bossIsArena || travelTried || !canTravel) return kStepOwn;  // its own Fight now goes there anyway / the trip failed / no trip
    return kStepTravel;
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

// bossrush_arena_calc.h - Boss Rush arena: every boss of a run is fought in the ONE arena the player picks (the "Run arena" row: any arena
// of Training's arena list; default = the first arena Boss Matches reaches with no boss). Pure: Nioh3BossRematch/tests/boss_rush_test.cpp.
//   The player is sent there with the 'Train in this arena' trip (Fight now with no boss) where Boss Matches has one, else with Training's
//   own arena trip (the 'Training - Choose an arena' pick: the arena's boss waits in Idle), and every boss is summoned there with
//   Training's summon (Nioh3Training_Summon; it replaces a waiting Training boss), only once the player is verified in that arena (running
//   mission + position; position only after Training's trip, which swaps in place without a mission load). The arena's own boss, with the
//   player not there yet, is its own Fight now (which lands in that same arena).
//   No fallback to a boss's own arena: a failed trip, a location mismatch or a refused summon is retried once (kArenaTries attempts per
//   boss); then the run ends with "Couldn't summon <boss> in <arena>".
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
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
// anyMission: Training's arena trip (an in-place swap keeps the old running mission): the position decides alone
inline bool InRunArena(const rcore::Row& r, bool missionOk, uint32_t mission, bool posOk, const float p[3], bool anyMission = false) {
    if (!posOk || !r.missionId) return false;
    if (!anyMission && (!missionOk || mission != r.missionId)) return false;
    return rcore::InTriggerBox(r, p) || (r.arenaOk && NearPoint(p, r.arena)) || (r.bossOk && NearPoint(p, r.boss));
}
// ---- the run's arenas: Training's arena list ('Training - Choose an arena': every boss with a Fight now start point; Picture Scrolls
// left out, they have no boss arena). ArenaPickOrder (by region in catalogue order, A-Z inside a region) is the default arena's search
// order; the picker page lists them as Training does (arena_pick_calc.h: its filter, A-Z, favorites first) ----
inline bool ArenaListRow(const rcore::Row& r) {
    return r.route != rcore::kX && r.route != rcore::kE && r.missionId && r.fightStart && r.id[0];
}
inline std::vector<int> ArenaPickOrder(const std::vector<rcore::Row>& rows) {
    std::vector<std::string> regions;
    std::vector<int> v;
    for (size_t i = 0; i < rows.size(); ++i) {
        if (!ArenaListRow(rows[i])) continue;
        bool seen = false;
        for (const auto& g : regions) seen |= g == rows[i].region;
        if (!seen) regions.push_back(rows[i].region);
        v.push_back((int)i);
    }
    auto regionAt = [&](int i) { for (size_t k = 0; k < regions.size(); ++k) if (regions[k] == rows[(size_t)i].region) return (int)k; return (int)regions.size(); };
    std::stable_sort(v.begin(), v.end(), [&](int a, int b) {
        const int ra = regionAt(a), rb = regionAt(b);
        return ra != rb ? ra < rb : rcore::CaseLess(rows[(size_t)a].name, rows[(size_t)b].name);
    });
    return v;
}
// the saved arena pick: "" = the default arena, kArenaFirstBoss = the run's first boss's arena, else a catalogue id
constexpr const char* kArenaFirstBoss = "first";
// How the player gets to the run's arena. kTripNoBoss: Boss Matches' 'Train in this arena' (no boss); kTripTraining: Training's arena
// trip (its boss waits, the summon replaces it); kTripNone: no way there.
enum TripKind : int { kTripNone = 0, kTripNoBoss = 1, kTripTraining = 2 };
inline TripKind PickTrip(bool noBossOk, bool trainingOk) { return noBossOk ? kTripNoBoss : trainingOk ? kTripTraining : kTripNone; }
// 2.0.16-test2 (23:06:34 - 23:06:59): Training's trip placed no boss, Boss Rush waited 9 s on its own 10 s queue cooldown, then the first
// boss came with a second loading screen + fade (two loads before the fight). carriesBoss = Training's travel can place this run's
// boss on arrival under the trip's own cover (Nioh3Training_RushTravelFight + CanSummon): one load, as Boss Matches' cross-world Fight
// now. It is then preferred over Boss Matches' no-boss mission trip too (that one is a mission load + a separate fight as well).
inline TripKind PickTripEx(bool noBossOk, bool trainingOk, bool carriesBoss) { return trainingOk && carriesBoss ? kTripTraining : PickTrip(noBossOk, trainingOk); }
inline bool TripWithBoss(TripKind k, bool carriesBoss) { return k == kTripTraining && carriesBoss; }
// The boss of a trip-with-boss started: Training started a rush session (its counter moved) or a fight began; refused on arrival =
// Training placed the arena only (its refusal counter moved): one failed attempt, the retry summons in place (the player is there).
enum TravelFightState : int { kTfWait = 0, kTfStarted = 1, kTfRefused = 2 };
inline TravelFightState TravelFightStep(int sessions0, int sessions, int refused0, int refused, bool fightBegan) {
    if (refused != refused0) return kTfRefused;
    if (sessions != sessions0 || fightBegan) return kTfStarted;
    return kTfWait;
}

// the trip to the run's arena (driver, UI worker): kTripWait until the player is verified there (kArrivedMs in a row), the trip was
// refused, the trip finished somewhere else (kMismatchMs after Fight now's "in the arena"), or kTripTimeoutMs passed.
enum TripResult : int { kTripWait = 0, kTripArrived = 1, kTripRefused = 2, kTripMismatch = 3, kTripTimeout = 4 };
constexpr uint64_t kArrivedMs = 1500, kMismatchMs = 3000, kTrainTripMismatchMs = 8000, kTripTimeoutMs = 120000;
struct Trip {
    bool on = false;
    uint64_t at = 0, inSince = 0, doneSince = 0, mismatchMs = kMismatchMs;
    void Start(uint64_t now, uint64_t mismatch = kMismatchMs) { on = true; at = now; inSince = doneSince = 0; mismatchMs = mismatch; }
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
            if (tripDone) { if (!doneSince) doneSince = now; if (now - doneSince >= mismatchMs) res = kTripMismatch; }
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

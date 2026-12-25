// rematch_core.h - the pure parts of the rematch (no game calls), shared by rematch.cpp and tests/rematch_harness.cpp:
// catalogue + verified-results parsing, the E lifecycle tracker and the
// "Fight now" (E1 straight to the boss) request check.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>
#include <algorithm>
#include "../../common/fallback_rosters_gen.h"  // the boss catalogue data (infra)
#include "../../common/list_pick_calc.h"  // list filter stop rule, FavoritesFirst (shared with Boss Rush)
#include "../../common/boss_catalog.h"
#include "../../common/resume_hold_calc.h"

namespace rcore {
// The boss catalogue itself (Row, Route, ParseCatalogue, the arena / verified overlays, InTriggerBox, CaseLess, the DLC lock rules and
// the 'Train in this arena' route) lives in common/boss_catalog.h (namespace n3cat), shared with Boss Rush and the Bosses tool.
using namespace n3cat;

// A waves row starts when its first wave group is checked, and an unmatched BossBattleModeEnd is the win.
// A boss row (BossBattleMode already open, or fight_signal boss) keeps the old path.
inline bool WavesFightStarts(const char* signal, bool bossModeOpen, bool alreadyStarted) {
    return signal && !strcmp(signal, "waves") && !bossModeOpen && !alreadyStarted;
}
inline bool WavesUnmatchedEndWins(const char* signal, bool bossModeOpen) {
    return signal && !strcmp(signal, "waves") && !bossModeOpen;
}
// #107117 (PC2 #107114): Leave Boss Match, a death / retry reload or a mission change ends the native boss mode without
// BossBattleModeEnd. Every place that drops the fight flag for that reason also closes the boss-mode-open state the waves win reads;
// otherwise the next Dojo's unmatched end is taken as the left fight's end and the waves win is never logged.
struct BossModeTrack {
    bool open = false;
    void Begin() { open = true; }
    bool Close() { const bool w = open; open = false; return w; }  // ended outside BossBattleModeEnd: true when one was open
    bool End() { const bool w = open; open = false; return w; }    // BossBattleModeEnd: true when it matched an open boss mode
};
inline bool StaleBossModeOnMissionChange(bool fightFlag, bool bossModeOpen, uint32_t lastMission) {
    return lastMission && (fightFlag || bossModeOpen);
}
// #107156 risk: a mission change is not proof the boss mode is gone (ms28 could change mid-fight before the kill). The open state
// the native win reads (ConfirmNativeWin, HkClear: open or 20 s after the end) is closed only once that same window has passed with
// no BossBattleModeEnd and no new BossBattleMode. A Dojo waves end after Leave Boss Match comes far later (hub, load, waves).
constexpr uint64_t kStaleBossModeGraceMs = 20000;
struct StaleBossModeClose {
    uint64_t at = 0;
    long fights = 0;
    void Arm(uint64_t t, long fightCount) {  // keeps the first change's time while one is pending (hub -> Dojo is a second change)
        if (at) return;
        at = t ? t : 1;
        fights = fightCount;
    }
    // true once: the left boss mode is still open, no new boss mode began, and the grace has passed
    bool Due(uint64_t t, long fightCount, bool bossModeOpen) {
        if (!at) return false;
        if (!bossModeOpen || fightCount != fights) { at = 0; return false; }  // its own end came, or a new fight owns the state
        if (t - at < kStaleBossModeGraceMs) return false;
        at = 0;
        return true;
    }
};

// Picture Scroll mission. A chosen scroll row uses its own story_mission.
// The game's pick (row < 0) uses that value only when every scroll row names the same one.
inline uint32_t ScrollMission(const std::vector<Row>& rows, int row) {
    if (row >= 0 && (size_t)row < rows.size()) {
        const Row& r = rows[(size_t)row];
        if (r.route == kE && r.storyMission) return r.storyMission;
    }
    uint32_t shared = 0;
    for (const Row& r : rows) {
        if (r.route != kE || !r.storyMission) continue;
        if (!shared) shared = r.storyMission;
        else if (shared != r.storyMission) return 0;
    }
    return shared;
}

// Roster member count for this catalogue id. 0 = no generated roster (a single boss, a scroll, or an unresolved row).
inline int RosterMembers(const char* id) {
    const FallbackRoster* row = FallbackRosterFind(id);
    return row ? (int)row->count : 0;
}

// Multi is a catalogue row whose generated roster has more than one member. A count of 0 is not multi.
// isFavorite: the player's one list (common/boss_favs.h).
inline bool RowInListStop(const Row& r, const ListCycle& c, int stop, bool isFavorite = false) {
    return ListRowInStop(r, c, stop, isFavorite, [](const char* id) { return RosterMembers(id); });  // the rule: common/list_pick_calc.h
}

inline int FightNowItemId(int catalogueIndex) { return 0x10000 + catalogueIndex; }

// ---- Fight now: did MissionRequestById(mission, slot, startPoint, params) queue what we asked? (0x58-byte queue slot) ----
// +4 u32 mission id, +0xC u32 start point (the request's third argument; 0 would have become the mission default), +0x14 u64 mode 2
inline bool FightSlotOk(const uint8_t* slot, uint16_t mission, uint32_t start) {
    uint32_t m = 0, sp = 0;
    uint64_t mode = 0;
    memcpy(&m, slot + 4, 4);
    memcpy(&sp, slot + 0xC, 4);
    memcpy(&mode, slot + 0x14, 8);
    return m == mission && sp == start && start != 0 && mode == 2;
}

// ---- Fight now SPAWN (1.4.0): the start point's warp-point record (0xA4 B: +8 flags, +40h spawn x y z yaw) gets the arena point ----
// Only a record that still spawns where the catalogue says (warp_x..z, the shipped +40h, within 1 m) is patched; bit 4 of the flags
// (the arrival-camera preset +7Ch/+80h, aimed for the start point) is cleared while it spawns in the arena.
inline bool SpawnRecordMatches(const Row& r, const float cur[4]) {
    const float dx = cur[0] - r.warp[0], dy = cur[1] - r.warp[1], dz = cur[2] - r.warp[2];
    return dx * dx + dy * dy + dz * dz <= 100.0f * 100.0f;
}
inline uint32_t SpawnFlags(uint32_t flags) { return flags & ~4u; }
// a player within 5 m (horizontal) of the start point's spawn = the override did not take (the warp fallback runs)
inline bool AtStartPoint(const Row& r, const float p[3]) {
    const float dx = p[0] - r.warp[0], dz = p[2] - r.warp[2];
    return dx * dx + dz * dz <= 500.0f * 500.0f;
}

inline uint32_t Crc32(const void* p, size_t n, uint32_t c = 0) {
    c = ~c;
    const uint8_t* b = (const uint8_t*)p;
    for (size_t i = 0; i < n; ++i) {
        c ^= b[i];
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}

// ---- E lifecycle (one call per pump tick) ----
// Idle -> Armed (request made) -> InMission (charMgr +0x2C18 == 1 seen) -> exit (+0x2C18 == 0 for 5 s, not loading) -> restore.
// Armed with no InMission within kArmTimeoutMs (kArmLoadTimeoutMs while the load flag is on) -> restore + refuse.
// A missed record lookup leaves the player on the mission's default start, and that load never ends.
// A retry inside the scroll keeps +0x2C18 = 1 (patch stays live). The in-mission exit still waits out a reload.
enum EState : int { kEIdle = 0, kEArmed = 1, kEIn = 2 };
struct ETrack {
    EState st = kEIdle;
    uint64_t armedAt = 0, zeroSince = 0;
    static constexpr uint64_t kArmTimeoutMs = 30000, kArmLoadTimeoutMs = 180000, kExitMs = 5000;
};
// returns: 0 nothing, 1 entered the mission, 2 exited (restore now), 3 armed timeout (restore now, refuse)
inline int ETick(ETrack& t, uint64_t now, bool isEmaki, bool loading) {
    switch (t.st) {
        case kEIdle: return 0;
        case kEArmed:
            if (isEmaki) {
                t.st = kEIn;
                t.zeroSince = 0;
                return 1;
            }
            // A slow load is not a stuck one: a return queued now would run right after it and throw the player out.
            if (now - t.armedAt > (loading ? ETrack::kArmLoadTimeoutMs : ETrack::kArmTimeoutMs)) {
                t.st = kEIdle;
                return 3;
            }
            return 0;
        case kEIn:
            if (isEmaki || loading) {
                t.zeroSince = 0;
                return 0;
            }
            if (!t.zeroSince) t.zeroSince = now ? now : 1;
            else if (now - t.zeroSince > ETrack::kExitMs) {
                t.st = kEIdle;
                return 2;
            }
            return 0;
    }
    return 0;
}

// One offset list for every Waves row (#77650). Step 0 is the live record warp. The next four are the
// 600 cm steps from Temp/s77376 and Temp/s77377 (those tries used y = warp y + 100). 1500 is the same
// four directions when 600 never reaches wave state 3. No per-row point.
// the list itself: WaveNudgeAt / WaveWakeStep, common/boss_catalog.h (also Training's empty scroll arenas)
// 0 wait, 1 take the next offset, 2 stop because wave state is 3, 3 the list is finished
inline int WaveNudgeDecide(int step, int state, bool dwellDone, int count = kWaveNudges) {
    if (state == 3) return 2;
    if (step < 0) return 1;
    if (!dwellDone) return 0;
    if (step + 1 >= count) return 3;
    return 1;
}
// The known offset first, then the whole old walk: a first warp that came too early gets its offset again in the walk.
inline int WaveWalkCount(int wakeStep) { return wakeStep > 0 ? kWaveNudges + 1 : kWaveNudges; }
inline int WaveWalkOffset(int wakeStep, int tryNo) {
    if (wakeStep <= 0) return tryNo;
    return tryNo == 0 ? wakeStep : tryNo - 1;
}
inline constexpr uint64_t kWaveDwellCoverMs = 4000, kWaveDwellMs = 9000;

// Wave state 1 also means "waiting for the next wave" (wave 2+, members still listed). The run is over only at wave 0 with no members (#75963 log, BR fd4eca18).
inline bool WaveRunOver(int state, unsigned waveNo, unsigned members) { return state == 1 && waveNo == 0 && members == 0; }

// ---- stale fight flag (user 20261018) ----
// A save made inside an arena reloads with no mission (0) and the area script runs BossBattleMode with no boss; BossBattleModeEnd never
// comes, so fight::g_active blocked every Boss Match / Practice start ("in a boss fight") for the rest of the session.
// Our flag is the stale one when: it went up while loading or within kStaleNearLoadMs after a load ended, no mission is running, no rematch
// flow is active and no session / summon / swap / return holds the fight.
constexpr uint64_t kStaleNearLoadMs = 5000;
inline bool FightRiseNearLoad(bool loading, uint64_t now, uint64_t loadEndAt) {
    return loading || (loadEndAt && now >= loadEndAt && now - loadEndAt < kStaleNearLoadMs);
}
inline bool StaleFight(bool active, bool riseNearLoad, bool msOk, uint32_t mission, bool idle, bool held) {
    return active && riseNearLoad && msOk && mission == 0 && idle && !held;
}
// A world load ends any native boss mode (the area script runs BossBattleMode again after the load if it wants one): the flag is
// dropped when a load begins, unless a rematch flow or a fight session owns that load (they handle their own fight state).
inline bool ClearFightOnLoad(bool active, bool idle, bool held) { return active && idle && !held; }

// Resume hold (#75648): the rules are common/resume_hold_calc.h, shared with the Trips tool.
inline bool ResumeBlocksWrite(bool armed, uint32_t trip, uint32_t source, uint32_t live, bool liveOk, bool session) {
    return N3ResumeBlocks(armed, trip, source, live, liveOk, session) != 0;
}
inline int ResumeHold(bool armed, uint32_t trip, uint32_t source, uint32_t live, bool liveOk,
                      bool loading, bool session, bool entered) {
    return N3ResumeHold(armed, trip, source, live, liveOk, loading, session, entered);
}

// #83427 FavoritesFirst: common/list_pick_calc.h (shared with Boss Rush's arena picker)

// Empty Picture Scroll bag: the shrine return still asks to reopen the list. Close that request
// only when the list's own item query is 0. A nonzero value keeps the game's list.
inline bool CloseScrollListWhenEmpty(uint32_t count, uint8_t reopenFlag) {
    return reopenFlag != 0 && count == 0;
}

// #78735 + #78985 scroll row loading screen: 1 = the trip ended, 2 = waves started (first enemy about 0.3 s later, E07 log),
// 3 = the walk tried every offset, 4 = safety timeout. 0 = keep it up. The whole walk is under 60 s after landing.
inline constexpr uint64_t kScrollCoverSafetyMs = 75000;
inline int ScrollCoverDone(bool tripLive, bool inMission, bool waves, bool walkOver, uint64_t inMs) {
    if (!tripLive) return 1;
    if (!inMission) return 0;
    if (waves) return 2;
    if (walkOver) return 3;
    return inMs >= kScrollCoverSafetyMs ? 4 : 0;
}

}  // namespace rcore

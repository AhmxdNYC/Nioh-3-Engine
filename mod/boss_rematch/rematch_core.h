// rematch_core.h - the pure parts of the rematch (no game calls), shared by rematch.cpp and tests/rematch_harness.cpp:
// catalogue + verified-results parsing, the E1 Emaki map redirect (snapshot / CRC / restore), the E lifecycle tracker and the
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
#include "../common/fallback_rosters_gen.h"  // the boss catalogue data (infra), not Training's forwarder
#include "../common/list_pick_calc.h"  // list filter stop rule, favorites file, FavoritesFirst (shared with Boss Rush)
#include "../common/boss_catalog.h"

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
inline uint32_t ArenaOnlyGate(bool arenaOnly, uint32_t gate) { return arenaOnly ? 0u : gate; }
// Training entry route -> Fight now FAIL: 5 = failed; 0 = ended, a failure only before a pass (#107705: a leave after an arena-only
// or native pass ends the entry too and showed fnow=fail).
inline bool FnFailOnRoute(int route, bool passed) { return route == 5 || (route == 0 && !passed); }
// #107683: the Return page of a running 'Train in this arena' trip (Training owns its mission gate) is the no-waves scroll page:
// Training rows, Return, Back, Close. No Fight again (it would reload the mission as a normal boss fight).
inline bool ArenaOnlyGatePage(bool fightRunning, bool arenaOnlyTrip, uint32_t nativeGateMission) {
    return fightRunning && arenaOnlyTrip && nativeGateMission != 0;
}
// #107642: a refused request (any gate, incl. 'mission state not readable' / 'mission queue full' after Training was told) drops
// both halves of a 'Train in this arena' pick: BR's row pick and Training's SetArenaOnlyNext, so the next normal Fight now fights.
template <class RowPick>
inline void ArenaOnlyRefuseClear(RowPick& row, void (*setArenaOnlyNext)(int)) {
    row.store(-1);
    if (setArenaOnlyNext) setArenaOnlyNext(0);
}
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
// isFavorite belongs to the list being drawn: Boss Matches and Training keep separate favorites (#79069).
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

// ---- E1: redirect every entry of the Emaki byte->record map to one record (8-byte entries {u8 byte, pad[3], u32 index}) ----
// The carrier's key resolves to SOME byte (a key-seeded lottery, 102BB60 / 102B840); with every valid entry pointing at the target
// index, whatever byte it lands on resolves to the target record, for the request and for every EmakiRecordGet during the mission.
struct MapPatch {
    static constexpr int kMax = 256;
    uint8_t* entries = nullptr;  // live map vector
    int n = 0;
    uint8_t snap[kMax * 8] = {}, written[kMax * 8] = {};
    uint32_t crcWritten = 0;
    uint32_t target = 0;
    bool active = false, conflict = false;
};
// writer: memcpy-like callback (so the live build can use a guarded write); returns false on failure
using WriteFn = bool (*)(void* dst, const void* src, size_t n);
using ReadFn = bool (*)(void* dst, const void* src, size_t n);
inline bool MapReadBytes(void* dst, const void* src, size_t n, ReadFn rd) {
    if (rd) return rd(dst, src, n);
    memcpy(dst, src, n); return true;  // pure harness callers own their memory
}
inline bool MapRedirect(MapPatch& mp, uint8_t* entries, int n, uint8_t emptyKey, uint32_t target, uint32_t count, WriteFn wr, ReadFn rd = nullptr) {
    if (mp.active || !entries || n <= 0 || n > MapPatch::kMax || target >= count) return false;
    if (!MapReadBytes(mp.snap, entries, (size_t)n * 8, rd)) return false;
    std::vector<uint8_t> nw(mp.snap, mp.snap + (size_t)n * 8);
    int firstValid = -1;
    for (int i = 0; i < n; ++i) {
        if (firstValid < 0 && nw[(size_t)i * 8] != emptyKey) firstValid = i;
        memcpy(&nw[(size_t)i * 8 + 4], &target, 4);
    }
    if (firstValid < 0) return false;
    // The game turns a key into a byte by picking a record index from the key, then scanning this map for that index (102B840). When
    // nothing matches it returns the byte of slot 0. With every index on the target, that is every key except the one that happens to
    // pick the target. Slot 0 is empty in the shipped map, so those keys got the empty byte: the lookup missed, the request lost its
    // region and the load never ended. Slot 0 now holds a real key. Empty slots carry the target too, so the scan cannot stop on one.
    if (nw[0] == emptyKey) nw[0] = nw[(size_t)firstValid * 8];
    mp.entries = entries;
    mp.n = n;
    mp.target = target;
    mp.crcWritten = Crc32(nw.data(), nw.size());
    memcpy(mp.written, nw.data(), nw.size());
    mp.active = true;  // recovery ownership precedes a possibly partial write
    return wr(entries, nw.data(), (size_t)n * 8);
}
// 0 restored/read back, -1 inactive, -2 write/readback failed, -3 foreign data, -4 unreadable.
// Foreign identity/bytes latch a conflict; never overwrite another owner's data.
inline int MapRestore(MapPatch& mp, WriteFn wr, ReadFn rd = nullptr) {
    if (!mp.active) return -1;
    if (mp.conflict) return -3;
    uint8_t current[MapPatch::kMax * 8] = {};
    const size_t size = (size_t)mp.n * 8;
    if (!MapReadBytes(current, mp.entries, size, rd)) return -4;
    if (memcmp(current, mp.snap, size)) {
        if (memcmp(current, mp.written, size)) { mp.conflict = true; return -3; }
        if (!wr(mp.entries, mp.snap, size)) return -2;
    }
    if (!MapReadBytes(current, mp.entries, size, rd) || memcmp(current, mp.snap, size)) return -2;
    mp.active = false;
    return 0;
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
struct WaveNudge { float dx, dz, dy; };
inline constexpr int kWaveNudges = 13;
inline WaveNudge WaveNudgeAt(int step) {
    static const WaveNudge k[kWaveNudges] = {
        {0.f, 0.f, 0.f},
        {600.f, 0.f, 100.f}, {-600.f, 0.f, 100.f}, {0.f, 600.f, 100.f}, {0.f, -600.f, 100.f},
        {1500.f, 0.f, 100.f}, {-1500.f, 0.f, 100.f}, {0.f, 1500.f, 100.f}, {0.f, -1500.f, 100.f},
        // E07 woke only at z-1200 (pc2 #77817), between the 600 and 1500 steps; main PC + pc2 walked past it.
        {0.f, -1200.f, 100.f}, {0.f, 1200.f, 100.f}, {1200.f, 0.f, 100.f}, {-1200.f, 0.f, 100.f},
    };
    if (step < 0 || step >= kWaveNudges) return {0.f, 0.f, 0.f};
    return k[step];
}
// 0 wait, 1 take the next offset, 2 stop because wave state is 3, 3 the list is finished
inline int WaveNudgeDecide(int step, int state, bool dwellDone, int count = kWaveNudges) {
    if (state == 3) return 2;
    if (step < 0) return 1;
    if (!dwellDone) return 0;
    if (step + 1 >= count) return 3;
    return 1;
}
// #78985: the offset that woke each record in the test runs, so the first warp under the loading screen lands on it. The numbers live in
// the catalogue column wake_step (tools/rematch_catalog.py WAKE_STEP; sources pc2 #78351 E00-E09, Ally #78283 E10-E19, E07 Ally #78389).
inline int WaveWakeStep(const Row& r) {
    return r.route == kE && r.wakeStep > 0 && r.wakeStep < kWaveNudges ? r.wakeStep : 0;
}
// The known offset first, then the whole old walk: a first warp that came too early gets its offset again in the walk.
inline int WaveWalkCount(int wakeStep) { return wakeStep > 0 ? kWaveNudges + 1 : kWaveNudges; }
inline int WaveWalkOffset(int wakeStep, int tryNo) {
    if (wakeStep <= 0) return tryNo;
    return tryNo == 0 ? wakeStep : tryNo - 1;
}
inline constexpr uint64_t kWaveDwellCoverMs = 4000, kWaveDwellMs = 9000;

// #79069 Training at a scroll arena: the same spot the waves wake at, twice, because a first warp can land before the mission
// takes it. Then the player keeps control. The wave request itself is skipped by VetoWaveRequest, so these warps wake nothing.
inline constexpr int kWaveTrainWarps = 2;
inline int WaveTryOffset(bool training, int wakeStep, int tryNo) { return training ? wakeStep : WaveWalkOffset(wakeStep, tryNo); }
inline int WaveTryCount(bool training, int wakeStep) { return training ? kWaveTrainWarps : WaveWalkCount(wakeStep); }

// Wave state 1 also means "waiting for the next wave" (wave 2+, members still listed). The run is over only at wave 0 with no members (#75963 log, BR fd4eca18).
inline bool WaveRunOver(int state, unsigned waveNo, unsigned members) { return state == 1 && waveNo == 0 && members == 0; }

// ---- stale fight flag (user 20261018) ----
// A save made inside an arena reloads with no mission (0) and the area script runs BossBattleMode with no boss; BossBattleModeEnd never
// comes, so fight::g_active blocked every Boss Match / Practice start ("in a boss fight") for the rest of the session.
// Our flag is the stale one when: it went up while loading or within kStaleNearLoadMs after a load ended, no mission is running, no rematch
// flow is active and Nioh3Training owns no session / summon / swap / return.
constexpr uint64_t kStaleNearLoadMs = 5000;
inline bool FightRiseNearLoad(bool loading, uint64_t now, uint64_t loadEndAt) {
    return loading || (loadEndAt && now >= loadEndAt && now - loadEndAt < kStaleNearLoadMs);
}
inline bool StaleFight(bool active, bool riseNearLoad, bool msOk, uint32_t mission, bool idle, bool trainingOwns) {
    return active && riseNearLoad && msOk && mission == 0 && idle && !trainingOwns;
}
// A world load ends any native boss mode (the area script runs BossBattleMode again after the load if it wants one): the flag is
// dropped when a load begins, unless a rematch flow or a Nioh3Training session owns that load (they handle their own fight state).
inline bool ClearFightOnLoad(bool active, bool idle, bool trainingOwns) { return active && idle && !trainingOwns; }

// Resume hold (#75648). MissionStartFromSave reloads [MissionMgr+8]+28h (0xCC96 -> EmakiMissionRequest,
// any other nonzero id -> MissionRequestById) and the start at +14h. A mission load autosaves those fields
// while the trip is current. MissionRequestReturn uses +1Ch, so Return can walk home in memory while the
// file still says the trip. The trip id is the one this request just passed, not a mission list.
// ResumeBlocksWrite is the disk decision. ResumeHold adds the game-thread result:
// 0 = not holding, 1 = keep holding, 2 = the trip is over, so the game's own autosave may run.
inline bool ResumeBlocksWrite(bool armed, uint32_t trip, uint32_t source, uint32_t live, bool liveOk, bool session) {
    if (!armed) return false;
    if (session) return true;
    if (!liveOk) return true;
    return trip != source && trip != 0 && live == trip;
}
inline int ResumeHold(bool armed, uint32_t trip, uint32_t source, uint32_t live, bool liveOk,
                      bool loading, bool session, bool entered) {
    if (!armed) return 0;
    if (ResumeBlocksWrite(armed, trip, source, live, liveOk, session) || loading) return 1;
    if (!entered) return 0;
    return 2;
}

// #79069 favorites file + #83427 FavoritesFirst: common/list_pick_calc.h (shared with Boss Rush's arena picker)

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

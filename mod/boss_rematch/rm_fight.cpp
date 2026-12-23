// rm_fight.cpp - Boss Matches' state: a start (replay menu, Fight now, shrine, teleport), the arena warp, the boss gate's right, the check that the
// fight began, and the way back to idle.
#include "rm_fight.h"
#include "rm_say.h"
#include "rm_start.h"
#include "rm_rows.h"
#include "rm_attempt.h"
#include "rm_calls.h"
#include "rm_level.h"
#include "rm_warp.h"
#include "rm_waves.h"
#include "rm_scroll.h"
#include "rm_cover.h"
#include "rm_again.h"
#include "../common/native_entry_gates_gen.h"  // moved with the boss catalogue (common/)

namespace addon {
namespace rematch {
namespace {
// GATE: the boss gate's exclusive right (Fight now for gate bosses). The check core 3B2354 is called from Online::IsExclusiveRightsValue
// (3B2323) while the boss start function waits in Function::WaitWarpStart(gate); the key it polls is copied here and requested with
// RightsRequest 1CA52C4(slot, key) = what the door interaction (StartWarpByGadgetRights) / StartWarp do. Mission-local runtime state.
uintptr_t F_RIGHTSREQ;
bool g_gateOk = false;
const char* g_gateWhy = "";
using RightsCheckFn = uint8_t (*)(uint32_t, const uint8_t*, uint8_t);
RightsCheckFn g_rightsCheckOrig = nullptr;
std::atomic<uint32_t> g_gateWant{0}, g_gateChecks{0};
std::atomic<int> g_gateSlot{-1};
std::atomic<bool> g_gateSeen{false};
alignas(16) uint8_t g_gateKey[16];
uint8_t RightsCheckHook(uint32_t slot, const uint8_t* key, uint8_t mode) {
    const uint32_t want = g_gateWant.load(std::memory_order_relaxed);
    if (want && key) {
        uint32_t a = 0, b = 0;
        memcpy(&a, key + 4, 4);
        memcpy(&b, key + 8, 4);
        if ((a == want || b == want) && !g_gateSeen.load()) {
            memcpy(g_gateKey, key, 16);
            g_gateSlot.store((int)slot);
            g_gateSeen.store(true);
        }
        g_gateChecks.fetch_add(1, std::memory_order_relaxed);
    }
    return g_rightsCheckOrig(slot, key, mode);
}

static uint32_t EntryGateChoice(uint32_t mission, uint32_t placement, uint32_t legacyGate,
                                bool door, bool atFight, bool training, bool warp, bool available) {
    if (!warp || !available) return 0;
    // Training moves the player; only request an observed script right. Generated
    // WaitWarpStart dependencies include box gates and indirect/wave creators.
    if (training) {
        const uint32_t generated = NativeEntryGateFind(mission, placement);
        if (generated) return generated;
    }
    return !atFight && door ? legacyGate : 0;
}
bool g_noSwap = false;  // game thread: kReqTeleport = Fight now through the NORMAL mission load (never Nioh3Training's in-place swap)
// The next Fight now is a Training page pick (a Practice session in Training). Layers audit: kept here and sent with the swap request
// (the Trips tool's fight_now mode N3TRIP_TRAINING; the tool tells Training), was Nioh3Training_SetPracticeNext.
std::atomic<int> g_practiceNext{0};
}  // namespace
void SetPracticeNext(int on) { g_practiceNext.store(on ? 1 : 0); }
namespace {
std::atomic<int> g_state{kIdle};
std::atomic<int> g_activeRow{-1};
}  // namespace
void FightScrollStarted(int row) {
    g_state.store(kEmaki);
    g_activeRow.store(row);
}
namespace {
std::atomic<bool> g_replayIn{false};
std::atomic<bool> g_fight{false};  // the active replay is a Fight now start
std::atomic<bool> g_practiceOwned{false};  // game thread publishes only after the native attempt begins
}  // namespace
void PracticeOwnedSet() { g_practiceOwned.store(true); }
namespace {
std::atomic<uint32_t> g_loadMs{0};  // request -> mission load finished, last Fight now / replay (status 'loadms', the slow-load check)
ULONGLONG g_openAt = 0, g_closedSince = 0, g_replayAt = 0, g_exitSince = 0, g_loadDoneAt = 0;
bool g_menuSeen = false, g_loadSeen = false;
uint32_t g_msAtOpen = 0, g_replayMs = 0;
uint32_t g_fightMission = 0, g_fightStart = 0;  // Fight now: requested mission + start point
bool g_gateReq = false;      // the gate right was requested for this start
bool g_trGateArmed = false;  // #71926: Training owns the destination, the door right is timed from the landing here
ULONGLONG g_gateDue = 0;     // when to request it (landing + 1 s, after the arena warp when there is one)
bool g_fightByMission = false;                   // exit detection on mission state +28h (seen == the mission after the load)
bool g_fightLoading = false;
int g_fightLoads = 0;
bool g_fightWarp = false;        // "Fight now (in the arena)": warp after the load
bool g_trainingDestination = false; // sticky for this attempt, even after Training finishes entry
// human #107514: the next Fight now of this row is 'Train in this arena' (no boss gate request, Training stops at the arena warp)
std::atomic<int> g_arenaOnlyRow{-1};
}  // namespace
void ArenaOnlyPick(int row) { g_arenaOnlyRow.store(row); }  // -1 = none
namespace {
bool g_fightArenaOnly = false;
int g_trainingRoute = -1;
bool g_warpPending = false;      // a warp is due once the mission is idle (load done, player, no fight)
ULONGLONG g_warpDue = 0;
int g_warps = 0, g_fightRow = -1;
int g_lastFightRow = -1;  // #106298: the row an attempt had when it ended, for the post-win white dot
ULONGLONG g_lastFightEnd = 0;
std::atomic<int> g_fn{kFnIdle};
LONG g_fnFights0 = 0;
ULONGLONG g_fnFirst = 0, g_fnCheckAt = 0, g_fnDeadline = 0, g_fnLastT = 0;
}  // namespace
const char* FnName(int v) {
    static const char* const n[] = {"idle", "armed", "warped", "pass", "fail"};
    return v >= 0 && v <= 4 ? n[v] : "?";
}
namespace {
uint64_t g_qHashAtOpen = 0;

// a refusal, and a Fight now that started (native or in place)
std::atomic<uint32_t> g_refusals{0}, g_fightStarts{0};
}  // namespace
void Refuse(const char* why) {
    g_refusals.fetch_add(1);
    // #107514/#107642: a refused request never leaves a 'Train in this arena' pick (BR row or Training arena-only) for a later Fight now
    rcore::ArenaOnlyRefuseClear(g_arenaOnlyRow, nullptr);  // layers audit: Training's arena-only flag is set by every swap request (Trips tool), nothing to clear there
    Log("Rematch: refused: %s", why);
    Result("refused: %s", why);
    ToastF(cOrange, 6000, "Boss match refused: %s", why);
}
void ToIdle(const char* why, bool normalExit) {
    StagedWaveReset();
    ScrollNoWavesOff();
    if (!normalExit) AttemptQuarantine(why);
    UnhideRestore(why);
    const bool restored = SpawnRestore(why);
    uint32_t liveMission = 0;
    const bool liveOk = ReadLiveMission(liveMission);
    const bool deferMap = EmakiMap().active && rcore::ResumeBlocksWrite(ResumeHold().armed.load() != 0, ResumeHold().trip.load(), ResumeHold().source.load(),
                                                                    liveMission, liveOk, ResumeHold().session.load() != 0);
    const bool mapRestored = deferMap ? true : MapRestoreNow(why);
    if (deferMap) {
        ResumeDeferMap();
        Log("Rematch: map restore deferred (%s) until the resume mission leaves the trip", why);
    }
    const int phase = PhaseNow();
    if (normalExit && restored && mapRestored && (phase == aActive || phase == aReturning)) {
        AttemptClear();
        g_practiceOwned.store(false);
    } else if (phase != aNone) AttemptQuarantine(why);
    ScrollIdle();
    g_state.store(kIdle);
    g_replayIn.store(false);
    g_activeRow.store(-1);
    g_fight.store(false);
    g_fightMission = g_fightStart = 0;
    g_fightByMission = g_fightLoading = false;
    g_fightLoads = 0;
    g_fightWarp = g_warpPending = false;
    g_trainingDestination = false; g_trainingRoute = -1;
    g_warps = 0;
    if (g_fightRow >= 0) { g_lastFightRow = g_fightRow; g_lastFightEnd = Ms(); }
    g_fightRow = -1;
    if (g_fn.load() == kFnArmed || g_fn.load() == kFnWarped) g_fn.store(kFnIdle);
    g_gateWant.store(0);
    g_gateReq = false;
    FreshMissionReset();
}

void ExecOpen(int row, const Snap& s) {
    if (!SpawnRestore("before replay menu")) return Refuse("spawn recovery unresolved; no new replay admitted");
    if (!MapRestoreNow("before replay menu")) return Refuse("scroll-map recovery unresolved; no new entry admitted");
    if (const char* why = AttemptStartGate()) return Refuse(why);
    if (!RaOk()) return Refuse(RaWhy());
    const bool unh = Config().hiddenDuels;
    if (unh) UnhideApply();
    const int r = CallOpenReplay();
    if (r != 0) {
        static const char* const kWhy[] = {"", "menu manager not ready", "replay menu object not created", "replay menu vtable not in the image",
                                           "the replay menu is already open", "exception in the game call"};
        UnhideRestore("open failed");
        return Refuse(kWhy[r]);
    }
    BrTripsPreload();  // boss models of this world start loading while the menu is open (Trips tool; Training's part through it)
    g_state.store(kMenuOpen);
    g_activeRow.store(row);
    g_openAt = Ms();
    g_menuSeen = false;
    g_closedSince = 0;
    g_msAtOpen = s.ms14;
    g_qHashAtOpen = s.qHash;
    Log("Rematch: R-a MenuOpenMissionReplay(0, 0, 6) called (row %s)", row >= 0 ? Rows()[(size_t)row].id : "-");
    Result("R-a opened the replay menu");
    ToastF(cGreen, 8000, row >= 0 ? "Boss Matches: pick '%s' in the replay list" : "Boss Matches: replay menu opened", row >= 0 ? Rows()[(size_t)row].mission : "");
}

// The in-place swap (ally arena-swap 4506): the Trips tool swaps the boss in place with no mission load inside Training's arena session
// (CAP_MATCH_SWAP); absent -> native load as before. Layers audit: was Nioh3Training_FightNow / _Preload.
bool TrainingSwapAvailable() { return BrTripsSwapAvailable(); }
void TrainingPreload() {
    static ULONGLONG last = 0;
    const ULONGLONG now = GetTickCount64();
    if (BrTrips() && now - last > 15000) { last = now; BrTripsPreload(); }
}
namespace {
// Cancel the host's pending auto-enter on every refusal/uncertain queue result (the Trips tool's native_result; it tells Training).
struct TrainingEntryAdmission {
    uint32_t mission; bool accepted = false;
    ~TrainingEntryAdmission() { BrTripsNativeResult(mission, accepted ? 1 : 0); }
};
// ExecDirect (Fight now): the request is queued; arm the fight state (gate, warp, spawn override, teleport fast load)
// ExecDirectArmFight helpers (split #164562)
static __forceinline void EdGateArm(const Row& r, bool warp, bool arenaOnly) {
    g_gateSeen.store(false);
    g_gateSlot.store(-1);
    g_gateChecks.store(0);
    g_gateReq = false;
    g_gateDue = 0;
    g_trGateArmed = false;
    // #71926: door-waiting boss scripts (WaitWarpStart) never create the boss without this right, and it moves nothing, so it stays on when Training owns the destination.
    g_gateWant.store(rcore::ArenaOnlyGate(arenaOnly, EntryGateChoice(r.missionId, r.placement, r.gateId, r.GateDoor(), r.atFight, g_trainingDestination, warp, g_gateOk)));
    if (arenaOnly) Log("Rematch: F %s: Train in this arena - boss gate not requested (the boss start waits on it), no waves, no boss", r.id);
    if (g_gateWant.load()) {
        Log("Rematch: F %s: boss gate %u (%s) armed: its exclusive right will be requested once the boss start waits for it", r.id, g_gateWant.load(), g_trainingDestination && NativeEntryGateFind(r.missionId, r.placement) ? "script WaitWarpStart" : r.gateKind);
        // #88516: tell Training a door-waiting script owns this boss, so idle same-character bodies are not taken as it.
        if (g_trainingDestination && NativeEntryGateFind(r.missionId, r.placement))
            BrNativeGatePending(r.missionId);
    }
}
static void ExecDirectArmFight(int row, const Row& r, uint32_t start, bool warp, bool arenaOnly, int freeSlot, const uint8_t* q,
                               ULONGLONG t, TrainingEntryAdmission& entryAdmission) {
    uint32_t sp = 0;
    memcpy(&sp, q + 0xC, 4);
    Log("Rematch: F %s: queued - slot %d +4 mission 0x%04X, +0xC start point %u, +0x14 mode 2", r.id, freeSlot, r.missionId, sp);
    entryAdmission.accepted = true;
    BrTripsTripBegan(r.missionId, !warp);  // the Trips tool runs the trip state (gear protection, Extra Weapons' wait), Training loaded or not
    g_trainingDestination = warp && BrTripsNativeRoute(r.missionId) != 0;  // the Trips tool's native_route (Training's native entry owns it)
    g_trainingRoute = -1;
    if (g_trainingDestination) Log("Rematch: F %s: destination owner=Training; BR spawn override, warp, rewarp and nudge disabled", r.id);
    g_fight.store(true);
    g_fightMission = r.missionId;
    g_fightStart = start;
    g_fightByMission = g_fightLoading = false;
    g_fightLoads = 0;
    g_fightRow = row;
    g_fightArenaOnly = arenaOnly;
    g_fightWarp = !g_trainingDestination && warp && !r.atFight && r.arenaOk && Config().fightWarp && WarpOk();
    EdGateArm(r, warp, arenaOnly);
    g_warpPending = false;
    g_warps = 0;
    g_fn.store(warp ? kFnArmed : kFnIdle);
    g_fnFights0 = fight::g_fights;
    if (g_fightWarp)
        Log("Rematch: F %s: arena warp armed: %.0f %.0f %.0f yaw %.0f (%s, %s) after the load", r.id, r.arena[0], r.arena[1], r.arena[2], r.arena[3],
            r.arenaSrc, r.arenaConf);
    EdSpawnArm(r, start, warp);
    TeleReset();
    if (g_noSwap && IniInt(L"Rematch", L"TeleportFastLoad", 1)) {
        ExecDirectTeleportArm(row, r, t);
    }
}
// ExecDirect helpers (split #163783)
static __forceinline void ExecQueueFreeSlot(const uint8_t* before, size_t qSz, int& freeSlot) {
    for (int i = 0; i < 3 && freeSlot < 0; ++i) {
        uint32_t m = 0;
        memcpy(&m, before + (size_t)i * qSz + 4, 4);
        if (m == 0 && before[(size_t)i * qSz + 8] == 0) freeSlot = i;
    }
}
}  // namespace
void ExecDirect(int row, const Snap& s, ULONGLONG t, bool fight, bool warp) {
    if (!SpawnRestore("before mission request")) return Refuse("spawn recovery unresolved; no new mission admitted");
    if (!MapRestoreNow("before mission request")) return Refuse("scroll-map recovery unresolved; no new entry admitted");
    if (const char* why = AttemptStartGate()) return Refuse(why);
    const bool arenaOnly = g_arenaOnlyRow.exchange(-1) == row && fight && warp;  // #107514: consumed by this request only
    const Row& r = Rows()[(size_t)row];
    TrainingEntryAdmission entryAdmission{r.missionId};
    const char* why = nullptr;
    const uint32_t start = fight ? r.fightStart : 0;
    if (fight) {
        if (!Config().fightNow) return Refuse("Fight now is off ([Rematch] FightNow = 0)");
        if (!FnowOk()) return Refuse(FnowWhy());
        if (!start) return Refuse("no start point next to this boss in the catalogue (use the replay)");
        if (const char* w = GearGate(r.missionId, r.world)) return Refuse(w);
        if (!warp && r.atFight) return Refuse("no separate shrine: this mission starts at the fight");
        if (warp && !r.atFight && (!Config().fightWarp || !WarpOk() || !r.arenaOk))
            return Refuse(!Config().fightWarp ? "the arena warp is off ([Rematch] FightNowWarp = 0)" : !WarpOk() ? WarpWhy() : "no arena position for this boss yet");
        Log("Rematch: F %s: gates ok (solo/offline, not loading, not paused, no fight, nothing active); checking the clear on this journey", r.id);
    }
    uint8_t onJourney = 0;
    if (const char* w = ExecDirectJourney(r, onJourney)) return Refuse(w);
    if (!ClearedNow(r.missionId, &why, fight && warp, onJourney)) return Refuse(why);
    // #107514: Training's next Fight now entry is arena-only (no boss wait, no fallback) or a normal fight: the swap request below carries it
    // (N3TRIP_F_ARENA_ONLY; the Trips tool hands it to Training)
    if (fight && arenaOnly && !BrTripsSwapAvailable()) return Refuse("Train in this arena needs Training (the Trips tool's arena session)");
    if (fight && warp && !g_noSwap && !onJourney) {  // (another Journey needs a real mission load) swapped in place: no queue slot, no cover, nothing armed (the add-on keeps the native request for every other case)
        if (BrTripsSwap(r.missionId, arenaOnly, g_practiceNext.exchange(0) != 0)) {
            Log("Rematch: F %s: arena swap in place by the Trips tool (Training's arena session, no mission load)", r.id);
            if (LvSyncNeedsLoad()) LvSyncWriteLive(LvSyncWant(), "arena swap, applied live");
            else Log("Rematch: level sync unchanged (arena swap, no mission load)");
            ResumeArm(s.ms28, s.ms28, t, true);
            SwappedInPlaceSet();
            g_fightStarts.fetch_add(1);
            Result("started %s (fight now, in place)", r.id);
            ToastF(cGreen, 6000, "Boss Matches: into the fight with %s...", r.name);
            return;
        }
    }
    uint64_t g = 0, ms = 0;
    uint8_t slot = 0;
    if (!Rd(at::MissionMgr(), g) || !g || !Rd(g + 8, ms) || !ms || !Rd(ms + 0x10, slot)) return Refuse("mission state not readable");
    if (onJourney) slot = onJourney;  // the request's Journey
    const size_t qSz = QueueSlotSize(), qBytes = 3 * qSz;
    uint8_t before[3 * kMaxQueueSlotSize] = {}, after[3 * kMaxQueueSlotSize] = {};
    if (!Copy(before, at::MissionQueue(), qBytes)) return Refuse("mission queue not readable");
    int freeSlot = -1;
    ExecQueueFreeSlot(before, qSz, freeSlot);
    if (freeSlot < 0) return Refuse("mission queue full");
    if (fight)
        Log("Rematch: F %s: calling MissionRequestById(0x%04X, slot byte %u, start point %u, {101 1000000 10100 0 0 0}) - %s, %d m from the boss, "
            "spawn %.0f %.0f %.0f yaw %.0f, confidence %s; queue slot %d free",
            r.id, r.missionId, slot, start, r.fightKind, r.fightDist, r.warp[0], r.warp[1], r.warp[2], r.warp[3], r.fightConf, freeSlot);
    AttemptBegin(r.missionId, start, slot, row, freeSlot, t, s, before);
    // Arm before the request can execute any native script, including an uncertain admission.
    if (fight && BypassId() == r.missionId) {
        UnbeatenJourney(onJourney);
        UnbeatenArm(r.missionId, r.id);
    }
    LvSyncBegin("before MissionRequestById");
    const int callResult = CallRequestById(r.missionId, slot, start);
    if (callResult != 0) {
        AttemptMatch(nullptr, false, false);
        return Refuse("native request outcome uncertain after exception; restart game");
    }
    const uint8_t* q = after + (size_t)freeSlot * qSz;
    uint32_t qid = 0;
    uint64_t mode = 0;
    const bool rd = Copy(after, at::MissionQueue(), qBytes);
    if (rd) {
        memcpy(&qid, q + 4, 4);
        memcpy(&mode, q + 0x14, 8);
    }
    if (!AttemptMatch(after, rd, true)) {
        Log("Rematch: native request #%llu uncertain (id %u, mode %llu): %s", (unsigned long long)Attempt().sequence,
            qid, (unsigned long long)mode, Attempt().reason);
        return Refuse("native request outcome uncertain; no fight effects armed; restart game");
    }
    char hb[kMaxQueueSlotSize * 3 + 4];
    Hex(hb, sizeof(hb), (uint64_t)q, qSz);
    if (fight) {
        ExecDirectArmFight(row, r, start, warp, arenaOnly, freeSlot, q, t, entryAdmission);
    }
    g_state.store(kInReplay);
    if (fight) g_fightStarts.fetch_add(1);
    g_activeRow.store(row);
    g_openAt = g_replayAt = t;
    g_msAtOpen = s.ms14;
    g_qHashAtOpen = s.qHash;
    g_replayMs = 0;
    g_exitSince = 0;
    g_loadSeen = s.st[2] != 0;
    g_loadDoneAt = 0;
    Log("Rematch: %s %s %s: MissionRequestById(0x%04X, slot byte %u, %u, {101 1000000 10100 0 0 0}) -> queue slot %d req[58]=%s", fight ? "F" : "R-b",
        r.id, fight ? "fight now" : rcore::RouteName(r.route), r.missionId, slot, start, freeSlot, hb);
    Result("started %s (%s, mission 0x%04X%s)", r.id, fight ? (warp ? "fight now" : "shrine before the boss") : rcore::RouteName(r.route), r.missionId,
           fight ? ", at the boss" : "");
    ToastF(cGreen, 8000, fight ? (warp ? "Boss Matches: into the fight with %s..." : "Boss Matches: to the shrine before %s...") : "Boss Matches: starting %s", r.name);
}
void ExecTeleport(int row, const Snap& s, ULONGLONG t) {
    g_noSwap = true;
    ExecDirect(row, s, t, true, true);
    g_noSwap = false;
}
namespace {
// game thread, inside the Fight now mission: warp into the arena trigger once the mission is idle
void DoWarp(const Snap& s, ULONGLONG t) {
    if (g_trainingDestination) return;
    if (NativeGate(s) || !AttemptEffectsAllowed()) return;  // unknown/quarantined requests cannot authorize mutation
    if (s.ms28 != g_fightMission) return;  // a different mission cannot supply fight/position evidence
    if (g_fightRow < 0) return;
    const Row& r = Rows()[(size_t)g_fightRow];
    if (s.st[2] || !s.player || s.st[3] || s.st[4]) return;  // loading / no player / paused: wait
    if (fight::g_active) {
        g_warpPending = false;
        Log("Rematch: F %s: the fight is already on - no warp", r.id);
        if (g_fn.load() == kFnArmed) {
            g_fn.store(kFnPass);
            Log("Rematch: F PASS %s: the fight began before the warp", r.id);
            Result("fight now PASS %s (fight before the warp)", r.id);
        }
        return;
    }
    if (SpawnNow().st == 2) {  // spawned in the arena: only a player still standing at the start point (override did not take) is warped
        float p[4] = {};
        if (!PlayerPos(p)) return;  // the controller is not readable yet: try next frame
        const float sx = p[0] - r.warp[0], sz = p[2] - r.warp[2], ax = p[0] - r.arena[0], az = p[2] - r.arena[2];
        if (!rcore::AtStartPoint(r, p)) {
            g_warpPending = false;
            Log("Rematch: F %s: no warp - the player spawned in the arena (start point override): %.0f %.0f %.0f, %.1f m from the arena point, %.1f m from "
                "the start point",
                r.id, p[0], p[1], p[2], sqrtf(ax * ax + az * az) / 100.0f, sqrtf(sx * sx + sz * sz) / 100.0f);
            if (g_fn.load() == kFnArmed) {
                g_fn.store(kFnWarped);
                g_fnFirst = g_fnLastT = t;
                g_fnDeadline = t + 60000;
                g_fnCheckAt = t + 1500;
            }
            return;
        }
        Log("Rematch: F %s: the player is at the start point despite the spawn override - warping as before", r.id);
    }
    if (s.ms28 != g_fightMission || s.ms14 != g_fightStart) {
        g_warpPending = false;
        Log("Rematch: F %s: not warping - mission 0x%X / retry point %u is not the Fight now start (the script moved the retry point)", r.id, s.ms28,
            s.ms14);
        if (g_fn.load() == kFnArmed) {
            g_fn.store(kFnFail);
            Result("fight now FAIL %s: not at the start point (mission 0x%X, retry point %u)", r.id, s.ms28, s.ms14);
        }
        return;
    }
    if (s.online || s.guest) {
        g_warpPending = false;
        if (g_fn.load() == kFnArmed) g_fn.store(kFnFail);
        return Refuse("online / co-op during Fight now: no warp");
    }
    float before[4] = {}, after[4] = {};
    if (!PlayerPos(before)) return;  // the controller is not readable yet: try next frame
    g_warpPending = false;
    const int rc = CallWarp(r.arena[0], r.arena[1], r.arena[2], r.arena[3]);
    PlayerPos(after);
    ++g_warps;
    if (g_fn.load() == kFnArmed) {
        g_fn.store(kFnWarped);
        g_fnFirst = t;
        g_fnDeadline = t + 60000;  // an intro cutscene after the trigger can be long; loading / paused time is added on top
    }
    g_fnCheckAt = t + 1500;
    g_fnLastT = t;
    Log("Rematch: F %s: warp #%d into the arena (%s): Player::SetPos path -> %s (step %d); player %.0f %.0f %.0f -> %.0f %.0f %.0f (target %.0f %.0f %.0f yaw %.0f) %.1f s "
        "after the start",
        r.id, g_warps, r.arenaSrc, rc == 0 ? "ok" : rc == 1 ? "NO PLAYER" : "EXCEPTION", WarpStep(), before[0], before[1], before[2], after[0], after[1], after[2],
        r.arena[0], r.arena[1], r.arena[2], r.arena[3], (double)(t - g_replayAt) / 1000.0);
    if (rc != 0) {
        g_fightWarp = false;
        if (g_fn.load() == kFnWarped) {
            g_fn.store(kFnFail);
            Log("Rematch: F FAIL %s: the warp call failed (step %d)", r.id, WarpStep());
            Result("fight now FAIL %s: warp call failed (step %d)", r.id, WarpStep());
        }
        ToastF(cRed, 8000, "Boss Matches: the arena warp failed (see the log); you are at the start point");
    } else {
        Log("Rematch: F %s: after warp #%d the player is %s the trigger box", r.id, g_warps, rcore::InTriggerBox(r, after) ? "inside" : r.boxOk ? "OUTSIDE" : "(no box data)");
        ToastF(cGreen, 5000, "Boss Matches: into the arena - %s", r.name);
    }
}

// game thread, every tick inside the Fight now mission: PASS = a BossBattleMode after the first warp; re-warp (<= 3) when the
// player is not in the trigger box 1.5 s after a warp; FAIL = no fight 8 s after the first warp (loading time not counted)
void FnVerify(const Snap& s, ULONGLONG t) {
    if (NativeGate(s) || !AttemptEffectsAllowed()) return;  // unknown/quarantined requests cannot authorize mutation
    if (s.ms28 != g_fightMission) return;  // replay exit settles later; never act on the destination mission
    if (g_trainingDestination) {
        const int route = BrTripsNativeRoute(g_fightMission);  // the Trips tool's native_route
        if (route != g_trainingRoute) {
            g_trainingRoute = route;
            const char* label = route == 1 ? "native pending" : route == 2 ? "native" : route == 3 ? "fallback pending" : route == 4 ? "fallback" : route == 5 ? "failed" : route == 6 ? "arena only (no boss)" : "ended";
            const char* id = g_fightRow >= 0 ? Rows()[(size_t)g_fightRow].id : "?";
            Log("Rematch: F %s: route=%s (Training owns destination; BR warps=%d)", id, label, g_warps);
            Result("fight now %s: route=%s", id, label);
            if (route == 2 || route == 4 || route == 6) g_fn.store(kFnPass);
            else if (rcore::FnFailOnRoute(route, g_fn.load() == kFnPass)) g_fn.store(kFnFail);
        }
        return; // never fall through to global fight-count PASS or BR rewarp/nudge
    }
    if (g_fn.load() != kFnWarped || g_fightRow < 0) return;
    const Row& r = Rows()[(size_t)g_fightRow];
    if (g_fightArenaOnly) {  // #107514: in the arena with no boss is the goal: no fight deadline, no nudge, no rewarp
        g_fn.store(kFnPass);
        Log("Rematch: F %s: Train in this arena - in the arena after warp #%d, no boss requested", r.id, g_warps);
        Result("train in arena %s: in the arena, no boss", r.id);
        return;
    }
    const ULONGLONG dt = g_fnLastT ? t - g_fnLastT : 0;
    g_fnLastT = t;
    if (fight::g_fights > g_fnFights0) {
        float p[4] = {};
        PlayerPos(p);
        g_fn.store(kFnPass);
        Log("Rematch: F PASS %s: BossBattleMode %.1f s after warp #1 (%d warp%s), player %.0f %.0f %.0f", r.id, (double)(t - g_fnFirst) / 1000.0, g_warps,
            g_warps == 1 ? "" : "s", p[0], p[1], p[2]);
        Result("fight now PASS %s %.1fs warps=%d", r.id, (double)(t - g_fnFirst) / 1000.0, g_warps);
        return;
    }
    if (s.st[2] || s.st[3] || s.st[4]) {  // loading (a boss intro) / paused: the clock stops
        g_fnDeadline += dt;
        g_fnCheckAt += dt;
        return;
    }
    if (t >= g_fnDeadline) {
        float p[4] = {};
        PlayerPos(p);
        g_fn.store(kFnFail);
        Log("Rematch: F FAIL %s: no BossBattleMode within %s (%d warps, gate %s); player %.0f %.0f %.0f %s the trigger box (%s)", r.id, g_gateReq ? "180 s of the gate request" : g_fightWarp ? "60 s of warp #1" : "60 s of the landing", g_warps,
            g_gateReq ? "requested" : g_gateWant.load() ? "never polled" : "-", p[0], p[1],
            p[2], rcore::InTriggerBox(r, p) ? "inside" : "outside", r.arenaSrc);
        Result("fight now FAIL %s: no fight in time (warps=%d)", r.id, g_warps);
        return;
    }
    if (s.ms14 == g_fightStart && !g_fightWarp && !g_gateReq && r.atFight && r.bossOk && !g_warps && t - g_fnFirst > (ULONGLONG)Config().fightNudgeMs && !fight::g_active) {  // #70586: was a fixed 10 s, most of a real load's 20 s
        float p[4] = {};
        if (PlayerPos(p)) {
            float dx = p[0] - r.boss[0], dz = p[2] - r.boss[2];
            const float d = sqrtf(dx * dx + dz * dz);
            if (d > 600.0f) {  // farther than 6 m: the duel range is 8 m
                dx /= d;
                dz /= d;
                const float x = r.boss[0] + dx * 400.0f, z = r.boss[2] + dz * 400.0f, y = r.boss[1] + 100.0f;
                const float yaw = atan2f(r.boss[0] - x, r.boss[2] - z) * 57.2957795f;
                const int rc = WarpOk() ? CallWarp(x, y, z, yaw) : 9;
                ++g_warps;
                Log("Rematch: F %s: no fight %.1f s after the landing at %.1f m from the boss (a duel starts inside 8 m) - %s to 4 m in front of it", r.id, (double)(t - g_fnFirst) / 1000.0,
                    d / 100.0f, rc == 0 ? "warped" : "warp FAILED");
            }
        }
    }
    if (t >= g_fnCheckAt) {
        float p[4] = {};
        if (!PlayerPos(p)) return;
        const float dx = p[0] - r.arena[0], dz = p[2] - r.arena[2];
        const bool in = rcore::InTriggerBox(r, p) || dx * dx + dz * dz < 600.0f * 600.0f;
        // re-warp only when a load put the player back at the start point (the 1.2.1 failure), never when the game's own intro moved them
        const float sx = p[0] - r.warp[0], sz = p[2] - r.warp[2];
        const bool backAtStart = sx * sx + sz * sz < 500.0f * 500.0f;
        if (s.ms14 == g_fightStart && !in && backAtStart && g_fightWarp && !g_gateReq && g_warps < 3 && !fight::g_active) {
            Log("Rematch: F %s: player %.0f %.0f %.0f is not in the trigger box 1.5 s after warp #%d - warping again", r.id, p[0], p[1], p[2], g_warps);
            g_warpPending = true;
            g_warpDue = t;
        }
        g_fnCheckAt = t + 1500;
    }
}

// game thread, inside the Fight now mission: open the boss gate the way the game does (door / StartWarp), once
void GateTick(const Snap& s, ULONGLONG t) {
    if (NativeGate(s) || !AttemptEffectsAllowed()) return;  // unknown/quarantined requests cannot authorize mutation
    const uint32_t want = g_gateWant.load();
    if (g_trainingDestination && want) {
        // #88390: route 2 (native alive) can be an idle same-character body (RB24D 574946); a gate the script itself waits on
        // (RightsCheck sees its key) is still requested then. Fallback / failed / unowned routes keep the door shut.
        const int route = BrTripsNativeRoute(g_fightMission);  // the Trips tool's native_route
        if (route != 1 && !(route == 2 && g_fightRow >= 0 && NativeEntryGateFind(g_fightMission, Rows()[(size_t)g_fightRow].placement))) {
            if (FreshDone()) Log("Rematch: Fight again direct: the boss script did not start after the reload (route %d)", route);
            g_gateWant.store(0);
            return;
        }
        if (!g_trGateArmed) {
            if (s.st[2] || s.st[3] || s.st[4] || !s.player || s.ms28 != g_fightMission) return;
            g_trGateArmed = true;
            g_gateDue = t + 5000;  // after Training's own move (3 s settle)
        }
    }
    if (!want || g_gateReq || !g_gateDue || t < g_gateDue || g_fightRow < 0) return;
    if (s.st[2] || s.st[3] || s.st[4] || !s.player || fight::g_active) {
        static ULONGLONG last = 0;
        if (last && t > last && t - last < 1000) g_gateDue += t - last;  // loading / paused time does not count
        last = t;
        return;
    }
    const Row& r = Rows()[(size_t)g_fightRow];
    if (s.online || s.guest || s.ms28 != g_fightMission) {
        g_gateWant.store(0);
        return;
    }
    if (!g_gateSeen.load()) {
        if (t - g_gateDue > 30000) {
            g_gateWant.store(0);
            Log("Rematch: F %s: the boss start never waited for gate %u in 30 s of play (%u exclusive-right checks seen) - not requesting", r.id, want,
                g_gateChecks.load());
            if (!g_trainingDestination && (g_fn.load() == kFnArmed || (g_fn.load() == kFnWarped && !g_fightWarp))) {
                g_fn.store(kFnFail);
                Result("fight now FAIL %s: boss start not waiting for gate %u", r.id, want);
            }
        }
        return;
    }
    g_gateReq = true;
    alignas(16) uint8_t key[16];
    memcpy(key, g_gateKey, 16);
    const int slot = g_gateSlot.load();
    char hb[64];
    Hex(hb, sizeof(hb), (uint64_t)key, 16);
    int rc = 0;
    if (!F_RIGHTSREQ) rc = 1;  // #anybuild: site not resolved on this build - no call
    else {
        __try {
            ((void (*)(uint32_t, const uint8_t*))F_RIGHTSREQ)((uint32_t)slot, key);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            rc = 1;
        }
    }
    Log("Rematch: F %s: requested the boss gate's exclusive right (slot %d, key %s) as the %s would -> %s", r.id, slot, hb,
        r.GateDoor() ? "boss door" : "arena box", rc ? "EXCEPTION" : "ok");
    if (g_trainingDestination) {
        if (!rc) BrNativeGateOpened(g_fightMission);
        return;
    }
    if (g_fn.load() == kFnArmed) {
        g_fn.store(kFnWarped);
        g_fnFirst = g_fnLastT = t;
        g_fnCheckAt = t + 3600000;
    }
    if (g_fn.load() == kFnWarped) g_fnDeadline = t + 180000;  // the gate intro: fade, RTM cutscene (Okita, Solitary Blade: ~60 s unskipped), create
    if (rc) {
        g_fn.store(kFnFail);
        Result("fight now FAIL %s: gate request exception", r.id);
    }
}

// TrackReplay parts (#160041): moved verbatim; each runs exactly where its block was.
// Return to Title while a rematch is active. True = went idle.
static bool TrackTitleExit(const Snap& s, ULONGLONG t) {
    // #79802/#79884: Return to Title never reaches the exit branches below (they need a player), so 'rematch active' outlived the title.
    // At the title the game manager pointer is null (pc2: state held 2.5 min with player=0 loading=0), so gm is not required.
    // gm readable: no player and no load for 20 s. gm null (load flag unreadable): 90 s, longer than any load seen (73.7 s).
    static ULONGLONG titleSince = 0;
    if (g_state.load() != kIdle && !s.player && !s.st[2]) {
        if (!titleSince) titleSince = t;
        else if (t - titleSince > (s.gm ? 20000u : 90000u)) {
            titleSince = 0;
            Log("Rematch: no player and no load for %u s (Return to Title) - idle", s.gm ? 20u : 90u);
            Result("exited %s (title)", RowName(g_activeRow.load()));
            ToIdle("returned to title", true);  // normal exit: restores run, a clean active/returning phase clears (a quarantine here would block every later attempt)
            return true;
        }
    } else titleSince = 0;
    return false;
}

// kMenuOpen: the replay menu is open; wait for a start or give up.
static void TrackMenuOpen(const Snap& s, ULONGLONG t) {
    const int busy = ReplayMenuBusy();
    if (busy == 1) {
        g_menuSeen = true;
        g_closedSince = 0;
    }
    const bool enq = s.queueOk && s.qHash != g_qHashAtOpen;
    if (enq || s.st[2] || (s.msOk && s.ms14 != g_msAtOpen)) {
        g_state.store(kInReplay);
        g_replayAt = t;
        g_replayMs = 0;
        g_exitSince = 0;
        g_loadSeen = s.st[2] != 0;
        g_loadDoneAt = 0;
        Log("Rematch: replay start seen %.1f s after the menu opened", (double)(t - g_openAt) / 1000.0);
        return;
    }
    if (!g_menuSeen) {
        if (t - g_openAt > 6000) {
            Log("Rematch: the replay menu never showed (+0x48) in 6 s - idle");
            BrTripsPreloadCancel();  // bridge 6550: a world prewarm must not outlive the menu (Trips tool)
            ToIdle("replay menu not seen");
        }
        return;
    }
    if (busy != 1) {
        if (!g_closedSince) g_closedSince = t;
        else if (t - g_closedSince > 5000) {
            Log("Rematch: replay menu closed without a start");
            BrTripsPreloadCancel();  // bridge 6550: a world prewarm must not outlive the menu (Trips tool)
            ToIdle("replay menu closed");
        }
    }
}

// The replay mission load settled: IN the mission (Fight now arms warp/gate/verify).
static void TrackReplayLanded(const Snap& s, ULONGLONG t) {
    g_replayMs = s.ms14;
    g_replayIn.store(true);
    Log("Rematch: IN replay mission (stage %u) %.1f s after the start (the load itself ended %.1f s after it)", s.ms14,
        (double)(t - g_replayAt) / 1000.0, (double)(g_loadDoneAt - g_replayAt) / 1000.0);
    g_loadMs.store((uint32_t)(g_loadDoneAt - g_replayAt));
    Result("in mission %s", RowName(g_activeRow.load()));
    if (g_fight.load()) {
        g_fightByMission = s.ms28 == g_fightMission;
        Log("Rematch: F landed: retry point (+14h) %u %s start point %u; mission state +28h = 0x%X (%s)", s.ms14,
            s.ms14 == g_fightStart ? "== the requested" : "!= the requested", g_fightStart, s.ms28,
            g_fightByMission ? "the requested mission: exit = it changes" : "not the mission id: exit = the retry point changes, as R-b");
        if (s.ms14 != g_fightStart && strcmp(SpawnNow().last, "arena") != 0)
            ToastF(cOrange, 8000, "Boss Matches: the game did not use the boss start point (see the log)");
        if (g_fightWarp && !g_warps) {  // landed (3 s with no load and a player) + 1 s settle
            g_warpPending = true;
            g_warpDue = t + 1000;
        }
        if (g_gateWant.load()) g_gateDue = t + (g_fightWarp ? 2500 : 1000);
        if (g_gateWant.load() && TeleLoad().on && TeleLoad().gateMs >= 0 && TeleLoad().gateMs < 2500 && strcmp(SpawnNow().last, "arena") == 0) {  // #12444: spawned in the arena, nothing to wait for
            g_gateDue = t + (ULONGLONG)TeleLoad().gateMs;
            Log("Rematch: TELEPORT gate request in %d ms (spawned in the arena; plain = 2500)", TeleLoad().gateMs);
        }
        if (!g_fightWarp && g_gateWant.load()) {
            // gate only: GateTick requests the right and starts the verification
        } else if (!g_fightWarp && g_fn.load() == kFnArmed) {  // the mission starts at the fight: no warp, just verify
            g_fn.store(kFnWarped);
            g_fnFirst = g_fnLastT = t;
            g_fnDeadline = t + 60000;
            g_fnCheckAt = t + 3600000;
        }
    }
}

// kInReplay before the mission is reached: load edges, landing, load timeout.
static void TrackReplayLoad(const Snap& s, ULONGLONG t) {
    if (s.st[2]) {
        g_loadSeen = true;
        g_loadDoneAt = 0;
    } else if (g_loadSeen && s.gm && s.player && s.msOk && !s.st[3] && !s.st[4]) {
        if (!g_loadDoneAt) g_loadDoneAt = t;
        else if (t - g_loadDoneAt > (g_fight.load() ? (ULONGLONG)Config().fightSettleMs : TeleLoad().on ? 1000u : 3000u)) {  // #12444 teleport: 1 s settle instead of 3 s; #70586 every Fight now: FightSettleMs
            TrackReplayLanded(s, t);
        }
    }
    if (!s.gm || !s.player || !s.msOk || s.st[3] || s.st[4]) g_loadDoneAt = 0;  // consecutive valid, unpaused frames
    // state-based: give up only when no load began within 120 s of the request, or a begun load never finished in 20 min
    if (!g_replayMs && ((!g_loadSeen && t - g_replayAt > 120000) || t - g_replayAt > 1200000)) {
        Log("Rematch: %s - idle", g_loadSeen ? "the mission load did not finish in 20 min" : "no mission load began within 120 s of the request");
        ToIdle("replay load timeout");
    }
}

// Fight now by mission id: in-mission loads, warp/gate/verify. True = still in the fight mission.
static bool TrackFightInMission(const Snap& s, ULONGLONG t) {
    if (s.st[2] && !g_fightLoading) {
        ++g_fightLoads;
        Log("Rematch: F load inside the mission #%d (death / retry, or leaving) - retry point %u", g_fightLoads, s.ms14);
        if (fight::g_active || fight::BossModeOpen()) {  // dying never runs BossBattleModeEnd: the stale flag made DoWarp skip the re-entry (user saw the player left at the door)
            fight::CloseBossMode("F load inside the mission");
            Log("Rematch: F load during a boss fight (death / retry) - fight flag cleared so the warp re-enters the arena");
            if (g_gateWant.load()) {  // the boss script restarts and waits for the gate again: re-arm the gate request after the warp
                g_gateReq = false;
                g_gateSeen.store(false);
                g_gateDue = 0;
            }
            StagedWaveReset();  // the script restarts; the next idle arms Full or Final again
        }
    }
    if (!s.st[2] && g_fightLoading && g_fightWarp && !(g_gateReq && g_fn.load() == kFnWarped)) {  // a reload (death / retry) ended: back into the arena; never during a gate intro
        g_warpPending = true;
        g_warpDue = t + 4500;  // 1.5 s after the 3 s settle the landing uses
        if (g_gateWant.load() && !g_gateDue) g_gateDue = t + 4500 + 2500;  // retry: request the gate right again after the warp
    }
    g_fightLoading = s.st[2] != 0;
    StagedWaveWatch(s, g_fightMission);
    if (g_warpPending && t >= g_warpDue) DoWarp(s, t);
    GateTick(s, t);
    FnVerify(s, t);
    if (!s.msOk || s.ms28 == g_fightMission || s.st[2]) {
        g_exitSince = 0;
        return true;
    }
    return false;
}
}  // namespace

void TrackReplay(const Snap& s, ULONGLONG t) {
    if (TrackTitleExit(s, t)) return;
    if (!s.gm) { g_loadDoneAt = 0; g_exitSince = 0; return; }  // an unreadable stop block is not a load-down edge
    const int st = g_state.load();
    if (st == kMenuOpen) {
        TrackMenuOpen(s, t);
        return;
    }
    if (st != kInReplay) return;
    if (!g_replayMs) {
        TrackReplayLoad(s, t);
        return;
    }
    if (g_fight.load() && g_fightByMission) {  // Fight now: the mission id decides (a retry or a script retry point keeps it)
        if (TrackFightInMission(s, t)) return;
    } else if (s.msOk && s.ms14 == g_replayMs && !s.st[2]) {
        if (g_warpPending && t >= g_warpDue) DoWarp(s, t);
        GateTick(s, t);
        FnVerify(s, t);
        g_exitSince = 0;
        return;
    }
    if (!s.msOk || !s.player || s.st[2] || s.st[3] || s.st[4]) { g_exitSince = 0; return; }
    if (!g_exitSince) g_exitSince = t;
    else if (t - g_exitSince > 5000) {
        Log("Rematch: replay mission exited (stage now %u, mission state +28h 0x%X)%s", s.ms14, s.ms28,
            g_fight.load() ? (SpawnNow().st == 2 ? " - Fight now over (the spawn record is restored next)" : " - Fight now over (nothing was patched, nothing to restore)") : "");
        Result("exited %s", RowName(g_activeRow.load()));
        ToIdle("replay mission exit", true);
    }
}

// #79955: called by the UI worker every ~33 ms, outside the game's frame pump (which may not run at the title).
void TitleWatchdog() {
    static rcore::TitleWatch w;
    static ULONGLONG nextAt = 0;
    const ULONGLONG t = Ms();
    if (t < nextAt) return;
    nextAt = t + 250;
    if (g_state.load() == kIdle) { w.since = 0; return; }
    const Snap s = ReadSnap();
    // v3 (#80182): the mission field is stale at the title (still the last mission), so it is not used; an unreadable game state counts as loading
    if (w.StepSnap(true, s.player, s.gm != 0, s.st[2] != 0, t)) {
        Log("Rematch: no player, no load and no mission for 20 s (Return to Title) - idle");
        Result("exited %s (title)", RowName(g_activeRow.load()));
        ToIdle("returned to title", true);  // normal exit: restores run, a clean active/returning phase clears (a quarantine here would block every later attempt)
    }
}
void PrepareGateRights() {
    g_gateOk = GroupOk("GATE", &g_gateWhy);
    if (g_gateOk) {
        F_RIGHTSREQ = Site("fn:RightsRequest");
        void* orig = nullptr;
        if (!InstallCallRetarget("call:RightsCheck", (void*)&RightsCheckHook, &orig, &g_gateWhy)) g_gateOk = false;
        else g_rightsCheckOrig = (RightsCheckFn)orig;
    }
}

// ---- what other files may read ----
bool GateOk() { return g_gateOk; }
const char* GateWhy() { return g_gateWhy; }
uint32_t GateWant() { return g_gateWant.load(); }
int StateNow() { return g_state.load(); }
int ActiveRow() { return g_activeRow.load(); }
bool ReplayIn() { return g_replayIn.load(); }
bool FightOn() { return g_fight.load(); }
bool PracticeOwned() { return g_practiceOwned.load(); }
uint32_t LoadMs() { return g_loadMs.load(); }
bool GateReq() { return g_gateReq; }
int FightLoads() { return g_fightLoads; }
bool FightWarp() { return g_fightWarp; }
bool TrainingDestination() { return g_trainingDestination; }
bool FightArenaOnly() { return g_fightArenaOnly; }
int FightRow() { return g_fightRow; }
int Warps() { return g_warps; }
int LastFightRow() { return g_lastFightRow; }
ULONGLONG LastFightEnd() { return g_lastFightEnd; }
int FnNow() { return g_fn.load(); }
ULONGLONG FnFirst() { return g_fnFirst; }
}  // namespace rematch
}  // namespace addon

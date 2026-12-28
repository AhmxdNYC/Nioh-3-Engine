// rematch.cpp - the boss rematch engine of Nioh3BossRematch (notes\boss-rematch-addon.md, notes\rematch-all-bosses.md).
// Routes (catalogue column `route`):
//   R  listable Battle Scroll mission: R-a = the game's replay menu (MenuOpenMissionReplay(0,0,6)), R-b = MissionRequestById(id,
//      slot byte, 0, params) = the shrine replay confirm (session 2026-10-08). R-b only for a mission cleared on this journey.
//   H  hidden duel: R-b direct (no patch needed), or R-a with the reverted un-hide ([Rematch] HiddenDuels = 1).
//   D  unlisted shipped record (master duels): R-b direct, cleared-on-this-journey only.
//   E  one of the 20 Waves rows (Picture Scroll records, mission 0xCC96). DEV default searches a key seed and does not
//      rewrite the emaki map (scrollctl noseedpick turns that rewrite back on). After the load, one shared warp walks the
//      live record point, then x±600, z±600, then those four directions at 1500, until wave state is 3. State 1 after that
//      ends the wave fight. These rows are not boss fights and do not arm a boss bar. Training arenas do not pick them.
//   X  no mission: started through the Trips tool where the catalogue knows a way (rm_reach.h), else listed greyed with the reason.
//   F  "Fight now (straight to the boss)" = route E1 of the build note, for R / H / D rows ([Rematch] FightNow = 1): the same R-b call
//      with the boss's start point as the third argument, MissionRequestById(id, slot byte, startPoint, params). The argument is
//      the request's +0xC start point (0 = the mission default, 1C17D8C), the value Continue passes for the saved retry point
//      (MissionStartFromSave 22375A9: [[MissionMgr]+8]+14h). The start point (catalogue stage_mission) is the one next to the boss
//      arena (tools/rematch_catalog.py pick_fight_start). Nothing is patched, so nothing has to be restored; a retry reloads at the
//      same start point because the mission state's retry point (+14h) is that start point. The Emaki-record patch of the design
//      cannot host a story boss (notes/rematch-all-bosses.md s.3: 0xCC96 only builds its own Picture Scroll placements).
//      Two lines per boss: "Fight now (in the arena)" = the start above + a warp to a point just inside the arena trigger box
//      ([Rematch] FightNowWarp = 1) once the mission has loaded (and again after every reload inside it, until the fight starts),
//      through the game's own warp (the tail of the script native Player::SetPos 23AB4DC, replayed with our x y z yaw), so the
//      game's trigger starts the fight; "Shrine before the boss" = the start alone. Every BossBattleMode start logs the player
//      position; [Rematch] ArenaCapture = 1 also appends it to Nioh3BossRematch_arenas.tsv, which overrides the catalogue point.
// Every game call and every write runs on the game thread (the per-frame pump); the UI / pipe only post a request word. No story
// flag is ever written. Solo / offline only (gates re-checked on the game thread right before every call).
#include "rematch.h"
#include "../../common/session_hold.h"
#include "rm_say.h"
#include "rm_start.h"
#include "rm_rows.h"
#include "rm_attempt.h"
#include "rm_calls.h"
#include "rm_level.h"
#include "rm_warp.h"
#include "rm_waves.h"
#include "rm_fight.h"
#include "rm_scroll.h"
#include "rm_cover.h"
#include "rm_again.h"
#include "rm_endbox.h"
#include "rm_amrita.h"
#include "host.h"
#include "rm_reach.h"

namespace addon {
namespace rematch {
namespace {
std::atomic<uint64_t> g_requestEpoch{0};
std::atomic<uint32_t> g_req{0};  // kind | (row + 1) << 8
uint64_t g_qHash = 0;

bool DlcStartKind(uint32_t kind) {
    return kind == kReqDirect || kind == kReqEmaki || kind == kReqFight || kind == kReqShrine || kind == kReqTeleport ||
           kind == kReqNativeAgain;
}
}  // namespace
bool Post(uint32_t kind, int row, const char* via) {
    static const char* const kn[] = {"", "R-a open the replay menu", "R-b direct start", "abort", "Picture Scroll (E1 redirect)", "Picture Scroll (game's pick)",
                                     "Fight now (in the arena)", "Shrine before the boss", "leave the mission (return)", "Practice Yamagata (native shrine)", "return from practice", "Teleport to arena (fast load)", "return and fight the same native boss again",
                                     "(retired)", "(retired)", "(retired: Boss Rush is Nioh3BossRush.dll)",
                                     "(retired: Boss Rush is Nioh3BossRush.dll)", "(retired: Carnage Select is Nioh3Carnage.dll)"};
    static_assert(sizeof(kn) / sizeof(kn[0]) == kReqCount, "every ReqKind needs a name: #79507 crashed reading past this table");
    if (row >= 0 && DlcStartKind(kind)) {
        const char* why = DlcLockForRow(row);
        if (why) {
            Log("Rematch: DLC lock refused %s for %s (%s)", kind < kReqCount ? kn[kind] : "unknown", RowName(row), why);
            return false;
        }
    }
    g_requestEpoch.fetch_add(1);
    g_req.store(kind | ((uint32_t)(row + 1) << 8));
    Log("Rematch: request %s%s%s queued from %s", kind < kReqCount ? kn[kind] : "unknown", row >= 0 ? " for " : "", RowName(row), via);
    return true;
}
namespace {
// user 20261018: our fight flag was found stale (BossBattleMode at a save load with no mission, no boss): the native boss mode itself may still
// be on (no fast travel), so 'Leave arena' stays offered until a load, a mission, a real fight or Leave arena itself ends it.
std::atomic<bool> g_staleBbm{false};
}  // namespace
void StaleBossModeOver() { g_staleBbm.store(false); }
namespace {
// ---- execution (game thread) ----
uint32_t g_pend = 0;
ULONGLONG g_pendAt = 0;
// player position on the last frame before the latest load began (the game's boss intro can load + move the player after the
// arena trigger: Yamagata 2026-10-09 trigger at ~337700 -> load -> BossBattleMode at 334650), for the arena capture
float g_posLive[4] = {}, g_posAtLoad[4] = {};
bool g_posLiveOk = false, g_posAtLoadOk = false, g_wasLoading = false;
ULONGLONG g_loadRiseAt = 0;
// Tick: a load begins / ends (position at load, fight flag cleared, stale no-boss boss mode), live position; true = a load ended this frame
static bool TickLoadEdges(const Snap& s, ULONGLONG t) {
    if (s.gm && s.st[2] && !g_wasLoading) {  // a load begins: keep where the player stood on the frame before
        memcpy(g_posAtLoad, g_posLive, sizeof(g_posAtLoad));
        g_posAtLoadOk = g_posLiveOk;
        g_loadRiseAt = t;
        // user 20261018: a load ends any native boss mode; BossBattleModeEnd never runs for it, so the flag would block Boss Matches /
        // Practice for the rest of the session (seen after a reload out of a no-boss arena fight: 'in fight' flag lines after the load)
        const bool idle = StateNow() == kIdle;
        if (rcore::ClearFightOnLoad(fight::g_active != 0, idle, SessionHoldsFight())) {
            fight::ForceEnd("world load began");
            Log("Rematch: a world load began during a boss fight without BossBattleModeEnd - fight flag cleared");
        }
        if (idle && g_staleBbm.exchange(false)) Log("Rematch: world load - stale native boss mode no longer offered for Leave arena");
    }
    const bool loadEnded = s.gm && g_wasLoading && !s.st[2];
    if (s.gm) g_wasLoading = s.st[2] != 0;
    {   // user 20261018: BossBattleMode at a save load with no mission and no session = the no-boss arena mode: our flag is stale
        static ULONGLONG loadEndAt = 0;
        static bool wasActive = false, riseNearLoad = false;
        if (loadEnded) loadEndAt = t;
        const bool active = fight::g_active != 0;
        if (active && !wasActive) {
            riseNearLoad = rcore::FightRiseNearLoad(s.gm && s.st[2], t, loadEndAt);
            if (!riseNearLoad) g_staleBbm.store(false);  // a real fight began: not the stale case any more
        }
        wasActive = active;
        if (active && riseNearLoad && rcore::StaleFight(active, riseNearLoad, s.msOk, s.ms28, StateNow() == kIdle, SessionHoldsFight())) {
            fight::ForceEnd("no-boss boss mode at a save load");
            g_staleBbm.store(true);
            wasActive = false;
            Log("Rematch: BossBattleMode began at a save load with no mission (0x%X) and no fight session: no-boss arena mode - fight flag "
                "cleared (Boss Matches / Practice / summon allowed); 'Leave arena' ends the native boss mode", s.ms28);
        }
    }
    if (s.gm && !s.st[2]) g_posLiveOk = s.player && PlayerPos(g_posLive);
    else if (!s.gm) g_posLiveOk = false;
    return loadEnded;
}
// Tick: the mission changed (ends a fight that never ran BossBattleModeEnd)
static void TickMissionChange(const Snap& s, ULONGLONG t) {
    // leaving a mission during a boss fight (the menu's leave, quit to title) never runs BossBattleModeEnd: the "in a boss fight"
    // gate would stay set for the rest of the session (self-test 2026-10-09 21:14). A mission change ends any fight.
    {
        static uint32_t lastMission = 0;
        static rcore::StaleBossModeClose g_staleBossMode;  // #107117 / #107156: Leave Boss Match closes the boss mode after the win window
        if (s.msOk && s.ms28 != lastMission) {
            if (rcore::StaleBossModeOnMissionChange(fight::g_active != 0, fight::BossModeOpen(), lastMission)) {  // #107117: Leave Boss Match
                InterlockedExchange(&fight::g_active, 0);
                if (fight::BossModeOpen()) g_staleBossMode.Arm(t, fight::g_fights);  // #107156: open state closes after the win window
                Log("Rematch: the mission changed (0x%X -> 0x%X) during a boss fight without BossBattleModeEnd - fight flag cleared%s", lastMission,
                    s.ms28, fight::BossModeOpen() ? "; boss mode closes in 20 s unless BossBattleModeEnd" : "");
            }
            if (s.ms28) g_staleBbm.store(false);  // user 20261018: a mission runs: not the no-boss arena mode
            lastMission = s.ms28;
        }
        if (g_staleBossMode.Due(t, fight::g_fights, fight::BossModeOpen()))
            fight::CloseBossMode("mission changed, no BossBattleModeEnd within 20 s");
    }
}
// TickExitRequest helpers (split #163508)
static __forceinline void TickExitHoldLog(const ULONGLONG t, const char* why) {
    static ULONGLONG holdLog = 0;
    if (!holdLog || t - holdLog >= 2000) {
        holdLog = t;
        Log("Rematch: exit held (%s); it stays queued until the mission can leave", why);
    }
}
// Tick requests: an exit / Practice exit / native Fight again request (held while loading, then return or direct retry)
static void TickExitRequest(uint32_t kind, int row, const Snap& s, ULONGLONG t) {
    const char* why = nullptr;
    if (kind == kReqNativeAgain && !NativeAgainOwned(row, s))
        why = "native gate no longer owns this fight";
    else if (!ExitOk()) why = ExitWhy();
    else if (kind == kReqPracticeExit) why = PracticeReturnGate(s);
    else if (const char* exitWhy = ExitGate(s)) why = exitWhy;
    else why = AttemptReturnGate();
    // A stuck scroll load never settles. Send the return now. Any other "loading" or
    // "not settled" exit stays queued: the pipe already said queued, and dropping it
    // left the next row "still pending" after a 0.6-11 s boss-intro load.
    const bool scrollStuck = why && ScrollLoadStuck(s) && !strcmp(why, "native replay has not settled");
    const bool hold = why && !scrollStuck && (!strcmp(why, "loading") || !strcmp(why, "native replay has not settled"));
    if (hold && t - g_pendAt < 20000) {
        TickExitHoldLog(t, why);
    } else if (why && !scrollStuck) {
        g_pend = 0;
        Refuse(hold ? "exit stayed queued 20 s and the mission was still loading or not settled" : why);
    } else {
        g_pend = 0;
        const FadResult fad = kind == kReqNativeAgain && !scrollStuck ? FightAgainDirect(row, s, t) : kFadFallback;
            if (kind == kReqNativeAgain && !scrollStuck && fad == kFadFallback && AgainRouteNow() == kAgainDirect)
                ToastF(cWhite, 5000, "Direct restart not possible now, going through the shrine...");
        if (fad == kFadStarted) {
            Result("fight again requested directly");
        } else if (fad == kFadRefused) {
            // one message already posted by FightAgainDirect / ExecDirect
        } else {
        AttemptReturning(s);
        const int rc = CallReturn();
        AttemptReturned(rc == 0);
        if (rc) AttemptQuarantine("return call exception");
        if (!rc && kind == kReqNativeAgain) {
            NativeAgainWait(row, t);
            if (rcore::WavesRow(Rows()[(size_t)row])) ScrollCoverOn(Rows()[(size_t)row].name, t);
            Log("Rematch: native gate retry waits for return cleanup (%s)", Rows()[(size_t)row].id);
        }
        if (scrollStuck) Log("Rematch: exit: MissionRequestReturn during a stuck scroll load (mission 0x%X, retry %u) -> %s", s.ms28, s.ms14, rc ? "EXCEPTION" : "requested");
        Log("Rematch: exit: MissionRequestReturn(params, 1) from mission 0x%X (retry point %u) -> %s", s.ms28, s.ms14, rc ? "EXCEPTION" : "requested");
        Result(rc ? "exit failed" : "exit requested");
        }
    }
}

// TickRequests helpers (split #164808)
static __forceinline void TrTake(const ULONGLONG& t) {
    if (const uint32_t r = g_req.exchange(0)) {
        if (g_pend) Refuse("a request is already pending");
        else {
            g_pend = r;
            g_pendAt = t;
        }
    }
}
static __forceinline void TrAbort() {
    g_pend = 0;
    if (StateNow() == kIdle) Refuse("nothing active");
    else if (ReplayIn() || EmakiTrack().st == rcore::kEIn) Refuse("inside the mission (it restores on exit)");
    else {
        Log("Rematch: abort - restoring now");
        Result("aborted");
        ToIdle("abort");
    }
}
static __forceinline void TrGated(const char* const& why, const ULONGLONG& t) {
    // The queue stays busy for 10 s after a return. Five seconds is not enough to start the next scroll.
    const ULONGLONG limit = !strcmp(why, "mission queue busy") ? 12000 : 5000;
    if (t - g_pendAt > limit) {
        g_pend = 0;
        Refuse(why);
    }
}
// Tick: take a menu / pipe request and run it once its gates pass
static void TickRequests(const Snap& s, ULONGLONG t) {
    TrTake(t);
    if (g_pend) {
        const uint32_t kind = g_pend & 0xFF;
        const int row = (int)(g_pend >> 8) - 1;
        if (kind == kReqExit || kind == kReqPracticeExit || kind == kReqNativeAgain) {
            TickExitRequest(kind, row, s, t);
        } else if (kind == kReqAbort) {
            TrAbort();
        } else if (const char* why = Gates(s, false)) {
            TrGated(why, t);
        } else if (ReachRow(row)) {  // no mission: the Trips tool's trip, which saves by itself
            g_pend = 0;
            if (kind == kReqFight) ExecReach(row);
            else Refuse("this boss has no mission; use Fight now");
        } else if (const int save = SaveFirst(kind, g_pendAt, t)) {
            if (save == kSaveRefused) g_pend = 0;
            CoverSaving(save == kSaveRefused, t);
        } else {
            g_pend = 0;
            if (kind == kReqDirect) ExecDirect(row, s, t, false, false);
            else if (kind == kReqFight) ExecDirect(row, s, t, true, true);
            else if (kind == kReqShrine) ExecDirect(row, s, t, true, false);
            else if (kind == kReqTeleport) ExecTeleport(row, s, t);
            else if (kind == kReqPractice) ExecPractice(row, s, t);
            else if (kind == kReqEmaki) ExecEmaki(row, t);
            else if (kind == kReqScroll) ExecEmaki(-1, t);
            else ExecOpen(row, s);
        }
    }
}
// The "match" service (shared/abi/match_abi.h): the Style Meter's result card reads whether a fight of ours runs.
// Tick writes g_match, the service only reads it.
std::atomic<uint64_t> g_match{0};
const N3MatchSvc kMatchSvc = {N3_SVC_HDR(N3MatchSvc, N3_MATCH_SVC_VERSION),
                              [] { return (int32_t)(MatchMode(g_match.load()) != 0); },
                              [] { return (int32_t)MatchPhase(g_match.load(), GetTickCount64()); },
                              [] { return (int32_t)MatchMode(g_match.load()); }};
void MatchTick() {
    const ULONGLONG t = GetTickCount64();
    g_match.store(MatchNext(g_match.load(), MatchModeOf(ReplayIn(), FightOn() || ReachFighting(), PracticeOwned()), t));
    // GameState v3 match_held: a match of ours is loading, running or over but not left yet, or its saves still wait
    static ULONGLONG last = 0;
    static bool held = false;
    const bool now = StateNow() != kIdle || PhaseNow() != aNone || NativeGateMission() || WavesGateNow() || ResumeHold().armed.load() != 0;
    N3SessionHold(N3ToolCore(), "BossMatches", now);  // the Trips tool's "session"
    if (now == held && (!now || t - last < N3SESS_REFRESH_MS)) return;
    const auto* gs = (const N3GameStateApi*)N3SvcGet(N3ToolCore(), N3_GAMESTATE_SVC, 3);
    if (!gs || !N3_SVC_HAS(gs, N3GameStateApi, match_held_set) || !gs->match_held_set) return;
    held = now;
    last = t;
    gs->match_held_set(now ? 1 : 0);
}
// 2.0.28 layers audit: Boss Rematch's report state as Core ctx keys (shared/report_ctx.h), once a second from Tick.
static void ReportCtxTick(ULONGLONG t) {
    static ULONGLONG last = 0;
    static const Nioh3CoreApi* api = nullptr;
    if (last && t - last < N3_REPORT_REFRESH_MS) return;
    last = t;
    if (!api) {
        const HMODULE core = GetModuleHandleW(L"Core.dll");
        const auto get = core ? reinterpret_cast<Nioh3Core_GetApi_t>(GetProcAddress(core, "Nioh3Core_GetApi")) : nullptr;
        const Nioh3CoreApi* a = get ? get(NIOH3_CORE_API_VERSION) : nullptr;
        if (!NIOH3_CORE_HAS_V4(a)) return;
        api = a;
        if (!a->svc_publish(N3_MATCH_SVC, N3_MATCH_SVC_VERSION, &kMatchSvc, (uint32_t)sizeof kMatchSvc, "BossRush"))
            Log("Rematch: service \"%s\" refused (another owner holds the name): no style result card", N3_MATCH_SVC);
    }
    api->ctx_set(N3_REPORT_BR_INMATCH, kMatchSvc.in_match());
    static const int64_t ver = [] { int a = 0, b = 0, c = 0; sscanf_s(ADDON_VERSION, "%d.%d.%d", &a, &b, &c); return (int64_t)a * 10000 + b * 100 + c; }();
    api->ctx_set(N3_REPORT_BR_VERSION, ver);  // the crash upload's module list (tools/reports/src/roster.h), no Nioh3BossRematch_Version lookup
    api->ctx_set(N3_REPORT_BR_BEAT, (int64_t)GetTickCount64());  // last
}
}  // namespace
// for the rest of the DLL (host.h): read from its worker
void MatchFill(MatchNow& m) {
    const int reach = ReachRunRow();  // a boss without a mission: his trip or his fight
    const int row = reach >= 0 ? reach : ActiveRow();
    m.fighting = fight::g_active != 0;
    m.fights = fight::g_fights;
    m.ends = fight::g_ends;
    if ((reach < 0 && !FightOn()) || row < 0 || (size_t)row >= Rows().size() || Rows()[(size_t)row].route == rcore::kE) return;
    m.kind = reach < 0 && FnNow() == kFnIdle ? kMatchShrine : kMatchArena;
    m.journey = reach < 0 && JourneyPicked() ? JourneyPicked() : JourneyCur();
    m.journeyName = m.journey ? journey::Name(m.journey) : "";
    snprintf(m.id, sizeof m.id, "%s", Rows()[(size_t)row].id);
    snprintf(m.name, sizeof m.name, "%s", Rows()[(size_t)row].name);
}
void Tick() {
    const ULONGLONG t = Ms();
    TickSeen(t);
    MatchTick();
    EndBoxTick();
    ReportCtxTick(t);
    Snap s = ReadSnap();
    LvSyncTick(s, t);
    UnbeatenTick(s, t);
    CoverTick(s,t);
    AttemptObserve(s, t);
    if (AttemptWonTake() && PhaseNow() == aActive) RetireWonAttempt();
    if (s.st[2]) RetiredGateEnd();  // a load (return, reload, new mission) ends the retired gate
    AmritaTick(t);
    TickResume(s, t);
    if (PhaseNow() == aReturning && Attempt().standaloneDone) ToIdle("native return landing observed", true);
    if (PhaseNow() == aQuarantined && StateNow() != kIdle) ToIdle("native attempt quarantined");
    const bool loadEnded = TickLoadEdges(s, t);
    SpawnTick(s, t, loadEnded);
    TickMissionChange(s, t);
    if (s.queueOk && s.qHash != g_qHash) {
        if (g_qHash) {
            QueueChanged(t);
        }
        g_qHash = s.qHash;
    }
    if (ScanTake()) DoScan(s);
    AgainTripsTick();
    ReachTick();
    TickRequests(s, t);
    FreshMissionTick(s);
    TrackReplay(s, t);
    TfTick(s, t);
    SelfTestTick(s, t);
    StagedPlaceTick(s);
    ScrollCoverTick(s, t);
    if (StateNow() == kEmaki) LogEmakiWave();
    ScrollGiveTick();
    TrackEmaki(s, t);
    RetryRefillTick(s, t);
    NativeGateRetryTick(s, t);
    CoverTick(s,t);
}

// ---- what other files may read ----
uint64_t RequestEpoch() { return g_requestEpoch.load(); }
uint32_t RequestWord() { return g_req.load(); }
bool StaleBossMode() { return g_staleBbm.load(); }
uint32_t RequestPending() { return g_pend; }
const float* PosAtLoad() { return g_posAtLoad; }
bool PosAtLoadOk() { return g_posAtLoadOk; }
ULONGLONG LoadRiseAt() { return g_loadRiseAt; }
}  // namespace rematch
void MatchRead(MatchNow& m) {
    m = MatchNow{};
    m.journeyName = "";
    if (rematch::Live()) rematch::MatchFill(m);
}
void Say(const char* fmt, ...) {
    char b[160];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    rematch::ToastF(rematch::cGreen, 8000, "%s", b);
}
}  // namespace addon

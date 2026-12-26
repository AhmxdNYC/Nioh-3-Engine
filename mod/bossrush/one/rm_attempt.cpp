// rm_attempt.cpp - one native start as a transaction: the snapshot of the game state, the gates before a start or an exit, the attempt's phases and
// the trip's resume hold (no trip mission is saved as the place to resume).
#include "rm_attempt.h"
#include "rematch.h"
#include "rm_say.h"
#include "rm_start.h"
#include "rm_fight.h"
#include "rm_scroll.h"
#include "rm_cover.h"
#include "rm_waves.h"

namespace addon {
namespace rematch {
// G-br (audit #15 / #16): no "needs Training" / "needs Enemy AI" helpers any more: no Boss Rematch row needs either (Boss Rush is its
// own mod; the Combat tool reports Enemy AI itself).
// user #6779: Boss Rematch "Return to where I was" state
int ReturnInfo() {  // the Trips tool's state() low bits: 1 spot stored, 2 boss defeated, 4 no boss, 8 swap running, 16 returning; -1 = no tool
    return BrTripsReturnInfo();  // layers audit: was Nioh3Training_ReturnInfo
}
namespace {
std::atomic<ULONGLONG> g_lastTick{0}, g_qChangedAt{0};
}  // namespace
void TickSeen(ULONGLONG t) { g_lastTick.store(t); }
void QueueChanged(ULONGLONG t) { g_qChangedAt.store(t); }
uint32_t PlayerTabSlot0Off() {
    static std::atomic<uint32_t> cached{0};
    uint32_t v = cached.load(std::memory_order_relaxed);
    if (v) return v;
    v = 0xCDu * 0x18u;
    const uint32_t callRva = Grva(0x23A910B);
    uint8_t c[5] = {}, f[36] = {};
    if (g_img.base && callRva && Copy(c, g_img.base + callRva, sizeof(c)) && c[0] == 0xE8) {
        int32_t rel = 0;
        memcpy(&rel, c + 1, 4);
        if (Copy(f, g_img.base + callRva + 5 + rel, sizeof(f)) && f[19] == 0x48 && f[20] == 0x63 && f[21] == 0xC1) {
            if (f[22] == 0x48 && f[23] == 0x8D && f[24] == 0x0C && f[25] == 0x40 &&
                f[26] == 0x48 && f[27] == 0x8B && f[28] == 0x84 && f[29] == 0xCA) {
                uint32_t off = 0;
                memcpy(&off, f + 30, 4);
                if (off >= 0x100u && off <= 0x4000u) v = off;
            } else if (f[22] == 0x48 && f[23] == 0x05 && f[28] == 0x48 && f[29] == 0x8D && f[30] == 0x04 && f[31] == 0x40) {
                uint32_t idx = 0;
                memcpy(&idx, f + 24, 4);
                if (idx >= 0x10u && idx <= 0x400u) v = idx * 0x18u;
            }
        }
    }
    cached.store(v, std::memory_order_relaxed);
    return v;
}
Snap ReadSnap() {
    Snap s;
    uint64_t gm = 0;
    if (Rd(at::GameMain(), gm) && gm) s.gm = Copy(s.st, gm + GameStateOff(), 6);
    uint64_t pt = 0, pl = 0;
    if (Rd(at::PlayerTab(), pt) && pt && Rd(pt + PlayerTabSlot0Off(), pl) && pl) s.player = true;
    uint64_t g = 0, ms = 0;
    if (Rd(at::MissionMgr(), g) && g && Rd(g + 8, ms) && ms) s.msOk = Rd(ms + 0x14, s.ms14) && Rd(ms + 0x28, s.ms28);
    uint8_t q[3 * kMaxQueueSlotSize] = {};
    const size_t qBytes = 3 * QueueSlotSize();
    if (Copy(q, at::MissionQueue(), qBytes)) {
        uint64_t h = 0xCBF29CE484222325ull;
        for (size_t i = 0; i < qBytes; ++i) h = (h ^ q[i]) * 0x100000001B3ull;
        s.qHash = h;
        s.queueOk = true;
    }
    s.queueBusy = Ms() - g_qChangedAt.load() < 10000;
    uint64_t a = 0, ch = 0;
    uint8_t e = 0;
    s.emakiOk = Rd(at::CharMgr(), a) && a && Rd(a, ch) && ch && Rd(ch + ChEmakiOff(0x2C18), e);
    if (s.emakiOk) s.emaki = e != 0;
    uint64_t pm = 0, net = 0;
    uint8_t conn = 0;
    s.onlineOk = Rd(at::PlayMode(), pm) && pm && Rd(pm + 0x34, s.playMode);
    if (s.onlineOk) s.online = s.playMode == 1 || s.playMode == 2;
    s.guestOk = Rd(at::NetMgr(), net) && net && Rd(net + 0x1DC, conn);
    if (s.guestOk) s.guest = conn != 0;
    return s;
}
namespace {
NativeAttempt g_attempt;
uint64_t g_attemptSequence = 0;
std::atomic<int> g_attemptPhase{aNone};
}  // namespace
void AttemptClear() {
    g_attempt = NativeAttempt{};
    g_attemptPhase.store(aNone);  // legacy operational exit, not training completion
}
void AttemptReturned(bool ok) { g_attempt.returnCompleted = ok; }
namespace {
// 1.8.9 (#80065): a native Fight now win leaves the attempt in aActive while the player stands at the Proceed gate, which refused every new
// start until the mission was left. The win is the script's boss-mode end / mission-clear (rematch::NoteNativeWin). Once the boss is dead,
// the player is in the world, not loading or paused, the attempt is settled: the pump retires it with a normal exit (ToIdle normalExit).
std::atomic<uint64_t> g_attemptWonSeq{0};  // attempt sequence a win was seen for
std::atomic<bool> g_attemptWonDone{false};  // set by AttemptObserve (game thread) when that win is settled at the gate
}  // namespace
bool AttemptWonTake() { return g_attemptWonDone.exchange(false); }
const char* AttemptStartGate() {
    const int phase = g_attemptPhase.load();
    return phase == aNone ? nullptr : phase == aQuarantined ? "native request uncertain; restart game before another replay" : "native replay/return still pending";
}
void AttemptQuarantine(const char* why) {
    if (g_attemptPhase.load() == aNone) return;
    if (!g_attempt.reason) g_attempt.reason = why;
    g_attemptPhase.store(aQuarantined);
}
namespace {
ResumeHoldState g_resume;
}  // namespace
void ResumeDeferMap() {
    g_resume.deferMap.store(1);
    g_resume.deferAt = Ms();
}
namespace {
using SaveWriteFn = uint8_t (*)(void*, void*, void*, uint32_t, uint32_t*);
using BackupWriteFn = uint8_t (*)(void*, void*, void*, uint32_t);
using AutosaveFn = void (*)();
SaveWriteFn g_saveWrite = nullptr;
BackupWriteFn g_backupWrite = nullptr;
BackupWriteFn g_rollingBackup = nullptr, g_restoreBackup = nullptr;  // 3.00.x only (common/writer_calls.h)
std::atomic<bool> g_saveHeld{false};  // the main writer's last call was held
bool g_holdOk = false;  // every way the game writes a save or a backup of it goes through the hold
SwWriters g_writers{};  // what those two did (common/trip_save.h)
AutosaveFn g_autoSave = nullptr;
}  // namespace
bool ReadLiveMission(uint32_t& live) {
    uint64_t g = 0, ms = 0;
    live = 0;
    return Rd(at::MissionMgr(), g) && g && Rd(g + 8, ms) && ms && Rd(ms + 0x28, live);
}
namespace {
bool ResumeSkipNow() {
    if (!g_resume.armed.load()) return false;
    uint32_t live = 0;
    const bool ok = ReadLiveMission(live);
    return rcore::ResumeBlocksWrite(true, g_resume.trip.load(), g_resume.source.load(), live, ok, g_resume.session.load() != 0);
}
uint8_t ResumeSaveWrite(void* dir, void* name, void* buf, uint32_t size, uint32_t* err) {
    const bool held = ResumeSkipNow();
    g_saveHeld.store(held);
    if (held) {
        if (err) *err = 0;
        g_resume.skipped.fetch_add(1);
        g_resume.entered.store(1);
        return 1;
    }
    return SwSave(&g_writers, g_saveWrite, dir, name, buf, size, err);
}
// Never held, only counted: the game writes this when a save is loaded. It has deleted the old BACKUP.BIN by then, and what it writes is the
// SAVEDATA.BIN it has just read from the disk: with the main writer held, the one from before the trip. Held = the player has no BACKUP.BIN.
uint8_t ResumeBackupWrite(void* a, void* b, void* c, uint32_t n) {
    return SwBackup(&g_writers, g_backupWrite, a, b, c, n);
}
// Right after a character save, with that save's bytes: a save that was held has no backup either, also when the player has just come home.
uint8_t ResumeRollingBackup(void* a, void* b, void* n, uint32_t d) {
    if (ResumeSkipNow() || g_saveHeld.load()) {
        g_resume.skipped.fetch_add(1);
        return 1;
    }
    return SwBackup(&g_writers, g_rollingBackup, a, b, n, d);
}
uint8_t ResumeRestoreBackup(void* menu, void* b, void* c, uint32_t d) {  // 0 = the game's own "it failed" message
    return ResumeSkipNow() ? uint8_t(0) : SwBackup(&g_writers, g_restoreBackup, menu, b, c, d);
}
}  // namespace
namespace {
// ---- the save before a trip and the one at home: asked for, then seen through until it is on the disk (common/trip_save.h SwStep). In between no save
// is written, so what a crash or a quit inside would lose is on the disk before the trip starts.
enum SaveFor : int { kSaveNone, kSaveTrip, kSaveHome };
std::atomic<int> g_saveFor{kSaveNone};  // the title ends it from the UI worker
SwState g_save{};                       // game thread
ULONGLONG g_saveReq = 0, g_saveSeen = 0;
int SaveRun(ULONGLONG t) {
    const SwIn in = SwRead(&g_writers, (uint32_t)t);
    const int r = SwStep(&g_save, &in);
    if (r == SW_ASK) {
        __try { g_autoSave(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("Rematch: the game's autosave raised an exception (try %d)", g_save.tries); }
    }
    return r;
}
void SaveBegin(int what, ULONGLONG t) {
    g_save = SwState{};
    g_save.t0 = (uint32_t)t - SW_QUIET_MS;
    g_saveFor.store(what);
}
void HomeSaveBegin(long begun, ULONGLONG t) {  // the first try is made: begun = the writer's calls before it
    if (!g_saveWrite || !g_autoSave) return;
    SaveBegin(kSaveHome, t);
    g_save.asked = g_save.tries = 1;
    g_save.tAsk = (uint32_t)t;
    g_save.seq = begun;
}
void HomeSaveTick(const Snap& s, ULONGLONG t) {
    if (g_saveFor.load() != kSaveHome || !s.player || s.st[2] || s.st[3] || s.st[4]) return;
    const int r = g_resume.armed.load() || BrTripsHoldsSaves() ? SW_DONE : SaveRun(t);  // a new trip holds the saves: that one's way home saves
    if (r == SW_DONE) g_saveFor.store(kSaveNone);
    if (r != SW_FAILED) return;
    g_saveFor.store(kSaveNone);
    Log("Rematch: the save at home was not written after %d tries", g_save.tries);
    ToastF(cOrange, 8000, "The game did not save after the boss fight. Pray at a shrine to save.");
}
}  // namespace
// Asked each tick until it is not kSaveWait: a trip starts only from a written save. Inside a running trip nothing can be saved and nothing needs to be (it
// was saved before the first one), so the next boss and Fight again there never wait; nor does a start right after the save at home.
int SaveFirst(uint32_t kind, ULONGLONG request, ULONGLONG t) {
    if (kind == kReqOpen) return kSaveGo;  // the game's own replay menu: the game saves as always
    if (!g_holdOk) { Refuse("your save cannot be protected on this game version"); return kSaveRefused; }
    if (g_resume.armed.load()) {
        if (ResumeSkipNow()) return kSaveGo;
        if (t - request < 3000) return kSaveWait;  // home for less than a second: the save there comes first
    }
    if (BrTripsHoldsSaves()) return kSaveGo;  // from inside a run of another mode: its save is the one from before it
    if (g_saveFor.load() == kSaveHome) return kSaveWait;
    if (g_saveFor.load() != kSaveTrip || g_saveReq != request || t - g_saveSeen > 2000) {
        if (SwFresh(&g_writers, (uint32_t)t)) return kSaveGo;
        if (!g_autoSave) { Refuse("the game cannot save first on this game version"); return kSaveRefused; }
        SaveBegin(kSaveTrip, t);
        g_saveReq = request;
        Log("Rematch: the game saves before the trip");
        ToastF(cWhite, 4000, "Saving first...");
    }
    g_saveSeen = t;
    const int r = SaveRun(t);
    if (r == SW_FAILED) {
        g_saveFor.store(kSaveNone);
        Log("Rematch: no save after %d tries, the trip does not start", g_save.tries);
        Refuse("the game could not save your progress first, so nothing was started");
        return kSaveRefused;
    }
    if (r != SW_DONE) return kSaveWait;
    g_saveFor.store(kSaveNone);
    return kSaveGo;
}
// The title screen ends the hold, so the save that is loaded next is written as always. The game's tick and the UI worker ask: the tick may not run at the
// title. A start or a return on its way can stand without a player for a moment, so it waits longer.
void ResumeTitleTick(const Snap& s, ULONGLONG t) {
    static SRWLOCK lock = SRWLOCK_INIT;
    static StState title{};
    if (!TryAcquireSRWLockExclusive(&lock)) return;
    const int phase = g_attemptPhase.load();
    if (!g_resume.armed.load() && g_saveFor.load() == kSaveNone) title = StState{};
    else if (StStep(&title, (uint32_t)t, s.player, s.st[2] != 0, s.gm, g_resume.entered.load() && phase != aAwaitLoad && phase != aReturning)) {
        Log("Rematch: the title screen: saves run again (trip 0x%X, %d had waited)", g_resume.trip.load(), g_resume.skipped.load());
        g_resume.armed.store(0);
        g_resume.session.store(0);
        g_resume.entered.store(0);
        g_resume.skipped.store(0);
        g_saveFor.store(kSaveNone);
        UnbeatenTitle();
        title = StState{};
    }
    ReleaseSRWLockExclusive(&lock);
}
void ResumeArm(uint32_t trip, uint32_t source, ULONGLONG t, bool inPlace) {
    // v3 (#80182): a trip started from the gate of a retired attempt (we are still in the old trip's mission) keeps the ORIGINAL home
    // and the saves already held for it. The current mission is a boss mission, never a home.
    // Home 0 (the hub) counts too: without it a refight from the arena made the boss mission its own home and the game saved inside it.
    const bool chained = g_resume.armed.load() && g_resume.trip.load() == source && g_resume.source.load() != source;
    // Log text only: the mission the player really returns to. A trip armed from the gate of an earlier trip returns to that trip's home
    // (possibly 0 = hub), not to the boss mission we stand in.
    const uint32_t logHome = (g_resume.armed.load() && g_resume.trip.load() == source) ? g_resume.source.load() : source;
    if (chained) {
        Log("Rematch: resume hold kept for the first trip: home stays 0x%X (not 0x%X)", g_resume.source.load(), source);
        source = g_resume.source.load();
    }
    g_resume.trip.store(trip);
    g_resume.source.store(source);
    g_resume.inPlace.store(inPlace ? 1 : 0);
    g_resume.session.store(0);
    g_resume.entered.store(0);
    if (!chained) g_resume.skipped.store(0);
    g_resume.homeSince = 0;
    g_resume.armedAt = t;
    g_resume.armed.store(1);
    Log("Rematch: resume hold armed. Trip mission 0x%X, resume mission was 0x%X%s", trip, logHome, inPlace ? " (same mission)" : "");
}
void AttemptBegin(uint32_t mission, uint32_t start, uint8_t journey, int row, int slot,
                  ULONGLONG t, const Snap& s, const uint8_t* before, bool scroll) {
    g_attempt = NativeAttempt{};
    g_attempt.sequence = ++g_attemptSequence;
    g_attempt.mission = mission;
    g_attempt.requestedStart = start;
    g_attempt.journey = journey;
    g_attempt.sourceMission = s.ms28;
    g_attempt.sourceRetry = s.ms14;
    ResumeArm(mission, s.ms28, t, mission == s.ms28);
    g_attempt.row = row;
    g_attempt.queueSlot = slot;
    g_attempt.scroll = scroll;
    g_attempt.requestedAt = t;
    memcpy(g_attempt.before, before, 3 * QueueSlotSize());
    g_attemptWonSeq.store(0);
    g_attemptWonDone.store(false);
    g_attempt.evidence = aPossible;
    g_attempt.callAttempted = true;
    g_attemptPhase.store(aAwaitLoad);  // before a native call can enqueue then throw
}
bool AttemptMatch(const uint8_t* after, bool valid, bool completed, uint64_t carrier, const uint8_t* key) {
    g_attempt.callCompleted = completed;
    g_attempt.afterValid = valid;
    if (valid) memcpy(g_attempt.after, after, 3 * QueueSlotSize());
    if (!completed || !valid) {
        AttemptQuarantine(completed ? "post-call queue unreadable" : "request call exception");
        return false;
    }
    const uint8_t* q = after + g_attempt.queueSlot * QueueSlotSize();
    uint32_t mission = 0, start = 0;
    uint64_t mode = 0;
    memcpy(&mission, q + 4, 4); memcpy(&start, q + 0xC, 4); memcpy(&mode, q + 0x14, 8);
    g_attempt.observedStart = start;
    if (mission != g_attempt.mission || mode != 2 ||
        (g_attempt.requestedStart && start != g_attempt.requestedStart)) {
        AttemptQuarantine("post-call mission/start/mode mismatch");
        return false;
    }
    if (g_attempt.scroll) {
        uint64_t observedCarrier = 0;
        memcpy(&observedCarrier, q + 0x30, sizeof(observedCarrier));
        if (!key || observedCarrier != carrier || memcmp(q + 0x20, key, 12)) {
            AttemptQuarantine("scroll carrier/key mismatch");
            return false;
        }
    }
    g_attempt.evidence = aMatched;
    return true;
}

// Unknown session reads are never evidence of offline play. Cleanup of an owned
// spawn record remains available separately; this gates new native actions.
const char* SessionGate(const Snap& s) {
    if (!s.onlineOk || !s.guestOk) return "session state unreadable";
    if (s.online) return "online";
    if (s.guest) return "co-op session";
    if (s.playMode != 0) return "unsupported session mode";
    return nullptr;
}
const char* NativeGate(const Snap& s) {
    if (const char* why = SessionGate(s)) return why;
    if (!s.gm) return "game not ready";
    if (!s.msOk) return "mission state unreadable";
    return nullptr;
}
const char* ExitGate(const Snap& s) {
    if (const char* why = NativeGate(s)) return why;
    if (s.st[2] && !ScrollLoadStuck(s)) return "loading";
    if (!s.ms28) return "not in a mission";
    return nullptr;
}
void AttemptObserve(const Snap& s, ULONGLONG t) {
    const int phase = g_attemptPhase.load();
    if (phase == aNone || phase == aQuarantined) return;
    if (SessionGate(s)) { AttemptQuarantine("session lost or connected during native attempt"); return; }
    if (phase == aReturning) {
        // A completed return owns only its transition, not a later real mission.
        // Latch departure across UI pauses/another load; never confuse the same
        // mission entered at its ordinary start with the old Boss Match.
        if (!g_attempt.returnCompleted || !s.gm) return;
        if (s.st[2]) { g_attempt.returnLoadSeen = true; return; }
        if (!g_attempt.returnLoadSeen || !s.msOk) return;
        if (s.ms28 != g_attempt.exitMission || s.ms14 != g_attempt.exitRetry)
            g_attempt.returnDeparted = true;
        if (!s.player || s.st[3] || s.st[4] || !g_attempt.returnDeparted) return;
        g_attempt.returnMission = s.ms28; g_attempt.returnRetry = s.ms14;
        g_attempt.standaloneDone = true; // all explicit returns; restore via ToIdle
        return;
    }
    if (phase == aActive) {
        if (g_attempt.sequence && g_attemptWonSeq.load() == g_attempt.sequence && !fight::g_active && s.gm && s.msOk && s.player &&
            !s.st[2] && !s.st[3] && !s.st[4])
            g_attemptWonDone.store(true);
        return;
    }
    if (phase != aAwaitLoad) return;
    if (!s.gm) { g_attempt.settledAt = 0; return; }
    if (s.st[2]) { g_attempt.loadSeen = true; g_attempt.settledAt = 0; return; }
    if (!s.msOk || !s.player || s.st[3] || s.st[4]) { g_attempt.settledAt = 0; return; }
    if (!g_attempt.loadSeen || g_attempt.evidence != aMatched || s.ms28 != g_attempt.mission ||
        (!g_attempt.scroll && s.ms14 != g_attempt.observedStart)) { g_attempt.settledAt = 0; return; }
    g_attempt.loadDown = true;
    if (!g_attempt.settledAt) g_attempt.settledAt = t;
    else if (t - g_attempt.settledAt > 3000) g_attemptPhase.store(aActive);
}
bool AttemptEffectsAllowed() {
    const int phase = g_attemptPhase.load();
    return phase != aQuarantined && phase != aReturning;
}
const char* AttemptReturnGate() {
    const int phase = g_attemptPhase.load();
    if (phase == aQuarantined) return "native request uncertain; no automatic recovery return";
    if (phase == aReturning) return "return already requested";
    if (phase == aAwaitLoad) return "native replay has not settled";
    return nullptr;
}
void AttemptReturning(const Snap& s) {
    // Legacy menu replay has no strict admission witness, but its return still
    // must not be retried after an exception with possible native side effects.
    if (g_attemptPhase.load() == aNone) {
        g_attempt = NativeAttempt{};
        g_attempt.sequence = ++g_attemptSequence;
        g_attempt.standaloneReturn = StateNow() == kIdle;
        g_attempt.sourceMission = s.ms28;
        g_attempt.sourceRetry = s.ms14;
    }
    g_attempt.exitMission = s.ms28; g_attempt.exitRetry = s.ms14;
    g_attempt.returnLoadSeen = g_attempt.returnDeparted = g_attempt.standaloneDone = false;
    g_attempt.returnAttempted = true;
    g_attemptPhase.store(aReturning);
}
namespace {
// a prewarm world load pending and unclaimed: not a reason to refuse, Fight now claims it (bridge 6473). The Trips tool's (was Nioh3Training_XwPending)
static bool XwPending() { return BrTripsPrewarmPending(); }
}  // namespace
// user 20261018: whoever runs a fight session holds the fight state (Core ctx key session.fight_held, shared/session_ctx.h), and so does a
// running trip or return: the stale-flag heal leaves the state alone then
bool SessionHoldsFight() {
    const Nioh3CoreApi* c = N3ToolCore();
    if (c && c->ctx_get && N3SessStampLive(c->ctx_get(N3CTX_FIGHT_HELD, 0), GetTickCount64(), N3SESS_FRESH_MS)) return true;
    const int ri = ReturnInfo();
    return XwPending() || (ri > 0 && (ri & (8 | 16)));
}
const char* Gates(const Snap& s, bool uiSide) {
    if (!Live()) return "not installed";

    if (const char* why = AttemptStartGate()) return why;
    if (const char* why = NativeGate(s)) return why;
    if (!s.queueOk) return "mission queue unreadable";
    if (!s.emakiOk) return "Picture Scroll state unreadable";
    if (s.st[2] && !XwPending()) return "loading";
    if (!uiSide && (s.st[3] | s.st[4])) return "game paused";  // uiSide: our own menu pauses the game (menu pause), so a click from it is not "paused"
    if (!s.player) return "no save loaded";
    if (BrTripsScrollArena()) return "in a Picture Scroll arena, leave it first";  // Training's, or on the way there or back
    if (s.queueBusy) return "mission queue busy";
    if (s.emaki) return "in a Picture Scroll";
    if (fight::g_active) return "in a boss fight";
    if (StateNow() != kIdle) return "rematch active";
    if (uiSide && Ms() - g_lastTick.load() > 2000) return "not in game (no frame tick)";
    return nullptr;
}

// ---- Tick parts (M12c #159939: split out of Tick, same order, same text) ----
// Tick: the resume hold (trip save held until the resume mission is home) and the deferred map restore
void TickResume(const Snap& s, ULONGLONG t) {
    ResumeTitleTick(s, t);
    HomeSaveTick(s, t);
    if (g_resume.armed.load()) {
        const bool sess = g_resume.inPlace.load() && (SessionHoldsFight() || fight::g_active || FightOn());
        g_resume.session.store(sess ? 1 : 0);
        uint32_t live = 0;
        const bool ok = ReadLiveMission(live);
        const int act = rcore::ResumeHold(true, g_resume.trip.load(), g_resume.source.load(), live, ok, s.st[2] != 0, sess,
                                           g_resume.entered.load() != 0);
        if (act == 1) {
            g_resume.entered.store(1);
            g_resume.homeSince = 0;
        } else if (act == 2 && s.player && !s.st[3] && !s.st[4]) {
            if (!g_resume.homeSince) g_resume.homeSince = t;
            else if (t - g_resume.homeSince >= 1000) {
                const int held = g_resume.skipped.exchange(0);
                const uint32_t trip = g_resume.trip.load();
                g_resume.armed.store(0);
                g_resume.session.store(0);
                Log("Rematch: resume home. Held %d save(s) for trip 0x%X; native autosave now (mission 0x%X)", held, trip, live);
                const long begun = g_writers.begun;
                if (g_autoSave) g_autoSave();
                else Log("Rematch: resume home autosave was not installed");
                HomeSaveBegin(begun, t);
            }
        } else if (act == 0 && !g_resume.entered.load() && g_resume.armedAt && t - g_resume.armedAt > 20000) {
            g_resume.armed.store(0);
            Log("Rematch: resume hold dropped. The trip never became the resume mission");
        }
    }
    if (g_resume.deferMap.load()) {
        uint32_t live = 0;
        const bool ok = ReadLiveMission(live);
        const bool still = g_resume.armed.load() && rcore::ResumeBlocksWrite(true, g_resume.trip.load(), g_resume.source.load(), live, ok,
                                                                              g_resume.session.load() != 0);
        if (!still || (g_resume.deferAt && t - g_resume.deferAt > 8000)) {
            MapRestoreNow(still ? "resume hold 8 s" : "resume mission left the trip");
            g_resume.deferMap.store(0);
        }
    }
}
// Prepare: the resume hold (save / backup writers held for a trip, native autosave)
void PrepareResumeHold() {
    auto findUniqueCallTo = [&](uintptr_t target, int& count) -> uint8_t* {
        count = 0;
        if (!g_img.base || !target) return nullptr;
        const auto* dos = (const IMAGE_DOS_HEADER*)g_img.base;
        const auto* nt = (const IMAGE_NT_HEADERS64*)(g_img.base + dos->e_lfanew);
        const auto* sh = IMAGE_FIRST_SECTION(nt);
        uint8_t* found = nullptr;
        __try {
            for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
                if (!(sh[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
                const uint8_t* lo = (const uint8_t*)(g_img.base + sh[i].VirtualAddress);
                const uint8_t* hi = lo + sh[i].Misc.VirtualSize;
                for (const uint8_t* cur = lo; cur + 5 <= hi;) {
                    const auto* f = (const uint8_t*)memchr(cur, 0xE8, (size_t)(hi - cur) - 4);
                    if (!f) break;
                    int32_t rel = 0;
                    memcpy(&rel, f + 1, 4);
                    if ((uintptr_t)(f + 5 + rel) == target) {
                        if (++count == 1) found = const_cast<uint8_t*>(f);
                        if (count >= 2) return nullptr;
                    }
                    cur = f + 1;
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            count = -1;
            return nullptr;
        }
        return count == 1 ? found : nullptr;
    };
    auto installSiteCall = [&](const char* siteName, void* fn, void** orig, const char* name) {
        const char* why = nullptr;
        if (!InstallCallRetarget(siteName, fn, orig, &why)) {
            Log("Rematch: resume hold did not install %s (%s)", name, why ? why : "?");
            char f[96]; snprintf(f, sizeof f, "Rematch resume hold %s (call guard)", name); PSkip_Off("BossRush", f, nullptr);  // #163749
        }
    };
    void* saveOrig = nullptr;
    void* backupOrig = nullptr;
    void* backupOrig2 = nullptr;
    if (const uintptr_t fnSave = Site("fn:SaveFileWriteAtomic")) {
        int nCalls = 0;
        uint8_t* callAt = findUniqueCallTo(fnSave, nCalls);
        const char* saveWhy = nullptr;
        if (callAt && InstallCallRetargetAt(callAt, "SaveFileWriteAtomic", (void*)&ResumeSaveWrite, &saveOrig, &saveWhy)) {
            Log("Rematch: resume hold installed SaveFileWriteAtomic (call +%llX -> +%llX)",
                (unsigned long long)((uintptr_t)callAt - g_img.base), (unsigned long long)(fnSave - g_img.base));
        } else {
            Log("Rematch: resume hold did not install SaveFileWriteAtomic (callee +%llX, %d call site(s)%s%s)",
                (unsigned long long)(fnSave - g_img.base), nCalls, saveWhy ? ": " : "", saveWhy ? saveWhy : "");
            PSkip_Off("BossRush", "Rematch resume hold SaveFileWriteAtomic (call guard)", nullptr);  // #163749
        }
    } else {
        Log("Rematch: resume hold did not install SaveFileWriteAtomic (fn:SaveFileWriteAtomic pattern not found)");
        PSkip_Off("BossRush", "Rematch resume hold SaveFileWriteAtomic (call guard)", nullptr);  // #163749
    }
    installSiteCall("call:BackupBinWrite", (void*)&ResumeBackupWrite, &backupOrig, "BackupBinWrite");
    installSiteCall("call:BackupBinWrite2", (void*)&ResumeBackupWrite, &backupOrig2, "BackupBinWrite2");
    g_saveWrite = (SaveWriteFn)saveOrig;
    g_backupWrite = (BackupWriteFn)(backupOrig ? backupOrig : backupOrig2);
    bool more = false;  // the rolling backup and the restore menu are held, or this game version has none
    WcCalls wc{};
    auto rva = [](const char* site) { const uintptr_t a = Site(site); return a ? uint32_t(a - g_img.base) : 0u; };
    if (WcFind(g_img.base, rva("call:BackupBinWrite"), rva("call:BackupBinWrite2"), &wc)) {
        more = true;
        auto hold = [&](uint32_t at, void* fn, BackupWriteFn* orig, const char* name) {
            const char* why = nullptr;
            if (!at || InstallCallRetargetAt((uint8_t*)(g_img.base + at), name, fn, (void**)orig, &why)) return;
            Log("Rematch: resume hold did not install %s (%s)", name, why ? why : "?");
            more = false;
        };
        hold(wc.roll[0], (void*)&ResumeRollingBackup, &g_rollingBackup, "RollingBackup");
        hold(wc.roll[1], (void*)&ResumeRollingBackup, &g_rollingBackup, "RollingBackup2");
        hold(wc.restore, (void*)&ResumeRestoreBackup, &g_restoreBackup, "RestoreBackup");
    } else {
        Log("Rematch: resume hold: %s (+%X)", wc.why, wc.at);
    }
    if (!more) PSkip_Off("BossRush", "Rematch resume hold rolling backup / restore menu", nullptr);
    uint8_t head[4] = {};
    uint8_t* autosave = (uint8_t*)(GameAt(Grva(0x5B635C)));
    if (autosave && Copy(head, (uint64_t)autosave, 4) && head[0] == 0x48 && head[1] == 0x83 && head[2] == 0xEC && head[3] == 0x28)
        g_autoSave = (AutosaveFn)autosave;
    else Log("Rematch: resume hold has no autosave (prologue mismatch at +5B635C)");
    if (!g_autoSave) PSkip_Off("BossRush", "Rematch resume hold autosave (5B635C prologue)", nullptr);  // #163749
    g_holdOk = g_saveWrite && backupOrig && backupOrig2 && more;
    if (!g_holdOk) Log("Rematch: resume hold is incomplete (a save writer was not hooked): no boss match starts");
    else Log("Rematch: resume hold on. A trip save waits until the resume mission is home");
}
void NoteNativeWin() {  // any thread; the boss-mode end or mission clear of the running fight
    if (g_attemptPhase.load() == aActive) g_attemptWonSeq.store(g_attempt.sequence);
}

// ---- what other files may read ----
ULONGLONG LastTick() { return g_lastTick.load(); }
const NativeAttempt& Attempt() { return g_attempt; }
uint64_t AttemptSeq() { return g_attemptSequence; }
int PhaseNow() { return g_attemptPhase.load(); }
const ResumeHoldState& ResumeHold() { return g_resume; }
}  // namespace rematch
}  // namespace addon

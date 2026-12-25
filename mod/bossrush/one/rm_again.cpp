// rm_again.cpp - starting the same fight again: the end of a match, the direct reload, the practice session and the self test.
#include "rm_again.h"
#include "rm_say.h"
#include "rm_start.h"
#include "rm_rows.h"
#include "rm_attempt.h"
#include "rm_warp.h"
#include "rm_waves.h"
#include "rm_fight.h"
#include "rm_scroll.h"
#include "rm_cover.h"
#include "rematch.h"
#include "native_entry_waves_gen.h"

namespace addon {
namespace rematch {
namespace {
// Native gate retry returns through the owned transaction, then starts a fresh guarded request.
int g_nativeAgainRow = -1;
ULONGLONG g_nativeAgainAt = 0;
uint64_t g_nativeAgainSequence = 0, g_nativeAgainEpoch = 0;
uint32_t g_freshMission = 0;  // Fight again directly: mission to clear once its reload has begun; 0 = nothing to do
bool g_freshDone = false;     // this fight came from a direct reload (for the log when the script still does not start)
}  // namespace
void FreshMissionReset() {
    g_freshMission = 0;
    g_freshDone = false;
}

// E (row >= 0: E1 redirect to its record) / game's pick (row < 0)
int PracticeRow() {
    int found = -1;
    for (size_t i = 0; i < Rows().size(); ++i) {
        const Row& r = Rows()[i];
        if (strcmp(r.id, "R1CBC")) continue;
        if (found >= 0 || r.route != rcore::kR || r.missionId != 0x1CBC || r.placement != 65092 ||
            r.fightStart != 67064 || r.atFight) return -1;
        found = (int)i;
    }
    return found;
}
const char* PracticeReturnGate(const Snap& s) {
    if (!PracticeOwned()) return "no owned Yamagata practice session";
    const int row = PracticeRow();
    if (row < 0 || ActiveRow() != row) return "practice route ownership does not match";
    if (const char* why = ExitGate(s)) return why;
    if (s.ms28 != 0x1CBC) return "not in the owned practice mission";
    if (const char* why = AttemptReturnGate()) return why;
    return PhaseNow() == aActive ? nullptr : "practice transaction is not active";
}
void ExecPractice(int row, const Snap& s, ULONGLONG t) {
    if (row < 0 || row != PracticeRow()) return Refuse("Yamagata practice catalogue tuple missing or changed");
    if (const char* why = Gates(s, false)) return Refuse(why);
    const uint64_t previous = Attempt().sequence;
    ExecDirect(row, s, t, true, false); // native shrine only: no warp, spawn override or gate injection
    if (Attempt().sequence != previous && PhaseNow() != aNone) PracticeOwnedSet();
}
namespace {
// ---- [Rematch] SelfTest = R1CBC,REA75,...: the add-on runs Fight now on each row by itself (no pipe, no input; for the Ally /
// Proton and any device without the pipe). Per row: wait until idle in the field for 8 s -> fight -> PASS / FAIL (the Fight now
// verification; E0 uses native scroll entry and first active wave) -> SelfTestHoldMs (default 4000) -> leave the mission -> next.
// SelfTestPlaceAt (three numbers, empty = off): 3 s after a PASS, one Player::SetPos warp. No mission-flag writes.
// Log lines 'SELFTEST ...'; never runs online.
struct SelfTest {
    std::vector<int> rows;
    size_t next = 0;
    int phase = 0;  // 0 wait idle, 1 started, 2 result seen -> exit, 3 left, 4 done
    ULONGLONG since = 0, idleSince = 0;
    int pass = 0, fail = 0, skip = 0;
    int holdMs = 4000;  // [Rematch] SelfTestHoldMs; missing or negative stays today's 4 s
    bool exitSent = false;
    bool placeOn = false;  // [Rematch] SelfTestPlaceAt parsed as x y z
    bool placed = false;
    bool lastOk = false;
    float place[3] = {};
    char table[600] = "";
} g_st;
}  // namespace
void SelfTestTick(const Snap& s, ULONGLONG t) {
    SelfTest& st = g_st;
    if (st.rows.empty() || st.phase == 4) return;
    const int stt = StateNow();
    if (st.phase == 0) {
        if (st.next >= st.rows.size()) {
            st.phase = 4;
            StagedWaveReset();
            Log("Rematch: SELFTEST DONE pass=%d fail=%d skip=%d:%s", st.pass, st.fail, st.skip, st.table);
            ToastF(cCyan, 15000, "One boss self-test: %d pass, %d fail, %d skip (see the log)", st.pass, st.fail, st.skip);
            return;
        }
        const bool idle = stt == kIdle && !Gates(s, false);
        if (!idle) {
            st.idleSince = 0;
            return;
        }
        if (!st.idleSince) st.idleSince = t;
        if (t - st.idleSince < 8000) return;
        const int row = st.rows[st.next];
        const Row& r = Rows()[(size_t)row];
        const char* why = nullptr;
        const bool scroll = r.route == rcore::kE;
        if (!scroll && !ClearedNow(r.missionId, &why)) {
            Log("Rematch: SELFTEST %s SKIP: %s", r.id, why);
            const size_t k = strlen(st.table);
            snprintf(st.table + k, sizeof(st.table) - k, " %s=skip", r.id);
            ++st.skip;
            ++st.next;
            st.idleSince = 0;
            return;
        }
        StagedWaveReset();
        Log("Rematch: SELFTEST %s (%zu/%zu): %s", r.id, st.next + 1, st.rows.size(), scroll ? "Picture Scroll (first wave)" : "Fight now");
        Post(scroll ? kReqEmaki : kReqFight, row, "self-test");
        st.phase = 1;
        st.since = t;
        return;
    }
    const Row& r = Rows()[(size_t)st.rows[st.next]];
    if (st.phase == 1) {
        const int fn = FnNow();
        const bool scroll = r.route == rcore::kE;
        // ExecEmaki resets seenFight for each accepted request. A prior replay's
        // g_fn PASS/FAIL is not scroll evidence; require this row's owned scroll.
        const bool wave = scroll && stt == kEmaki && EmakiRow() == st.rows[st.next] &&
            EmakiTrack().st == rcore::kEIn && s.msOk && r.storyMission && s.ms28 == r.storyMission &&
            s.emakiOk && s.emaki && !s.st[2] &&
            s.player && !s.online && !s.guest &&
            AttemptEffectsAllowed() && WavePlaceNow().seenFight;
        if (!scroll) StagedWaveWatch(s, r.missionId);
        const bool over = scroll ? wave : (fn == kFnPass || fn == kFnFail);
        const bool gaveUp = (stt == kIdle && t - st.since > 15000 &&
            (scroll || (fn != kFnWarped && fn != kFnArmed))) || t - st.since > 300000;
        if (!over && !gaveUp) return;
        const bool ok = scroll ? wave : fn == kFnPass;
        if (ok && scroll) Log("Rematch: SELFTEST %s first wave active (native wave state 3 observed); leaving without waiting for a clear", r.id);
        float p[4] = {};
        PlayerPos(p);
        Log("Rematch: SELFTEST %s %s (%.1f s after the request, %d warp%s, spawn %s, player %.0f %.0f %.0f)", r.id, ok ? "PASS" : "FAIL",
            (double)(t - st.since) / 1000.0, Warps(), Warps() == 1 ? "" : "s", SpawnNow().last, p[0], p[1], p[2]);
        const size_t k = strlen(st.table);
        snprintf(st.table + k, sizeof(st.table) - k, " %s=%s", r.id, ok ? "PASS" : "FAIL");
        (ok ? st.pass : st.fail)++;
        st.exitSent = false;
        st.lastOk = ok;
        st.placed = false;
        st.phase = stt == kIdle ? 3 : 2;
        st.since = t;
        return;
    }
    if (st.phase == 2) {
        // Test-only. One warp, 3 s after PASS, while the hold is still counting. Loading waits. A FAIL never moves.
        // A mission with staged invade waves is not placed: the script thread requests those waves instead.
        uint16_t waveN = 0;
        const bool staged = NativeEntryWaves(r.missionId, &waveN) && waveN;
        if (st.placeOn && staged && !st.placed) {
            st.placed = true;
            Log("Rematch: SELFTEST place skipped - staged waves run on the script thread");
        }
        if (!staged && st.placeOn && st.lastOk && !st.placed && t - st.since >= 3000 && !(s.st[2] || s.st[3] || s.st[4] || !s.player)) {
            st.placed = true;
            if (!WarpOk()) {
                Log("Rematch: SELFTEST place skipped - the Player::SetPos path is off");
            } else {
                float before[4] = {}, after[4] = {};
                PlayerPos(before);
                const int rc = CallWarp(st.place[0], st.place[1], st.place[2], 0.f);
                PlayerPos(after);
                Log("Rematch: SELFTEST place %.0f %.0f %.0f -> %s (step %d); player %.0f %.0f %.0f -> %.0f %.0f %.0f",
                    st.place[0], st.place[1], st.place[2], rc == 0 ? "ok" : rc == 1 ? "NO PLAYER" : "EXCEPTION", WarpStep(),
                    before[0], before[1], before[2], after[0], after[1], after[2]);
            }
        }
        const ULONGLONG hold = (ULONGLONG)st.holdMs;
        if (t - st.since < hold) return;
        if (stt == kIdle) {
            st.phase = 3;
            st.since = t;
            return;
        }
        if (!st.exitSent) {
            st.exitSent = true;
            Post(kReqExit, -1, "self-test");
        } else if (t - st.since > 120000) {  // never left: try again; stamp so this hold is already elapsed
            Post(kReqExit, -1, "self-test (again)");
            st.since = t - hold;
        }
        return;
    }
    if (st.phase == 3) {
        ++st.next;
        st.phase = 0;
        st.idleSince = 0;
    }
}

namespace {
// #121854 (human v1.8.24): the won native attempt retired at the gate (#80065, so a new Fight now is accepted) left g_activeRow -1,
// so the gate page's Fight again refused 'native boss row is no longer owned' and only Return worked. The retired win keeps owning
// that gate's Fight again while the pump is idle, in the same mission, with no newer attempt (any AttemptBegin / AttemptReturning
// bumps g_attemptSequence) and no load since. Same rule for every boss.
std::atomic<int> g_retiredRow{-1};
std::atomic<uint32_t> g_retiredMission{0};
std::atomic<uint64_t> g_retiredSequence{0};
}  // namespace
void RetiredGateEnd() {
    if (g_retiredRow.load() >= 0) g_retiredRow.store(-1);
}
namespace {
int RetiredGateRow(const Snap& s) {
    const int row = g_retiredRow.load();
    if (row < 0 || (size_t)row >= Rows().size() || g_retiredSequence.load() != AttemptSeq()) return -1;
    if (PhaseNow() != aNone || StateNow() != kIdle || ActiveRow() >= 0) return -1;
    if (!s.msOk || !s.ms28 || s.ms28 != g_retiredMission.load()) return -1;
    return row;
}
}  // namespace
// The mission of our fight whose end gate the player may use now: the running attempt, or the won one retired at the gate. 0 = none, also
// while a load runs, on a shrine start (its end is the game's own) and in the practice session (its own rows leave it).
uint32_t NativeGateMission() {
    const Snap s = ReadSnap();
    if (!s.msOk || !s.ms28 || s.st[2]) return 0;
    const int row = ActiveRow();
    if (FightOn() && ReplayIn() && PhaseNow() == aActive && FnNow() != kFnIdle && row >= 0 && (size_t)row < Rows().size() &&
        Rows()[(size_t)row].missionId == s.ms28) return s.ms28;
    return RetiredGateRow(s) >= 0 ? s.ms28 : 0;
}
// #78735: the scroll's end object asks the same 'end the mission' box. While our Waves row runs, our gate owns it.
bool WavesGateNow() {
    const int row = ActiveRow();
    if (StateNow() != kEmaki || EmakiTrack().st != rcore::kEIn || row < 0 || (size_t)row >= Rows().size() || !rcore::WavesRow(Rows()[(size_t)row])) return false;
    const Snap s = ReadSnap();
    const uint32_t scroll = rcore::ScrollMission(Rows(), row);  // the row's catalogue story_mission (was 0xCC96)
    return s.msOk && scroll && s.ms28 == scroll;
}
void RetireWonAttempt() {
    const int row = Attempt().row;
    const uint32_t mission = Attempt().mission;
    const bool arenaStart = FnNow() != kFnIdle;  // a shrine start keeps the game's own end gate
    Log("Rematch: native attempt won and settled at the gate; retired so a new Fight now is accepted");
    ToIdle("won native attempt settled at the gate", true);
    if (PhaseNow() != aNone || row < 0 || !arenaStart) return;  // quarantined or no row: the gate offers no Fight again
    g_retiredMission.store(mission);
    g_retiredSequence.store(AttemptSeq());
    g_retiredRow.store(row);
    Log("Rematch: the retired win keeps the gate's Fight again for row %d (mission 0x%X)", row, mission);
}
int NativeGateRow() {
    if (WavesGateNow()) return ActiveRow();
    const uint32_t mission = NativeGateMission();
    if (!mission) return -1;
    const int row = ActiveRow();
    if (row >= 0 && (size_t)row < Rows().size() && Rows()[(size_t)row].missionId == mission) return row;
    const int won = RetiredGateRow(ReadSnap());
    return won >= 0 && Rows()[(size_t)won].missionId == mission ? won : -1;
}
// The game thread revalidates a queued native Fight again: the open attempt, or the won one retired at this gate (#121854).
void NativeAgainWait(int row, ULONGLONG t) {
    g_nativeAgainRow = row; g_nativeAgainAt = t;
    g_nativeAgainSequence = AttemptSeq(); g_nativeAgainEpoch = RequestEpoch();
}
bool NativeAgainOwned(int row, const Snap& s) {
    if (row < 0 || (size_t)row >= Rows().size()) return false;
    if (RetiredGateRow(s) != row && (PhaseNow() != aActive || Attempt().row != row || Attempt().mission != s.ms28)) return false;
    if (!WavesGateNow() && Rows()[(size_t)row].missionId != NativeGateMission()) return false;
    return true;
}
namespace {
std::atomic<int> g_againRoute{kAgainIni};
}  // namespace
void AgainRouteSet(int route) { g_againRoute.store(route); }
namespace {
std::atomic<int> g_againAskRow{-1};
}  // namespace
bool AgainAskTrips(int row, const char* why) {
    g_againAskRow.store(row);
    if (BrTripsFightAgain(why)) return true;
    g_againAskRow.store(-1);
    return false;
}
void AgainTripsTick() {  // game thread, before the requests of the same tick
    if (g_againAskRow.load() < 0 || !BrTripsAgainTake()) return;
    Post(kReqNativeAgain, g_againAskRow.exchange(-1), "native Proceed gate");
}
// The game forgets a mission's flags (boss beaten, ...) only when it is LEFT (load step 223C6B8, running mode 2 -> 1). A mission -> same
// mission reload keeps them, so after a win the boss script never started and a spawned stand-in came instead. The small reset is used, not
// 215FDE4: that one also cleans the inventory, and in loaned-gear missions it removes every item.
void FreshMissionTick(const Snap& s) {  // game thread, at the start of the reload: the old script is gone, the new one has not started
    static bool loading = false;
    if (!g_freshMission) { loading = false; return; }
    const uint32_t want = g_freshMission;
    if (!s.st[2]) {
        if (loading) {
            Log("Rematch: Fight again direct: the reload ended before mission 0x%X could be cleared; its flags are left alone", want);
            g_freshMission = 0;
        }
        return;
    }
    loading = true;
    uint64_t g = 0, ms = 0;
    uint32_t mode = 0;
    // Only the running Boss Match mission (mode 2): never the open world's rows.
    if (!Rd(at::MissionMgr(), g) || !g || !Rd(g + 8, ms) || !ms || !Rd(ms + 0x24, mode) || mode != 2 || s.ms28 != want) return;
    g_freshMission = 0;
    uint8_t row[kFreshRowSize];
    int set = -1, left = -1;
    const auto count = [&] { int n = 0; for (uint8_t b : row) n += b != 0xFF; return n; };
    if (!FreshAt().row) return;  // #anybuild: not found in this game version - no write
    if (Copy(row, ms + FreshAt().row, sizeof(row))) set = count();
    if (!FreshReset(FreshAt(), [&](uint32_t at, const void* p, size_t n) { return WrGuard((void*)(ms + at), p, n); })) {
        Log("Rematch: Fight again direct: clearing the mission flags failed (memory not writable)");
        return;
    }
    if (Copy(row, ms + FreshAt().row, sizeof(row))) left = count();
    g_freshDone = true;
    Log("Rematch: Fight again direct: mission 0x%X starts fresh (%d mission flags were set, %d left)", want, set, left);
}
namespace {
// FightAgainDirect helpers (split #161755)
static bool FadL1Check(int row, const Snap& s) {
    const Row& r = Rows()[(size_t)row];
    uint64_t g = 0, ms = 0;
    uint8_t b10 = 0, b11 = 0, b18 = 0, b19 = 0;
    uint32_t mode = 0;
    const bool rd = Rd(at::MissionMgr(), g) && g && Rd(g + 8, ms) && ms && Rd(ms + 0x10, b10) && Rd(ms + 0x11, b11) && Rd(ms + 0x18, b18) &&
                    Rd(ms + 0x19, b19) && Rd(ms + 0x24, mode);
    // 0x223B3F8 mode-1 step: MissionMgr slot mission == 0x497 -> 0x2186C60(Mgr, 0x4B0) + 0x1D112E0 + 0x22181B4 (story hand-off, not a boss row).
    const bool step497 = s.ms28 == 0x497 || r.missionId == 0x497;
    // MissionRequestReturn routes slot 0xC0 with params+0xD != 0 to 0x3D08A; our params {101 1000000 10100 0 0 0} have +0xD = 0.
    // 0x21DDBCC warps in place (0x215FDE4) when +0x19 == 0xC0, +0x18 == +0x10 and +0x11 == 0xC0.
    const bool inPlace = rd && b19 == 0xC0 && b18 == b10 && b11 == 0xC0;
    Log("Rematch: Fight again direct %s: L1 check: mission state %s (mode +24h %u, slot +10h %02X, +11h %02X, return tuple +18h %02X +19h %02X); "
        "catalogue id 0x%X %s running 0x%X (remap 1C17BE4 %s); params +0Dh 0 -> no 3D08A route; mode-1 step 497 (2186C60 Mgr,4B0) would run: %s; "
        "mode-1 MissionLoadStep 1C03A180 skipped (body unknown, not called); 21DDBCC warp-in-place (215FDE4) would apply: %s",
        r.id, rd ? "read" : "NOT readable", mode, b10, b11, b18, b19, r.missionId, r.missionId == s.ms28 ? "==" : "!=", s.ms28,
        r.missionId == s.ms28 ? "already applied by the game for this load" : "differs - the catalogue id is requested as Fight now does", step497 ? "YES" : "no",
        inPlace ? "yes (not used in this build)" : "no");
    if (step497) { Log("Rematch: Fight again direct %s: mission 0x497 needs the mode-1 hand-off; using the return path", r.id); return true; }
    return false;
}
}  // namespace
FadResult FightAgainDirect(int row, const Snap& s, ULONGLONG t) {
    const int route = g_againRoute.load();
    if (!(route == kAgainDirect || (route == kAgainIni && Config().fightAgainDirect)) || row < 0 || (size_t)row >= Rows().size() || rcore::WavesRow(Rows()[(size_t)row])) return kFadFallback;
    // A win is already retired at the gate (RetireWonAttempt: phase aNone, idle); only an open attempt still has to be retired.
    const bool retiredWin = RetiredGateRow(s) == row;
    if (!retiredWin && PhaseNow() != aActive) return kFadFallback;
    if (!FreshAt().row) { Log("Rematch: Fight again direct %s: the mission flag reset is not available in this game build; using the return path", Rows()[(size_t)row].id); return kFadFallback; }
    if (!retiredWin) ToIdle("fight again direct: retire the won/lost attempt", true);
    // #101032 note 1: a failed spawn/map restore quarantines the attempt. Quarantine forbids any automatic recovery return, so never
    // fall back to AttemptReturning/MissionRequestReturn from here.
    if (PhaseNow() == aQuarantined) {
        Log("Rematch: Fight again direct %s: attempt quarantined while retiring; no return", Rows()[(size_t)row].id);
        Refuse("native request uncertain; no automatic recovery return");
        return kFadRefused;
    }
    if (PhaseNow() != aNone) { Log("Rematch: Fight again direct %s: attempt did not retire cleanly; using the return path", Rows()[(size_t)row].id); return kFadFallback; }
    // #100425 live: Gates() refuses 'in a boss fight' (fight::g_active), which is the normal state at a Fight again (the same boss is
    // still up or just beaten). That check is last before the idle-state check (idle after ToIdle), so it is accepted here; every
    // earlier gate (loading, queue busy, scroll) still sends the retry down the return path.
    // #100792 (PC2 #100780, 0/2 direct): the Fight again click comes from our pause-menu Return page, which pauses the game
    // (st[3]|st[4]); the menu path already passed ExitGate, so this is the menu side (uiSide = true), as every other menu action.
    const bool paused = (s.st[3] | s.st[4]) != 0;
    if (const char* why = Gates(s, true)) {
        if (strcmp(why, "in a boss fight") != 0) { Log("Rematch: Fight again direct %s: gate '%s'; using the return path", Rows()[(size_t)row].id, why); return kFadFallback; }
        Log("Rematch: Fight again direct %s: boss fight still flagged active - expected at a retry, continuing", Rows()[(size_t)row].id);
    }
    Log("Rematch: Fight again direct %s: gates passed (menu side; game %s by our menu; not loading, queue free, no scroll, idle, frame tick live)",
        Rows()[(size_t)row].id, paused ? "paused" : "not paused");
    // #100425 (deepseek/4 note D/462, notes/load-fix-99501.md L1): what the stock Return leg does that a direct ById skips. Logged per retry.
    {
        if (FadL1Check(row, s)) return kFadFallback;
    }
    // #101099 (PC2 #101089: R3513/R7B35/R4D8E gate armed, never requested): the boss mode never ended before this same-mission reload, so
    // the stale flag made GateTick wait forever ('boss fight still flagged active') and the WaitWarpStart boss never spawned. A reload during a
    // fight is exactly the death/retry case in the mission tracker, which clears the flag the same way; the new boss mode sets it again.
    if (InterlockedCompareExchange(&fight::g_active, 0, 0) || fight::BossModeOpen()) {
        fight::CloseBossMode("Fight again direct reload");
        Log("Rematch: Fight again direct %s: boss fight flag cleared for the reload (as a death / retry does), so the boss gate is requested again", Rows()[(size_t)row].id);
    }
    const uint64_t seq0 = AttemptSeq();
    Log("Rematch: Fight again direct %s: MissionRequestById for mission 0x%X from mission 0x%X (retry point %u), no MissionRequestReturn home leg",
        Rows()[(size_t)row].id, Rows()[(size_t)row].missionId, s.ms28, s.ms14);
    ExecDirect(row, s, t, true, true);
    const bool started = StateNow() != kIdle && AttemptSeq() != seq0;
    if (started) g_freshMission = Rows()[(size_t)row].missionId;
    // #101032 note 2: ExecDirect already posted its refusal (one message). Do not add a return leg and a second 'exit requested'.
    if (!started) Log("Rematch: Fight again direct %s: request refused; no return leg", Rows()[(size_t)row].id);
    return started ? kFadStarted : kFadRefused;
}
namespace {
// NativeGateRetryTick helpers (split #163783)
static __forceinline void NgrHomeUp(const ULONGLONG t, bool& clear, ULONGLONG& clearFor, ULONGLONG& clearSince, int& windows, ULONGLONG& busySince, ULONGLONG& coolAt, const ULONGLONG& kSettleMs) {
    const ULONGLONG busyMs = busySince ? t - busySince : 0;
    clear = true; clearFor = g_nativeAgainAt; clearSince = t; ++windows; busySince = 0; coolAt = 0;
    if (windows > 1)
        Log("Rematch: native gate retry: home is up, waiting %llu ms for it to settle before the boss request (window %d, %llu ms after the press, home was busy %llu ms)",
            (unsigned long long)kSettleMs, windows, (unsigned long long)(t - g_nativeAgainAt), (unsigned long long)busyMs);
    else
        Log("Rematch: native gate retry: home is up, waiting %llu ms for it to settle before the boss request (window %d, %llu ms after the press)",
            (unsigned long long)kSettleMs, windows, (unsigned long long)(t - g_nativeAgainAt));
}
}  // namespace
void NativeGateRetryTick(const Snap& s, ULONGLONG t) {
    if (g_nativeAgainRow < 0) return;
    // Ally #105245: the 120 s limit counted from the Fight again press, but a slow device spent ~2 min on the
    // return trip home itself, so every retry was cancelled while still loading. The idle limit now counts from
    // the last tick on which the return was still in progress (load, gates, pending request); a hard cap from
    // the press still ends a real hang.
    static constexpr ULONGLONG kIdleMs = 120000, kHardCapMs = 600000;
    static ULONGLONG busyAt = 0, busyFor = 0;
    if (busyFor != g_nativeAgainAt) { busyFor = g_nativeAgainAt; busyAt = g_nativeAgainAt; }
    const bool timedOut = t - busyAt > kIdleMs || t - g_nativeAgainAt > kHardCapMs;
    if (RequestEpoch() != g_nativeAgainEpoch || AttemptSeq() != g_nativeAgainSequence ||
        PhaseNow() == aQuarantined || timedOut || SessionGate(s)) {
        if (timedOut)
            Log("Rematch: native gate retry cancelled: timeout (%llu ms since the return was last busy, %llu ms since the press)",
                (unsigned long long)(t - busyAt), (unsigned long long)(t - g_nativeAgainAt));
        else
            Log("Rematch: native gate retry cancelled (new action, changed attempt, session loss or timeout)");
        g_nativeAgainRow = -1; return;
    }
    // Never overlap the old return, restored placement transaction, or any new request.
    // Crash #78: the boss request went out 1.3 s after the home load ended. The new load tore down home
    // resources that worker jobs were still stage-polling (ResourceIsReady 1A6030, handler +20h = 0, AV).
    // A player cannot ask that fast, so wait until home has been clear of every gate for a settle window.
    static constexpr ULONGLONG kSettleMs = 5000;
    // Ally RC2 #105680/#105916: 'home is up' twice ~10.7 s apart = the window really restarted (a gate closed inside it), not a
    // duplicate line. The interruption is now logged with its reason so a device log shows which gate re-closed.
    // #106167 (Ally #106152): 'mission queue busy' is our own 10 s cooldown after any queue change (ReadSnap queueBusy), not a home
    // change: loading, pause and no-player are checked before it in Gates(). Inside an open window it no longer restarts the 5 s
    // settle; the clock keeps running and the boss request waits until the queue is free. Every other gate (or one hidden behind the
    // queue reason) still restarts the full wait. Same rule for every boss.
    static ULONGLONG clearSince = 0, clearFor = 0, windowsFor = 0, coolAt = 0, busySince = 0;
    static bool clear = false;
    static int windows = 0;
    if (windowsFor != g_nativeAgainAt) { windowsFor = g_nativeAgainAt; windows = 0; coolAt = 0; busySince = 0; }
    const char* busy = PhaseNow() != aNone ? "native attempt still open"
                       : StateNow() != kIdle      ? "rematch active"
                       : RequestWord()                 ? "request queued"
                       : RequestPending()                       ? "request pending"
                                                      : Gates(s, false);
    const bool open = clear && clearFor == g_nativeAgainAt;
    if (busy && open && !strcmp(busy, "mission queue busy")) {
        Snap rest = s;
        rest.queueBusy = false;
        if (const char* other = Gates(rest, false)) busy = other;  // a gate behind the queue reason is a real interruption
        else {
            busyAt = t;
            if (!coolAt) {
                coolAt = t;
                Log("Rematch: native gate retry: mission queue cooldown %llu ms into settle window %d; the settle keeps counting, the boss request waits for the queue",
                    (unsigned long long)(t - clearSince), windows);
            }
            return;
        }
    }
    if (busy) {
        if (open)
            Log("Rematch: native gate retry: settle interrupted after %llu ms (%s); the %llu ms wait restarts once home is clear again",
                (unsigned long long)(t - clearSince), busy, (unsigned long long)kSettleMs);
        if (open || !busySince) busySince = t;
        clear = false; coolAt = 0;
        busyAt = t;  // still returning: refresh the idle limit
        return;
    }
    if (coolAt && open) {
        Log("Rematch: native gate retry: mission queue free after %llu ms of cooldown; window %d has settled %llu ms",
            (unsigned long long)(t - coolAt), windows, (unsigned long long)(t - clearSince));
        coolAt = 0;
    }
    if (!open) {
        NgrHomeUp(t, clear, clearFor, clearSince, windows, busySince, coolAt, kSettleMs);
        return;
    }
    if (t - clearSince < kSettleMs) return;
    clear = false;
    const int row = g_nativeAgainRow; g_nativeAgainRow = -1;
    Post(rcore::WavesRow(Rows()[(size_t)row]) ? kReqEmaki : kReqFight, row, "native gate after completed return");
}

// Prepare: SelfTest rows / place point and the staged Final from the ini
void PrepareSelfTest(const wchar_t* stw, const wchar_t* ini) {
    if (stw[0]) {  // SelfTest = id,id,... or 'arena' (every row with an arena point)
        int hold = IniInt(L"Rematch", L"SelfTestHoldMs", 4000);
        if (hold < 0) hold = 4000;
        g_st.holdMs = hold;
        wchar_t pw[160] = {};
        GetPrivateProfileStringW(L"Rematch", L"SelfTestPlaceAt", L"", pw, 160, ini);
        char p8[160] = {};
        WideCharToMultiByte(CP_ACP, 0, pw, -1, p8, (int)sizeof(p8), nullptr, nullptr);
        float px = 0, py = 0, pz = 0;
        if (sscanf_s(p8, "%f %f %f", &px, &py, &pz) == 3) {
            g_st.placeOn = true;
            g_st.place[0] = px;
            g_st.place[1] = py;
            g_st.place[2] = pz;
            Log("Rematch: SELFTEST place armed: %.0f %.0f %.0f, 3 s after a PASS (Player::SetPos, no flag writes)", px, py, pz);
        } else if (pw[0]) {
            Log("Rematch: SELFTEST place OFF - SelfTestPlaceAt needs x y z");
        }
        char st8[512] = {};
        WideCharToMultiByte(CP_ACP, 0, stw, -1, st8, sizeof(st8), nullptr, nullptr);
        if (!_stricmp(st8, "arena")) {
            for (size_t i = 0; i < Rows().size(); ++i)
                if ((Rows()[i].FightNowReady() || Rows()[i].route == rcore::kE) && Rows()[i].route != rcore::kX) g_st.rows.push_back((int)i);
        } else {
            char* ctx = nullptr;
            for (char* tok = strtok_s(st8, ", ", &ctx); tok; tok = strtok_s(nullptr, ", ", &ctx))
                for (size_t i = 0; i < Rows().size(); ++i)
                    if (!_stricmp(Rows()[i].id, tok)) g_st.rows.push_back((int)i);
        }
        Log("Rematch: SELFTEST armed: %zu rows (%ls); hold %d ms; starts 8 s after the add-on is idle in the field", g_st.rows.size(), stw, g_st.holdMs);
    }
    if (IniInt(L"Rematch", L"SelfTestStagedFinal", 0)) {
        StagedFinalSet(1);
        Log("Rematch: staged start Final from SelfTestStagedFinal (session only, before the wave arm, no save write)");
    }
}

// ---- what other files may read ----
int NativeAgainRow() { return g_nativeAgainRow; }
bool FreshDone() { return g_freshDone; }
int AgainRouteNow() { return g_againRoute.load(); }
}  // namespace rematch
}  // namespace addon

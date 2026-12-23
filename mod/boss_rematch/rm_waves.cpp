// rm_waves.cpp - missions with waves and missions never beaten: the clear guard, the staged start (Full climb / Final wave).
#include "rm_waves.h"
#include "rm_say.h"
#include "rm_start.h"
#include "rm_rows.h"
#include "rm_attempt.h"
#include "rm_level.h"
#include "rm_warp.h"
#include "rm_fight.h"
#include "rm_scroll.h"
#include "native_entry_waves_gen.h"

namespace addon {
namespace rematch {
namespace {
// #256 Boss Match without save progress: an unbeaten mission started by IgnoreProgress is fought with the game's
// Mission::SetMissionClearFlag script call skipped (hooks.cpp InstallVeto), so no clear / unlock / first-clear reward is written.
// Armed when the request is queued; active only while the running mission (ms28) is that id; disarmed once the player
// has been in it and then is anywhere else. The clear byte is read at arm and at disarm and logged (must stay 0).
bool g_clearGuardOk = false;
uint16_t g_bypassId = 0;              // set by ClearedNow when it let an uncleared id through (game thread)
std::atomic<uint32_t> g_unbeaten{0};  // mission id of the running unbeaten trip, 0 = none
std::atomic<int> g_unbeatenSeen{0}, g_unbeatenVetoes{0};
ULONGLONG g_unbeatenAt = 0;
uint8_t g_unbeatenClear0 = 0xFF;
uint32_t g_runningMission = 0;        // ms28, refreshed every Tick (the veto runs on the script thread)
uint8_t g_mjArm = 0;                      // Journey of the armed unbeaten trip: ClearByte reads that Journey's clear
}  // namespace
void UnbeatenJourney(uint8_t j) { g_mjArm = j; }
namespace {
// ---- #256 unbeaten trip guard ----
uint8_t ClearByte(uint16_t id) {
    uint64_t db = 0;
    uint8_t c = 0xFF;
    if (!Rd(at::ClearDb(), db) || !db || !CallClearedJ(db, id, g_mjArm, c)) return 0xFF;
    return c;
}
bool VetoClear(int) {  // script thread: Mission::SetMissionClearFlag (no args; clears the RUNNING mission)
    const uint32_t m = g_unbeaten.load();
    uint64_t g = 0, ms = 0;
    uint32_t run = 0;
    if (!Rd(at::MissionMgr(), g) || !g || !Rd(g + 8, ms) || !ms || !Rd(ms + 0x28, run)) run = g_runningMission;
    fight::ConfirmNativeWin(run);  // outcome observation precedes (and never disables) save protection
    if (!m || run != m) return false;
    g_unbeatenVetoes.fetch_add(1);
    Log("Rematch: UNBEATEN 0x%04X: the game's mission-clear call was SKIPPED (boss beaten in a Boss Match of a mission this save has not cleared; no clear/unlock/story write) (#256)", m);
    return true;
}
}  // namespace
// The mission script can finish its native actor while a generated roster still
// has a missing member. Do not put that remaining fight into clear-gadget wait
// mode. The native is resolved by its registered name; no mission/boss/address list.
bool VetoRosterClearWait(int) {
    if (!BrNativeRosterPending()) return false;
    Log("Rematch: roster still pending; ClearGadgetAccessWaitMode SKIPPED (keep remaining boss in combat)");
    return true;
}
namespace {
// The D2DF script's Emaki::RequestWaveBattle is skipped on that trip only. The wave list is the scroll's only enemy source and the
// call pushes no script value, so the script sits in its next wait (wave clear or player dead). A normal start, or a save that
// resumes into a scroll, never has the flag; the state + mission checks refuse a stale one.
bool g_waveVetoOk = false;
bool ScrollTrainingNow() {
    if (!ScrollNoWaves() || StateNow() != kEmaki) return false;
    uint64_t g = 0, ms = 0;
    uint32_t run = 0;
    const uint32_t scroll = rcore::ScrollMission(Rows(), ActiveRow());  // the running row's catalogue story_mission (was 0xCC96)
    return scroll && Rd(at::MissionMgr(), g) && g && Rd(g + 8, ms) && ms && Rd(ms + 0x28, run) && run == scroll;
}
bool VetoWaveRequest(int) {  // script thread
    if (!ScrollTrainingNow()) return false;
    static std::atomic<int> logged{0};
    if (logged.fetch_add(1) < 8) Log("Rematch: scroll Training: Emaki::RequestWaveBattle SKIPPED (no waves on this trip)");
    return true;
}
// Staged invade-box waves (#88648, #88701). RequestID is a script binding: rcx at a binding's entry is the VM
// wrapper. Push one int, call it, then restore the stack count so the interrupted native keeps its own arguments.
// The engine native Time::DebugDispPoppingWait is not what the mission script calls (that name is a user function
// which only yields), so the pump is Character::Create plus the wait-loop natives GetTimeStep and IsEnterPlacementBox.
// No mission-flag writes. A row with a boss gate waits until that gate's exclusive right has been requested.
enum { kWvOff = 0, kWvReq = 1, kWvAct = 2, kWvClr = 3, kWvDone = 4 };
struct StagedWaves {
    const uint16_t* id = nullptr;
    uint16_t n = 0;
    uint16_t index = 0;
    uint16_t hpThou = 0;
    uint32_t hpPlace = 0;
    uint32_t mission = 0;
    int final = 0;
    volatile LONG step = kWvOff;
    volatile LONG busy = 0;
    volatile LONG polls = 0;
    volatile LONG waitLogged = 0;
    volatile LONG pushLogged = 0;
    volatile LONG hpDone = 0;
    volatile LONG hpTries = 0;
    volatile LONG bossSeen = 0;   // Character::Create of hpPlace
    volatile LONG standBox = 0;   // station box to place into; 0 = no place pending
    int standX = 0, standY = 0, standZ = 0;
    volatile LONG standDone = 0;  // index+1 already handled
    uint32_t pollArg[4] = {};
    volatile LONG pollN = 0;      // distinct IsEnterPlacementBox args logged this station
    volatile LONG waitBoss = 0;   // one log while the place waits for the chain placement
} g_wv;
}  // namespace
void StagedBossSeen(uint64_t placement) {
    if (g_wv.hpPlace && (uint32_t)placement == g_wv.hpPlace) InterlockedExchange(&g_wv.bossSeen, 1);
}
namespace {
volatile int g_stagedFinal = 0;  // 0 = Full climb, 1 = Final wave. This session only. Not written to the save.
}  // namespace
void StagedFinalSet(int v) { g_stagedFinal = v; }
namespace {
struct WaveFrame {
    uint64_t countObj = 0, values = 0, inner = 0, count = 0;
    uint16_t base = 0;
    bool pushed = false;
};
bool WavePush(uint64_t wrapper, uint32_t id, WaveFrame* f) {
    uint64_t script = 0, cap = 0;
    if (!f || wrapper < 0x10000 || !Rd(wrapper + 8, script) || script < 0x10000) return false;
    if (!Rd(script + 0x18, f->values) || !Rd(script + 0x20, f->countObj) || !Rd(script + 8, f->inner)) return false;
    if (f->values < 0x10000 || f->countObj < 0x10000 || f->inner < 0x10000) return false;
    if (!Rd(f->countObj, f->count) || !Rd(f->countObj + 8, cap) || f->count >= cap || cap > 100000) return false;
    if (!Rd(f->inner + 0xA6, f->base)) return false;
    uint8_t slot[8] = {};
    memcpy(slot, &id, 4);
    const uint16_t typ = 1;
    memcpy(slot + 4, &typ, 2);
    if (!WrBytes(f->values + f->count * 8, slot, 8)) return false;
    const uint64_t next = f->count + 1;
    if (!WrBytes(f->countObj, &next, 8)) return false;
    const uint16_t nb = (uint16_t)f->count;
    if (!WrBytes(f->inner + 0xA6, &nb, 2)) {
        WrBytes(f->countObj, &f->count, 8);
        return false;
    }
    f->pushed = true;
    return true;
}
void WaveRestore(const WaveFrame& f) {
    if (!f.pushed) return;
    WrBytes(f.inner + 0xA6, &f.base, 2);
    WrBytes(f.countObj, &f.count, 8);
}
// No C++ object in this function: MSVC rejects __try where a destructor would run.
int WaveInvoke(uintptr_t fn, uint64_t wrapper, WaveFrame* f, bool* outBool) {
    __try {
        ((void (*)(uint64_t))fn)(wrapper);
        if (outBool) {
            uint64_t now = 0;
            uint8_t top[8] = {};
            *outBool = false;
            if (Rd(f->countObj, now) && now > 0 && Copy(top, f->values + (now - 1) * 8, 8)) *outBool = top[0] != 0;
        }
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
// 1 called, 0 the stack was not ready, -1 the binding faulted. A bool result is read before the count is restored.
int WaveCall(uint64_t wrapper, const char* site, uint32_t id, bool* outBool) {
    const uintptr_t fn = Site(site);
    if (!fn) return 0;
    WaveFrame f = {};
    if (!WavePush(wrapper, id, &f)) return 0;
    const int rc = WaveInvoke(fn, wrapper, &f, outBool);
    WaveRestore(f);
    return rc;
}
}  // namespace
void StagedWaveReset() {
    g_wv.id = nullptr;
    g_wv.n = 0;
    g_wv.index = 0;
    g_wv.hpThou = 0;
    g_wv.hpPlace = 0;
    g_wv.mission = 0;
    g_wv.final = 0;
    g_wv.standX = g_wv.standY = g_wv.standZ = 0;
    InterlockedExchange(&g_wv.polls, 0);
    InterlockedExchange(&g_wv.waitLogged, 0);
    InterlockedExchange(&g_wv.pushLogged, 0);
    InterlockedExchange(&g_wv.hpDone, 0);
    InterlockedExchange(&g_wv.hpTries, 0);
    InterlockedExchange(&g_wv.bossSeen, 0);
    InterlockedExchange(&g_wv.standBox, 0);
    InterlockedExchange(&g_wv.standDone, 0);
    InterlockedExchange(&g_wv.pollN, 0);
    InterlockedExchange(&g_wv.waitBoss, 0);
    InterlockedExchange(&g_wv.step, kWvOff);
}
namespace {
void StagedWaveArm(uint32_t mission) {
    if (g_wv.step != kWvOff) return;
    uint16_t n = 0;
    const uint16_t* w = NativeEntryWaves(mission, &n);
    if (!w || !n) {
        InterlockedExchange(&g_wv.step, kWvDone);
        return;
    }
    const int final = g_stagedFinal && n > 1;
    uint16_t thou = 0;
    uint32_t place = NativeEntryWavePlace(mission);
    if (final) NativeEntryWaveFinal(mission, &thou, &place);
    g_wv.id = w;
    g_wv.n = n;
    g_wv.index = StagedStartIndex(n, g_stagedFinal);
    g_wv.final = final;
    g_wv.hpThou = thou;
    g_wv.hpPlace = place;
    g_wv.mission = mission;
    InterlockedExchange(&g_wv.polls, 0);
    InterlockedExchange(&g_wv.hpDone, 0);
    InterlockedExchange(&g_wv.hpTries, 0);
    InterlockedExchange(&g_wv.step, kWvReq);
    Log("Rematch: staged waves armed mission 0x%X %s %u/%u id %u hp %u/1000 place %u (request after the door right, no save writes)",
        mission, final ? "final" : "full", (unsigned)g_wv.index + 1, n, w[g_wv.index], thou, place);
}
}  // namespace
void StagedWaveWatch(const Snap& s, uint32_t mission) {
    if (!mission || g_wv.step != kWvOff) return;
    if (!s.msOk || !s.player || s.ms28 != mission || s.st[2] || s.st[3] || s.st[4]) return;
    StagedWaveArm(mission);
}
namespace {
void StagedHpTry() {
    if (!StagedFinalHpPending(g_wv.final, g_wv.n, g_wv.index, g_wv.hpThou, g_wv.hpPlace, (int)g_wv.hpDone)) return;
    if ((InterlockedIncrement(&g_wv.hpTries) % 15) != 1) return;
    // G-br: the Bosses tool's hp_set (bosses v3, Mods\Tools\Bosses), never Training (rule 3 / 13)
    const auto* bs = (const N3BossesApi*)N3ToolGet(N3_BOSSES_SVC, 3, N3_BOSSES_DLL);
    if (!N3_SVC_HAS(bs, N3BossesApi, hp_set) || !(bs->caps & N3_BOSSES_CAP_HPSET)) {
        InterlockedExchange(&g_wv.hpDone, 1);
        Log("Rematch: staged final HP not set: the Bosses tool has no hp_set (%s)", bs ? "not on this game version" : "tool absent");
        return;
    }
    const int rc = bs->hp_set(g_wv.hpPlace, (int)g_wv.hpThou);
    if (rc > 0) {
        InterlockedExchange(&g_wv.hpDone, 1);
        Log("Rematch: staged final HP placement %u set to %u/1000 (session memory, no save)", g_wv.hpPlace, g_wv.hpThou);
    } else if (rc < 0) {
        InterlockedExchange(&g_wv.hpDone, 1);
        Log("Rematch: staged final HP placement %u refused (%d)", g_wv.hpPlace, rc);
    }
}
// Wait_InvadeBox returns before RequestID, so once the wave is active the script is in IsClearID
// and is not still polling that station box. The centre is the generated chain's PlacementBox.
// The game thread places there once, after the chain's boss placement has been created.
// A one-station chain is left alone. No mission-flag writes. Only when the player is more than 20 m out.
// IsEnterPlacementBox args are logged once per station and are not the place trigger.
void OnStagedBoxPoll(uint64_t rcx, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    if (g_wv.n < 2 || g_wv.step != kWvClr || g_wv.pollN >= 4) return;
    uint32_t val[4] = {};
    uint16_t ty[4] = {};
    const int n = VmArgs(rcx, val, ty, 1);
    if (n < 1) {
        if (InterlockedCompareExchange(&g_wv.pollN, 4, 0) == 0)
            Log("Rematch: staged box poll unreadable (%d) while the wave is active", n);
        return;
    }
    for (LONG i = 0; i < g_wv.pollN && i < 4; ++i) if (g_wv.pollArg[i] == val[0]) return;
    const LONG i = g_wv.pollN;
    if (i < 0 || i >= 4) return;
    g_wv.pollArg[i] = val[0];
    InterlockedIncrement(&g_wv.pollN);
    Log("Rematch: staged box poll arg %u type %u (sample %ld, not used to place)", val[0], (unsigned)ty[0], (long)i + 1);
}
}  // namespace
void StagedPlaceTick(const Snap& s) {
    const LONG box = g_wv.standBox;
    if (!box || g_wv.n < 2 || g_wv.step != kWvClr) return;
    if (g_wv.standDone == (LONG)g_wv.index + 1) return;
    if (g_wv.hpPlace && !g_wv.bossSeen) {
        if (!InterlockedExchange(&g_wv.waitBoss, 1))
            Log("Rematch: staged stand box %ld waits for placement %u", box, g_wv.hpPlace);
        return;
    }
    if (s.online || s.guest || s.st[2] || s.st[3] || s.st[4] || !s.player) return;
    const int x = g_wv.standX, y = g_wv.standY, z = g_wv.standZ;
    if (!WarpOk()) {
        InterlockedExchange(&g_wv.standDone, (LONG)g_wv.index + 1);
        InterlockedExchange(&g_wv.standBox, 0);
        Log("Rematch: staged stand place skipped - the Player::SetPos path is off");
        return;
    }
    float p[4] = {};
    if (!PlayerPos(p)) return;
    InterlockedExchange(&g_wv.standDone, (LONG)g_wv.index + 1);
    InterlockedExchange(&g_wv.standBox, 0);
    const float dx = p[0] - (float)x, dy = p[1] - (float)y, dz = p[2] - (float)z;
    if (dx * dx + dy * dy + dz * dz < 2000.f * 2000.f) {
        Log("Rematch: staged stand box %ld already within 20 m (%.0f %.0f %.0f); no place", box, p[0], p[1], p[2]);
        return;
    }
    const int rc = CallWarp((float)x, (float)y, (float)z, 0.f);
    float after[4] = {};
    PlayerPos(after);
    Log("Rematch: staged stand place box %ld -> %.0f %.0f %.0f %s (from %.0f %.0f %.0f, no flag writes)",
        box, after[0], after[1], after[2], rc == 0 ? "ok" : rc == 1 ? "NO PLAYER" : "EXCEPTION", p[0], p[1], p[2]);
}
namespace {
void OnStagedWave(uint64_t rcx, uint64_t, uint64_t, uint64_t, const uint64_t*) {
    const LONG step = g_wv.step;
    if (step != kWvReq && step != kWvAct && step != kWvClr) return;
    if (GateWant() && !GateReq()) {
        if (!InterlockedExchange(&g_wv.waitLogged, 1)) Log("Rematch: staged wave waiting for the door right");
        return;
    }
    if (InterlockedExchange(&g_wv.busy, 1)) return;
    __try {
        if (g_wv.index >= g_wv.n || !g_wv.id) {
            g_wv.step = kWvDone;
        } else {
            const uint32_t id = g_wv.id[g_wv.index];
            if (step == kWvReq) {
                const int rc = WaveCall(rcx, "WaveBattle::RequestID", id, nullptr);
                if (rc < 0) {
                    g_wv.step = kWvDone;
                    Log("Rematch: staged wave RequestID %u faulted; chain stopped", id);
                } else if (rc > 0) {
                    g_wv.step = kWvAct;
                    InterlockedExchange(&g_wv.polls, 0);
                    Log("Rematch: staged wave RequestID %u (%u/%u)", id, (unsigned)g_wv.index + 1, g_wv.n);
                } else if (!InterlockedExchange(&g_wv.pushLogged, 1)) {
                    Log("Rematch: staged wave RequestID %u stack not ready", id);
                }
            } else {
                bool on = false;
                const char* site = step == kWvAct ? "WaveBattle::IsActiveID" : "WaveBattle::IsClearID";
                const int rc = WaveCall(rcx, site, id, &on);
                if (rc < 0) {
                    g_wv.step = kWvDone;
                    Log("Rematch: staged wave %s %u faulted; chain stopped", site, id);
                } else if (rc > 0 && on) {
                    if (step == kWvAct) {
                        g_wv.step = kWvClr;
                        Log("Rematch: staged wave %u active", id);
                        uint32_t stand = 0;
                        int sx = 0, sy = 0, sz = 0;
                        if (g_wv.n > 1 && NativeEntryWaveStand(g_wv.mission, g_wv.index, &stand, &sx, &sy, &sz)) {
                            g_wv.standX = sx;
                            g_wv.standY = sy;
                            g_wv.standZ = sz;
                            InterlockedExchange(&g_wv.standBox, (LONG)stand);
                            Log("Rematch: staged stand armed box %u at %d %d %d (place after placement %u exists)", stand, sx, sy, sz, g_wv.hpPlace);
                        }
                    } else {
                        Log("Rematch: staged wave %u clear", id);
                        g_wv.index++;
                        InterlockedExchange(&g_wv.polls, 0);
                        InterlockedExchange(&g_wv.pushLogged, 0);
                        InterlockedExchange(&g_wv.standBox, 0);
                        InterlockedExchange(&g_wv.pollN, 0);
                        InterlockedExchange(&g_wv.waitBoss, 0);
                        g_wv.step = g_wv.index < g_wv.n ? (LONG)kWvReq : (LONG)kWvDone;
                    }
                } else if (step == kWvAct) {
                    const LONG n = InterlockedIncrement(&g_wv.polls);
                    if (n == 30 || n == 90 || n == 180) {
                        // human 2026-11-29 ("spawned bosses get revived"): a wave that went active and ended between two polls must not be
                        // requested again (that spawns its boss a second time). Clear already = go on with the chain, no retry.
                        bool clr = false;
                        if (WaveCall(rcx, "WaveBattle::IsClearID", id, &clr) > 0 && clr) {
                            g_wv.step = kWvClr;
                            Log("Rematch: staged wave %u already clear at retry %ld (ran between polls): no RequestID again", id, n);
                            goto wave_polled;
                        }
                        const int again = WaveCall(rcx, "WaveBattle::RequestID", id, nullptr);
                        Log("Rematch: staged wave RequestID %u retry %ld (%s)", id, n, again > 0 ? "called" : again < 0 ? "fault" : "stack not ready");
                        if (again < 0) g_wv.step = kWvDone;
                    }
                }
            }
        wave_polled:
            if (g_wv.step == kWvAct || g_wv.step == kWvClr) StagedHpTry();
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_wv.step = kWvDone;
        Log("Rematch: staged wave hook faulted; chain stopped");
    }
    InterlockedExchange(&g_wv.busy, 0);
}
}  // namespace
void InstallClearGuard() {
    const char* why = nullptr;
    g_waveVetoOk = InstallVeto("Emaki::RequestWaveBattle", &VetoWaveRequest, &why);
    Log("Rematch: scroll Training wave guard %s%s", g_waveVetoOk ? "installed" : "NOT installed: ", g_waveVetoOk ? "" : (why ? why : "?"));
    const char* pumps[] = {"Character::Create", "Time::GetTimeStep", "Player::IsEnterPlacementBox"};
    int stagedOk = 0;
    for (const char* pump : pumps) {
        why = nullptr;
        if (InstallEntry(pump, &OnStagedWave, &why)) ++stagedOk;
        else Log("Rematch: staged wave pump %s NOT installed: %s", pump, why ? why : "?");
    }
    Log("Rematch: staged wave pumps %d/3", stagedOk);
    why = nullptr;
    if (!InstallEntry("Player::IsEnterPlacementBox", &OnStagedBoxPoll, &why))
        Log("Rematch: staged box poll log NOT installed: %s", why ? why : "?");
    why = nullptr;
    g_clearGuardOk = InstallVeto("Mission::SetMissionClearFlag", &VetoClear, &why);
    Log("Rematch: IgnoreProgress %s; clear guard %s%s%s", Config().ignoreProgress ? "ON (unbeaten bosses can be fought)" : "off",
        g_clearGuardOk ? "installed" : "NOT installed - ", g_clearGuardOk ? "" : (why ? why : "?"), g_clearGuardOk ? "" : " (unbeaten rows stay refused)");
}
void UnbeatenArm(uint16_t id, const char* row) {
    g_unbeatenClear0 = ClearByte(id);
    g_unbeatenSeen.store(0);
    g_unbeatenVetoes.store(0);
    g_unbeatenAt = Ms();
    g_unbeaten.store(id);
    Log("Rematch: UNBEATEN 0x%04X (%s) armed: clear byte now 0x%02X; the game's clear call is skipped while this mission runs", id, row, g_unbeatenClear0);
}
void UnbeatenTick(const Snap& s, ULONGLONG t) {
    if (s.msOk) g_runningMission = s.ms28;
    const uint32_t m = g_unbeaten.load();
    if (!m) return;
    if (s.msOk && s.ms28 == m) {
        if (!g_unbeatenSeen.exchange(1)) Log("Rematch: UNBEATEN 0x%04X: the mission is running (guard active)", m);
        return;
    }
    const bool left = g_unbeatenSeen.load() && s.msOk && s.ms28 != m;
    const bool never = !g_unbeatenSeen.load() && t - g_unbeatenAt > 180000 &&
        s.msOk && s.queueOk && !s.st[2] && PhaseNow() == aNone;  // never expire protection during an owned/uncertain native load
    if (!left && !never) return;
    const uint8_t c = ClearByte((uint16_t)m);
    g_unbeaten.store(0);
    g_mjArm = 0;
    Log("Rematch: UNBEATEN 0x%04X disarmed (%s): %d clear call(s) skipped; clear byte before 0x%02X after 0x%02X -> %s", m,
        left ? "left the mission" : "mission never loaded", g_unbeatenVetoes.load(), g_unbeatenClear0, c,
        c == 0xFF ? "unreadable" : (c & 1) == (g_unbeatenClear0 & 1) ? "save progress unchanged" : "WARNING the clear changed");
}

bool ClearedNow(uint16_t id, const char** why, bool bossMatch, uint8_t onJourney) {  // onJourney 0 = the one you are on
    // Scroll rows have no replay mission id. Zero is also the field's ms28;
    // it must never be treated as an active unbeaten replay or passed to the DB.
    if (!id) {
        g_bypassId = 0;
        *why = "row has no replay mission id (Picture Scrolls use scroll entry)";
        return false;
    }
    uint64_t db = 0;
    uint8_t c = 0;
    if (!Rd(at::ClearDb(), db) || !db || !CallClearedJ(db, id, onJourney, c)) {
        *why = onJourney ? "the clears of that Journey could not be read" : "clear db not readable";
        return false;
    }
    g_bypassId = 0;
    if (!(c & 1)) {
        if (bossMatch || Config().ignoreProgress) {
            if (!g_clearGuardOk) {
                *why = "Unbeaten entry requires the clear guard (Mission::SetMissionClearFlag veto) is not installed - refused so the save cannot change";
                return false;
            }
            const Snap s = ReadSnap();
            if (s.msOk && s.ms28 == id) {
                *why = "you are playing this unbeaten mission right now - beat it normally first";
                return false;
            }
            Log("Rematch: mission 0x%04X not cleared on this journey - protected Boss Match/dev entry; the game's clear call is skipped for this trip (#256)", id);
            g_bypassId = id;
            return true;
        }
        *why = onJourney ? "mission not cleared on the chosen Boss Match difficulty (the game's replay only offers cleared missions)"
                         : "mission not cleared on this journey (the game's replay only offers cleared missions)";
        return false;
    }
    return true;
}

// ---- what other files may read ----
bool ClearGuardOk() { return g_clearGuardOk; }
uint16_t BypassId() { return g_bypassId; }
bool WaveVetoOk() { return g_waveVetoOk; }
int StagedFinal() { return g_stagedFinal; }
}  // namespace rematch
}  // namespace addon

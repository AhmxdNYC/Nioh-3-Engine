// ef_rows_game.cpp - Engine Fix's rows of the Game page (ef_rows.h).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../../perf/fwarp.h"
#include "max_latency.h"
#include "ef_rows.h"
#include <windows.h>

namespace efrows {
namespace {
int g_workerCap = 0, g_p12 = 0;  // what Save writes; the launch values stay in Host()

const char* VrrMissing(const Row&, bool) { return Host().vrrEnable ? nullptr : HookMissing(); }
bool VrrOn() { return *(Host().vrrUserEnable ? Host().vrrUserEnable : Host().vrrEnable) != 0; }
Now VrrNow(const Row&) { return {OnOff(VrrOn()), VrrOn()}; }
void VrrSet(const Row&, int v) {
    if (Host().vrrUserEnable) *Host().vrrUserEnable = v ? 1u : 0u;
    if (!Host().vrrOnlineState || *Host().vrrOnlineState != 1) *Host().vrrEnable = v ? 1u : 0u;  // online keeps it off
}

const char* HitStopMissing(const Row&, bool) { return Host().hitStopOn ? nullptr : "needs real-speed fix - see the log"; }
Now HitStopNow(const Row&) { return {OnOff(*Host().hitStopOn != 0), *Host().hitStopOn != 0}; }
void HitStopSet(const Row&, int v) { InterlockedExchange(reinterpret_cast<volatile LONG*>(Host().hitStopOn), v ? 1 : 0); }

Now LatencyNow(const Row&) {
    const maxlatency::Status s = maxlatency::Now();
    return {LatencyText({s.want, s.game, s.state}), maxlatency::Want()};
}
void LatencySet(const Row&, int v) { maxlatency::SetWant(std::clamp(v, 0, 3)); }
void LatencyReset(const Row&, int v) { maxlatency::SetIni(v); }
int LatencyStep(const Row&, int cur, int dir) { return LatencyNext(cur, dir); }
void LatencySave(const Row& r, Sink& out) { Put(out, r.section, r.key, maxlatency::Ini()); }
void LatencyFile(const Row& r, int v) { if (v >= 0 && v <= 3) LatencySet(r, v); }

Now WarpNow(const Row&) { return {FrameWarpText(fwarp::Mode(), fwarp::Failed(), fwarp::IsFgActive()), fwarp::Mode()}; }
int WarpNext(const Row&, int cur, int) { return cur ? 0 : 1; }
void WarpSet(const Row&, int v) { fwarp::SetMode(std::clamp(v, 0, 2)); }

Now CapNow(const Row&) { return {WorkerCapText(g_workerCap, Host().workerCap), g_workerCap, true, g_workerCap != Host().workerCap, true}; }
int CapStep(const Row&, int cur, int dir) { return WorkerCapNext(cur, dir); }
void CapSet(const Row&, int v) { g_workerCap = WorkerCapClamp(v); }
void CapReset(const Row&, int v) { g_workerCap = v; }
Now P12Now(const Row&) { return {NextLaunchSwitch(g_p12, Host().p12), g_p12, true, g_p12 != Host().p12, true}; }
void P12Set(const Row&, int v) { g_p12 = v ? 1 : 0; }

const Row kRows[] = {
    {{1, "VRR", "Real speed below the frame cap", "(VRR)", "When the PC cannot reach the frame cap, the game keeps its real speed instead of running slower.",
      "Changes timing, not the picture. Applies now. Off while online.",
      N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "VRR", nullptr, VrrMissing, VrrNow, Flip, VrrSet, ResetSwitch, SaveNow, VrrSet},
    {{2, "HitStopFix", "Normal length of slow moments in moves", "(HitStopFix)", "Below the frame cap, the slow part of some moves (jumps, many enemy moves) lasts its normal time instead of too long.",
      "Only while 'Real speed below the frame cap' is on. Changes timing, not the picture. Applies now.",
      N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "VRR", "HitStopFix", nullptr, HitStopMissing, HitStopNow, Flip, HitStopSet, ResetSwitch, SaveNow, HitStopSet},
    {{3, "Latency", "Max queued frames (input lag vs FPS)", "(max latency)", "How many finished frames may queue before display (game default: 1). Higher values can smooth FPS when GPU-limited, at the cost of extra input lag.",
      "Same visuals. Applies now (Linux/Proton: after a restart). No measured FPS gain.", N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "Latency", "MaxFrameLatency", nullptr, nullptr, LatencyNow, LatencyStep, LatencySet, LatencyReset, LatencySave, LatencyFile},
    {{4, "FrameWarp", "Frame Warp (Beta)", "(FrameWarp)", "Re-projects generated frames using your latest camera movement to reduce input lag. Screen edges and fast-moving objects may show minor artifacts.",
      "Experimental. Only works with FSR frame generation. Off by default. Applies now.",
      N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Latency", "FrameWarp", nullptr, nullptr, WarpNow, WarpNext, WarpSet, WarpSet, SaveNow, WarpSet},
    {{5, "WorkerCap", "Limit CPU worker threads (handhelds)", "(WorkerCap)", "Caps how many worker threads the game starts (try 10, then 8) to leave more power for integrated graphics on handhelds.",
      "Experimental. Same visuals. Applies at next launch. No measured FPS gain.", N3SEC_KIND_NUMBER, true, true, 0, 31, 1},
     "Patches", "WorkerCap", nullptr, nullptr, CapNow, CapStep, CapSet, CapReset, SaveNow, nullptr},
    {{6, "P12", "Add extra worker threads (<=12-thread CPUs)", "(P12)", "Keeps three additional worker threads active on processors with 12 threads or fewer.",
      "Experimental. Same visuals. Applies at next launch. No measured FPS gain.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "P12", nullptr, nullptr, P12Now, Flip, P12Set, P12Set, SaveNow, nullptr},
};
}  // namespace

Page GameRows() { return {kRows, (int)(sizeof kRows / sizeof kRows[0])}; }
void GameStart() {
    g_workerCap = Host().workerCap;
    g_p12 = Host().p12;
}
}  // namespace efrows

// vrr.h - Variable frame time and the tick governor (VRR, TG).
#pragma once
#include "../ef_feature.h"

extern "C" {
// caves.asm (patches_gen.h target table)
void caveFps();
void caveScale();
void caveLim();
void caveTier();
void caveGov();
void caveHold();
void caveHitStop();
void caveMenu();
void caveTick();      // RealTick (perf/realtick_calc.h)
void caveTickGate();
// what dllmain publishes
extern uint32_t tg_cap;
extern uint32_t vrr_fpsOut;
extern uint32_t vrr_tier;
extern uint32_t vrr_hsOn;     // GH #159 HitStopFix: hit-stop drain scaled to real time while VRR is armed
extern uint64_t hs_callee;    // GH #159: stock hit-stop drain 0x7D13EC (from the P11 call)
}

namespace efrows { struct RowHost; }

namespace vrr {

// [Patches] / [VRR] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
    int vrrOnline = -1, vrr = 1;
    int arm[3] = {1, 1, 1};
    int minF[3] = {20, 24, 48};
    int maxF[3] = {30, 60, 120};
    int maxFps = 120, menuQuantize = 0;
    int t120Floor = 0, t120FloorHoldMs = 2000, t120FloorProbeS = 30;  // GitHub #98 stopgap, 0 = off
    int timeEffectArm = 0;  // GH #155: 1 = VRR stays armed (real-time dt) while the game's time effect halves G[620] in the 120 tier
    int dtSmooth = 0;  // GitHub #98 (pc/1 #113171): VRR game dt = EMA of the frame interval, weight 1/2^N (0 = off, 1..6)
    int holdWindowFix = 0;  // GitHub #98 (DeepSeek #112736): P10 ages the player notice list in real 60 Hz ticks while VRR is armed
    int hitStopFix = 1;  // GH #159: P11 drains the motion hit-stop timers by real time while VRR is armed (stock: per frame = slow-mo below the cap)
    int realTick = 1;    // the game's fixed 1/60 s ticks (shots, shot bursts, object scripts) from real time while VRR is armed
    int govFpsFix = 0, govTrace = 0;  // GitHub #98 (DeepSeek #112015): P8d governor threshold uses the stock GetFps / log it
    char stockSites[128] = {};  // GitHub #98 bisection (test only): VRR site ids left stock, e.g. "P3a,P3b" (P3a-g, P6, P8a-d, P9)
    int tg = 0, tgFloor = 30, tgRatioPct = 125;
};
extern Settings set;

extern const ef::Feature kVRR, kTG;
extern const ef::Feature kVRRStart;  // after TG: on or off for this session, and the online guard

bool Installed();
void FillRows(efrows::RowHost& h);  // switches and states of VRR, hit-stop and TG

// the Present tool's rates (ef_present.h)
void TgOnRates(double rendered, double ticks);
void TgRatesLost();

// the governor's numbers (Fight Context keys ef.tg.*)
extern volatile long g_tgState, g_tgSeen;
extern volatile double g_tgRendered, g_tgTicks;

}  // namespace vrr

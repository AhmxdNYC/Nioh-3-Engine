// framewaits.h - Main-loop and frame-pacing waits: message pump, render begin, frame limiter, FSR presenter, retry spin (W3, R1, L1, F1, DS).
#pragma once
#include "../ef_feature.h"

// what the patched sites call (patches_gen.h target table)
extern "C" {
int __stdcall hookPeek(struct tagMSG* msg, struct HWND__* wnd, unsigned fmin, unsigned fmax, unsigned remove);
void caveL1();
void fgWait(int64_t target);
void caveDs();
}

namespace efrows { struct RowHost; enum class FixState : uint8_t; }

namespace framewaits {

// [Patches] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
    int w3 = 1, r1 = 1, l1 = 1, l1OnWine = 0, fg = 1, fgOnWine = 0, w3WineSleep = 1;
    int w3Ms = 1, r1Ms = 2, l1MarginUs = 1000, l1MinUs = 500;
    int fgTrim = 0, fgTrimFloorUs = 200, fgTrimGuardUs = 150;  // #189943 [Perf] FgSpinTrim (fgpace.h), next launch, default 0 (#190466)
    int ds = 1, dsMarginUs = 150, dsDqMarginUs = 80;  // DS default on (#96048; -5.5% CPU at a 60 fps cap, #96036)
    int dsAdaptiveWake = 0;  // #169820: DS_AdaptiveWake off (Main PC: no fps gain, main thread spins)
};
extern Settings set;

extern const ef::Feature kW3, kR1, kL1, kF1, kDS;
extern const ef::Feature kW3Wine;  // after R1: the "running under Wine" line and W3's plain sleep there

efrows::FixState L1State();  // DS and TG need L1; both states show in the start-up popup
efrows::FixState F1State();
void FillRows(efrows::RowHost& h);   // switches, states and counters of W3, R1, L1, F1 and DS
void StatsBegin();             // the stats thread starts: the first 30 s line counts from here

extern volatile long g_l1Enable;  // L1's live switch
// counters for a profiler
extern volatile long g_w3Count, g_l1Count, g_fgCount, g_dsWaits;
extern volatile long long g_dsTicks;

}  // namespace framewaits

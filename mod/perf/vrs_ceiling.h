// vrs_ceiling.h - the VRS ceiling unit (rewrite M5 F6): [Perf] Vrs* boot config read once, live tuning, the per-draw
// shading rate and the VRS reports. gpuopt owns the command-list hooks and calls in here; the gpuopt:: VRS API in
// gpuopt.h (SetVrsTuning, VrsSetLive, VrsBootMode, ...) is implemented in vrs_ceiling.cpp. Include after <windows.h>.
#pragma once
#include <d3d12.h>
#include <cstdint>
#include "vrs_selective.h"

namespace vrsceil {

using LogFn = void (*)(const char*, ...);

// #79098: the tuning values are read on every draw, so a menu change reaches the next draw (one aligned write each).
extern volatile int g_vrsMode;
extern bool g_vrsMotionGuard;
extern volatile unsigned g_vrsWideExclude;
// Fixed at startup: which draw hooks exist and whether tracking slots are routed. A later Off must not unhook anything.
extern int g_vrsBootMode;
extern bool g_vrsBootTracking;
// [Perf] VrsLight: a pipeline's data is read once. VrsReport: the debug counts and samples, and the rate sent on every draw. Both live (Tuning.*).
extern volatile bool g_vrsLight, g_vrsReport;
// [Perf] VrsShadowBlur: the blur of the sun's shadow mask is computed for 2 (1) or 4 (2) pixels at once. Live (Tuning.VrsShadowBlur).
extern volatile int g_vrsShadowBlur;

inline bool SelectiveTracking() { return g_vrsMode == 3 || (g_vrsMode && (g_vrsMotionGuard || g_vrsWideExclude)); }
// SlowVrs gate: with World shading on since the start, everything that changes a list's rate has to be seen.
inline bool TrackWanted() { return g_vrsBootMode || SelectiveTracking(); }

// gpuopt seam: its log sink and its per-set command-list vtable slot counts (read when a list's caps are cached).
void SetSeam(LogFn log, const int* vtSlots);
// Reads [Perf] Vrs* + [ExtraPerf] Preset (vrs_config.h), logs the VRS boot lines, routes the VRS slots (gpuopt_vrs).
void Start(const wchar_t* iniPath);

void VrsTrack(void* self, int set, int slot, uintptr_t a1);               // every slow call: PSO / target binds
void VrsApply(void* self, int set, bool reset, bool indirect = false);    // draw (or list Reset): set the rate
void* ResetHook(int set);   // the command-list Reset hook gpuopt installs in slot Reset when VRS was on at boot
void VrsDiagFrame();        // once per presented frame (draw-sample window)
void ReportTick(unsigned tick);  // gpuopt watch thread, every 2 s: one line every 30 s; VrsReport = 1: signatures and samples every 10 s

}  // namespace vrsceil

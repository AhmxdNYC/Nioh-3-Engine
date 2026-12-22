// perf_stub.h - the levers behind the GPU page (extraperf, gpuopt, psotool) without a game: they hold what is set and clamp like the
// real ones (perf/extraperf.cpp, gpuopt.cpp). As it starts nothing is installed. Included once, by the test that links no real lever.
#pragma once
#include <algorithm>
#include <cstdio>
#include "../../perf/extraperf.h"
#include "../../perf/gpuopt.h"
#include "../../perf/pso_client.h"
#include "../../perf/vrs_menu.h"

namespace gpuopt {
State g_stateStub = State::Off;
bool g_batchStub = false, g_rewriteStub[3] = {};
int g_barriersStub = 0;
State GetState() { return g_stateStub; }
bool Batching() { return g_batchStub; }
int BarriersIni() { return g_barriersStub; }
bool Rewrite(int i) { return g_rewriteStub[i]; }
void SetBatching(bool on) {  // Standby: the first switch-on installs the hooks
    g_batchStub = on;
    if (g_stateStub == State::Active || g_stateStub == State::Paused || (on && g_stateStub == State::Standby)) g_stateStub = on ? State::Active : State::Paused;
}
void SetRewrite(int i, bool on) { g_rewriteStub[i] = on; }
int g_vrsSupportStub = 0, g_vrsBootStub = 0, g_vrsLiveCalls = 0, g_vrs4x4Stub = 1;
bool g_vrsTrackStub = false;
vrsmenu::Values g_vrsLiveStub;
int VrsSupport() { return g_vrsSupportStub; }
int Vrs4x4() { return g_vrs4x4Stub; }  // #150941 slider label
int VrsBootMode() { return g_vrsBootStub; }
bool VrsBootTracking() { return g_vrsTrackStub; }
void VrsSetLive(const vrsmenu::Values& v) { ++g_vrsLiveCalls; g_vrsLiveStub = v; }
}
namespace psotool {
bool g_ptclStub = false;
bool PtclArmed() { return g_ptclStub; }
}
#ifndef PERF_STUB_REAL_EXTRAPERF  // ef_rows_preset_test.cpp links the real one
namespace extraperf {
bool g_testHooks = false;  // every hook found
bool g_testAny = false;    // regression #157059: preset row available only inside its test
const char* g_testPresetName = nullptr;  // regression #157059: the preset row text under test
bool g_testRestart = false;
int g_lvStub[kNumOpts] = {}, g_rdStub = 100, g_pvisStub = 100, g_psizeStub = 100, g_sharpStub = 0, g_skipStub = 0, g_resStub = 0;
constexpr int kPresetStub[kNumPresets][kNumOpts] = {{},
    {1, 0, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0}, {1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0}, {2, 2, 2, 2, 2, 2, 2, 2, 1, 0, 0, 0}, {2, 2, 2, 2, 2, 2, 3, 2, 1, 0, 0, 0},
    {2, 0, 3, 0, 1, 0, 0, 0, 0, 0, 1, 1}, {2, 1, 2, 1, 1, 1, 1, 1, 1, 0, 0, 1}, {1, 1, 2, 1, 1, 0, 1, 1, 1, 0, 0, 1}, {2, 2, 3, 2, 2, 2, 2, 2, 1, 0, 0, 2}};
constexpr int kPresetResStub[kNumPresets] = {0, 0, 0, 0, 3, 0, 3, 0, 4};
bool AnyAvailable() { return g_testAny || g_testHooks; }
bool Available(int o) { return g_testHooks && o != kRetiredPost; }
bool RdAvailable() { return g_testHooks; }
bool PamAvailable() { return g_testHooks; }
bool PvisAvailable() { return g_testHooks; }
bool SharpAvailable() { return g_testHooks; }
int Levels(int o) { return o == kAO ? 2 : o == kGi ? 5 : o == kShadowFilter || o == kFogScale || o == kSsr ? 3 : o == kParticles ? 5 : o == kRetiredPost ? 1 : 4; }
int Level(int o) { return g_lvStub[o]; }
void SetLevel(int o, int l) { g_lvStub[o] = std::clamp(l, 0, Levels(o) - 1); }
const char* Key(int o) {
    static const char* const k[kNumOpts] = {"XCLD", "XFOG", "XGI", "XSHD", "XSHF", "XLOD", "XTER", "XPRT", "XAO", "", "XFOGS", "XSSR"};
    return k[o];
}
const char* LevelName(int, int l) {
    static const char* const k[] = {"game", "level one", "level two", "level three", "level four"};
    return k[l];
}
const char* PresetName(int p) {
    static const char* const k[kNumPresets] = {"game (all off)", "preset 1", "preset 2", "preset 3", "preset 4", "preset 5", "preset 6", "preset 7", "preset 8"};
    return g_testPresetName ? g_testPresetName : p < 0 ? "custom" : k[p];
}
void ApplyPreset(int p) {
    for (int o = 0; o < kNumOpts; ++o) g_lvStub[o] = kPresetStub[p][o];
    g_resStub = kPresetResStub[p];
    g_skipStub = PresetWantsRenewFilter(p) ? 1 : 0;
    if (PresetRdPct(p)) g_rdStub = std::min(g_rdStub, PresetRdPct(p));
}
int MatchPreset() {
    for (int p = 0; p < kNumPresets; ++p)
        if (g_resStub == kPresetResStub[p] && std::equal(g_lvStub, g_lvStub + kNumOpts, kPresetStub[p])) return p;
    return -1;
}
int PendingRes() { return g_resStub; }
bool ResRestartNeeded() { return g_testRestart; }
int RdPct() { return g_rdStub; }
float RdMul() { return (float)g_rdStub / 100.f; }
void SetRdPct(int v) { g_rdStub = (std::clamp(v, 50, 100) + 2) / 5 * 5; }
void StepRd(int d) { SetRdPct(d ? g_rdStub + (d > 0 ? 5 : -5) : 100); }
inline int SnapStub(const int (&lv)[5], int v) {  // the nearest step
    int best = lv[0];
    for (int x : lv) if (std::abs(x - v) < std::abs(best - v)) best = x;
    return best;
}
inline int StepStub(const int (&lv)[5], int v, int d) {
    int i = 0;
    while (i < 4 && lv[i] != v) ++i;
    return d ? lv[std::clamp(i + (d > 0 ? -1 : 1), 0, 4)] : lv[0];
}
constexpr int kPamStub[5] = {100, 75, 50, 25, 10}, kPvisStub[5] = {100, 60, 35, 15, 5}, kPsizeStub[5] = {100, 80, 60, 40, 25};
int PamPct() { return kPamStub[g_lvStub[kParticles]]; }
void SetPamPct(int v) { v = SnapStub(kPamStub, v); for (int i = 0; i < 5; ++i) if (kPamStub[i] == v) g_lvStub[kParticles] = i; }
void StepPam(int d) { SetPamPct(StepStub(kPamStub, PamPct(), d)); }
int SnapPvis(int v) { return SnapStub(kPvisStub, v); }
int PvisPct() { return g_pvisStub; }
void SetPvisPct(int v) { g_pvisStub = SnapPvis(v); }
void StepPvis(int d) { g_pvisStub = StepStub(kPvisStub, g_pvisStub, d); }
int SnapPsize(int v) { return SnapStub(kPsizeStub, v); }
int PsizePct() { return g_psizeStub; }
void SetPsizePct(int v) { g_psizeStub = SnapPsize(v); }
void StepPsize(int d) { g_psizeStub = StepStub(kPsizeStub, g_psizeStub, d); }
int SharpLevel() { return g_sharpStub; }
void SetSharpLevel(int l) { g_sharpStub = std::clamp(l, 0, kSharpLevels - 1); }
const char* SharpName(int l) { return LevelName(0, std::min(l, 4)); }
int SkipRenewFilterLevel() { return g_skipStub; }
void SetSkipRenewFilterLevel(int l) { g_skipStub = l ? 1 : 0; }
}
#endif

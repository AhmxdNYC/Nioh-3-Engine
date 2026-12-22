// ef_rows_gpu.cpp - Engine Fix's rows of the GPU page (ef_rows.h): the Preset, the Extra performance levels, particles, sharpening and
// the barrier switches. World shading is ef_rows_vrs.cpp.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include "../../perf/extraperf.h"
#include "../../perf/extraperf_menu.h"
#include "../../perf/gpuopt.h"
#include "../../perf/pso_client.h"
#include "ef_rows.h"

namespace efrows {
namespace {
constexpr const char* kNoHook = "extra-performance hook was not found - see the log";
const char* HookMiss(const Row&, bool) { return extraperf::AnyAvailable() ? nullptr : kNoHook; }
Text Level(const char* name, bool changed) { return Say(changed ? kCyan : kGray, "%s", name); }

// ---- Preset. The levels are what loads: a save writes them all with Preset = 0.
int g_picked = -1;  // only a preset picked here changes the half-rate key (epmenu::HalfForSave)
constexpr int kOrder[extraperf::kNumPresets] = {  // Left / Right: from the game's look to the most fps, then the handhelds
    extraperf::kPresetGame, extraperf::kPresetPerformance, extraperf::kPresetPotato, extraperf::kPresetRisky, extraperf::kPresetExtreme,
    extraperf::kPresetExtremeHQ, extraperf::kPresetHandheldBalanced, extraperf::kPresetHandheld, extraperf::kPresetHandheld60};
Now PresetNow(const Row&) {
    const int m = extraperf::MatchPreset();  // -1 = custom
    const char* name = extraperf::PresetName(m);
    if (extraperf::ResRestartNeeded()) return {Say(kYellow, "Restart needed: %s", name), m};  // #155320: first, a long name gets cut
    return {Say(m == 0 ? kGray : m > 0 ? kGreen : kCyan, "%s", name), m};
}
void PresetSet(const Row&, int v) {
    g_picked = std::clamp(v, 0, extraperf::kNumPresets - 1);
    extraperf::ApplyPreset(g_picked);
}
void PresetFile(const Row& r, int v) {  // the next start turns World shading on with it, so the row has to know
    PresetSet(r, v);
    VrsForPreset(g_picked);
}
void PresetPress(const Row& r, int dir) {
    const int* at = std::find(kOrder, kOrder + extraperf::kNumPresets, extraperf::MatchPreset());
    const int i = at == kOrder + extraperf::kNumPresets ? 0 : (int)(at - kOrder);
    PresetSet(r, kOrder[(i + (dir < 0 ? extraperf::kNumPresets - 1 : 1)) % extraperf::kNumPresets]);
    VrsForPreset(g_picked);
}
void PresetSave(const Row& r, Sink& out) { if (extraperf::AnyAvailable()) Put(out, r.section, r.key, 0); }
void HalfSave(const Row& r, Sink& out) {
    if (!extraperf::AnyAvailable()) return;
    auto key = [](const wchar_t* k, int missing) { return (int)GetPrivateProfileIntW(L"ExtraPerf", k, missing, IniPath()); };
    Put(out, r.section, r.key, !Saving() ? 0 : epmenu::HalfForSave(g_picked, key(L"XHALF", -1), key(L"Preset", 0), key(L"Enabled", 1) == 1));
}
void ResSave(const Row& r, Sink& out) { if (extraperf::AnyAvailable()) Put(out, r.section, r.key, extraperf::PendingRes()); }  // #80507: from the next launch

// ---- levels, 0 = the game's own
const char* LevelMiss(const Row& r, bool) { return extraperf::Available(r.arg) ? nullptr : kNoHook; }
Now LevelNow(const Row& r) { return {Level(extraperf::LevelName(r.arg, extraperf::Level(r.arg)), extraperf::Level(r.arg) != 0), extraperf::Level(r.arg)}; }
int Wrap(int cur, int dir, int n) { return dir ? cur + dir : (cur + 1) % n; }  // A goes round, set() stops at the ends
int LevelNext(const Row& r, int cur, int dir) { return Wrap(cur, dir, extraperf::Levels(r.arg)); }
void LevelSet(const Row& r, int v) { extraperf::SetLevel(r.arg, v); }
void LevelSave(const Row& r, Sink& out) { if (extraperf::AnyAvailable()) SaveNow(r, out); }  // all of them as soon as one hook is there
const char* SharpMiss(const Row&, bool) { return extraperf::SharpAvailable() ? nullptr : kNoHook; }
Now SharpNow(const Row&) { return {Level(extraperf::SharpName(extraperf::SharpLevel()), extraperf::SharpLevel() != 0), extraperf::SharpLevel()}; }
int SharpNext(const Row&, int cur, int dir) { return Wrap(cur, dir, extraperf::kSharpLevels); }
void SharpSet(const Row&, int v) { extraperf::SetSharpLevel(v); }

// ---- percent rows
void FxSave(const Row& r, Sink& out) { if (extraperf::AnyAvailable() || extraperf::RdAvailable()) SaveNow(r, out); }
const char* DistanceMiss(const Row&, bool) { return extraperf::RdAvailable() ? nullptr : "render-distance hook was not found - see the log"; }
Now DistanceNow(const Row&) { return {Say(extraperf::RdPct() >= 100 ? kGray : kCyan, "%.2f", (double)extraperf::RdMul()), extraperf::RdPct()}; }
int DistanceNext(const Row&, int cur, int dir) { return dir ? cur + dir * 5 : 100; }
void DistanceSet(const Row&, int v) { extraperf::SetRdPct(v); }
void DistanceFile(const Row&, int v) { extraperf::SetRdPct(v > 0 ? v : 100); }  // no number = the game's distance
Text Percent(int v, const char* tail) { return v >= 100 ? Say(kGray, "100%% (game)") : Say(kCyan, "%d%%%s", v, tail); }
Now FaintNow(const Row&) { return {Percent(extraperf::PvisPct(), ""), extraperf::PvisPct()}; }
void FaintSet(const Row&, int v) { extraperf::SetPvisPct(v); }
void FaintPress(const Row&, int dir) { extraperf::StepPvis(dir); }
Now SizeNow(const Row&) { return {Percent(extraperf::PsizePct(), psotool::PtclArmed() ? "" : " (restart)"), extraperf::PsizePct()}; }
void SizeSet(const Row&, int v) { extraperf::SetPsizePct(v); }
void SizePress(const Row&, int dir) { extraperf::StepPsize(dir); }

// ---- keys without a row
void AmountSave(const Row& r, Sink& out) {  // #151195: the same setting as XPRT, kept for older files
    if (extraperf::AnyAvailable() || extraperf::RdAvailable()) Put(out, r.section, r.key, extraperf::PamPct());
}
void AmountFile(const Row&, int v) { if (extraperf::PamAvailable()) extraperf::SetPamPct(v); }
void SkipSave(const Row& r, Sink& out) { if (extraperf::AnyAvailable()) Put(out, r.section, r.key, extraperf::SkipRenewFilterLevel()); }
void SkipFile(const Row&, int v) { if (extraperf::AnyAvailable()) extraperf::SetSkipRenewFilterLevel(v ? 1 : 0); }
constexpr Row KeyRow(const char* key, void (*save)(const Row&, Sink&), void (*file)(const Row&, int)) {
    Row r{};
    r.section = "ExtraPerf";
    r.key = key;
    r.save = save;
    r.file = file;
    r.key_only = true;
    return r;
}

// ---- barriers
using gpuopt::State;
bool Hooked() { return gpuopt::GetState() == State::Active || gpuopt::GetState() == State::Paused; }
bool BarriersShown(const Row&) { return gpuopt::GetState() != State::Off; }
bool BarriersUsable() { return Hooked() || gpuopt::GetState() == State::Standby; }  // #180459: Standby = switching it on installs the hooks
const char* WhyNot() { return gpuopt::GetState() == State::Waiting ? "waiting for the renderer" : "GPU hook failed - see the log"; }
const char* BarriersMiss(const Row&, bool full) {
    if (BarriersUsable()) return nullptr;
    return full ? WhyNot() : gpuopt::GetState() == State::Waiting ? "waiting for the device" : "failed - see the log";
}
Now BarriersNow(const Row&) {
    const State s = gpuopt::GetState();
    return {Say(s == State::Active ? kGreen : kGray, "%s", s == State::Active ? "ON" : s == State::Paused ? "OFF (hooked)" : "OFF"), gpuopt::Batching()};
}
void BarriersSet(const Row&, int v) { if (gpuopt::Batching() != (v != 0)) gpuopt::SetBatching(v != 0); }
void BarriersFile(const Row&, int v) { gpuopt::SetBatching(v == 1); }
void BarriersSave(const Row& r, Sink& out) {  // hooks installed only for the GP profiler (0 at launch) stay 0 unless switched on here
    if (!BarriersUsable()) return;
    Put(out, r.section, r.key, gpuopt::Batching() ? 1 : gpuopt::BarriersIni() ? 2 : 0);
}
bool RewriteShown(const Row& r) { return Host().wine && BarriersShown(r); }
const char* RewriteMiss(const Row& r, bool full) {
    if (Hooked()) return nullptr;
    if (!full) return gpuopt::Rewrite(r.arg) ? "ON" : "off";
    return gpuopt::GetState() == State::Standby ? "GPU hook is off in the settings file" : WhyNot();
}
Now RewriteNow(const Row& r) {
    const bool on = gpuopt::Rewrite(r.arg);
    return {Say(!on ? kGray : r.arg == 0 ? kGreen : kYellow, "%s", on ? "ON" : "off"), on};
}
void RewriteSet(const Row& r, int v) { gpuopt::SetRewrite(r.arg, v != 0); }
void RewriteSave(const Row& r, Sink& out) { if (Host().wine && BarriersUsable()) SaveNow(r, out); }

const Row kRows[] = {
    {{110, "XPRE", "Preset", "(XPRE)",
      "Off = game look. Effect visuals = cheaper clouds, GI and shadows. Optimized = also coarser fog, no AO or blur. Extreme = lower render size. Extreme HQ = full size, cheaper GI, fog, clouds and reflections.",
      "Handheld Balanced = sharp native res + VRS 70. Handheld Performance = 0.7x res + VRS 70. Handheld 60 = 0.6x res + RenderDistance 0.70 + VRS 70. Restart after a change.",
      N3SEC_KIND_NONE, true, true, 0, 0, 0},
     "ExtraPerf", "Preset", nullptr, HookMiss, PresetNow, nullptr, PresetSet, PresetSet, PresetSave, PresetFile, 0, PresetPress, false, true},
    {{111, "XCLD", "Cloud quality", "(XCLD)",
      "Fewer ray-march steps for the volumetric clouds (game: up to 256 per pixel).",
      "Simpler cloud edges for lower GPU cost. Applies now.",
      N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "ExtraPerf", "XCLD", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kClouds, nullptr, false, true},
    {{112, "XFOG", "Volumetric fog detail", "(XFOG)",
      "Coarser fog light grid than the game's lowest (LIGHT = 80x32); 'off' = VOLUMETRIC LIGHTEST.",
      "Softer god rays and fog lighting; off disables volumetric fog. Applies now.",
      N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "ExtraPerf", "XFOG", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kFog, nullptr, false, true},
    {{113, "XGI", "Global illumination resolution", "(XGI)",
      "The bounce-light / reflection gathers run at this share of the GI setting's resolution.",
      "Softer indirect light and reflections for higher GPU headroom. Applies now.",
      N3SEC_KIND_NUMBER, true, true, 0, 4, 1},
     "ExtraPerf", "XGI", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kGi, nullptr, false, true},
    {{114, "XSHD", "Shadow distance", "(XSHD)",
      "Sun shadows fade out and stop drawing casters closer to the camera (game: 250-500 m).",
      "Distant objects lose their shadows. Applies now.",
      N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "ExtraPerf", "XSHD", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kShadowDist, nullptr, false, true},
    {{115, "XSHF", "Shadow filtering", "(XSHF)",
      "Fewer soft-shadow filter taps (game: 4).",
      "Harder shadow edges for lower GPU cost. Applies now.",
      N3SEC_KIND_NUMBER, true, true, 0, 2, 1},
     "ExtraPerf", "XSHF", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kShadowFilter, nullptr, false, true},
    {{116, "XLOD", "Geometry detail", "(XLOD)",
      "Meshes switch to their simpler versions sooner (game MESHLET_QUALITY LIGHT = x2).",
      "Simpler distant models for lower CPU draw overhead. Applies now.",
      N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "ExtraPerf", "XLOD", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kGeometry, nullptr, false, true},
    {{117, "XTER", "Terrain detail", "(XTER)",
      "Shorter terrain tessellation distance and rate than LANDSCAPE LIGHTEST.",
      "Flatter distant ground geometry. Applies now.",
      N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "ExtraPerf", "XTER", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kTerrain, nullptr, false, true},
    {{118, "XPRT", "Amount (fewer particles, more fps)", "(XPRT)",
      "Fewer particles in every effect: full, 75 %, 50 %, 25 % or fewest. Presets set this too.",
      "Every effect is thinned evenly and keeps at least one particle: sparks, hits, Ki pulse and enemy tells never vanish. Applies now.",
      N3SEC_KIND_NUMBER, true, true, 0, 4, 1},
     "ExtraPerf", "XPRT", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kParticles, nullptr, false, true},
    {{119, "XAO", "Ambient occlusion off", "(XAO)",
      "Same values as the game's AMBIENT_OCCLUSION OFF, here so presets and A/B can switch it.",
      "Flatter contact shadows for extra GPU headroom. Applies now.",
      N3SEC_KIND_NUMBER, true, true, 0, 1, 1},
     "ExtraPerf", "XAO", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kAO, nullptr, false, true},
    {{120, "XFOGS", "Volumetric fog grid scale", "(XFOGS)",
      "The fog light grid at 75 % / 50 % of the game's cells per axis (not used while XFOG is set).",
      "Slightly softer fog shafts and glow. Applies now. Included in Extreme HQ.",
      N3SEC_KIND_NUMBER, true, true, 0, 2, 1},
     "ExtraPerf", "XFOGS", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kFogScale, nullptr, false, true},
    {{121, "XSSR", "Reflections at half size", "(XSSR)",
      "Screen-space reflections traced at half size (the game's SSR STANDARD path); 2 also halves the ray steps.",
      "Softer reflections on wet / shiny surfaces. Applies now. Included in Extreme HQ.",
      N3SEC_KIND_NUMBER, true, true, 0, 2, 1},
     "ExtraPerf", "XSSR", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kSsr, nullptr, false, true},
    {{122, "RenderDistance", "Render distance", "(RenderDistance)",
      "How far entities and grass are drawn (1.00 = the game). Lower hides distant detail. Characters keep the game distance.",
      "Draws distant props closer to the camera for smoother frame times. Applies now.",
      N3SEC_KIND_NUMBER, true, true, 50, 100, 5},
     "ExtraPerf", "RenderDistance", nullptr, DistanceMiss, DistanceNow, DistanceNext, DistanceSet, DistanceSet, FxSave, DistanceFile, 0, nullptr, false, true, true},
    {{123, "ParticleVisibility", "Visibility (fainter)", "(ParticleVisibility)",
      "Effects drawn fainter and more see-through: 100 % (the game), 60, 35, 15 or 5 %. Same number of particles.",
      "For a cleaner screen in busy fights. Applies now (GPU particles: after one restart the first time). Uses the game's effect colour setting plus the GPU particle opacity. Needs Extra performance on.",
      N3SEC_KIND_NUMBER, true, true, 5, 100, 5},
     "ExtraPerf", "ParticleVisibility", nullptr, HookMiss, FaintNow, nullptr, FaintSet, FaintSet, FxSave, FaintSet, 0, FaintPress, false, true},
    {{124, "ParticleSize", "Size (smaller)", "(ParticleSize)",
      "Sparks, embers, Ki and spell bits drawn smaller: 100 % (the game), 80, 60, 40 or 25 %. Same number of particles.",
      "For a cleaner screen in busy fights. Applies now once it was on at launch; the first time after one game restart. Mesh effects and trails keep their size.",
      N3SEC_KIND_NUMBER, true, true, 25, 100, 5},
     "ExtraPerf", "ParticleSize", nullptr, nullptr, SizeNow, nullptr, SizeSet, SizeSet, FxSave, SizeSet, 0, SizePress},
    {{125, "XSHARP", "Upscaler sharpening", "(XSHARP)",
      "FSR 3 sharpening strength (RCAS), overriding the game's FSR sharpness. Game = your FSR setting.",
      "Crisper image, more shimmer at high values. Applies now. Only with the game's FSR upscaler. Separate from the presets (use with Extreme).",
      N3SEC_KIND_NUMBER, true, true, 0, 5, 1},
     "ExtraPerf", "XSHARP", nullptr, SharpMiss, SharpNow, SharpNext, SharpSet, SharpSet, LevelSave, SharpSet, 0, nullptr, false, true},
    {{140, "Barriers", "Batch GPU barriers", "(GPU)",
      "Batches the game's D3D12 resource barriers into fewer calls.",
      "Picture unchanged. Applies now. Reduces D3D12 submit overhead.",
      N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "GpuOpt", "Barriers", BarriersShown, BarriersMiss, BarriersNow, Flip, BarriersSet, ResetSwitch, BarriersSave, BarriersFile, 0, nullptr, false, true},
    {{141, "R2a", "Cheaper barriers A (Proton)", "(R2a)",
      "Buffer COMMON barriers get their real read state (cheaper wait on RADV).",
      "Picture unchanged. Applies now. Lowers GPU sync cost on Linux/Proton.",
      N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "GpuOpt", "R2a", RewriteShown, RewriteMiss, RewriteNow, Flip, RewriteSet, ResetSwitch, RewriteSave, RewriteSet, 0, nullptr, false, true},
    {{142, "R2b", "Cheaper barriers B (Proton)", "(R2b)",
      "EXPERIMENT. Same for UAV buffers. May flicker or show stale data.",
      "Experimental: check for flicker. Applies now.",
      N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "GpuOpt", "R2b", RewriteShown, RewriteMiss, RewriteNow, Flip, RewriteSet, ResetSwitch, RewriteSave, RewriteSet, 1, nullptr, false, true},
    {{143, "R1gpu", "Drop read->read barriers", "(R1 gpu)",
      "EXPERIMENT. Drops read->read superset barriers.",
      "Experimental: check for visual artifacts. Applies now.",
      N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "GpuOpt", "R1", RewriteShown, RewriteMiss, RewriteNow, Flip, RewriteSet, ResetSwitch, RewriteSave, RewriteSet, 2, nullptr, false, true},
    KeyRow("ParticleAmount", AmountSave, AmountFile),
    KeyRow("SkipRenewFilter", SkipSave, SkipFile),
    KeyRow("XRES", ResSave, nullptr),
    KeyRow("XHALF", HalfSave, nullptr),
};
}  // namespace

Page GpuRows() { return {kRows, (int)(sizeof kRows / sizeof kRows[0])}; }
}  // namespace efrows

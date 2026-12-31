// ef_rows_gpu.cpp - Engine Fix's rows of the GPU page (ef_rows.h): the Preset, the Extra performance levels, particles, sharpening and
// the barrier switches. World shading is ef_rows_vrs.cpp.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <atomic>
#include "../../perf/extraperf.h"
#include "../../perf/extraperf_menu.h"
#include "../../perf/gpuopt.h"
#include "../../perf/pso_client.h"
#include "ef_rows.h"

namespace efrows {
namespace {
constexpr const char* kNoHook = "extra-performance hook was not found - see the log";
const char* HookMiss(const Row&, bool) { return extraperf::AnyAvailable() ? nullptr : kNoHook; }
void NoSave(const Row&, Sink&) {}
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

// ---- Lighter effects: the levels with a measured gain in one row. Their own rows save them (and end a preset, as by hand).
struct Lighter { int opt, level; };
constexpr Lighter kLighter[] = {{extraperf::kGi, 3}, {extraperf::kFog, 1}, {extraperf::kAO, 1}, {extraperf::kClouds, 2}};
std::atomic<bool> g_handheld{false};  // graphics inside the processor
int LighterN() { return g_handheld ? 4 : 3; }  // the clouds gave something on the Ally only
Now LighterNow(const Row&) {
    int on = 0;
    for (int i = 0; i < LighterN(); ++i) on += extraperf::Level(kLighter[i].opt) != 0;
    return {Say(!on ? kGray : on == LighterN() ? kGreen : kCyan, "%s", !on ? "OFF" : on == LighterN() ? "ON" : "Some on"), on == LighterN()};
}
void LighterSet(const Row&, int v) {
    for (int i = 0; i < LighterN(); ++i)
        if (!v) extraperf::SetLevel(kLighter[i].opt, 0);
        else if (!extraperf::Level(kLighter[i].opt)) extraperf::SetLevel(kLighter[i].opt, kLighter[i].level);  // one that is set stays as it is
}
int LighterNext(const Row&, int cur, int dir) { return dir ? dir > 0 : !cur; }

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
    {{110, "XPRE", "Visual quality preset (changes look)", "(XPRE)", "Applies a bundle of lighter visual settings at once. Off = game defaults; higher presets trade detail for more FPS. Handheld presets also lower render scale and enable World shading.",
      "Changes visuals. Measured +3 to +10% FPS depending on preset. Restart after changing.",
      N3SEC_KIND_NONE, true, true, 0, 0, 0},
     "ExtraPerf", "Preset", nullptr, HookMiss, PresetNow, nullptr, PresetSet, PresetSet, PresetSave, PresetFile, 0, PresetPress, false, true},
    {{126, "Lighter", "Lighter effects", "(Lighter)",
      "Changes visuals: lowers indirect lighting and fog quality and disables contact shadows (plus simpler clouds on handhelds). Corners look flatter and glow is softer.",
      "Applies now. Each setting alone gave about 1.5 to 4% more FPS. Individual controls are under Advanced.",
      N3SEC_KIND_SWITCH, true, false, 0, 0, 0},
     "", "", nullptr, HookMiss, LighterNow, LighterNext, LighterSet, nullptr, NoSave, nullptr},
    {{111, "XCLD", "Simpler sky clouds", "(XCLD)", "Renders clouds in fewer steps with slightly simpler edges.",
      "Changes visuals. Applies now. Measured +2.5% FPS on handhelds; minimal change on desktop.",
      N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "ExtraPerf", "XCLD", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kClouds, nullptr, false, true},
    {{112, "XFOG", "Lower volumetric fog quality", "(XFOG)", "Renders fog and light shafts in coarser blocks, softening glow. The highest level turns volumetric fog off.",
      "Changes visuals. Applies now. Measured +1.5 to +2.8% FPS on desktop GPUs.",
      N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "ExtraPerf", "XFOG", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kFog, nullptr, false, true},
    {{113, "XGI", "Simpler indirect lighting", "(XGI)", "Calculates bounce lighting and indirect reflections at a lower resolution for extra FPS.",
      "Slight visual change. Applies now. Measured +2.1 to +3.6% FPS.",
      N3SEC_KIND_NUMBER, true, true, 0, 4, 1},
     "ExtraPerf", "XGI", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kGi, nullptr, false, true},
    {{114, "XSHD", "Shorter sun shadow distance", "(XSHD)", "Sun shadows end closer to the camera, so distant objects stop casting shadows.",
      "Experimental. Changes visuals. Applies now. No measured FPS gain.",
      N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "ExtraPerf", "XSHD", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kShadowDist, nullptr, false, true},
    {{115, "XSHF", "Harder shadow edges", "(XSHF)", "Softens shadow edges with fewer filter steps.",
      "Experimental. Changes visuals. Applies now. No measured FPS gain.",
      N3SEC_KIND_NUMBER, true, true, 0, 2, 1},
     "ExtraPerf", "XSHF", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kShadowFilter, nullptr, false, true},
    {{116, "XLOD", "Simpler distant models sooner", "(XLOD)", "Switches distant models to lower-detail versions closer to the camera.",
      "Experimental. Changes visuals. Applies now. No measured FPS gain.",
      N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "ExtraPerf", "XLOD", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kGeometry, nullptr, false, true},
    {{117, "XTER", "Flatter distant terrain", "(XTER)", "Fades out fine ground surface bumps closer to the camera.",
      "Experimental. Changes visuals. Applies now. No measured FPS gain.",
      N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "ExtraPerf", "XTER", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kTerrain, nullptr, false, true},
    {{118, "XPRT", "Particle count", "(XPRT)", "Reduces particle density in effects: full, 75%, 50%, 25%, or fewest. Presets set this too.",
      "Every effect keeps at least one particle so sparks, hits, Ki pulses, and enemy tells stay visible. Applies now.",
      N3SEC_KIND_NUMBER, true, true, 0, 4, 1},
     "ExtraPerf", "XPRT", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kParticles, nullptr, false, true},
    {{119, "XAO", "Disable contact shadows", "(XAO)", "Turns off soft ambient shadows in corners and where objects meet.",
      "Changes visuals: flatter corners. Applies now. Measured +1.8 to +2.0% FPS.",
      N3SEC_KIND_NUMBER, true, true, 0, 1, 1},
     "ExtraPerf", "XAO", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kAO, nullptr, false, true},
    {{120, "XFOGS", "Fine-tune fog resolution", "(XFOGS)", "Scales fog and light shafts to 75% or 50% resolution. Ignored when 'Lower volumetric fog quality' is active.",
      "Experimental. Slight visual change. Applies now. No measured FPS gain.",
      N3SEC_KIND_NUMBER, true, true, 0, 2, 1},
     "ExtraPerf", "XFOGS", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kFogScale, nullptr, false, true},
    {{121, "XSSR", "Half-resolution reflections", "(XSSR)", "Renders wet and glossy surface reflections at half resolution; level 2 also halves reflection ray steps.",
      "Experimental. Slight visual change. Applies now. No measured FPS gain.",
      N3SEC_KIND_NUMBER, true, true, 0, 2, 1},
     "ExtraPerf", "XSSR", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kSsr, nullptr, false, true},
    {{122, "RenderDistance", "Shorter draw distance", "(RenderDistance)", "Scales how far props and foliage are drawn (1.00 = game default). Characters keep full draw distance.",
      "Experimental. Changes visuals: distant scenery disappears sooner. Applies now. No measured FPS gain.",
      N3SEC_KIND_NUMBER, true, true, 50, 100, 5},
     "ExtraPerf", "RenderDistance", nullptr, DistanceMiss, DistanceNow, DistanceNext, DistanceSet, DistanceSet, FxSave, DistanceFile, 0, nullptr, false, true, true},
    {{123, "ParticleVisibility", "Particle opacity (fainter)", "(ParticleVisibility)",
      "Makes combat and spell effects fainter and more transparent: 100% (game default), 60%, 35%, 15%, or 5%. Keeps particle count unchanged.",
      "Improves visibility in busy fights. Applies now (GPU particles need one restart the first time). Needs Extra performance enabled.",
      N3SEC_KIND_NUMBER, true, true, 5, 100, 5},
     "ExtraPerf", "ParticleVisibility", nullptr, HookMiss, FaintNow, nullptr, FaintSet, FaintSet, FxSave, FaintSet, 0, FaintPress, false, true},
    {{124, "ParticleSize", "Particle size (smaller)", "(ParticleSize)",
      "Draws sparks, embers, Ki, and spell particles smaller: 100% (game default), 80%, 60%, 40%, or 25%. Keeps particle count unchanged.",
      "Improves visibility in busy fights. Applies now once active at launch; needs one restart the first time. Mesh effects and trails keep full size.",
      N3SEC_KIND_NUMBER, true, true, 25, 100, 5},
     "ExtraPerf", "ParticleSize", nullptr, nullptr, SizeNow, nullptr, SizeSet, SizeSet, FxSave, SizeSet, 0, SizePress},
    {{125, "XSHARP", "FSR sharpening strength", "(XSHARP)", "Adjusts image sharpening when using the game's FSR upscaler. Game = default sharpening.",
      "Visual only: high values can shimmer. Applies now. Only affects the FSR upscaler; no FPS gain.",
      N3SEC_KIND_NUMBER, true, true, 0, 5, 1},
     "ExtraPerf", "XSHARP", nullptr, SharpMiss, SharpNow, SharpNext, SharpSet, SharpSet, LevelSave, SharpSet, 0, nullptr, false, true},
    {{140, "Barriers", "Batch GPU sync barriers", "(GPU)", "Groups graphics card synchronization waits into fewer driver calls.",
      "Experimental. Same visuals, applies now. Measured slower (-7% FPS) on desktop; for testing only.",
      N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "GpuOpt", "Barriers", BarriersShown, BarriersMiss, BarriersNow, Flip, BarriersSet, ResetSwitch, BarriersSave, BarriersFile, 0, nullptr, false, true},
    {{141, "R2a", "Relaxed GPU barriers A (Linux/Proton)", "(R2a)", "Narrows what the graphics card waits for on Linux/Proton. Requires 'Batch GPU sync barriers'.",
      "Experimental. Same visuals, applies now. No measured FPS gain.",
      N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "GpuOpt", "R2a", RewriteShown, RewriteMiss, RewriteNow, Flip, RewriteSet, ResetSwitch, RewriteSave, RewriteSet, 0, nullptr, false, true},
    {{142, "R2b", "Relaxed GPU barriers B (Linux/Proton)", "(R2b)", "Relaxes additional graphics waits on Linux/Proton. May cause flickering or stale frames.",
      "Experimental. Applies now. No measured FPS gain.",
      N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "GpuOpt", "R2b", RewriteShown, RewriteMiss, RewriteNow, Flip, RewriteSet, ResetSwitch, RewriteSave, RewriteSet, 1, nullptr, false, true},
    {{143, "R1gpu", "Skip redundant GPU read barriers", "(R1 gpu)", "Omits synchronization waits between consecutive GPU reads. May cause visual artifacts.",
      "Experimental. Applies now. No measured FPS gain.",
      N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "GpuOpt", "R1", RewriteShown, RewriteMiss, RewriteNow, Flip, RewriteSet, ResetSwitch, RewriteSave, RewriteSet, 2, nullptr, false, true},
    KeyRow("ParticleAmount", AmountSave, AmountFile),
    KeyRow("XRES", ResSave, nullptr),
    KeyRow("XHALF", HalfSave, nullptr),
};
}  // namespace

void GpuPoll() {
    static int n = 0;  // asked once, after the start: by then the answer is known already (ef_stats.cpp asks at 30 s)
    if (++n == 70) g_handheld = gpuopt::DefaultAdapterUma(Host().log) == 1;
}
Page GpuRows() { return {kRows, (int)(sizeof kRows / sizeof kRows[0])}; }
}  // namespace efrows

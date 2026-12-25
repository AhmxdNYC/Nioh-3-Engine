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
    {{110, "XPRE", "Preset (changes the look)", "(XPRE)", "Sets many of the look settings on this page at once. Off = the game's look. The further right, the more FPS and the less detail; Handheld presets also draw at a lower size and use World shading strength 4.",
      "Measured: the lightest preset +3 to +4 % (PC and Ally), Optimized about +10 %. Restart after a change.",
      N3SEC_KIND_NONE, true, true, 0, 0, 0},
     "ExtraPerf", "Preset", nullptr, HookMiss, PresetNow, nullptr, PresetSet, PresetSet, PresetSave, PresetFile, 0, PresetPress, false, true},
    {{126, "Lighter", "Lighter effects", "(Lighter)",
      "Changes the look: coarser bounce light, coarser fog and no contact shadows, on handhelds also simpler clouds. Corners get flatter and glow gets weaker.",
      "Applies now. Each of them alone gave about 1.5 to 4 % more FPS; together they were never measured. Each has its own row under Advanced.",
      N3SEC_KIND_SWITCH, true, false, 0, 0, 0},
     "", "", nullptr, HookMiss, LighterNow, LighterNext, LighterSet, nullptr, NoSave, nullptr},
    {{111, "XCLD", "Simpler clouds", "(XCLD)", "Clouds are worked out in fewer steps. Cloud edges get simpler.",
      "Changes the look. Applies now. Measured: +2.5 % on the Ally, nothing on a PC.",
      N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "ExtraPerf", "XCLD", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kClouds, nullptr, false, true},
    {{112, "XFOG", "Coarser fog", "(XFOG)", "Fog and light shafts are worked out in larger blocks: the glow gets weaker. The last step turns the fog volume off.",
      "Changes the look. Applies now. Measured: +1.5 to +2.8 % on a PC, nothing on the Ally.",
      N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "ExtraPerf", "XFOG", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kFog, nullptr, false, true},
    {{113, "XGI", "Coarser bounce light", "(XGI)", "Bounce light and its reflections are worked out at a smaller size.",
      "Changes the look a little. Applies now. Measured at 35 %: +3.6 % on a PC, +2.1 % on the Ally.",
      N3SEC_KIND_NUMBER, true, true, 0, 4, 1},
     "ExtraPerf", "XGI", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kGi, nullptr, false, true},
    {{114, "XSHD", "Shorter sun shadow distance", "(XSHD)", "Sun shadows end closer to the camera, so far things lose theirs.",
      "Changes the look. Applies now. No gain measured.",
      N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "ExtraPerf", "XSHD", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kShadowDist, nullptr, false, true},
    {{115, "XSHF", "Harder shadow edges", "(XSHF)", "Shadow edges are softened with fewer steps.",
      "Changes the look. Applies now. No gain measured.",
      N3SEC_KIND_NUMBER, true, true, 0, 2, 1},
     "ExtraPerf", "XSHF", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kShadowFilter, nullptr, false, true},
    {{116, "XLOD", "Simpler shapes sooner", "(XLOD)", "Things switch to their simpler shape closer to the camera.",
      "Changes the look. Applies now. No gain measured.",
      N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "ExtraPerf", "XLOD", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kGeometry, nullptr, false, true},
    {{117, "XTER", "Flatter far ground", "(XTER)", "Fine bumps of the ground end closer to the camera.",
      "Changes the look. Applies now. No gain measured.",
      N3SEC_KIND_NUMBER, true, true, 0, 3, 1},
     "ExtraPerf", "XTER", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kTerrain, nullptr, false, true},
    {{118, "XPRT", "Amount of particles", "(XPRT)", "Fewer particles in every effect: full, 75 %, 50 %, 25 % or fewest. Presets set this too.",
      "Every effect keeps at least one particle: sparks, hits, Ki pulse and enemy tells never vanish. Applies now. No gain measured.",
      N3SEC_KIND_NUMBER, true, true, 0, 4, 1},
     "ExtraPerf", "XPRT", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kParticles, nullptr, false, true},
    {{119, "XAO", "No contact shadows", "(XAO)", "Turns off the soft shadows in corners and where things touch, like the game's own option.",
      "Changes the look: flatter corners. Applies now. Measured: +1.8 % on a PC, +2.0 % on the Ally.",
      N3SEC_KIND_NUMBER, true, true, 0, 1, 1},
     "ExtraPerf", "XAO", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kAO, nullptr, false, true},
    {{120, "XFOGS", "Finer steps for the fog blocks", "(XFOGS)", "Fog and light shafts at 75 % or 50 % of the game's blocks. Not used while 'Coarser fog' is set.",
      "Changes the look a little. Applies now. No gain measured.",
      N3SEC_KIND_NUMBER, true, true, 0, 2, 1},
     "ExtraPerf", "XFOGS", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kFogScale, nullptr, false, true},
    {{121, "XSSR", "Reflections at half size", "(XSSR)", "Reflections on wet and shiny ground are worked out at half size; 2 also halves their steps.",
      "Changes the look a little. Applies now. No gain measured.",
      N3SEC_KIND_NUMBER, true, true, 0, 2, 1},
     "ExtraPerf", "XSSR", nullptr, LevelMiss, LevelNow, LevelNext, LevelSet, LevelSet, LevelSave, LevelSet, extraperf::kSsr, nullptr, false, true},
    {{122, "RenderDistance", "Shorter view distance", "(RenderDistance)", "How far things and grass are drawn (1.00 = the game). Characters keep the game's distance.",
      "Changes the look: far things are missing. Applies now. No gain measured.",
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
    {{125, "XSHARP", "Sharper picture with FSR", "(XSHARP)", "How much FSR sharpens the picture. Game = your FSR setting.",
      "Changes the look: high values shimmer more. Applies now. Only with the game's FSR upscaler. No FPS gain.",
      N3SEC_KIND_NUMBER, true, true, 0, 5, 1},
     "ExtraPerf", "XSHARP", nullptr, SharpMiss, SharpNow, SharpNext, SharpSet, SharpSet, LevelSave, SharpSet, 0, nullptr, false, true},
    {{140, "Barriers", "Send GPU waits in groups", "(GPU)", "Sends the waiting points for the graphics card in fewer calls.",
      "Same picture. Applies now. Slower: -7 % on one PC.",
      N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "GpuOpt", "Barriers", BarriersShown, BarriersMiss, BarriersNow, Flip, BarriersSet, ResetSwitch, BarriersSave, BarriersFile, 0, nullptr, false, true},
    {{141, "R2a", "Lighter GPU waits, A (Linux/Proton)", "(R2a)", "Tells the graphics card more exactly what it has to wait for. Needs 'Send GPU waits in groups'.",
      "Same picture. Applies now. No gain measured.",
      N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "GpuOpt", "R2a", RewriteShown, RewriteMiss, RewriteNow, Flip, RewriteSet, ResetSwitch, RewriteSave, RewriteSet, 0, nullptr, false, true},
    {{142, "R2b", "Lighter GPU waits, B (Linux/Proton)", "(R2b)", "The same for more kinds of data. The picture can flicker or show old data.",
      "Applies now. No gain measured.",
      N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "GpuOpt", "R2b", RewriteShown, RewriteMiss, RewriteNow, Flip, RewriteSet, ResetSwitch, RewriteSave, RewriteSet, 1, nullptr, false, true},
    {{143, "R1gpu", "Leave out GPU waits between reads", "(R1 gpu)", "Leaves out waits between two reads. The picture can show errors.",
      "Applies now. No gain measured.",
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

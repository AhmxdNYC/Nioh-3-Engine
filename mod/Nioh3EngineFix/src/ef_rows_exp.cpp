// ef_rows_exp.cpp - Engine Fix's experimental switches (ef_rows.h): CPU, GPU, scheduling and the two measurements. One family: live
// when the patch is in with a switch, else the ini value for the next start.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "ef_rows.h"
#include "patch_defaults.h"

namespace efrows {
namespace {
constexpr const char* kCpu = "Picture unchanged. Applies now. Reduces CPU overhead.";
constexpr const char* kCpuNext = "Picture unchanged. Applies at next launch (save to ini). Reduces CPU overhead.";

int g_ini[kNumExp];      // what Save writes (the live state while there is a switch)
int g_start[kNumExp];    // ... at the start or after a reset
bool g_auto[kNumExp];    // the ini holds -1: decided by the OS
bool g_isReset[kNumExp];  // nothing changed since a reset: the ini gets the shipped value itself

const ExpFix& Fix(const Row& r) { return Host().exp[r.arg]; }

Now ExpNow(const Row& r) {
    const ExpFix& x = Fix(r);
    const int v = g_ini[r.arg];
    if (x.enable) {
        const bool on = *x.enable != 0;
        const RowHost& h = Host();
        if (on && r.arg == kExpTS) return {InputDelayText(h.tsInDispUs ? *h.tsInDispUs : -1), 1};
        if (on && r.arg == kExpTG) return {TickGovernorText(h.tgState ? *h.tgState : 0, h.tgCap ? *h.tgCap : 0), 1};
        return {OnOff(on), on};
    }
    return {ExpBootText(v, x.ini, x.applied, Host().knownBuild, g_auto[r.arg] && v == g_start[r.arg]), v != 0, true, v != x.ini, true};
}
void ExpSet(const Row& r, int v) {
    if (volatile uint32_t* sw = Fix(r).enable) *sw = v ? 1u : 0u;
    g_ini[r.arg] = v ? 1 : 0;
    g_isReset[r.arg] = false;
}
void ExpReset(const Row& r, int v) {
    const bool on = v < 0 ? Host().wine : v == 1;
    g_ini[r.arg] = g_start[r.arg] = v < 0 ? on : v;
    g_auto[r.arg] = v < 0;
    g_isReset[r.arg] = true;
    if (volatile uint32_t* sw = Fix(r).enable) *sw = on ? 1u : 0u;
}
// Installed with the switch off stays installed (2), so the live A/B keeps working after the next start. (TG needs no install.)
bool StaysInstalled(int e) {
    switch (e) {
        case kExpED: case kExpWG: case kExpDS: case kExpCP: case kExpSPF: case kExpMQ: case kExpPT1: case kExpDL: case kExpDQ: case kExpP1E7:
        case kExpBPO: case kExpAABB: case kExpW1B: case kExpRPA: case kExpAS: case kExpPJH: case kExpVSMA: case kExpLPVR: case kExpSKYR:
        case kExpFOGT: case kExpCLDR: case kExpPCM: return true;
        default: return false;
    }
}
void ExpSave(const Row& r, Sink& out) {
    const ExpFix& x = Fix(r);
    int v = g_ini[r.arg];
    if (!v && !g_isReset[r.arg] && x.enable && !*x.enable && StaysInstalled(r.arg)) v = 2;
    Put(out, r.section, r.key, g_auto[r.arg] && v == g_start[r.arg] ? -1 : v);  // unchanged automatic stays automatic
}
void ExpFile(const Row& r, int v) { if (Fix(r).enable) ExpSet(r, v == 1); }

const Row kRows[] = {
    {{40, "W6", "CPU waits sleep instead of spinning", "(W6)", "The main thread sleeps while Present blocks, instead of spinning a core.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "W6", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpW6},
    {{41, "B", "Faster draw-list search", "(B)", "Draw-list group length found by galloping, not a full binary search.",
      "Picture unchanged. Applies now. About +5 % main-thread headroom on PC.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "B", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpB},
    {{42, "PP", "Page-pool sweep less often", "(PP)", "Streaming page-pool usage sweep runs every N-th frame (Tuning PP_Period, default 4).",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "PP", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpPP},
    {{43, "FPC", "Cache material lookups", "(FPC)", "Per-frame cache of material parameter lookups on the render thread.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "FPC", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpFPC},
    {{44, "AABB", "Faster bounding boxes", "(AABB)", "Character bounding boxes computed in SSE, bit-identical results.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "AABB", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpAABB},
    {{45, "M1", "Meshlet pool sum cached", "(M1)", "Meshlet workers stop re-summing the page-pool capacity per chunk.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "M1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpM1},
    {{46, "X1", "Skip empty pad slots", "(X1)", "The active-pad scan skips XInput slots the game knows are empty.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "X1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpX1},
    {{47, "E1", "Hidden effects update less", "(E1)", "Effects nobody can see update every N-th pass with N x the time step (E1_N=2).",
      "Visible effects untouched. Applies now. Saves off-screen CPU work.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "E1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpE1},
    {{48, "M2", "Meshlet plain loads", "(M2)", "Meshlet workers read bitmaps with plain loads instead of locked ones.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "M2", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpM2},
    {{49, "J1", "Job-queue plain loads", "(J1)", "Idle job workers poll queues with plain loads instead of locked ones.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "J1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpJ1},
    {{50, "S1", "Pause in end-of-frame spin", "(S1)", "A PAUSE instruction in the main thread's end-of-frame spin.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "S1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpS1},
    {{51, "IK", "Read input earlier", "(IK)", "The pad is read at the start of the logic frame, not the end.",
      "Lower input delay (-4..9 ms), picture unchanged. Applies now: toggle while idle.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "IK", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpIK},
    {{52, "TS", "Input-to-screen timing", "(TS)", "Measures button press to frame shown (median; add half a refresh).",
      "Measurement only. Applies now.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "TS", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpTS},
    {{53, "WakeStats", "Count worker wakes", "(WakeStats)", "Counts job-worker wakes and sleeps (log line every 30 s).",
      "Measurement only. Applies now.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "WakeStats", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpWS},
    {{54, "ED", "Skip empty effect lists", "(ED)", "Effect workers with nothing to update are not woken.",
      "Same output. Applies now. Saves idle CPU wake-ups.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "ED", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpED},
    {{55, "GF", "GPU wait fix", "(GF)", "Main thread and workers sleep until the GPU fence fires instead of spinning.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "GF", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpGF},
    {{56, "WL", "Close leaked handles", "(WL)", "Closes the per-frame frame-latency handle the game leaks (Windows; no-op on Proton).",
      "Picture unchanged. Applies now. Prevents a slow handle leak.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "WL", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpWL},
    {{57, "WG", "Wake gate", "(WG)", "No second wake-one while a woken worker of the pool is still on its way.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "WG", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpWG},
    {{58, "TG", "Logic ticks follow render rate", "(TG)", "EXPERIMENT: logic ticks follow rendered fps (floor 30). Needs the frame-limiter fix (L1).",
      "Changes timing behaviour. Applies now. Judge by feel.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "TG", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpTG},
    {{59, "DS", "Retry-spin sleeps", "(DS)", "The main loop's 1 ms no-new-frame spin sleeps on a timer. Needs L1.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "DS", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpDS},
    {{60, "LK", "Plain loads in workers", "(LK)", "18 locked 'atomic loads' in worker code become plain loads.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "LK", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpLK},
    {{61, "CP", "Collision prefetch", "(CP)", "Collision workers prefetch the next colliders (same results, less memory stall).",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "CP", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpCP},
    {{62, "SPF", "Stage prefetch", "(SPF)", "The stage-update worker prefetches placeables 4 ahead (same results).",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "SPF", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpSPF},
    {{63, "MQ", "Faster matrix math", "(MQ)", "Skeleton matrix build in SSE, bit-identical (about 1 % of each scheduler thread).",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "MQ", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpMQ},
    {{64, "PT1", "Texture pool lock once", "(PT1)", "Texture tile requests take the pool lock once per texture (same state, fewer lock pairs).",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "PT1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpPT1},
    {{65, "DL", "Skip dead collision lookup", "(DL)", "Collision update skips a part-map search whose result is thrown away.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "DL", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpDL},
    {{66, "DQ", "Shorter no-frame retry", "(DQ)", "The main loop re-checks for a new frame every 200 us instead of a blind 1 ms spin.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "DQ", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpDQ},
    {{67, "P1E7", "Texture-loop prefetch", "(P1E7)", "The main thread prefetches the next texture's streaming data (same results).",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "P1E7", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpP1E7},
    {{68, "MA", "Plain loads in main thread", "(MA)", "25 locked 'atomic loads' in the main thread's meshlet bookkeeping become plain loads.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "MA", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpMA},
    {{69, "BPO", "Faster part bounds", "(BPO)", "Per-part bounds reuse each part's rotation instead of rebuilding it every frame (bit-identical).",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "BPO", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpBPO},
    {{70, "W1B", "Glyph clear plain stores", "(W1B)", "The text atlas padding clear writes its zeros with plain stores (same bytes, no rep stosd per row).",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "W1B", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpW1B},
    {{71, "RPA", "Range copy render params", "(RPA)", "RenderParamsAssign copies its 21 field ranges in 16-byte moves instead of 29.6 KB of code (same bytes).",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "RPA", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpRPA},
    {{72, "AS", "Async compute slots", "(AS)", "EXPERIMENT. Effects / grass / tree wind compute run on the game's own async queues (same shaders, game's fences).",
      "Picture unchanged. Applies now. GPU-bound only: watch fps / GPU ms. Off = stock queues.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "AS", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpAS},
    {{73, "PJH", "Pipelines ready before first use", "(PJH)", "Pipelines the game built in earlier sessions are built at the title screen and handed over when first drawn.",
      "Picture unchanged. Applies now. Fewer first-sight hitches from the 2nd launch on. Off = the game compiles them itself.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "PJH", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpPJH},
    {{75, "VSMA", "Fewer shadow tile redraws", "(VSMA)", "Shadow-map tiles still waiting for their turn are redrawn on 1 visit in VSMA_K, not every visit.",
      "Same shadows (unmarked tiles are never shown). Applies now. Cuts shadow redraw bursts while moving.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "VSMA", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpVSMA},
    {{76, "LPVR", "LPV update rate", "(LPVR)", "EXPERIMENT. Writes LPVUpdateFrequency = LPVR_N into the frame's render config (game: 1).",
      "Slightly slower indirect light response. Applies now.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "LPVR", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpLPVR},
    {{77, "SKYR", "Sky ambient update rate", "(SKYR)", "EXPERIMENT. Writes SkylightAmbientUpdateFreq = SKYR_V into the render config (game: 1).",
      "Slower sky ambient updates. Applies now.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "SKYR", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpSKYR},
    {{78, "FOGT", "Fog temporal factor", "(FOGT)", "EXPERIMENT. Writes VolumetricFogTemporalFactor = FOGT_V (game: 0 = no history blend).",
      "Smoother fog with slight lag on moving lights. Applies now.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "FOGT", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpFOGT},
    {{79, "CLDR", "Cloud reprojection weight", "(CLDR)", "EXPERIMENT. Writes VolumetricCloudReprojectionBlendWeightCurrentFrame = CLDR_V (game: 0).",
      "Reprojects clouds across frames. Applies now.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "CLDR", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpCLDR},
    {{81, "PCM", "Faster pipeline lookup", "(PCM)", "The D3D12 submit thread remembers the last pipelines it found instead of searching the cache each draw.",
      "Picture unchanged (same pipelines). Applies now. CPU-bound PCs: shorter submit tail per frame.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "PCM", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpPCM},
};
}  // namespace

Page ExpRows() { return {kRows, (int)(sizeof kRows / sizeof kRows[0])}; }
void ExpStart(const wchar_t* ini) {
    for (const Row& r : kRows) {
        const ExpFix& x = Fix(r);
        g_ini[r.arg] = g_start[r.arg] = x.enable ? *x.enable != 0 : x.ini;
        g_auto[r.arg] = (int)patchdef::PatchIniInt(std::wstring(r.key, r.key + strlen(r.key)).c_str(), 0, ini) < 0;
    }
}
}  // namespace efrows

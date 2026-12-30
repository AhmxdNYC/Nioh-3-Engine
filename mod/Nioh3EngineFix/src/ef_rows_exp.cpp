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
constexpr const char* kCpu = "Same picture. Applies now.";
constexpr const char* kCpuNext = "Same picture. Applies at the next launch.";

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
    {{40, "W6", "Main thread sleeps during frame present", "(W6)", "Lets the main thread sleep while waiting for the frame to display instead of spinning a CPU core.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "W6", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpW6},
    {{41, "B", "Faster draw list search", "(B)", "Finds the end of each render group in the draw list in fewer CPU steps.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "B", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpB},
    {{42, "PP", "Check texture memory less often", "(PP)", "Counts used texture memory every 4th frame instead of every frame.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "PP", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpPP},
    {{43, "FPC", "Cache repeated material lookups", "(FPC)", "Reuses material values requested more than once in the same frame from a small cache.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "FPC", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpFPC},
    {{44, "AABB", "Faster character bounding boxes", "(AABB)", "Computes each character's bounding volume with fewer CPU instructions. Exact same result.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "AABB", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpAABB},
    {{45, "M1", "Approximate free geometry memory", "(M1)", "Sums free geometry memory once per call instead of once per chunk.",
      "Experimental. Same visuals, applies now. No meaningful FPS gain (+0.1%).", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "M1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpM1},
    {{46, "X1", "Fix hitches from empty controller slots", "(X1)", "Scans for newly plugged-in controllers on a background thread so the game never stalls waiting.",
      "Same visuals. Applies now. Eliminates periodic 3-9 ms controller scan hitches.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "X1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpX1},
    {{47, "E1", "Throttle off-screen effects", "(E1)", "Updates effects outside your view every other frame. Effects may briefly lag when entering view.",
      "Experimental. Applies now. No measured FPS gain.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "E1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpE1},
    {{48, "M2", "Lock-free geometry worker reads", "(M2)", "Lets geometry workers read shared state without locking.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "M2", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpM2},
    {{49, "J1", "Lock-free idle worker job checks", "(J1)", "Lets idle worker threads check job queues without locking.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "J1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpJ1},
    {{50, "S1", "Gentler end-of-frame wait", "(S1)", "Gives the CPU core brief yield breaks during the main thread's end-of-frame wait.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "S1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpS1},
    {{51, "IK", "Poll controller earlier each frame", "(IK)", "Reads controller input at the start of each game step instead of the end.",
      "Same visuals. Applies now.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "IK", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpIK},
    {{52, "TS", "Measure input-to-screen latency", "(TS)", "Measures median time from button press to displayed frame (add half a display refresh).",
      "Diagnostic measurement only. Applies now.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "TS", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpTS},
    {{53, "WakeStats", "Log worker wake-up counts", "(WakeStats)", "Logs how often worker threads wake and sleep every 30 seconds.",
      "Diagnostic measurement only. Applies now.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "WakeStats", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpWS},
    {{54, "ED", "Skip empty effect updates", "(ED)", "Avoids waking effect worker threads when there are no effects to update.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "ED", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpED},
    {{55, "GF", "Sleep while waiting on GPU", "(GF)", "Lets threads sleep until the graphics card finishes instead of spinning CPU cores.",
      "Same visuals. Applies now. Automatically enabled on Linux/Proton; lowers CPU usage without losing FPS.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "GF", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpGF},
    {{56, "WL", "Fix per-frame Windows handle leak", "(WL)", "Closes a Windows system handle that the game opens every frame and forgets to release.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "WL", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpWL},
    {{57, "WG", "Wake one worker at a time", "(WG)", "Avoids waking a second worker thread while the first one is still starting.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "WG", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpWG},
    {{58, "TG", "Match simulation rate to FPS", "(TG)", "Matches game logic steps per second to your frame rate (minimum 30). Changes game timing.",
      "Experimental. Applies now. Requires 'Frame limiter sleeps instead of spinning'.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "TG", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpTG},
    {{59, "DS", "Main loop sleeps between frames", "(DS)", "Lets the main loop sleep while waiting for the next frame instead of spinning a core. Requires the sleeping frame limiter.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "DS", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpDS},
    {{60, "LK", "Lock-free worker reads", "(LK)", "Removes unnecessary memory locks on 18 read-only checks in worker threads.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "LK", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpLK},
    {{61, "CP", "Prefetch collision data", "(CP)", "Collision workers prefetch upcoming shapes from memory ahead of time. Exact same result.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "CP", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpCP},
    {{62, "SPF", "Prefetch level objects", "(SPF)", "Level-object workers prefetch the next four objects from memory ahead of time. Exact same result.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "SPF", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpSPF},
    {{63, "MQ", "Faster character bone math", "(MQ)", "Computes character skeleton bone positions with fewer CPU instructions. Exact same result.",
      "Same visuals. Applies now. Automatically enabled on Linux/Proton.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "MQ", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpMQ},
    {{64, "PT1", "Lock texture memory once per texture", "(PT1)", "Locks texture memory once per texture instead of once per piece when streaming.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "PT1", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpPT1},
    {{65, "DL", "Skip unused collision search", "(DL)", "Skips a redundant lookup during collision updates whose result is discarded.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "DL", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpDL},
    {{66, "DQ", "Check for next frame more often", "(DQ)", "Checks for the next ready frame every 0.2 ms instead of every 1 ms for steadier pacing.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "DQ", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpDQ},
    {{67, "P1E7", "Prefetch texture data", "(P1E7)", "Prefetches upcoming texture data on the main thread ahead of use. Exact same result.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "P1E7", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpP1E7},
    {{68, "MA", "Lock-free main thread reads", "(MA)", "Removes unnecessary memory locks on 25 read-only checks on the main thread.",
      kCpuNext, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "MA", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpMA},
    {{69, "BPO", "Reuse character hitbox rotations", "(BPO)", "Reuses each body part's rotation instead of recalculating it every frame. Exact same result.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "BPO", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpBPO},
    {{70, "W1B", "Faster UI text buffer clearing", "(W1B)", "Clears text glyph borders faster with the exact same visual output.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "W1B", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpW1B},
    {{71, "RPA", "Bulk-copy rendering settings", "(RPA)", "Copies rendering settings in contiguous blocks instead of one field at a time. Exact same result.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "RPA", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpRPA},
    {{72, "AS", "Run effects on async GPU queue", "(AS)", "Moves effects, grass, and foliage wind onto the graphics card's secondary compute queue.",
      kCpu, N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "AS", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpAS},
    {{73, "PJH", "Pre-warm learned shaders at title", "(PJH)", "Compiles shaders seen in previous sessions on the title screen to reduce stutter during play.",
      "Same visuals. Applies now. Helps from the second launch onward.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "PJH", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpPJH},
    {{75, "VSMA", "Reduce shadow redraw frequency", "(VSMA)", "Redraws queued shadow regions less often.",
      "Experimental. Same visuals, applies now. No measured FPS gain.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "VSMA", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpVSMA},
    {{76, "LPVR", "Slower indirect light updates", "(LPVR)", "Updates bounce lighting less often; lighting reacts slightly slower to changes.",
      "Experimental. Changes visuals, applies now. No measured FPS gain.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "LPVR", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpLPVR},
    {{77, "SKYR", "Slower sky light updates", "(SKYR)", "Updates sky lighting less often; outdoor light reacts slightly slower.",
      "Experimental. Changes visuals, applies now. No measured FPS gain.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "SKYR", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpSKYR},
    {{78, "FOGT", "Temporal fog blending", "(FOGT)", "Blends fog across frames for a smoother look, though fog may trail behind moving lights.",
      "Experimental. Changes visuals, applies now. No measured FPS gain.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "FOGT", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpFOGT},
    {{79, "CLDR", "Temporal cloud blending", "(CLDR)", "Blends sky clouds across frames.",
      "Experimental. Changes visuals, applies now. No measured FPS gain.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
     "Patches", "CLDR", nullptr, nullptr, ExpNow, Flip, ExpSet, ExpReset, ExpSave, ExpFile, kExpCLDR},
    {{81, "PCM", "Cache recent shader lookups", "(PCM)", "Caches recently used shaders on the render thread instead of searching each draw.",
      "Same visuals. Applies now. Small CPU savings on slower processors.", N3SEC_KIND_SWITCH, false, true, 0, 0, 0},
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

// fullrate120_cadence.h - FullRate120 AI cadence (#186675). Pure logic, no game access: tests/fullrate120_test.cpp runs it.
//
// Cause (live #186675, static v2.02): with FullRate120 the 120 fps cap runs the game's full-rate code, so the per-character
// AI step 27EB18 runs every frame with the step 27EC38 = [char+8E8h] = the character's per-frame time in 1/60 s units,
// 60 / fps = 0.5 at 120 fps. The AI (27CC04 and everything below it) was written for steps of >= 1 unit: it never gets less
// in stock (30 cap: 2.0 per 30 Hz step, 60 cap: 1.0 per frame, 120 cap: half-rate gate 27EC74 -> 1.0 per 2 frames). About
// 15 places in the AI tree truncate the step to an int and add / subtract it from frame counters: 27B5FF (27B5E0 stores it
// in the brain's step int), 27BE90, 27256D, 27C6E6 (C+1CD4 +=), 26F233, 2779BE, 20107A7, 200EA0F, 201994D, 54FD2D, 982C74,
// 572077 (all `cvttss2si` of the step or of C+7Ch = the step stored at 27CCAB), plus the three AiStepReal covers
// (27CCB7, 273317, 2757C2). cvttss2si(0.5) = 0: those counters never move, so a boss whose next action waits on one of them
// (Hino-enma R23E5: spawn action 0x4E8F never ends, 0 attacks in 120 s) stands forever. Also C+84h (frames per AI step,
// 1 or 2 in 30 mode) is added per call, so per-call frame counters ran 2x fast at 120 Hz.
//
// Fix (one rule, every character, every boss): the AI brain keeps the cadence it has in every stock mode - at most 60 steps
// a second of >= 1 unit each. While FullRate120 is on and the fps is above 60 (G+614h > 60, the 30 / 60 caps never get
// there), each character's AI step runs on every 2nd of its AI passes (the stock half-rate cadence), with the whole 1/60 s
// units of the frames it covers (sum of [char+8E8h], fraction carried to the next step); on the pass between, the game's
// own off-frame path (201AC04, the gate-failed path) runs, exactly as in stock 120 mode. Animation, actions, status,
// events and every other system keep FullRate120's every-frame update. Below 61 fps every step is the game's own value.
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cmath>
#include <cstdint>

namespace fullrate120 {
namespace cadence {

struct Ent {
    void* volatile key;
    float carry;       // 1/60 s units seen since the last AI step that did not reach a whole unit
    uint32_t used;     // GetTickCount of the last pass (stale entries are reused)
    uint32_t passes;   // passes since the entry was taken (bit 0 + phase = run / skip)
    uint32_t phase;    // 0 / 1: which passes run (spreads characters over the two frames, like the game's phase B51Ch)
    float since;       // 1/60 s units of the passes since the last AI step (its real length, GH #219)
};
constexpr unsigned kTab = 4096;       // power of 2
constexpr unsigned kProbe = 32;
constexpr uint32_t kStaleMs = 10000;  // a character with no AI pass for 10 s gives its entry up
constexpr int kMaxWhole = 30;         // a step covers at most half a second (a long hitch counts at most this)

enum class Act { Pass, Run, Skip };
struct Out {
    Act act = Act::Pass;
    float step = 0.0f;  // Run: the step to pass to the AI (whole 1/60 s units)
    int frames = 1;     // Run: AI passes this step covers (2 normally)
    float real = 0.0f;  // Run: 1/60 s units those passes covered (the approach-rate divide uses it, GH #219)
};

// Active: FullRate120's full-rate mode at the 120 cap and the frame rate above 60 (no 120-mode flag, fps > 60).
inline bool Active(bool fullRateOn, bool mode120Flag, int fps) { return fullRateOn && !mode120Flag && fps > 60; }

// One AI pass of character `key` (27EB18 reached its AI call) with the game's step (27EC38 result). Counts passes, not game
// ticks: a state where the tick counter G+610h stands still while the AI runs cannot stop a character's AI.
inline Out Decide(Ent* tab, void* key, float step, uint32_t nowMs) {
    Out o;
    if (!key || !(step >= 0.0f) || step > 1000.0f) return o;  // NaN / negative / huge: the game's own value
    const uint64_t h = ((uint64_t)(uintptr_t)key >> 4) * 0x9E3779B97F4A7C15ull;
    const unsigned i0 = (unsigned)(h >> 52) & (kTab - 1);
    Ent* e = nullptr;
    for (unsigned i = 0; i < kProbe && !e; ++i) {
        Ent& s = tab[(i0 + i) & (kTab - 1)];
        void* k = s.key;
        if (k == key) {
            e = &s;
        } else if (!k || nowMs - s.used > kStaleMs) {
            if (InterlockedCompareExchangePointer((PVOID volatile*)&s.key, key, k) == k) {
                s.carry = 0.0f;
                s.since = 0.0f;
                s.passes = 0;
                s.phase = (uint32_t)(h >> 40) & 1;
                e = &s;
            }
        }
    }
    if (!e) return o;  // table full: the game's own value
    e->used = nowMs;
    e->carry += step;
    e->since += step;
    const uint32_t n = e->passes++;
    if (((n + e->phase) & 1) == 0) {  // phase 1: passes 0, 2, 4.. run; phase 0: passes 1, 3, 5.. run
        o.act = Act::Skip;
        return o;
    }
    float w = std::floor(e->carry);
    if (w > (float)kMaxWhole) {
        w = (float)kMaxWhole;
        e->carry = 0.0f;
    } else {
        e->carry -= w;
    }
    o.act = Act::Run;
    o.step = w;
    o.real = e->since > (float)kMaxWhole ? (float)kMaxWhole : e->since;
    e->since = 0.0f;
    o.frames = n == 0 ? 1 : 2;
    return o;
}

}  // namespace cadence
}  // namespace fullrate120

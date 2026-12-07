// aistepreal_calc.h - AiStepReal ([General] AiStepReal = 0 by default, human #177828; part of AiTimer120; #193 / #165902 / #166328).
// Pure logic, no game access: tests/aitimer120_test.cpp runs it.
//
// Cause (live-proven on PC2, 2026-12-02, report #193 "enemies stay out of Ki way longer at the 120 fps cap"):
// the per-character AI step 27EB18 passes a step value (27EC38, in 1/60 s units) down to the AI update, and three places
// in it truncate that step to an integer that then drives the AI's integer timers:
//   27CCB7 cvttss2si r12d,xmm12  (27CC04: C+18D0h += n and the countdowns at 27D933..27DBB3)
//   273317 cvttss2si r12d,xmm6   (2732B8: int timers C+FA8h..C+1018h)
//   2757C2 cvttss2si esi,xmm1    (2757A8: the AI attack timer C+F9Ch, BA3f)
// In 120 fps mode the step is [char+8E8h] * fps / 60 = 1.0 for a step that the half-rate gate runs only every 2nd frame,
// so these timers count fps/2 units per second instead of 60 (37/s at 74 fps, ~25/s at 51 fps). A boss whose Ki is far
// below 0 refills only when its AI picks the Ki-recovery action (Takeda Shingen: 0x4E67 -> anim event 0x27F0 -> status
// 0x2815/0x2817 -> SetKi), and that pick waits on these timers: out of Ki 9-18 s (and 50 s) at the 120 cap vs 5-10 s at
// 60 on the same boss; doubling the 120-mode step brought it to 4.7-9.7 s (run s120f). The fraction lost by the
// truncation also slows them at the 60 cap below 60 fps (60/51 = 1.18 -> 1 per frame).
//
// Fix (one rule for every character, every fps and any frame pacing):
//   1. RealStep: on the half-rate path the step is the time of the 2 frames it covers, 2 * [char+8E8h] (the game's own
//      per-frame step of that character, its time scale included). Every other step stays the game's value.
//   2. Whole: the integer the three sites use is floor(carry + step); the fraction is carried to that character's next
//      step, so the integer timers add up to the real elapsed 1/60 s units at any fps (at 60 fps: 1 per frame = stock).
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdint>

namespace aistepreal {

// stock = the game's step value (27EC38); perFrame = [char+8E8h]; interval = frames this step covers (2 = 120-mode
// half-rate path, 1 = every frame, 0 = not set).
inline float RealStep(float stock, float perFrame, uintptr_t interval) {
    if (interval == 2 && perFrame > 0.0f && perFrame < 1000.0f) return 2.0f * perFrame;
    return stock;
}

struct Ent {
    void* volatile key;
    float carry;
    uint32_t used;  // GetTickCount of the last step
};
constexpr unsigned kTab = 4096;      // power of 2
constexpr unsigned kProbe = 32;
constexpr uint32_t kStaleMs = 10000;  // a character with no AI step for 10 s gives its entry up

// Whole 1/60 s units of this step for `key` (a character): floor(carry + step), keeping the fraction for its next step.
// A negative / NaN / huge step, or no free entry within kProbe, gives the game's own truncation.
inline int Whole(Ent* tab, void* key, float step, uint32_t now) {
    if (!(step >= 0.0f) || step > 1.0e6f) return (int)step;
    const uint64_t h = ((uint64_t)(uintptr_t)key >> 4) * 0x9E3779B97F4A7C15ull;
    const unsigned i0 = (unsigned)(h >> 52) & (kTab - 1);
    Ent* slot = nullptr;
    for (unsigned i = 0; i < kProbe && !slot; ++i) {
        Ent& e = tab[(i0 + i) & (kTab - 1)];
        void* k = e.key;
        if (k == key) {
            slot = &e;
        } else if (!k || now - e.used > kStaleMs) {
            if (InterlockedCompareExchangePointer((PVOID volatile*)&e.key, key, k) == k) {
                e.carry = 0.0f;
                slot = &e;
            }
        }
    }
    if (!slot) return (int)step;
    const float v = slot->carry + step;
    const int n = (int)v;
    slot->carry = v - (float)n;
    slot->used = now;
    return n;
}

}  // namespace aistepreal

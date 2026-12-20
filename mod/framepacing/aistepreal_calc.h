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
//
// GH #219 (v1.8.98: "at the 120 fps cap enemies sometimes dodge backwards endlessly or run at me nonstop without attacking";
// real fps 64-95, FullRate120 = 0): the whole units are right for the counters, but the AI step also uses the step int as
// a DIVISOR. 2732B8 measures how fast the distance to its target changes per 1/60 s:
//   273EA4: d = [C+1000h] - value(6)   ([C+1000h] = value(6) stored by 275ADC at the end of the previous AI step, so d is
//                                       the change over exactly one AI step)
//   273EB9: if (n > 0) d /= n          (idiv r12d, n = the int of 273317)
//   273EC6: d > [C+194h] -> C+FFCh = 0x732 ; d > [C+198h] -> 0x6F8B ; d < [C+19Ch] -> 0x798B ; else 0x7B21
// C+FFC is the AI's approach class: AI data tests it (condition 25BF78 `[C+FFCh] == param`) and value(5) (274D29) offsets the
// target distance by C+1A0/1A4/1A8 per class - the approach / back-off spacing. The game's own n is the step's real length
// at every stock cadence (60 cap: 1 per 1-frame step; 30 cap: 2 per 2-frame step; 120 cap at 120 fps: 1 per 2-frame step),
// so d is a speed per 1/60 s. With EngineFix VRR armed (variable dt) and the real fps under the cap that stops being true:
//   120 cap at 65 fps: a step covers 2 frames = 1.846 units. Stock n = 1 -> speed x1.85 every step. AiStepReal n =
//   floor(carry + 1.846) = 1,2,2,2,2,2,1,.. -> x1.85 / x0.92 alternating.  95 fps: 1.263 units, stock x1.26 every step,
//   AiStepReal n = 1,1,1,2 -> x1.26 / x0.63. (FullRate120 cadence: the same whole-unit steps, same jitter.)
// A character's own run toward / away from its target reads as the target closing / leaving fast, the class flips to the
// extreme ones, and its spacing logic keeps backing off or chasing instead of attacking. At a true 120 / 60 fps n is
// exactly the step length and nothing changes, which is why the 120 fps live A/B (#186675) attacked normally.
// Fix (RealRate): divide d by the step's real length in 1/60 s units (the float RealStep, the same time the delta was
// measured over) when it is above 1 unit and more than kRateTol away from n; else the game's own `d / n` (at or below 1
// unit the game skips / does a divide by 1; at 60 / 120 / 30 caps at full speed the length is n within the VRR's +-1 fps
// rounding, so those stay bit-for-bit stock).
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

// 273EB9: the game's per-step rate d / n (n = the step int; the game skips the divide when n <= 0). idiv truncates.
// #196781 (GH #248 A/B): [General] AiApproachReal (default 1) gates only the +273EBE approach-rate site. It is installed when
// the key is not 0, all 3 truncation sites are in (IntB's n is the jle test there) and the site bytes matched.
// 0 = installed, 1 = off by the key, 2 = not all 3 sites, 3 = bytes differ / no thunk.
inline int RateGate(int iniApproach, int sites, bool bytesOk) {
    if (iniApproach == 0) return 1;
    if (sites != 3) return 2;
    return bytesOk ? 0 : 3;
}

inline int StockRate(int d, int n) { return n > 0 ? d / n : d; }
constexpr float kRateTol = 0.02f;  // |real - n| up to this: the step is n units long (stock cadence), keep the game's divide
// GH #219: the rate per 1/60 s over the step's real length `real` (the RealStep the delta was measured over):
// truncate(d / real), like the idiv, when real > 1 and |n - real| > kRateTol; else the game's own d / n. Same float ops as
// the Rate thunk (aitimer120_thunk.h), so tests/aitimer120_test.cpp compares the two bit for bit.
inline int RealRate(int d, int n, float real) {
    if (real > 1.0f) {  // NaN: false -> stock
        const float diff = (float)n - real;
        const float ad = diff > -diff ? diff : -diff;
        if (ad > kRateTol) return (int)((float)d / real);
    }
    return StockRate(d, n);
}

}  // namespace aistepreal

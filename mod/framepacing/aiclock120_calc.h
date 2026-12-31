// aiclock120_calc.h - AiClock120 ([General] AiClock120 = 0 by default, opt-in, GH #333): the units a half-rate AI step adds to the
// behaviour clock. Pure logic, no game access: tests/aiclock120_test.cpp runs it. The machine code is
// aitimer120_thunk.h BuildClock, the install aitimer120.cpp.
//
// The behaviour clock C+1AB8h (v2.02) / C+1AF8h (DLC2) gains [chr+8F0h] + C+84h per AI step: the frames the character spent
// frozen plus 1 per step (2 at the 30 fps cap). Its data limits are 1/60 s units (300 / 480 / 600 = 5 / 8 / 10 s,
// notes/boss-ai-pacing.md). At the 120 fps cap a character's step runs only every 2nd frame (the half-rate gate), so at a
// real fps F the clock gains F / 2 per second: 60 at a true 120, 54 at 108, 33 at 66. A half-rate step covers two of the
// character's frames, 2 x [chr+8FCh] in 1/60 s units (AiStepReal's RealStep), so that step adds those units instead of 1,
// with the fraction carried per character. At a true 120 fps it is exactly 1 every step (stock).
#pragma once
#include <cstdint>

#include "aistepreal_calc.h"

namespace aiclock120 {

constexpr int kMax = 30;  // half a second of 60 Hz units per step: a long hitch adds at most this

// Units for a half-rate step of `key` with the per-frame step perFrame ([chr+8FCh]). n >= 0: AiStepReal already carried
// this step's whole units (the same length) - use them, one carry per character.
inline int Units(aistepreal::Ent* tab, void* key, float perFrame, uint32_t now, int n = -1) {
    if (n < 0) n = aistepreal::Whole(tab, key, aistepreal::RealStep(1.0f, perFrame, 2), now);
    if (n < 0) n = 0;
    return n > kMax ? kMax : n;
}

}  // namespace aiclock120

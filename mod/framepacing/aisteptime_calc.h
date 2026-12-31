// aisteptime_calc.h - AiStepTime: the measured length of a half-rate AI step (GH #290; part of AiStepReal / AiApproachReal).
// Pure logic, no game access: tests/aisteptime_test.cpp runs it (and replays the #290 pattern).
//
// Cause (player report #290, 2.0.18 on 3.00.01, Ryzen 5 5600 + RTX 4060, 120 fps cap, CPU-bound at ~80 rendered fps and
// ~102 engine ticks/s, every AI fix installed): the one engaged enemy on the 120-mode half-rate path flipped
// steady / closing / leaving 44 times in 2 minutes, "leaving" while the distance was flat or shrinking, with +5.5..+6.3 m
// back-jumps. The approach-rate fix (aistepreal_calc.h RealRate, the Rate thunk at +273EBE / DLC2 +5F41E5) divides the
// per-step distance change d by the step's length `real`, and `real` was 2 x [char+8FCh] = twice the CURRENT frame's time.
// The step really covers the two frames since the character's previous step. At ~102 ticks/s with uneven frames the AILOG
// lines show `real` 1.07 .. 1.29 for consecutive steps of the same enemy (fps 93 .. 112 at 61C), so the speed the game
// compares with its class thresholds jitters by +-10 % around the true one.
// The class code right after the divide (DLC2 3.00.01 / 3.00.02 +5F41F2, ClassSite below):
//   d > [C+194h] -> closing-fast 0x732 ; d > [C+198h] -> closing 0x6F8B ; d < [C+19Ch] -> leaving 0x798B ;
//   else if ([C+1AECh] - 0x12 <= r13d (unsigned) or [C+1AECh] == 0x18) and d < [C+198h] -> leaving  else steady 0x7B21
// so in those approach modes the class is closing / leaving on ONE threshold (C+198h) with no dead band: an enemy closing at
// about that speed flips closing <-> leaving on every step the estimate wobbles, which is the "leaving while the distance
// shrinks" of #290 and the spacing offset C+1A0/1A4/1A8 (value 5) jumping with it.
//
// Fix: per character, the real time since its previous AI step, from QueryPerformanceCounter, in 1/60 s units and scaled
// by the character's time scale (the game's own 120-mode step value, [char+8E8h] * fps / 60 = 1.0 at normal speed). That is
// exactly the time the game's d was measured over (C+1018h was stored at the end of the previous step), whatever the frame
// pacing. Guards, each falls back to the old per-frame estimate:
//   - only the 120-mode half-rate path (interval 2); every other step keeps RealStep's value (30 / 60 caps, full-rate steps
//     and every build without the half-rate gate are untouched);
//   - the first step of a character (or one after > kStaleMs without a step) has no previous time;
//   - a measured length outside [kLo, kHi] x the estimate or outside [kMin, kMax] units (pause, hitch, catch-up tick);
//   - a time scale outside (0, kScaleMax] (hit-stop, frozen character: the game's own step is 0 or odd);
//   - stock cadence: when the estimate is a whole number of units (60 / 120 fps at full speed, kSnapTol) and the measured
//     length is within kSnapRel of it, the estimate stays, so RealRate keeps the game's own divide bit for bit there.
// Smoothing: Step can average the character's measured lengths (alpha < 1), but the shipped kAlpha = 1 does not: the step
// after a hitch frame really is long (its d covers the hitch), and an average under-reads exactly that step. The #290
// replay (tests/aisteptime_test.cpp) has more flips with alpha 0.5 than with none, also with +-2 ms call-time jitter.
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace aisteptime {

struct Ent {
    void* volatile key;
    int64_t last;      // QPC of this character's previous AI step (any path)
    float avg;         // smoothed measured length of its half-rate steps (1/60 s units), 0 = none
    uint32_t used;     // GetTickCount of the last step
};
constexpr unsigned kTab = 4096;  // power of 2
constexpr unsigned kProbe = 32;
constexpr uint32_t kStaleMs = 10000;
constexpr float kMin = 0.25f, kMax = 8.0f;  // plausible half-rate step: 1/240 s .. 133 ms
constexpr float kLo = 0.34f, kHi = 3.0f;    // vs the per-frame estimate (2 x [char+8FCh]): one 2.5x hitch frame fits
constexpr float kScaleMax = 4.0f;
constexpr float kSnapTol = 0.02f;           // = aistepreal::kRateTol: the estimate is a stock cadence
constexpr float kSnapRel = 0.10f;
constexpr float kAlpha = 1.0f;  // no smoothing: an average lags behind a hitch step (tests/aisteptime_test.cpp)

// Why a step got the value it got (AiLog "src", and the 60 s AISTEPREAL step-time line).
enum Src : uint8_t { kNotHalf = 0, kMeasured = 1, kFirst = 2, kRange = 3, kScale = 4, kSnapped = 5, kNoSlot = 6 };
inline const char* SrcName(int s) {
    switch (s) {
        case kNotHalf: return "game";
        case kMeasured: return "qpc";
        case kFirst: return "first";
        case kRange: return "range";
        case kScale: return "scale";
        case kSnapped: return "cadence";
        case kNoSlot: return "noslot";
        default: return "?";
    }
}

struct Out {
    float len = 0;     // the length to divide by (what the Rate thunk gets)
    float raw = 0;     // this step's raw measured length (0 = none)
    uint8_t src = kNotHalf;
};

inline Ent* Find(Ent* tab, void* key, uint32_t ms) {
    const uint64_t h = ((uint64_t)(uintptr_t)key >> 4) * 0x9E3779B97F4A7C15ull;
    const unsigned i0 = (unsigned)(h >> 52) & (kTab - 1);
    for (unsigned i = 0; i < kProbe; ++i) {
        Ent& e = tab[(i0 + i) & (kTab - 1)];
        void* k = e.key;
        if (k == key) return &e;
        if (!k || ms - e.used > kStaleMs) {
            if (InterlockedCompareExchangePointer((PVOID volatile*)&e.key, key, k) == k) {
                e.last = 0;
                e.avg = 0.0f;
                e.used = ms;
                return &e;
            }
        }
    }
    return nullptr;
}

// One AI step of `key`. est = RealStep's value (2 x [char+8FCh] on the half-rate path), scale = the game's step value
// (the character's time scale on the 120-mode path), interval = 2 on the half-rate path. now / freq = QPC, ms = GetTickCount.
// Every step (any interval) stamps the character's time; only half-rate steps get a measured length.
inline Out Step(Ent* tab, void* key, float est, float scale, uintptr_t interval, int64_t now, int64_t freq, uint32_t ms,
                float alpha = kAlpha) {
    Out o;
    o.len = est;
    Ent* e = Find(tab, key, ms);
    if (!e) {
        o.src = interval == 2 ? kNoSlot : kNotHalf;
        return o;
    }
    const int64_t prev = e->last;
    e->last = now;
    e->used = ms;
    if (interval != 2) {
        e->avg = 0.0f;
        return o;
    }
    if (!prev || freq <= 0 || now <= prev) {
        e->avg = 0.0f;
        o.src = kFirst;
        return o;
    }
    if (!(scale > 0.0f && scale <= kScaleMax)) {
        e->avg = 0.0f;
        o.src = kScale;
        return o;
    }
    const float raw = (float)((double)(now - prev) * 60.0 / (double)freq) * scale;
    o.raw = raw;
    if (!(raw >= kMin && raw <= kMax && est > 0.0f && raw >= kLo * est && raw <= kHi * est)) {
        e->avg = 0.0f;
        o.src = kRange;
        return o;
    }
    const float whole = (float)(int)(est + 0.5f);
    const float de = est - whole, dr = raw - est;
    if ((de > -kSnapTol && de < kSnapTol) && (dr > -kSnapRel * est && dr < kSnapRel * est)) {
        e->avg = raw;
        o.src = kSnapped;
        return o;  // stock cadence: the estimate stays (RealRate keeps the game's divide)
    }
    const float a = alpha > 0.0f && alpha <= 1.0f ? alpha : 1.0f;
    const float avg = e->avg > 0.0f ? e->avg + a * (raw - e->avg) : raw;
    e->avg = avg;
    o.len = avg;
    o.src = kMeasured;
    return o;
}

// ---- the class code after the approach-rate divide (DLC2 +5F41DD .. +5F424F on 3.00.01 / 3.00.02) ----------------------
// Bytes from the `mov ecx,[rdi+pd6]` that loads the previous step's value 6 (8 bytes before the Rate site's `test r15d,
// r15d`) to the leaving store. Masked: the six field displacements, the two forward jmp rel8 and the 8 bytes of the divide
// (+13..+20: `mov eax,ecx ; cdq ; idiv r15d ; mov ecx,eax`, or AiStepReal's `call Rate ; nop3` once patched).
//   8B 8F [pd6]          mov ecx,[rdi+pd6]          2B C8 sub ecx,eax
//   45 85 FF 7E 08       test r15d,r15d ; jle        (8 divide bytes)
//   3B 8F [thrFast]      cmp ecx,[rdi+thrFast]      7E 0C ; C7 87 [cls] 32 07 00 00 ; EB ..
//   44 8B 87 [thrClose]  mov r8d,[rdi+thrClose]     41 3B C8 7E 0C ; C7 87 [cls] 8B 6F 00 00 ; EB ..
//   3B 8F [thrLeave]     cmp ecx,[rdi+thrLeave]     7C 20
//   8B 97 [mode]         mov edx,[rdi+mode]         8D 42 EE 41 3B C5 76 05 83 FA 18 75 05 41 3B C8 7C 08
//   89 9F [cls] EB 0A C7 87 [cls] 8B 79 00 00
constexpr size_t kClassBack = 8;  // pattern start = Rate site (test r15d,r15d) - 8
constexpr uint8_t kClassBytes[] = {
    0x8B, 0x8F, 0, 0, 0x00, 0x00, 0x2B, 0xC8,                                   // 0
    0x45, 0x85, 0xFF, 0x7E, 0x08, 0, 0, 0, 0, 0, 0, 0, 0,                       // 8  (divide masked)
    0x3B, 0x8F, 0, 0, 0x00, 0x00, 0x7E, 0x0C,                                   // 21
    0xC7, 0x87, 0, 0, 0x00, 0x00, 0x32, 0x07, 0x00, 0x00, 0xEB, 0,              // 29
    0x44, 0x8B, 0x87, 0, 0, 0x00, 0x00, 0x41, 0x3B, 0xC8, 0x7E, 0x0C,           // 41
    0xC7, 0x87, 0, 0, 0x00, 0x00, 0x8B, 0x6F, 0x00, 0x00, 0xEB, 0,              // 53
    0x3B, 0x8F, 0, 0, 0x00, 0x00, 0x7C, 0x20,                                   // 65
    0x8B, 0x97, 0, 0, 0x00, 0x00, 0x8D, 0x42, 0xEE, 0x41, 0x3B, 0xC5, 0x76, 0x05,  // 73
    0x83, 0xFA, 0x18, 0x75, 0x05, 0x41, 0x3B, 0xC8, 0x7C, 0x08,                 // 87
    0x89, 0x9F, 0, 0, 0x00, 0x00, 0xEB, 0x0A, 0xC7, 0x87, 0, 0, 0x00, 0x00, 0x8B, 0x79, 0x00, 0x00};  // 97
// 1 = checked
constexpr uint8_t kClassMask[] = {
    1, 1, 0, 0, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0,
    1, 1, 0, 0, 1, 1, 1, 1,
    1, 1, 0, 0, 1, 1, 1, 1, 1, 1, 1, 0,
    1, 1, 1, 0, 0, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 0, 0, 1, 1, 1, 1, 1, 1, 1, 0,
    1, 1, 0, 0, 1, 1, 1, 1,
    1, 1, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 1, 1, 1, 1};
static_assert(sizeof kClassBytes == sizeof kClassMask, "class mask");

struct ClassSite {
    uint32_t pd6 = 0, thrFast = 0, thrClose = 0, thrLeave = 0, mode = 0, cls = 0;
    bool ok = false;
};
inline uint32_t Disp(const uint8_t* p) {
    uint32_t d;
    memcpy(&d, p, 4);
    return d;
}
// p = the pattern start (Rate site - kClassBack). The three class stores must name the same field; every offset a sane
// struct offset.
inline ClassSite ParseClass(const uint8_t* p) {
    ClassSite s;
    if (!p) return s;
    for (size_t i = 0; i < sizeof kClassBytes; ++i)
        if (kClassMask[i] && p[i] != kClassBytes[i]) return s;
    s.pd6 = Disp(p + 2);
    s.thrFast = Disp(p + 23);
    s.cls = Disp(p + 31);
    s.thrClose = Disp(p + 44);
    s.thrLeave = Disp(p + 67);
    s.mode = Disp(p + 75);
    if (Disp(p + 55) != s.cls || Disp(p + 99) != s.cls || Disp(p + 107) != s.cls) return s;
    for (uint32_t d : {s.pd6, s.thrFast, s.thrClose, s.thrLeave, s.mode, s.cls})
        if (d < 0x100 || d >= 0x4000 || (d & 3)) return s;
    s.ok = true;
    return s;
}

// The game's class pick for a per-step speed d (the code above; r13 = the site's r13d, not read by the mod: mode 0x18 takes
// the one-threshold branch whatever it is). Used by the tests.
inline uint32_t ClassOf(int d, int thrFast, int thrClose, int thrLeave, int mode, unsigned r13 = 0) {
    if (d > thrFast) return 0x732;
    if (d > thrClose) return 0x6F8B;
    if (d < thrLeave) return 0x798B;
    if (((unsigned)(mode - 0x12) <= r13 || mode == 0x18) && d < thrClose) return 0x798B;
    return 0x7B21;
}

}  // namespace aisteptime

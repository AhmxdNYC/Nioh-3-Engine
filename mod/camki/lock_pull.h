// lock_pull.h - LockOnPull: how hard lock-on turns the camera to the locked enemy. No game reads but the camera fields named
// below; tests/lock_pull_test.cpp runs all of it.
//
// 2B1868 (called by the camera update 2AEAA8) is the game's lock-on turn. Once a frame it takes the angle left to the target
// (yaw, pitch), a part of that angle as this frame's step (never more than its cap), and at 2B2164 adds step * lock blend to
// camera+A4 / +A0. The hook changes the two steps right before that. LockOnStrength never reaches this code: it scales the
// look-at point of moves with a partner (camera.cpp LockScale, camera+4D0), and 2B1868 does not run during those.
#pragma once
#include <cmath>
#include <stdint.h>
#include <string.h>

namespace lockpull {

constexpr int kMin = -100, kMax = 100;  // 0 = the game
constexpr float kMostPull = 3.f;        // +100: three times the game's step

inline int Clamp(int v) { return v < kMin ? kMin : v > kMax ? kMax : v; }

// -100 no pull, -50 half the step, 0 the game, +50 twice, +100 three times.
inline float Factor(int v) {
    v = Clamp(v);
    return v < 0 ? 1.f + (float)v / 100.f : 1.f + (kMostPull - 1.f) * (float)v / 100.f;
}

// This frame's step for the angle still left. A stronger pull ends on the target and never goes past it.
inline float Step(float step, float left, int v) {
    if (v == 0 || !std::isfinite(step) || !std::isfinite(left)) return step;
    const float s = step * Factor(v);
    if (v > 0 && std::fabs(s) > std::fabs(left)) return std::fabs(step) > std::fabs(left) ? step : std::copysign(left, step);
    return s;
}

// Turns the game times itself stay as they are: a turn with a budget (+5FC set, +5F8 = what is left of it; the game waits for
// it to be used up), and a look-at with its own timer (slot 2 at +5B0 with a target at +568).
inline bool TimedTurn(const uint8_t* cam) {
    int32_t slot; uint64_t look;
    memcpy(&slot, cam + 0x5B0, 4);
    memcpy(&look, cam + 0x568, 8);
    return cam[0x5FC] != 0 || (slot == 2 && look != 0);
}

struct Turn { float yawStep, yawLeft, pitchStep, pitchLeft; };

inline void Apply(Turn* t, const uint8_t* cam, int v) {
    if (v == 0 || TimedTurn(cam)) return;
    t->yawStep = Step(t->yawStep, t->yawLeft, v);
    t->pitchStep = Step(t->pitchStep, t->pitchLeft, v);
}

// At 2B2164: rdi camera, xmm10 yaw step, xmm15 yaw left, xmm0 pitch step, xmm14 pitch left, rsp aligned. xmm6 is written next,
// and no other volatile register is in use.
constexpr uint8_t kHead[16] = {
    0x80, 0xBF, 0xFC, 0x05, 0x00, 0x00, 0x00,  // cmp byte [rdi+5FCh], 0
    0x41, 0x0F, 0x28, 0xF3,                    // movaps xmm6, xmm11
    0xF3, 0x41, 0x0F, 0x59, 0xF2};             // mulss xmm6, xmm10

// Writes the code that calls fn(Turn*, camera) and takes the two steps back. Returns its length; the head and the jump back
// follow it (EmitTail).
inline int EmitCall(uint8_t* stub, uint64_t fn) {
    static const uint8_t kTpl[] = {
        0x48, 0x83, 0xEC, 0x40,                    // sub rsp, 40h
        0xF3, 0x44, 0x0F, 0x11, 0x54, 0x24, 0x20,  // movss [rsp+20h], xmm10
        0xF3, 0x44, 0x0F, 0x11, 0x7C, 0x24, 0x24,  // movss [rsp+24h], xmm15
        0xF3, 0x0F, 0x11, 0x44, 0x24, 0x28,        // movss [rsp+28h], xmm0
        0xF3, 0x44, 0x0F, 0x11, 0x74, 0x24, 0x2C,  // movss [rsp+2Ch], xmm14
        0x48, 0x8D, 0x4C, 0x24, 0x20,              // lea rcx, [rsp+20h]
        0x48, 0x89, 0xFA,                          // mov rdx, rdi
        0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0,        // mov rax, fn
        0xFF, 0xD0,                                // call rax
        0xF3, 0x44, 0x0F, 0x10, 0x54, 0x24, 0x20,  // movss xmm10, [rsp+20h]
        0xF3, 0x0F, 0x10, 0x44, 0x24, 0x28,        // movss xmm0, [rsp+28h]
        0x48, 0x83, 0xC4, 0x40};                   // add rsp, 40h
    memcpy(stub, kTpl, sizeof kTpl);
    memcpy(stub + 41, &fn, 8);
    return (int)sizeof kTpl;
}

}  // namespace lockpull

// flank.h - geometry around the player for [Flank] (steer.h, steer_tick.h) and the instant turn used before a forced poke (breakout.h, readpunish.h).
// Angles in degrees, 0..360, atan2(dx, dz), like the game's yaw. Pure part: tests/ai/flank_test.c.
#ifndef FLANK_H
#define FLANK_H
#include <stdint.h>
#include <math.h>
static float FkNorm(float a) { a = fmodf(a, 360.0f); if (a < 0) a += 360.0f; return a >= 360.0f ? 0.0f : a; }
static float FkDiff(float a, float b) { float d = fabsf(FkNorm(a) - FkNorm(b)); return d > 180.0f ? 360.0f - d : d; }   // 0..180
// angle (deg, 0..360) of point (ex,ez) around the player (px,pz); same yaw convention as the rest of the mod: atan2(dx, dz)
static float FkAngle(float px, float pz, float ex, float ez) { return FkNorm(atan2f(ex - px, ez - pz) * 57.2957795f); }
// 2026-12-07 user: an enemy must NEVER cross past the player to reach a slot on the other side (it destroys the illusion). The old step aimed straight at the slot point,
// a chord that cuts through / right past the player when the slot is far round. Now every step is an ARC step: at most maxStep degrees along the SHORT arc round the
// player, at a radius that never goes inside the ring, raised to go OUTSIDE any other enemy standing on that arc (round him, not through him).
static float FkSigned(float from, float to) { float d = FkNorm(to) - FkNorm(from); if (d > 180.0f) d -= 360.0f; if (d < -180.0f) d += 360.0f; return d; }
static void FkArcStep(float a, float slot, int d, int ring, int maxStep, const float* oa, const int* od, int n, int self, float* outAng, float* outR) {
    float sd = FkSigned(a, slot), st = sd > (float)maxStep ? (float)maxStep : sd < -(float)maxStep ? -(float)maxStep : sd;
    float r = d > ring ? (float)(d + ring) / 2.0f : (float)ring;
    for (int j = 0; j < n; ++j) { if (j == self) continue; const float oj = FkSigned(a, oa[j]);
        if (((st >= 0.0f && oj > -8.0f && oj <= st + 8.0f) || (st < 0.0f && oj < 8.0f && oj >= st - 8.0f)) && fabsf((float)od[j] - r) < 170.0f && (float)od[j] + 170.0f > r) r = (float)od[j] + 170.0f; }
    *outAng = FkNorm(a + st); *outR = r;
}
// the point an enemy should walk to: player + r cm at angle (deg)
static void FkPoint(float px, float pz, float angDeg, float rCm, float* ox, float* oz) { const float a = angDeg * 0.0174532925f; *ox = px + sinf(a) * rCm; *oz = pz + cosf(a) * rCm; }
#ifndef RX_PURE_ONLY
static __attribute__((noinline)) void FkTurnTo(uint64_t a, float tx, float tz) {   // instant yaw write toward a world point (the native matrix builder, as AgDrillFace)
    uint64_t b01 = 0, b23 = 0; if (!Rd64(a + 0x110, &b01) || !Rd64(a + 0x118, &b23)) return;
    float b[4]; memcpy(b, &b01, 8); memcpy(b + 2, &b23, 8);
    const float dx = tx - b[0], dz = tz - b[2]; if (dx * dx + dz * dz < 1.0f) return;
    const float yaw = atan2f(dx, dz) * 57.2957795f;
    __attribute__((aligned(16))) float m[16];
    __try { ((void* (*)(float*, float))GrFn(0x5ECE50))(m, yaw * 0.0174532925f); memcpy((void*)(a + 0x120), m, sizeof m); } __except (EXCEPTION_EXECUTE_HANDLER) {  }
}
#endif
#endif

// enemy_spot.h - where the enemies of 'Regular enemies' stand: in front of you, on ground the game's own stage line test says one can walk to.
// Pure part first (tests/enemy_spot_test.c runs it in a made-up world); the last part finds the line test. The idea and the pattern are Enemy AI's (enemyai/ai/scatter.h).
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
typedef int (*EsRay)(const float a[3], const float b[3], float hit[3], float nrm[3]);  // 1 = the line a -> b hits the stage
#define ES_GAP 220.0f   // cm between two of them
#define ES_STEP 60.0f   // the largest change of height per metre
static int EsGround(EsRay ray, float x, float y, float z, float* gy) {
    const float a[3] = {x, y + 120.0f, z}, b[3] = {x, y - 150.0f, z}; float h[3], n[3];
    if (!ray(a, b, h, n) || n[1] < 0.82f) return 0;
    *gy = h[1]; return 1;
}
static int EsClear(EsRay ray, const float a[3], const float b[3]) { float h[3], n[3]; return !ray(a, b, h, n) && !ray(b, a, h, n); }  // both ways: a one-sided wall is seen from one side only
// a straight walk from the player to (x, z): ground every metre, no step or drop, nothing in the way at knee and chest height; then room for a body
static int EsWalk(EsRay ray, const float from[3], float x, float z, float* gy) {
    const float dx = x - from[0], dz = z - from[2]; const int n = (int)(sqrtf(dx * dx + dz * dz) / 100.0f) + 1; float p[3], g;
    if (!EsGround(ray, from[0], from[1], from[2], &g)) return 0;
    p[0] = from[0]; p[1] = g; p[2] = from[2];
    for (int i = 1; i <= n; ++i) {
        const float t = (float)i / (float)n, q[3] = {from[0] + dx * t, 0, from[2] + dz * t};
        if (!EsGround(ray, q[0], p[1], q[2], &g) || fabsf(g - p[1]) > ES_STEP) return 0;
        for (float h = 65.0f; h < 140.0f; h += 65.0f) { const float a[3] = {p[0], p[1] + h, p[2]}, b[3] = {q[0], g + h, q[2]}; if (!EsClear(ray, a, b)) return 0; }
        p[0] = q[0]; p[1] = g; p[2] = q[2];
    }
    for (int k = 0; k < 8; ++k) {
        const float s = sinf(k * 0.785398f) * 80.0f, c = cosf(k * 0.785398f) * 80.0f, a[3] = {p[0], p[1] + 100.0f, p[2]}, b[3] = {p[0] + s, p[1] + 100.0f, p[2] + c};
        if (!EsGround(ray, b[0], p[1], b[2], &g) || fabsf(g - p[1]) > ES_STEP || !EsClear(ray, a, b)) return 0;
    }
    *gy = p[1]; return 1;
}
// Up to want spots, 6 to 11 m away, the middle of the picture first, then to the sides and at last behind you. (fx, fz) = where the camera looks. Returns how many.
static int EsSpots(EsRay ray, const float pl[3], float fx, float fz, int want, float (*out)[3]) {
    static const float R[4] = {650.0f, 850.0f, 1100.0f, 500.0f}, A[13] = {0, 20, -20, 40, -40, 60, -60, 85, -85, 115, -115, 150, 180}; int n = 0;
    for (int far_ = 0; far_ < 2; ++far_) for (int r = 0; r < 4; ++r) for (int a = far_ ? 7 : 0; a < (far_ ? 13 : 7) && n < want; ++a) {
        const float s = sinf(A[a] / 57.2957795f), c = cosf(A[a] / 57.2957795f), x = pl[0] + (fx * c + fz * s) * R[r], z = pl[2] + (fz * c - fx * s) * R[r]; int near_ = 0; float y;
        for (int k = 0; k < n && !near_; ++k) { const float ex = out[k][0] - x, ez = out[k][2] - z; near_ = ex * ex + ez * ez < ES_GAP * ES_GAP; }
        if (near_ || !EsWalk(ray, pl, x, z, &y)) continue;
        out[n][0] = x; out[n][1] = y; out[n][2] = z; ++n;
    }
    return n;
}
#ifndef ES_PURE_ONLY
// the call is copied from the game's own "put this onto the ground" (mask 0x4013 = what characters stand on, 0x4313 = also what stops a shot)
static uint64_t (*g_es_fn)(uint64_t, const float*, const float*, float*, float*, uint64_t, uint8_t, uint64_t); static uint64_t g_es_ctx; static int g_es_tried;
static __attribute__((noinline)) int EsGameRay(const float a[3], const float b[3], float hit[3], float nrm[3]) {
    __attribute__((aligned(16))) float s[4] = {a[0], a[1], a[2], 0}, e[4] = {b[0], b[1], b[2], 0}, h[4] = {0}, n[4] = {0}; int r = 0;
    if (!g_es_fn) return 0;
    __try { const uint64_t c = *(const uint64_t*)g_es_ctx; if (c) r = g_es_fn(c, s, e, h, n, a[0] == b[0] && a[2] == b[2] ? 0x4013 : 0x4313, 1, 0) != 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_es_fn = 0; Log("ENEMY spot: the line test faulted, nobody is placed by it any more"); return 0; }
    memcpy(hit, h, 12); memcpy(nrm, n, 12); return r;
}
static int EsReady(void) {  // looked for once, when the first enemy is asked for
    static GrPat p; const uint8_t* at = 0;
    if (g_es_tried) return g_es_fn != 0;
    g_es_tried = 1;
    if (!GrParse("48 83 64 24 38 00 48 8D 45 27 48 8B 0D ?? ?? ?? ?? 4C 8D 4D 47 C6 44 24 30 01 4C 8D 45 37 48 C7 44 24 28 13 40 00 00 48 8D 55 17 48 89 44 24 20 E8 ?? ?? ?? ??", &p) || GrScan(&p, &at) != 1 || !at) { Log("ENEMY spot: the game's line test was not found on this version"); return 0; }
    int32_t ctx, fn; memcpy(&ctx, at + 13, 4); memcpy(&fn, at + 49, 4);
    g_es_ctx = (uint64_t)(at + 17) + (int64_t)ctx; g_es_fn = (__typeof__(g_es_fn))((uint64_t)(at + 53) + (int64_t)fn);
    return 1;
}
#endif

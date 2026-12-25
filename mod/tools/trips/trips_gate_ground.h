// trips_gate_ground.h - where the floor is for the Return object, and when the player's feet tell it. Pure: tests/gate_ground_test.c.
// The stored round-1 pose is ~1 m above the floor (the warp drops the player). A lost round puts the player back on it, and the object was
// placed in that same tick: "player now" was the pose (log 23:16:03: 13724, floor 13624), it was near the object, so it beat every real
// sample. Which run floated depended only on whether the fight had passed within 5 m of the object.
#pragma once
#include <math.h>
#include <stdint.h>

enum { GG_FALL_MS = 600, GG_HELD_MAX_MS = 4000 };
typedef struct { float x, y, z; uint32_t age; } GgSample;
typedef struct { uint32_t held, off, last; } GgLand;

// on the stored pose itself: the warp still holds the player there. It says nothing about the floor.
static inline int GgOnPose(float x, float y, float z, const float* pose) {
    return pose && fabsf(x - pose[0]) < 2.0f && fabsf(y - pose[1]) < 2.0f && fabsf(z - pose[2]) < 2.0f;
}
// 1 = the player has left the pose and had the time to land, or really stands on it (GG_HELD_MAX_MS)
static inline int GgLanded(GgLand* s, uint32_t now, int onPose) {
    if (!s->last || now - s->last > 500) { s->held = s->off = 0; }  // a new wait
    s->last = now ? now : 1;
    uint32_t* t = onPose ? &s->held : &s->off;
    if (onPose) s->off = 0;
    if (!*t) *t = now ? now : 1;
    return now - *t >= (uint32_t)(onPose ? GG_HELD_MAX_MS : GG_FALL_MS);
}
// The object's y at x / z. s = the trail and the player now (age 0), pose = the stored pose or NULL. Lowest sample within 5 m (a jump is higher,
// never lower), else the median of all, else y0. Only samples of the last 30 s within 3 m of y0's height.
static inline float GgFloor(const GgSample* s, int n, float x, float z, float y0, const float* pose, const char** src) {
    float all[64], low = 1e9f; int na = 0, nn = 0;
    for (int i = 0; i < n && na < 64; ++i) {
        if (s[i].age > 30000 || fabsf(s[i].y - y0) > 300.0f || GgOnPose(s[i].x, s[i].y, s[i].z, pose)) continue;
        int j = na++; while (j > 0 && all[j - 1] > s[i].y) { all[j] = all[j - 1]; --j; } all[j] = s[i].y;
        const float dx = s[i].x - x, dz = s[i].z - z;
        if (dx * dx + dz * dz > 500.0f * 500.0f) continue;
        ++nn; if (s[i].y < low) low = s[i].y;
    }
    *src = nn ? "lowest sample near the object" : na ? "median of the trail" : "round-1 pose (no floor sample)";
    return nn ? low : na ? all[na / 2] : y0;
}

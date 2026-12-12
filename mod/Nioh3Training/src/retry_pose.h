// GH #158 (#128707): the retry / hazard-rescue pose must stand on a floor.
// Report 158: the round-1 pose 76403 3557 55897 (world 0x96) was a void, so every retry warped the
// player back into the fall (151 rounds in 0.65 s steps). No native raycast is known (TECH_DEBT), so a
// floor is proven only by where the player really stood: two trail samples 0.5 s apart whose height
// changed by at most RP_STILL_DY ("grounded"; a fall moves hundreds of units per sample). A grounded
// sample near the pose (RP_NEAR_XZ horizontally, feet at most RP_DROP_DY below / RP_RISE_DY above)
// proves the pose. An unproven pose is replaced by the newest grounded sample of the same world.
// PC2 live #128938: a pair right after a rescue warp passed (the rescue kept re-warping to the same void point, so two
// samples 0.5 s apart had the same height). Now (a) no sample within RP_SETTLE_MS of any player warp counts, and
// (b) a floor needs RP_RUN still samples in a row (1 s of stillness; a fall from rest covers ~490 units in 1 s).
// Pure state + decisions, no game access (tests/retry_pose_test.c). Units are game units (~100 per m).
#include <math.h>
#include <string.h>
#define RP_N 64
#define RP_STILL_DY 40.0f
#define RP_NEAR_XZ 300.0f
#define RP_DROP_DY 400.0f
#define RP_RISE_DY 150.0f
#define RP_MAX_STEP 1500.0f  // farther in 0.5 s = a warp, not a walk: the pair proves nothing
#define RP_SETTLE_MS 2000u   // #128938: samples this soon after a warp never prove a floor
#define RP_RUN 3             // #128938: still samples in a row needed (two 0.5 s pairs)
typedef struct { float p[4]; int world; unsigned t; } RpSample;
static struct {
    RpSample g[RP_N]; int n, head;     // grounded samples, newest at head-1
    float prev[3]; int prevWorld, hasPrev;
    float proven[3]; int hasProven;    // last pose a grounded sample matched
    unsigned warpAt; int hasWarp, run; // #128938: last player warp; still samples in a row
} g_rpose;
static int RpFinite(const float* p, int n) { for (int i = 0; i < n; i++) if (!isfinite(p[i])) return 0; return 1; }
static inline void RpReset(void) { memset(&g_rpose, 0, sizeof g_rpose); }
// #128938: every player warp (retry, rescue, enter) restarts the stillness run and opens the settle window.
static inline void RpNoteWarp(unsigned now) { g_rpose.warpAt = now; g_rpose.hasWarp = 1; g_rpose.run = 0; g_rpose.hasPrev = 0; }
static int RpNear(const float* s, const float* pose) {
    float dx = s[0] - pose[0], dz = s[2] - pose[2], dy = s[1] - pose[1];
    return dx * dx + dz * dz <= RP_NEAR_XZ * RP_NEAR_XZ && dy >= -RP_DROP_DY && dy <= RP_RISE_DY;
}
static int RpSame(const float* a, const float* b) { return a[0] == b[0] && a[1] == b[1] && a[2] == b[2]; }
// pos = feet x y z yaw. ok = 0 while the player is dead, loading or in a native hazard: never a floor.
// pose = the current round-1 pose (0 = none); a grounded sample near it marks it proven.
static void RpSampleTick(const float* pos, int world, unsigned now, int ok, const float* pose) {
    if (!pos || !RpFinite(pos, 4)) { g_rpose.hasPrev = 0; return; }
    if (g_rpose.n && g_rpose.g[(g_rpose.head + RP_N - 1) % RP_N].world != world) g_rpose.n = 0;  // world change: old floors are elsewhere
    const float sx = pos[0] - g_rpose.prev[0], sz = pos[2] - g_rpose.prev[2];
    const int settled = !g_rpose.hasWarp || now - g_rpose.warpAt >= RP_SETTLE_MS;
    const int still = ok && settled && g_rpose.hasPrev && g_rpose.prevWorld == world && fabsf(pos[1] - g_rpose.prev[1]) <= RP_STILL_DY && sx * sx + sz * sz <= RP_MAX_STEP * RP_MAX_STEP;
    memcpy(g_rpose.prev, pos, sizeof g_rpose.prev); g_rpose.prevWorld = world; g_rpose.hasPrev = ok && settled;
    g_rpose.run = still ? g_rpose.run + 1 : 0;
    if (g_rpose.run < RP_RUN - 1) return;
    RpSample* s = &g_rpose.g[g_rpose.head]; memcpy(s->p, pos, sizeof s->p); s->world = world; s->t = now;
    g_rpose.head = (g_rpose.head + 1) % RP_N; if (g_rpose.n < RP_N) g_rpose.n++;
    if (pose && RpFinite(pose, 3) && RpNear(pos, pose)) { memcpy(g_rpose.proven, pose, sizeof g_rpose.proven); g_rpose.hasProven = 1; }
}
static int RpProven(const float* pose) { return g_rpose.hasProven && RpSame(g_rpose.proven, pose); }
// 1 = pose is proven or nothing better is known (keep it); 2 = out = newest grounded sample of this world.
static int RpPick(const float* pose, int world, float out[4]) {
    memcpy(out, pose, 4 * sizeof(float));
    if (RpProven(pose)) return 1;
    for (int i = 0; i < g_rpose.n; i++) {
        const RpSample* s = &g_rpose.g[(g_rpose.head + RP_N - 1 - i) % RP_N];
        if (s->world != world) continue;
        if (RpNear(s->p, pose)) { memcpy(g_rpose.proven, pose, sizeof g_rpose.proven); g_rpose.hasProven = 1; return 1; }
    }
    for (int i = 0; i < g_rpose.n; i++) {
        const RpSample* s = &g_rpose.g[(g_rpose.head + RP_N - 1 - i) % RP_N];
        if (s->world == world) { memcpy(out, s->p, 4 * sizeof(float)); return 2; }
    }
    return 1;
}

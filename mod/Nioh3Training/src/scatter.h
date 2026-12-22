// scatter.h - where a spawn of ours stands (user 2026-12-21: "sometimes they all spawn on top of each other ... without them clipping through objects or ground").
// Before: every planned spot snapped to the nearest known-walkable sample, so a base you arrive at with few samples put up to 7 enemies on ONE point (log 23:24:11).
// Now: starting from a known-walkable sample (the anchor) a spot 2.5-12 m away is taken only if the game's own stage line test says it is good:
//   ground under it and all round it (no hole, ledge, steep slope), room for a body, nothing overhead, and a clear walk from the anchor (no wall, no step > 60 cm).
// It also keeps SC_GAP from every living enemy and every spot already used. No good spot: the nearest sample with that gap, else it waits.
// 2026-12-22 (user: enemies on a roof nobody could reach): crows and corpses gave samples on the roofs. Now only real fighters and the player give samples, and only
// samples at the height of the floor the real enemies stand on are used.
// The planner is pure (tests/scatter_test.c runs it in a made-up world); only the last part touches the game.
#ifndef SCATTER_H
#define SCATTER_H
#include <math.h>
#include <stdint.h>
#include <string.h>
#define SC_GAP 250.0f       // cm between two spawns / a spawn and any enemy
#define SC_PLAYER 500.0f    // cm from the player
#define SC_STEP 60.0f       // largest height change per metre walked
#define SC_TRIES 30
#define SC_GOOD 3           // stop after this many good spots, take the best
// 1 = the line a -> b hits the stage; hit / normal filled. wide = 1: also breakable objects (what stops a projectile)
typedef int (*ScRay)(const float a[3], const float b[3], int wide, float hit[3], float nrm[3]);
static float ScD2(const float* a, const float* b) { const float x = a[0] - b[0], z = a[2] - b[2]; return x * x + z * z; }
static int ScGap(const float p[3], const float (*busy)[3], int n, float gap) { for (int i = 0; i < n; ++i) if (ScD2(p, busy[i]) < gap * gap && fabsf(p[1] - busy[i][1]) < 400.0f) return 0; return 1; }
// ground at (x, z) near height y: from 1.2 m above to 1.5 m below. Too steep (over ~35 degrees) = no ground
static int ScGround(ScRay ray, float x, float y, float z, float* gy) {
    const float a[3] = {x, y + 120.0f, z}, b[3] = {x, y - 150.0f, z}; float h[3], n[3];
    if (!ray(a, b, 0, h, n) || n[1] < 0.82f) return 0;
    *gy = h[1]; return 1;
}
static int ScClear(ScRay ray, float ax, float ay, float az, float bx, float by, float bz) { const float a[3] = {ax, ay, az}, b[3] = {bx, by, bz}; float h[3], n[3]; return !ray(a, b, 1, h, n) && !ray(b, a, 1, h, n); }   // both ways: a one-sided wall is seen from one side only
// room for a body of radius 80 cm standing at p, ground all round it
static int ScRoom(ScRay ray, const float p[3]) {
    for (int k = 0; k < 8; ++k) { const float s = sinf(k * 0.785398f), c = cosf(k * 0.785398f); float g;
        if (!ScGround(ray, p[0] + s * 80.0f, p[1], p[2] + c * 80.0f, &g) || fabsf(g - p[1]) > 65.0f) return 0;
        for (float h = 70.0f; h < 180.0f; h += 70.0f) if (!ScClear(ray, p[0], p[1] + h, p[2], p[0] + s * 80.0f, p[1] + h, p[2] + c * 80.0f)) return 0; }
    for (int k = 0; k < 9; ++k) { const float q = k < 8 ? 70.0f : 0.0f, x = p[0] + sinf(k * 0.785398f) * q, z = p[2] + cosf(k * 0.785398f) * q; if (!ScClear(ray, x, p[1] + 70.0f, z, x, p[1] + 230.0f, z)) return 0; }   // headroom, shoulders too
    return 1;
}
// a straight walk from the anchor to p: ground every metre without a step or a drop, nothing in the way at knee and chest height
static int ScWalk(ScRay ray, const float a[3], const float p[3]) {
    const float len = sqrtf(ScD2(a, p)); const int n = (int)(len / 100.0f) + 1; float px = a[0], py = a[1], pz = a[2];
    for (int i = 1; i <= n; ++i) { const float t = (float)i / (float)n, x = a[0] + (p[0] - a[0]) * t, z = a[2] + (p[2] - a[2]) * t; float g;
        if (!ScGround(ray, x, py, z, &g) || fabsf(g - py) > SC_STEP) return 0;
        if (!ScClear(ray, px, py + 65.0f, pz, x, g + 65.0f, z) || !ScClear(ray, px, py + 130.0f, pz, x, g + 130.0f, z)) return 0;
        px = x; py = g; pz = z; }
    return fabsf(py - p[1]) < 30.0f;
}
// lo / hi: allowed height (the floor the real enemies stand on, ElFloor in elite.h): samples and spots outside are never used. gap: free space around a spot.
// smp: known-walkable samples. busy: living enemies + spots already used. want: the planned spot. Returns 2 = a tested spot, 1 = a sample with the gap, 0 = none (the caller waits and tries again)
static int ScPick(ScRay ray, const float (*smp)[3], int nsmp, const float (*busy)[3], int nbusy, const float pl[3], const float want[3], float gap, float lo, float hi, uint32_t seed, float out[3]) {
    float A[10][3]; int na = 0;   // anchors: the nearest samples to the planned spot, 2 m apart, same level, within 25 m
    while (na < 10) { int b = -1; float bd = 2500.0f * 2500.0f;
        for (int i = 0; i < nsmp; ++i) { const float d = ScD2(smp[i], want); if (d >= bd || smp[i][1] < lo || smp[i][1] > hi) continue; int near_ = 0; for (int k = 0; k < na && !near_; ++k) near_ = ScD2(smp[i], A[k]) < 200.0f * 200.0f; if (!near_) { b = i; bd = d; } }
        if (b < 0) break;
        memcpy(A[na++], smp[b], 12); }
    int good = 0; float best = -1e30f; uint32_t r = seed | 1u;
    if (ray) for (int i = 0; i < na; ++i) { float g; if (!ScGround(ray, A[i][0], A[i][1], A[i][2], &g) || fabsf(g - A[i][1]) > 45.0f) { memmove(A[i], A[i + 1], sizeof A[0] * (size_t)(na - 1 - i)); --na; --i; } else A[i][1] = g; }   // the line test must agree with ground we know
    if (ray && na) for (int t = 0; t < SC_TRIES && good < SC_GOOD; ++t) {
        r ^= r << 13; r ^= r >> 17; r ^= r << 5; const float* a = A[t % na];
        const float ang = (float)t * 2.399963f + (float)(r & 255u) * 0.004f, rad = 250.0f + (float)((r >> 8) & 1023u) / 1023.0f * (t < SC_TRIES / 2 ? 550.0f : 950.0f);
        float p[3] = {a[0] + sinf(ang) * rad, a[1], a[2] + cosf(ang) * rad};
        if (ScD2(p, pl) < SC_PLAYER * SC_PLAYER || !ScGap(p, busy, nbusy, gap)) continue;
        float gy = 0; int ok = 0; for (int k = 0; k < 3 && !ok; ++k) { static const float off[3] = {0.0f, 150.0f, -150.0f}; ok = ScGround(ray, p[0], a[1] + off[k], p[2], &gy); }
        if (!ok || gy < lo - 100.0f || gy > hi + 100.0f) continue;
        p[1] = gy;
        if (!ScWalk(ray, a, p) || !ScRoom(ray, p)) continue;
        float nn = 700.0f; for (int k = 0; k < nbusy; ++k) { const float dd = sqrtf(ScD2(p, busy[k])); if (dd < nn) nn = dd; }
        const float sc = nn - 0.35f * sqrtf(ScD2(p, want)); ++good; if (sc > best) { best = sc; memcpy(out, p, 12); }
    }
    if (good) return 2;
    float bd = 4000.0f * 4000.0f; int b = -1;
    for (int i = 0; i < nsmp; ++i) { const float d = ScD2(smp[i], want); if (d < bd && smp[i][1] >= lo && smp[i][1] <= hi && ScD2(smp[i], pl) >= 400.0f * 400.0f && ScGap(smp[i], busy, nbusy, gap)) { bd = d; b = i; } }
    if (b < 0) return 0;
    memcpy(out, smp[b], 12); return 1;
}
#ifndef RX_PURE_ONLY
// ---- game side ---- the call is copied from the game's own "drop this onto the ground" (same mask 0x4013 = what characters stand on); 0x4313 = what stops a projectile
static int g_sc_on = 1; static uint64_t (*g_sc_fn)(uint64_t, const float*, const float*, float*, float*, uint64_t, uint8_t, uint64_t); static uint64_t g_sc_ctx; static volatile LONG g_sc_nlog, g_sc_rays;
static __attribute__((noinline)) int ScGameRay(const float a[3], const float b[3], int wide, float hit[3], float nrm[3]) {
    __attribute__((aligned(16))) float s[4] = {a[0], a[1], a[2], 0}, e[4] = {b[0], b[1], b[2], 0}, h[4] = {0, 0, 0, 0}, n[4] = {0, 0, 0, 0};
    if (!g_sc_fn) return 0; int r = 0; ++g_sc_rays;
    __try { const uint64_t c = *(const uint64_t*)g_sc_ctx; if (c) r = g_sc_fn(c, s, e, h, n, wide ? 0x4313 : 0x4013, 1, 0) != 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_sc_fn = 0; Log("SCATTER line test faulted: off, spots use known samples only"); return 0; }
    memcpy(hit, h, 12); memcpy(nrm, n, 12); return r;
}
static void ScInstall(void) {
    static int tried; if (tried) return;
    tried = 1; if (!g_sc_on) { Log("SCATTER off ([Spawns] Scatter 0)"); return; }
    static HcPat P[1] = {{"48 83 64 24 38 00 48 8D 45 27 48 8B 0D ?? ?? ?? ?? 4C 8D 4D 47 C6 44 24 30 01 4C 8D 45 37 48 C7 44 24 28 13 40 00 00 48 8D 55 17 48 89 44 24 20 E8 ?? ?? ?? ??"}};
    HcFind(P, 1);
    if (P[0].hits != 1) { Log("SCATTER line test pattern found %d times (need 1): spots use known samples only", P[0].hits); return; }
    g_sc_ctx = (uint64_t)(P[0].at + 17) + (int64_t)*(const int32_t*)(P[0].at + 13); g_sc_fn = (__typeof__(g_sc_fn))HcRel(P[0].at + 48);
    Log("SCATTER on: stage line test exe+%llX, world exe+%llX, gap %.1f m", (unsigned long long)((uint64_t)g_sc_fn - B), (unsigned long long)(g_sc_ctx - B), SC_GAP / 100.0f);
}
#endif
#endif

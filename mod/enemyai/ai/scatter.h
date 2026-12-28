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
// room for a body of this size: the ring under his feet, his shoulders at two heights and more for a tall one, and the space over him
static int ScRoomOf(ScRay ray, const float p[3], float rad, float high) {
    if (rad <= 80.0f && high <= 230.0f) return ScRoom(ray, p); if (!ScRoom(ray, p)) return 0;   // the inner ring too
    float g[13]; for (int k = 0; k < 12; ++k) { if (!ScGround(ray, p[0] + sinf(k * 0.523599f) * rad, p[1], p[2] + cosf(k * 0.523599f) * rad, &g[k]) || fabsf(g[k] - p[1]) > 65.0f * rad / 80.0f) return 0; } g[12] = g[0];
    for (float h = 110.0f; h < high - 30.0f; h += 90.0f) for (int k = 0; k < 12; ++k) { const float x = p[0] + sinf(k * 0.523599f) * rad, z = p[2] + cosf(k * 0.523599f) * rad, x2 = p[0] + sinf((k + 1) * 0.523599f) * rad, z2 = p[2] + cosf((k + 1) * 0.523599f) * rad;
        if (!ScClear(ray, p[0], p[1] + h, p[2], x, p[1] + h, z) || !ScClear(ray, x, p[1] + h, z, x2, p[1] + h, z2)) return 0; }   // from him outwards, and round him: a corner between two of them
    for (int k = 0; k < 13; ++k) { const float q = k < 12 ? rad : 0.0f, x = p[0] + sinf(k * 0.523599f) * q, z = p[2] + cosf(k * 0.523599f) * q; if (!ScClear(ray, x, p[1] + 110.0f, z, x, p[1] + high, z)) return 0; }
    return 1; }
// Is there ground over him, 0.6-12 m up: a cave, a cellar, the space under a bridge, or a hole in the world under the hill? When you stand under the open sky an ambush does not belong in there (user 2026-12-24 21:32:
// "Something seems to have spawned below the ground, maybe we need to look into making sure nothing can clip")
static int ScUnder(ScRay ray, const float p[3]) { const float a[3] = {p[0], p[1] + 1200.0f, p[2]}, b[3] = {p[0], p[1] + 60.0f, p[2]}; float h[3], n[3]; return ray(a, b, 0, h, n) && n[1] > 0.6f; }
static int g_sc_open;   // 1 = spots under something are no good (ElPlace, ElFront)
// 0 = he stands on something, or flies. 1 = his feet are 60 cm and more in the ground, 2 = no ground under him within 3 m, but some over his head: he is below the world
static int ScBelow(ScRay ray, const float p[3]) { const float a[3] = {p[0], p[1] + 170.0f, p[2]}, b[3] = {p[0], p[1] - 300.0f, p[2]}; float h[3], n[3]; if (ray(a, b, 0, h, n) && n[1] > 0.3f) return h[1] > p[1] + 60.0f; return ScUnder(ray, p) ? 2 : 0; }
// ---- does he stand on a roof? (user 2026-12-28 07:54: "Enemies should not be on rooftops from our adds .. make sure adds spawn on the ground") ----
// Until then the only question was the height of the enemies around: where an archer of the game stands on a roof, ours were put beside him. Now the walkable patch round the spot is followed, cell by cell of 1.5 m, no step
// higher than a man can walk. Solid ground = a cell with no other floor within 15 m under it. A patch that ends without any is a roof, a tower or a boulder. A bridge or a wall walk leads to solid ground, a big upper floor
// (400 cells) counts as one.
#define SI_N 41
#define SI_CELL 150.0f
#define SI_SOLID 8
#define SI_BIG 400
typedef struct { float o[3], h[SI_N][SI_N]; uint8_t seen[SI_N][SI_N]; int16_t q[SI_BIG + 4]; int head, tail, solid, on; } ScIsle;
static void ScIsleStart(ScIsle* j, const float p[3]) { memset(j, 0, sizeof *j); memcpy(j->o, p, 12); const int m = SI_N / 2; j->h[m][m] = p[1]; j->seen[m][m] = 1; j->q[j->tail++] = (int16_t)(m * SI_N + m); j->on = 1; }
// -1 = go on, 0 = ground, 1 = a roof or something like it. Each cell costs at most 5 line tests
static int ScIsleStep(ScIsle* j, ScRay ray, int cells) {
    static const int8_t D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}}; if (!ray) return 0;
    for (; cells > 0; --cells) { if (j->head == j->tail) { j->on = 0; return 1; } if (j->tail >= SI_BIG) { j->on = 0; return 0; } const int c = j->q[j->head++], r = c / SI_N, k = c % SI_N; const float x = j->o[0] + (float)(k - SI_N / 2) * SI_CELL, z = j->o[2] + (float)(r - SI_N / 2) * SI_CELL, y = j->h[r][k];
        { const float a[3] = {x, y - 60.0f, z}, b[3] = {x, y - 1500.0f, z}; float h[3], n[3]; if (!(ray(a, b, 0, h, n) && n[1] > 0.3f) && ++j->solid >= SI_SOLID) { j->on = 0; return 0; } }
        for (int d = 0; d < 4; ++d) { const int r2 = r + D[d][1], k2 = k + D[d][0]; if (r2 < 0 || k2 < 0 || r2 >= SI_N || k2 >= SI_N) { j->on = 0; return 0; }   /* 30 m and still going on */ if (j->seen[r2][k2]) continue; float g; if (!ScGround(ray, x + (float)D[d][0] * SI_CELL, y, z + (float)D[d][1] * SI_CELL, &g) || fabsf(g - y) > SC_STEP * 1.5f) continue;
            j->seen[r2][k2] = 1; j->h[r2][k2] = g; if (j->tail < SI_BIG) j->q[j->tail++] = (int16_t)(r2 * SI_N + k2); } }
    return -1; }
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
static float g_sc_pull = 0.35f;       // how much a spot loses per cm away from the plan (free space counts 1); elite.h raises it for who rises out of the ground close to you
static float g_sc_pmin = SC_PLAYER;   // nobody is placed closer to the player than this; elite.h asks for more while there is a choice
// The search in steps: a spot costs up to 120 line tests of the game, a whole search some 300 (1 ms on average, 3 ms at worst, all in one frame before 2026-12-23). ScStart finds the anchors, every
// ScStep tests at most `heavy` spots; -1 = go on in the next frame. The result is the same as in one go.
// g_sc_far (popin.h): the plan lies up to 22 m beyond the ground we know. The spots are taken around the plan, and the way there from the nearest known ground is walked to the end
static int g_sc_far;
// g_sc_form: he has his place in a formation (spawn_plan.h PlAngles): the plan itself first, then close round it; more than 3.5 m of free space is worth nothing, a metre away from the plan costs a metre.
// Until 2026-12-26 the free space won: half of them stood 3 to 8 m from their place, and nobody could have seen who guards whom
static int g_sc_form;
static float g_sc_rad = 80.0f, g_sc_high = 230.0f;   // the body of the one who is placed (spawn_plan.h PlBody)
static int ScTrace(ScRay ray, const float a[3], float x, float z, float* gy) {   // as ScWalk, but the height at the end is found on the way; what is in the way is looked for every two metres
    float y = a[1], px = a[0], py = a[1], pz = a[2]; const float l = sqrtf((x - a[0]) * (x - a[0]) + (z - a[2]) * (z - a[2])); const int n = (int)(l / 100.0f) + 1;
    for (int i = 1; i <= n; ++i) { const float t = (float)i / (float)n, qx = a[0] + (x - a[0]) * t, qz = a[2] + (z - a[2]) * t; float g; if (!ScGround(ray, qx, y, qz, &g) || fabsf(g - y) > SC_STEP) return 0; y = g;
        if (i & 1 && i < n) continue; if (!ScClear(ray, px, py + 80.0f, pz, qx, g + 80.0f, qz) || !ScClear(ray, px, py + 150.0f, pz, qx, g + 150.0f, qz)) return 0; px = qx; py = g; pz = qz; }
    *gy = y; return 1; }
typedef struct { float A[10][3], want[3], out[3], best, gap, lo, hi, pull, pmin, rad, high; int na, t, good, far_, open, form; uint32_t r; } ScJob;
static void ScStart(ScJob* j, ScRay ray, const float (*smp)[3], int nsmp, const float want[3], float gap, float lo, float hi, uint32_t seed) {
    memset(j, 0, sizeof *j); memcpy(j->want, want, 12); j->gap = gap; j->lo = lo; j->hi = hi; j->pull = g_sc_pull; j->pmin = g_sc_pmin; j->far_ = g_sc_far; j->open = g_sc_open; j->rad = g_sc_rad; j->high = g_sc_high; j->form = g_sc_form && g_sc_far; j->best = -1e30f; j->r = seed | 1u; float (*A)[3] = j->A; int na = 0;   // anchors: the nearest samples to the planned spot, 2 m apart, same level, within 25 m
    while (na < 10) { int b = -1; float bd = 2500.0f * 2500.0f;
        for (int i = 0; i < nsmp; ++i) { const float d = ScD2(smp[i], want); if (d >= bd || smp[i][1] < lo || smp[i][1] > hi) continue; int near_ = 0; for (int k = 0; k < na && !near_; ++k) near_ = ScD2(smp[i], A[k]) < 200.0f * 200.0f; if (!near_) { b = i; bd = d; } }
        if (b < 0) break;
        memcpy(A[na++], smp[b], 12); }
    if (ray) for (int i = 0; i < na; ++i) { float g; if (!ScGround(ray, A[i][0], A[i][1], A[i][2], &g) || fabsf(g - A[i][1]) > 45.0f) { memmove(A[i], A[i + 1], sizeof A[0] * (size_t)(na - 1 - i)); --na; --i; } else A[i][1] = g; }   // the line test must agree with ground we know
    j->na = na;
}
static int ScStep(ScJob* j, ScRay ray, const float (*smp)[3], int nsmp, const float (*busy)[3], int nbusy, const float pl[3], int heavy, float out[3]) {
    const float lo = j->lo, hi = j->hi, gap = j->gap, *want = j->want;
    if (ray && j->na) for (; j->t < SC_TRIES && j->good < SC_GOOD; ++j->t) {
        if (heavy <= 0) return -1;
        const int t = j->t; uint32_t r = j->r; r ^= r << 13; r ^= r >> 17; r ^= r << 5; j->r = r; const float* a = j->A[t % j->na];
        const float ang = (float)t * 2.399963f + (float)(r & 255u) * 0.004f, rad = 250.0f + (float)((r >> 8) & 1023u) / 1023.0f * (t < SC_TRIES / 2 ? 550.0f : 950.0f);
        float p[3] = {a[0] + sinf(ang) * rad, a[1], a[2] + cosf(ang) * rad};
        if (j->far_) { const float q = (float)((r >> 8) & 1023u) / 1023.0f * (j->form && t < 12 ? (t ? 200.0f : 0.0f) : t < SC_TRIES / 2 ? 500.0f : 1000.0f); p[0] = want[0] + sinf(ang) * q; p[2] = want[2] + cosf(ang) * q; }
        if (ScD2(p, pl) < j->pmin * j->pmin || !ScGap(p, busy, nbusy, gap)) continue;
        float gy = 0; int ok = j->far_ ? ScTrace(ray, a, p[0], p[2], &gy) : 0; for (int k = 0; k < 3 && !ok && !j->far_; ++k) { static const float off[3] = {0.0f, 150.0f, -150.0f}; ok = ScGround(ray, p[0], a[1] + off[k], p[2], &gy); }
        if (j->far_ && !ok) --heavy; if (!ok || gy < lo - (j->far_ ? 400.0f : 100.0f) || gy > hi + (j->far_ ? 400.0f : 100.0f)) continue;
        p[1] = gy; --heavy;
        if ((!j->far_ && !ScWalk(ray, a, p)) || !ScRoomOf(ray, p, j->rad, j->high) || (j->open && ScUnder(ray, p))) continue;
        float nn = j->form ? 350.0f : 700.0f; for (int k = 0; k < nbusy; ++k) { const float dd = sqrtf(ScD2(p, busy[k])); if (dd < nn) nn = dd; }
        const float sc = nn - (j->form ? 1.0f : j->pull) * sqrtf(ScD2(p, want)); ++j->good; if (sc > j->best) { j->best = sc; memcpy(j->out, p, 12); }
    }
    if (j->good) { memcpy(out, j->out, 12); return 2; }
    float bd = j->far_ ? 1500.0f * 1500.0f : 4000.0f * 4000.0f; int b = -1;   // far_: a spawn of a group stays with it
    for (int i = 0; i < nsmp; ++i) { const float d = ScD2(smp[i], want); if (d < bd && smp[i][1] >= lo && smp[i][1] <= hi && ScD2(smp[i], pl) >= (j->pmin > SC_PLAYER ? j->pmin * j->pmin : 400.0f * 400.0f) && ScGap(smp[i], busy, nbusy, gap)) { bd = d; b = i; } }
    if (b < 0) return 0;
    memcpy(out, smp[b], 12); return 1;
}
// a spot in the picture of the camera (elite.h ElFront): from the player's own ground c a straight walk to (yaw + ang, dist), then a little beside it, nearer or further, never more than
// SC_CONE from the middle and never closer than 5 m. (lx, lz) = how far he will have run until the enemy stands there. *t = the next try, one tested line a call: -1 = call again, 0 = none left, 1 = out
#define SC_CONE 46.0f
static int ScFrontStep(ScRay ray, const float c[3], float yaw, float ang, float dist, float lx, float lz, const float (*busy)[3], int nb, int* t, float out[3]) {
    static const float dA[11] = {0, 9, -9, 18, -18, 27, -27, 38, -38, 50, -50}, dR[8] = {0, -200.0f, 250.0f, -400.0f, 500.0f, -600.0f, 750.0f, 1000.0f};   // eight deep since 2026-12-28: in a corridor they stand behind one another
    for (; *t < 88; ++*t) { const float a0 = ang + dA[*t % 11], d = dist + dR[*t / 11], a = (yaw + a0) / 57.2957795f; if (fabsf(a0) > SC_CONE || d < 500.0f) continue;
        float p[3] = {c[0] + sinf(a) * d, c[1], c[2] + cosf(a) * d}, y = c[1]; const float k = sinf(a) * lx + cosf(a) * lz; if (k > 0) { p[0] += sinf(a) * k; p[2] += cosf(a) * k; }   // only what he runs towards it
        if (!ScGap(p, busy, nb, SC_GAP)) continue;
        const float len = sqrtf(ScD2(c, p)); const int n = (int)(len / 100.0f) + 1; int ok = 1; for (int i = 1; i <= n && ok; ++i) { const float q = (float)i / (float)n; float g; ok = ScGround(ray, c[0] + (p[0] - c[0]) * q, y, c[2] + (p[2] - c[2]) * q, &g) && fabsf(g - y) <= SC_STEP; if (ok) y = g; }
        if (!ok) { ++*t; return -1; } p[1] = y; if (!ScWalk(ray, c, p) || !ScRoom(ray, p) || (g_sc_open && ScUnder(ray, p))) { ++*t; return -1; }
        memcpy(out, p, 12); return 1; }
    return 0;
}
static int ScPick(ScRay ray, const float (*smp)[3], int nsmp, const float (*busy)[3], int nbusy, const float pl[3], const float want[3], float gap, float lo, float hi, uint32_t seed, float out[3]) {
    ScJob j; ScStart(&j, ray, smp, nsmp, want, gap, lo, hi, seed); return ScStep(&j, ray, smp, nsmp, busy, nbusy, pl, SC_TRIES + 1, out); }   // all at once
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
    static AiPat P[1] = {{"48 83 64 24 38 00 48 8D 45 27 48 8B 0D ?? ?? ?? ?? 4C 8D 4D 47 C6 44 24 30 01 4C 8D 45 37 48 C7 44 24 28 13 40 00 00 48 8D 55 17 48 89 44 24 20 E8 ?? ?? ?? ??"}};
    AiFind(P, 1);
    if (P[0].hits != 1) { Log("SCATTER line test pattern found %d times (need 1): spots use known samples only", P[0].hits); return; }
    g_sc_ctx = (uint64_t)(P[0].at + 17) + (int64_t)*(const int32_t*)(P[0].at + 13); g_sc_fn = (__typeof__(g_sc_fn))AiRel(P[0].at + 48);
    Log("SCATTER on: stage line test exe+%llX, world exe+%llX, gap %.1f m", (unsigned long long)((uint64_t)g_sc_fn - B), (unsigned long long)(g_sc_ctx - B), SC_GAP / 100.0f);
}
#endif
#endif

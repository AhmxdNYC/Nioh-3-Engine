// unstick.h - [Unstick]: enemies get round what they are stuck on (user 2026-12-24 15:46: "get stuck on objects like doors and run in place .. I see this a lot in the base game"; 15:48: "not just doors, in real time").
// What the game does (FINDINGS "Why enemies run in place"): its walkable map is made once; a closed door or a thing that was put there is on it only if a script of the level marked that one spot. So the way
// leads straight through. Somebody who pushes against something gets the jump after a second, after two seconds his AI starts afresh, and picks the same way again. There is no "go round it" in the game at all.
// Here: the ground round him is searched with the game's own line test (a small A*, 60 cm cells, 6.6 m each way), and he walks the way that was found with his own legs. What the line test does not see (another
// enemy, some doors) is learned: where he pushes and nothing is there, something is there. No way round at all: he stops pushing for a moment, that looks like somebody who waits at the door.
// Pure part: tests/ai/unstick_test.c. Game side: unstick_tick.h.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "scatter.h"
#define US_CELL 60.0f
#define US_FINE 38.0f      // the second look, when there is no way with the big cells: a door of 1.2 m can lie just between two of them
#define US_STEP 42.0f      // up or down from one cell to the next: more is a step, that is ledge.h's
#define US_BY 260.0f       // so near to you he only counts as stuck when something stands between you (UsBy)
#define US_AHEAD 250.0f    // the way is found when he has this much open ground in front of him again
enum { US_R = 11, US_W = 2 * US_R + 1, US_N = US_W * US_W, US_PTS = 14, US_BLK = 24 };
typedef struct { float x, z, r, lx, lz; } UsBlk;   // nobody walks within r of the line x z -l .. +l: other enemies (l = 0), and what he pushed against (a bar across his way)
typedef struct { float o[3], goal[3], d0, r, cell; UsBlk b[US_BLK]; int nb, cur, next, rays, seen; uint8_t st[US_N], from[US_N]; float h[US_N], g[US_N]; float pt[US_PTS][3]; int n; } UsJob;   // st: 1 ground, 2 no, 4 done; from: the direction he came from + 1
static const int8_t kUsD[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
// Beside you, and yet not at you: the ronin and the ninja behind the rope between the stone posts of a shrine (user 2026-12-26 22:03, "stuck running into a wall": 1.6 m from you for as long as you stood there;
// until then nobody within 2.6 m of you was ever looked at, and a way round ended with "at you" on the wrong side). open: nothing between you that the line test sees; push: he has been running against something
// for a quarter of a second, and it is neither another enemy (other) nor you (you two touch at 0.8 m)
static int UsBy(float d, int open, int push, int other) { return d < US_BY && (!open || (push && !other && d > 130.0f)); }
static float UsPast(float d0) { return d0 > 160.0f ? d0 - 80.0f : d0 * 0.5f > 45.0f ? d0 * 0.5f : 45.0f; }   // that near to the goal the obstacle lies behind him
static void UsPos(const UsJob* j, int i, float* x, float* z) { *x = j->o[0] + (float)(i % US_W - US_R) * j->cell; *z = j->o[2] + (float)(i / US_W - US_R) * j->cell; }
static float UsPtSeg(float x, float z, float ax, float az, float bx, float bz) { const float dx = bx - ax, dz = bz - az; float t = ((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz + 0.01f); t = t < 0 ? 0 : t > 1 ? 1 : t; return hypotf(ax + dx * t - x, az + dz * t - z); }
static float UsGap(const UsBlk* b, float x, float z) { return UsPtSeg(x, z, b->x - b->lx, b->z - b->lz, b->x + b->lx, b->z + b->lz); }
static int UsBlocked(const UsJob* j, float x, float z) { for (int i = 0; i < j->nb; ++i) if (UsGap(&j->b[i], x, z) < j->b[i].r) return 1; return 0; }
static int UsCross(const UsJob* j, const float* a, const float* b) {   // does the line a -> b come too near to one of them
    for (int i = 0; i < j->nb; ++i) { const UsBlk* k = &j->b[i]; const float px = k->x - k->lx, pz = k->z - k->lz, qx = k->x + k->lx, qz = k->z + k->lz;
        if (UsPtSeg(a[0], a[2], px, pz, qx, qz) < k->r || UsPtSeg(b[0], b[2], px, pz, qx, qz) < k->r || UsPtSeg(px, pz, a[0], a[2], b[0], b[2]) < k->r || UsPtSeg(qx, qz, a[0], a[2], b[0], b[2]) < k->r) return 1;
        const float c1 = (b[0] - a[0]) * (pz - a[2]) - (b[2] - a[2]) * (px - a[0]), c2 = (b[0] - a[0]) * (qz - a[2]) - (b[2] - a[2]) * (qx - a[0]), c3 = (qx - px) * (a[2] - pz) - (qz - pz) * (a[0] - px), c4 = (qx - px) * (b[2] - pz) - (qz - pz) * (b[0] - px); if (c1 * c2 < 0 && c3 * c4 < 0) return 1; }
    return 0; }
static void UsStart(UsJob* j, const float* a, const float* goal, float r, const UsBlk* b, int nb) {
    memset(j, 0, sizeof *j); memcpy(j->o, a, 12); memcpy(j->goal, goal, 12); j->r = r; j->cell = US_CELL; j->nb = nb > US_BLK ? US_BLK : nb; if (j->nb) memcpy(j->b, b, sizeof *b * (size_t)j->nb); for (int i = 0; i < j->nb; ++i) { const float d = UsGap(&b[i], a[0], a[2]) - 4.0f; if (j->b[i].r > d) j->b[i].r = d; }   // he stands in it already: only not deeper
    j->d0 = hypotf(goal[0] - a[0], goal[2] - a[2]);
    const int s = US_R * US_W + US_R; j->st[s] = 1; j->h[s] = a[1]; j->g[s] = 0.001f; j->cur = -1; }
static int UsLine(UsJob* j, ScRay ray, const float* a, const float* b) {   // no wall, knee and chest; both ways at the knee: a one-sided wall is seen from one side only
    float h[3], n[3]; const float p[3] = {a[0], a[1] + 55.0f, a[2]}, q[3] = {b[0], b[1] + 55.0f, b[2]}, p2[3] = {a[0], a[1] + 125.0f, a[2]}, q2[3] = {b[0], b[1] + 125.0f, b[2]}; j->rays += 3; return !ray(p, q, 1, h, n) && !ray(q, p, 1, h, n) && !ray(q2, p2, 1, h, n); }
static int UsRoom(UsJob* j, ScRay ray, const float* p) {   // his shoulders fit
    for (int k = 0; k < 2; ++k) { const float dx = k ? 0 : j->r, dz = k ? j->r : 0, a[3] = {p[0] - dx, p[1] + 90.0f, p[2] - dz}, b[3] = {p[0] + dx, p[1] + 90.0f, p[2] + dz}, m[3] = {p[0], p[1] + 90.0f, p[2]}; float h[3], n[3]; j->rays += 2; if (ray(m, a, 1, h, n) || ray(m, b, 1, h, n)) return 0; } return 1; }
static int UsSides(UsJob* j, ScRay ray, const float* p, const float* q) {   // his sides do not catch on a corner
    const float sx = (q[2] - p[2]), sz = -(q[0] - p[0]), l = hypotf(sx, sz) + 0.01f, r = j->r * 0.9f; float h[3], n[3]; j->rays += 2; for (int k = -1; k < 2; k += 2) { const float x = sx / l * r * (float)k, z = sz / l * r * (float)k, a[3] = {p[0] + x, p[1] + 60.0f, p[2] + z}, b[3] = {q[0] + x, q[1] + 60.0f, q[2] + z}; if (ray(a, b, 1, h, n)) return 0; } return 1; }
static int UsWalk(UsJob* j, ScRay ray, int (*wet)(const float*), const float* a, const float* b) {   // straight from a to b with room on both sides; b's height is not asked
    const float dx = b[0] - a[0], dz = b[2] - a[2], len = hypotf(dx, dz); const int n = (int)(len / 55.0f) + 1; float p[3] = {a[0], a[1], a[2]}; if (UsCross(j, a, b)) return 0;
    for (int i = 1; i <= n; ++i) { float q[3] = {a[0] + dx * (float)i / (float)n, p[1], a[2] + dz * (float)i / (float)n}, g; ++j->rays; if (!ScGround(ray, q[0], p[1], q[2], &g) || fabsf(g - p[1]) > US_STEP) return 0; q[1] = g; if (!UsSides(j, ray, p, q) || !UsLine(j, ray, p, q) || !UsRoom(j, ray, q) || (wet && wet(q))) return 0; memcpy(p, q, 12); }
    return 1; }
// at most `budget` line tests a call. 0 = not done yet, 1 = the way is in pt[0..n-1], -1 = there is none
static int UsStep(UsJob* j, ScRay ray, int (*wet)(const float*), int budget) {
    const int end = j->rays + budget;
    for (;;) {
        if (j->cur < 0) {   // the best open cell
            float bf = 1e30f; for (int i = 0; i < US_N; ++i) if (j->g[i] > 0 && j->st[i] == 1) { float x, z; UsPos(j, i, &x, &z); const float f = j->g[i] + hypotf(j->goal[0] - x, j->goal[2] - z); if (f < bf) { bf = f; j->cur = i; } }
            if (j->cur < 0) return -1; j->next = 0; ++j->seen; float p[3]; UsPos(j, j->cur, &p[0], &p[2]); p[1] = j->h[j->cur];
            const float d = hypotf(j->goal[0] - p[0], j->goal[2] - p[2]);
            if (j->g[j->cur] > 30.0f && d < UsPast(j->d0)) { const float go = d < US_AHEAD ? d - 40.0f : US_AHEAD, e[3] = {p[0] + (j->goal[0] - p[0]) / (d + 0.01f) * go, p[1], p[2] + (j->goal[2] - p[2]) / (d + 0.01f) * go};
                if (go < 30.0f || UsWalk(j, ray, wet, p, e)) {   // the obstacle is behind him: back along the way, then drop every point he does not need
                    float w[US_N / 4][3]; int n = 0; if (go >= 30.0f) memcpy(w[n++], e, 12); for (int i = j->cur; n < US_N / 4; ) { UsPos(j, i, &w[n][0], &w[n][2]); w[n++][1] = j->h[i]; if (!j->from[i]) break; const int8_t* s = kUsD[j->from[i] - 1]; i -= s[0] + s[1] * US_W; }
                    j->n = 0; int at = n - 1; while (at > 0 && j->n < US_PTS) { int to = at - 1; for (int k = 0; k < at - 1; ++k) if (k >= at - 7 && UsWalk(j, ray, wet, w[at], w[k])) { to = k; break; } memcpy(j->pt[j->n++], w[to], 12); at = to; }
                    return j->n > 0 ? 1 : -1; } }
        }
        const int c = j->cur, cx = c % US_W, cz = c / US_W; float p[3]; UsPos(j, c, &p[0], &p[2]); p[1] = j->h[c];
        while (j->next < 8) { if (j->rays >= end) return 0; const int k = j->next++, nx = cx + kUsD[k][0], nz = cz + kUsD[k][1]; if (nx < 0 || nz < 0 || nx >= US_W || nz >= US_W) continue; const int i = nz * US_W + nx; if (j->st[i] & 6) continue;
            const float g = j->g[c] + (k < 4 ? j->cell : j->cell * 1.4143f); if (j->g[i] > 0 && g >= j->g[i]) continue; float q[3]; UsPos(j, i, &q[0], &q[2]); q[1] = j->h[i];
            if (!j->st[i]) { float y; ++j->rays; if (UsBlocked(j, q[0], q[2]) || !ScGround(ray, q[0], p[1], q[2], &y)) { j->st[i] = 2; continue; } if (fabsf(y - p[1]) > US_STEP) continue; q[1] = y; if (!UsRoom(j, ray, q) || (wet && wet(q))) { j->st[i] = 2; continue; } j->st[i] = 1; j->h[i] = y; }
            if (fabsf(q[1] - p[1]) > US_STEP || UsCross(j, p, q) || !UsLine(j, ray, p, q)) continue; j->g[i] = g; j->from[i] = (uint8_t)(k + 1); }
        j->st[c] |= 4; j->cur = -1; if (j->rays >= end) return 0; }
}

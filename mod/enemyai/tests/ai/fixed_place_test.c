// fixed_place_test.c - the one place of an added enemy (ai/fixed_place.h) in made-up worlds: meadow, slope, a path between walls, a path along a cliff, a yard with walls and a gate, a roof beside the group.
// gcc -O2 -I. tests/ai/fixed_place_test.c -lm
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
#include "../../ai/fixed_place.h"
#include "../../ai/fixed_nat_gen.h"
static int fails; static long cks, rays; static int W, off; static float A1;
#define CK(c) do { ++cks; if (!(c)) { if (fails < 25) printf("FAIL line %d (world %d): %s\n", __LINE__, W, #c); ++fails; } } while (0)
static void UV(float x, float z, float* u, float* v) { *u = x * cosf(A1) + z * sinf(A1); *v = -x * sinf(A1) + z * cosf(A1); }
// solid: 0 meadow, 1 slope, 2 a path 7 m wide between walls, 3 a path 6 m wide, a wall on one side and a drop of 20 m on the other, 4 a yard of 24 x 24 m with a gate 4 m wide, 5 a house with a flat roof 5 m from the group, 6 a dead end: a room of 7 x 7 m with one door
static float Gr(float x, float z) { float u, v; UV(x, z, &u, &v); if (W == 1) return u * 0.25f; if (W == 3 && u < -300) return -2000; if (W == 5 && fabsf(u - 1000) < 450 && fabsf(v) < 600) return 400; return 0; }
static int Wall(float x, float z) { float u, v; UV(x, z, &u, &v); if (W == 2) return fabsf(u) > 350; if (W == 3) return u > 300; if (W == 4) return (fabsf(fabsf(u) - 1220) < 20 && fabsf(v) < 1240) || (fabsf(fabsf(v) - 1220) < 20 && fabsf(u) < 1240 && !(v > 0 && fabsf(u) < 200)); if (W == 6) return (fabsf(fabsf(u) - 370) < 20 && fabsf(v) < 390) || (fabsf(fabsf(v) - 370) < 20 && fabsf(u) < 390 && !(v > 0 && fabsf(u) < 120)); return 0; }
static int Solid(const float* p) { return p[1] < Gr(p[0], p[2]) || (Wall(p[0], p[2]) && p[1] < 500); }
static int Ray(const float a[3], const float b[3], int wide, float h[3], float n[3]) { (void)wide; ++rays; if (off || Solid(a)) return 0; const float l = sqrtf(ScD2(a, b) + (a[1] - b[1]) * (a[1] - b[1])); const int N = (int)(l / 12) + 2; float p[3], q[3]; memcpy(p, a, 12);
    for (int i = 1; i <= N; ++i) { const float t = (float)i / (float)N; for (int k = 0; k < 3; ++k) q[k] = a[k] + (b[k] - a[k]) * t; if (Solid(q)) { for (int s = 0; s < 12; ++s) { float m[3]; for (int k = 0; k < 3; ++k) m[k] = (p[k] + q[k]) / 2; memcpy(Solid(m) ? q : p, m, 12); }
            memcpy(h, q, 12); if (fabsf(p[1] - Gr(p[0], p[2])) < 4 && !Wall(q[0], q[2])) { const float gx = (Gr(p[0] + 4, p[2]) - Gr(p[0] - 4, p[2])) / 8, gz = (Gr(p[0], p[2] + 4) - Gr(p[0], p[2] - 4)) / 8, m = sqrtf(gx * gx + gz * gz + 1); n[0] = -gx / m; n[1] = 1 / m; n[2] = -gz / m; } else { n[0] = 1; n[1] = n[2] = 0; } return 1; }
        memcpy(p, q, 12); } return 0; }
static uint64_t gS = 5; static uint32_t Rnd(void) { return SdR(&gS); }
static int Clips(const float* p, float rad) { for (float x = -rad; x <= rad; x += 20) for (float z = -rad; z <= rad; z += 20) if (x * x + z * z <= rad * rad && (Wall(p[0] + x, p[2] + z) || fabsf(Gr(p[0] + x, p[2] + z) - p[1]) > 90)) return 1; return 0; }
static float Free(const float* p, float yaw) { for (float d = 20; d < 1200; d += 20) if (Wall(p[0] + sinf(yaw) * d, p[2] + cosf(yaw) * d)) return d; return 1200; }   // independent of the code under test
static int Run(FxJob* j) { int r, n = 0; while ((r = FxStep(j)) == FX_MORE && ++n < 200000) {} CK(n < 200000); return r; }
int main(void) { BlSet(BL_DEFAULT, 0, 0); static FxJob j, j2; static const uint32_t C[5][4] = {{970966, 383854, 0, 0}, {626769, 278238, 278238, 0}, {972465, 445093, 972465, 972465}, {553568, 163259, 0, 0}, {109203, 0, 0, 0}};
    CK((int)(sizeof kSdPidAt / sizeof kSdPidAt[0]) == SD_NPID); int nh = 0; for (int i = 0; i < SD_NPID; ++i) { nh += kSdPidAt[i].yaw != 999; CK(kSdPidAt[i].yaw == 999 || (kSdPidAt[i].yaw >= -180 && kSdPidAt[i].yaw <= 180)); } CK(nh > 7000);
    for (W = 0; W < 7; ++W) { int all = 0, put = 0, formed = 0, wall = 0, turned = 0; long rmax = 0, rsum = 0; float worst = 1e9f, offSum = 0;
        for (int s = 0; s < 200; ++s) { A1 = (float)(Rnd() % 628) / 100; memset(&j, 0, sizeof j); const int c = s % 5; int n = 0; while (n < 4 && C[c][n]) ++n;
            // two or three of the game's own on good ground, turned towards the shrine or along the path
            const float sa = W == 2 || W == 3 ? A1 + (s & 1 ? 0 : 3.14159265f) : W == 4 || W == 6 ? 0 : (float)(Rnd() % 628) / 100; float su, sv; (void)su; (void)sv; const float dirx = W == 2 || W == 3 || W == 4 || W == 6 ? -sinf(A1) * (W > 3 || s & 1 ? 1.0f : -1.0f) : sinf(sa), dirz = W == 2 || W == 3 || W == 4 || W == 6 ? cosf(A1) * (W > 3 || s & 1 ? 1.0f : -1.0f) : cosf(sa), look = atan2f(dirx, dirz);
            for (int t = 0; t < 200 && j.nnat < 3; ++t) { const float r = W == 6 ? 250 : 800; float q[3] = {(float)(Rnd() % 1000) / 500 * r - r, 0, (float)(Rnd() % 1000) / 500 * r - r}; q[1] = Gr(q[0], q[2]); if (q[1] < -500 || q[1] > 390 || Clips(q, 80)) continue; memcpy(j.nat[j.nnat].p, q, 12); j.nat[j.nnat].yaw = remainderf(look * 57.29578f + (float)(Rnd() % 60) - 30, 360); memcpy(j.busy[j.nbusy++], q, 12); ++j.nnat; }
            CK(j.nnat > 0); for (int i = 0; i < j.nnat; ++i) for (int k = 0; k < 3; ++k) j.c[k] += j.nat[i].p[k] / (float)j.nnat; j.lo = j.c[1] - 350; j.hi = j.c[1] + 200; j.hasShrine = 1; j.shrine[0] = dirx * 9000; j.shrine[1] = dirz * 9000;
            j.n = j.nadd = n; memcpy(j.who, C[c], sizeof C[c]); PlAngles(C[c], n, 1e5f, j.ang, j.ring); j.form = PlForm(C[c], n); j.lead = PlLead(C[c], n); for (int i = 0; i < n; ++i) PlBody(C[c][i], &j.rad[i], &j.high[i]); j.ahead = FxAhead(j.nat, j.nnat, j.c[0], j.c[2], j.c[1], 1, j.shrine, 1);
            j2 = j; rays = 0; FxStart(&j, Ray); const int r = Run(&j); rsum += rays; if (rays > rmax) rmax = rays; formed += j.formed;
            // the ground is not there yet: BLIND, and the same answer once it is
            off = 1; FxStart(&j2, Ray); CK(Run(&j2) == FX_BLIND); off = 0; FxStart(&j2, Ray); CK(Run(&j2) == r); CK(!memcmp(j.ok, j2.ok, sizeof j.ok)); for (int i = 0; i < n; ++i) if (j.ok[i]) CK(!memcmp(j.p[i], j2.p[i], 12) && j.yaw[i] == j2.yaw[i]);
            for (int i = 0; i < n; ++i) { ++all; if (!j.ok[i]) continue; ++put; CK(!Clips(j.p[i], j.rad[i] * 0.7f)); for (int k = 0; k < i; ++k) if (j.ok[k]) CK(ScD2(j.p[i], j.p[k]) >= SC_GAP * SC_GAP - 1); for (int k = 0; k < j.nbusy; ++k) CK(ScD2(j.p[i], j.busy[k]) >= SC_GAP * SC_GAP - 1); CK(ScD2(j.p[i], j.c) <= FG_REACH * FG_REACH + 1); CK(W != 5 || j.p[i][1] < 100);
                const float f = Free(j.p[i], j.yaw[i] / 57.29578f); if (f < worst) worst = f; wall += f < 250; const float o = fabsf(remainderf(j.yaw[i] - look * 57.29578f, 360)); offSum += o; turned += o > 90; } }
        printf("  world %d: %d of %d have a place, %d of 200 formations whole, faces a wall nearer than 2.5 m: %d (nearest %.1f m), %.0f deg off the way you come on average, %d looks away; %ld line tests on average, %ld at most\n", W, put, all, formed, wall, worst / 100, offSum / (float)(put ? put : 1), turned, rsum / 200, rmax);
        CK(!wall); CK(put * 100 >= all * (W == 6 ? 25 : W == 3 ? 85 : 95)); CK(turned * 100 <= put * (W == 6 ? 60 : 5)); }
    // what turns a head: the neighbour, the shrine, nothing
    { FxNat a[2] = {{{0, 0, 0}, 90}, {{300, 0, 0}, 90}}; const float sh[2] = {9000, 0}, s2[2] = {0, 9000}; CK(fabsf(FxAhead(a, 2, 100, 100, 0, 1, sh, 1) * 57.3f - 90) < 1); const float m = FxAhead(a, 2, 100, 100, 0, 1, s2, 1) * 57.3f; CK(m > 45 && m < 90); CK(fabsf(FxAhead(a, 0, 0, 0, 0, 1, s2, 1)) < 0.01f); CK(FxAhead(a, 2, 100, 100, 900, 0, 0, 7) == FxAhead(a, 0, 5, 5, 0, 0, 0, 7)); }
    printf("%s (%ld checks, %d fails)\n", fails ? "FAILED" : "ok", cks, fails); return fails != 0; }

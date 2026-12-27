// ground_fit_test.c - formations on hills, terraces, ledges, in caves and beside walls (ai/ground_fit.h). gcc -O2 -I. tests/ai/ground_fit_test.c -lm
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
#include "../../ai/ground_fit.h"
static int fails; static long cks;
#define CK(c) do { ++cks; if (!(c)) { if (fails < 25) printf("FAIL line %d (world %d): %s\n", __LINE__, W, #c); ++fails; } } while (0)
static int W; static float A1, A2; static long rays;
// the worlds: height of the ground at (x, z); a cliff is a jump of it. 0 flat, 1 a steady slope, 2 rolling hills, 3 terraces 2.4 m high every 14 m, 4 a cliff of 6 m through the group, 5 steps of 45 cm, 6 a pit, 7 a gorge wall and a roof
static float Gr(float x, float z) { const float u = x * cosf(A1) + z * sinf(A1), v = -x * sinf(A1) + z * cosf(A1);
    switch (W) { case 1: return u * 0.36f; case 2: return 260.0f * sinf(u / 900.0f + A2) + 200.0f * sinf(v / 1100.0f + 2 * A2); case 3: return 240.0f * floorf((u + A2 * 300) / 1400.0f); case 4: return u > 400.0f + A2 * 100 ? 600.0f : 0.0f; case 5: return 45.0f * floorf(u / 250.0f); case 6: return hypotf(u - 700.0f, v) < 350.0f ? -900.0f : 0.0f; default: return 0; } }
static int Wall(float x, float z) { const float u = x * cosf(A1) + z * sinf(A1); return W == 7 && u > 600.0f; }   // solid from here on
static float Roof(float x, float z) { const float v = -x * sinf(A1) + z * cosf(A1); return W == 7 && v < -300.0f ? 300.0f : 1e9f; }
static int Solid(const float* p) { return p[1] < Gr(p[0], p[2]) || Wall(p[0], p[2]) || (p[1] > Roof(p[0], p[2]) && p[1] < Roof(p[0], p[2]) + 40.0f); }
static int Ray(const float a[3], const float b[3], int wide, float h[3], float n[3]) { (void)wide; ++rays; if (Solid(a)) return 0; const float l = sqrtf(ScD2(a, b) + (a[1] - b[1]) * (a[1] - b[1])); const int N = (int)(l / 6.0f) + 2; float p[3], q[3]; memcpy(p, a, 12);
    for (int i = 1; i <= N; ++i) { const float t = (float)i / (float)N; for (int k = 0; k < 3; ++k) q[k] = a[k] + (b[k] - a[k]) * t; if (Solid(q)) { for (int s = 0; s < 14; ++s) { float m[3]; for (int k = 0; k < 3; ++k) m[k] = (p[k] + q[k]) / 2; if (Solid(m)) memcpy(q, m, 12); else memcpy(p, m, 12); } memcpy(h, p, 12);
            const float g = Gr(p[0], p[2]); if (fabsf(p[1] - g) < 3.0f) { const float gx = (Gr(p[0] + 4, p[2]) - Gr(p[0] - 4, p[2])) / 8, gz = (Gr(p[0], p[2] + 4) - Gr(p[0], p[2] - 4)) / 8, m = sqrtf(gx * gx + gz * gz + 1); n[0] = -gx / m; n[1] = 1 / m; n[2] = -gz / m; } else { n[0] = 1; n[1] = n[2] = 0; } return 1; }
        memcpy(p, q, 12); } return 0; }
static uint64_t gS = 5; static uint32_t Rnd(void) { return SdR(&gS); }
// independent of the code under test: the body in a hill, a wall, the roof, or over an edge? Every 10 cm of his circle
static int Clips(const float* p, float rad, float high) { for (float x = -rad; x <= rad; x += 10) for (float z = -rad; z <= rad; z += 10) { if (x * x + z * z > rad * rad) continue; const float g = Gr(p[0] + x, p[2] + z), d = hypotf(x, z); if (Wall(p[0] + x, p[2] + z)) return 1; if (Roof(p[0] + x, p[2] + z) < p[1] + high * 0.85f) return 2; if (g > p[1] + 50.0f + d * 0.75f) return 3; if (g < p[1] - 50.0f - d * 0.75f) return 4; } return fabsf(Gr(p[0], p[2]) - p[1]) > 6.0f ? 5 : 0; }
int main(void) { BlSet(BL_DEFAULT, 0, 0); static const uint32_t C[6][4] = {{626769, 278238, 278238, 278238}, {972465, 445093, 972465, 972465}, {553568, 553568, 163259, 553568}, {429222, 972465, 972465, 0}, {279367, 972465, 972465, 0}, {243822, 353832, 353832, 353832}}; static const char* const N[8] = {"flat", "slope 20 deg", "hills", "terraces 2.4 m", "cliff 6 m", "steps 45 cm", "a pit", "wall and roof"};
    for (W = 0; W < 8; ++W) { int blind = 0, shr = 0, shrf = 0, fit = 0, turned = 0, runs = 0, naive = 0, places = 0; long rmax = 0; float spread = 0;
        for (int s = 0; s < 600; ++s) { A1 = (float)(Rnd() % 628) / 100; A2 = (float)(Rnd() % 100) / 100; const int c = s % 6; int n = 0; while (n < 4 && C[c][n]) ++n; if (n > 3 && s % 3) --n; float ang[PL_MAXA], rad[PL_MAXA]; FgJob j; memset(&j, 0, sizeof j);
            const float dist = 5500.0f + (float)(Rnd() % 2500); if (s % 4 == 0) { const float a = (float)(Rnd() % 628) / 100, d = 3750.0f + (float)(Rnd() % 1500); j.nno = 1; j.no[0][0] = sinf(a) * d; j.no[0][1] = cosf(a) * d; j.no[0][2] = 4050; ++shr; } j.pl[0] = 0; j.pl[2] = -dist; j.pl[1] = Gr(0, -dist); PlAngles(C[c], n, dist, ang, rad); j.n = n; j.form = PlForm(C[c], n); j.lead = PlLead(C[c], n); j.need = 5300; for (int i = 0; i < n; ++i) { j.ang[i] = ang[i]; j.ring[i] = rad[i]; PlBody(C[c][i], &j.b[i].rad, &j.b[i].high); }
            float smp[5][3]; int m = 0; for (int t = 0; t < 40 && m < 4; ++t) { float q[3] = {(float)(Rnd() % 700) - 350, 0, (float)(Rnd() % 700) - 350}; q[1] = Gr(q[0], q[2]); if (Clips(q, 60, 200)) continue; if (m && fabsf(q[1] - smp[0][1]) > 300) continue; int ok = 1; for (int k = 0; k < m; ++k) ok &= ScD2(q, smp[k]) > 40000; if (ok) memcpy(smp[m++], q, 12); } if (m < 2) continue;
            float lo = 1e9f; for (int k = 0; k < m; ++k) if (smp[k][1] < lo) lo = smp[k][1]; j.lo = lo - EL_FL_DOWN; j.hi = lo + EL_FL_UP; j.c0[1] = lo; ++runs; j.open = !ScUnder(Ray, j.pl);
            for (int i = 0; i < n; ++i) { float x, z; ElSpotAng(0, 0, j.pl[0], j.pl[2], rad[i], ang[i], &x, &z); const float q[3] = {x, Gr(x, z), z}; ++places; naive += Clips(q, j.b[i].rad, j.b[i].high) > 0; }
            FgStart(&j); int r, calls = 0; long r1, most = 0; do { r1 = rays; r = FgStep(&j, Ray, (const float (*)[3])smp, m, (const float (*)[3])smp, m); if (rays - r1 > most) most = rays - r1; ++calls; } while (r == FG_MORE && calls < 400); CK(calls < 400); blind += r == FG_BLIND; if (most > rmax) rmax = most; if (r != FG_OK) continue;
            ++fit; turned += j.cand > 0; shrf += j.nno; for (int i = 0; i < n; ++i) { CK(ScD2(j.p[i], j.c0) <= FG_REACH * FG_REACH + 1); if (j.nno) CK(hypotf(j.p[i][0] - j.no[0][0], j.p[i][2] - j.no[0][1]) >= 4049); } float a = 1e9f, b = -1e9f;
            for (int i = 0; i < n; ++i) { CK(!Clips(j.p[i], j.b[i].rad - 7, j.b[i].high)); CK(sqrtf(ScD2(j.p[i], j.pl)) >= 5000); if (j.p[i][1] < a) a = j.p[i][1]; if (j.p[i][1] > b) b = j.p[i][1]; for (int k = 0; k < i; ++k) CK(ScD2(j.p[i], j.p[k]) >= SC_GAP * SC_GAP - 1); for (int k = 0; k < m; ++k) CK(ScD2(j.p[i], smp[k]) >= SC_GAP * SC_GAP - 1); }
            if (b - a > spread) spread = b - a; if (j.form == PL_GUARDED) for (int i = 0; i < n; ++i) if (i != j.lead && j.ring[i] < j.ring[j.lead]) CK(fabsf(j.p[i][1] - j.p[j.lead][1]) <= FG_LEVEL && sqrtf(ScD2(j.p[i], j.pl)) < sqrtf(ScD2(j.p[j.lead], j.pl)) + 100); }
        printf("%-15s %3d groups: %3.0f %% fit (%3.0f %% turned or drawn in), on a flat plan %3.0f %% of the places would clip, at most %.1f m of height in one formation, %ld line tests in one frame at the most; beside a shrine %d of %d fit\n", N[W], runs, 100.0 * fit / runs, 100.0 * turned / (fit ? fit : 1), 100.0 * naive / places, spread / 100, rmax, shrf, shr);
        CK(blind <= 2); CK(fit * 100 >= runs * (W == 4 || W == 3 ? 25 : W == 7 ? 40 : 70)); }
    // you stand 34 m away: no formation can be moved so far, and nobody waits for it. No ground known at all: he is told so
    { W = 0; FgJob j; memset(&j, 0, sizeof j); float a[PL_MAXA], q[PL_MAXA]; j.pl[2] = -3400; j.n = 3; PlAngles(C[1], 3, 3400, a, q); j.form = PlForm(C[1], 3); j.lead = -1; j.need = 5300; j.lo = -350; j.hi = 200; for (int i = 0; i < 3; ++i) { j.ang[i] = a[i]; j.ring[i] = q[i]; PlBody(C[1][i], &j.b[i].rad, &j.b[i].high); } const float s1[2][3] = {{0, 0, 0}, {300, 0, 0}}; int r, k = 0; FgStart(&j); while ((r = FgStep(&j, Ray, s1, 2, s1, 2)) == FG_MORE && ++k < 400) {} CK(r == FG_NONE && k < 5 || r == FG_OK && j.shift > 1000);
      j.pl[2] = -6500; FgStart(&j); k = 0; while ((r = FgStep(&j, Ray, s1, 0, 0, 0)) == FG_MORE && ++k < 400) {} CK(r == FG_BLIND); }
    printf("ground_fit_test: %ld checks, %d failed\n", cks, fails); return fails != 0; }

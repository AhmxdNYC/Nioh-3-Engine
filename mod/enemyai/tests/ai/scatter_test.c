// scatter_test.c - the spawn spot planner in a made-up world: floor at 0, a wall, a pit, a crate, a low roof, a steep hill
#define RX_PURE_ONLY
#include <stdio.h>
#include "../../ai/scatter.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
typedef struct { float lo[3], hi[3]; int brk; } Box;
static const Box W[] = {{{400, -50, -5000}, {440, 400, 5000}, 0}, {{-700, 0, -200}, {-500, 120, 0}, 1}, {{-300, 190, 500}, {300, 230, 900}, 0}};   // wall, breakable crate, low roof
static int inPit(float x, float z) { return z < -400 && z > -900 && x < 300; }
static float hill(float x) { return x < -1100 ? (-1100 - x) * 1.2f : 0.0f; }
static int ray(const float a[3], const float b[3], int wide, float h[3], float n[3]) {
    float bt = 2; 
    for (int k = 0; k < 3; ++k) { if (W[k].brk && !wide) continue; float t0 = 0, t1 = 1; int ax = -1, ok = 1;
        for (int q = 0; q < 3 && ok; ++q) { const float dd = b[q] - a[q]; if (fabsf(dd) < 1e-4f) { if (a[q] < W[k].lo[q] || a[q] > W[k].hi[q]) ok = 0; continue; }
            float u = (W[k].lo[q] - a[q]) / dd, v = (W[k].hi[q] - a[q]) / dd; if (u > v) { const float s = u; u = v; v = s; } if (u > t0) { t0 = u; ax = q; } if (v < t1) t1 = v; if (t0 > t1) ok = 0; }
        if (ok && ax >= 0 && t0 < bt) { bt = t0; n[0] = n[1] = n[2] = 0; n[ax] = 1; } }   // starting inside: not seen, like a one-sided mesh
    for (int i = 0; i <= 400; ++i) { const float t = i / 400.0f; if (t >= bt) break; const float x = a[0] + (b[0] - a[0]) * t, y = a[1] + (b[1] - a[1]) * t, z = a[2] + (b[2] - a[2]) * t; if (!inPit(x, z) && y <= hill(x) && a[1] > hill(a[0])) { bt = t; n[0] = 0; n[2] = 0; n[1] = x < -1100 ? 0.64f : 1.0f; break; } }
    if (bt > 1) return 0;
    for (int q = 0; q < 3; ++q) h[q] = a[q] + (b[q] - a[q]) * bt; return 1;
}
static float gapTo(const Box* w, const float* p) { const float x = p[0] < w->lo[0] ? w->lo[0] - p[0] : p[0] > w->hi[0] ? p[0] - w->hi[0] : 0, z = p[2] < w->lo[2] ? w->lo[2] - p[2] : p[2] > w->hi[2] ? p[2] - w->hi[2] : 0; return sqrtf(x * x + z * z); }
static int bad(const float p[3]) {   // a body (radius 50 cm) in something, over the pit, past the wall or on the hill?
    if (p[0] > 400 || p[0] < -1100 || fabsf(p[1]) > 2 || (p[0] < 350 && p[2] < -350 && p[2] > -950)) return 1;
    for (int k = 0; k < 3; ++k) if (gapTo(&W[k], p) < 50.0f) return 2 + k;
    return 0;
}
int main(void) {
    const float pl[3] = {-300, 0, 2500}, want[3] = {0, 0, 0}; const float one[1][3] = {{0, 0, 100}};
    int full = 0;
    for (uint32_t s = 1; s <= 200; ++s) { float busy[16][3]; int nb = 0;   // 7 spawns from ONE known sample (the 23:24 case)
        for (int k = 0; k < 7; ++k) { float o[3]; const int r = ScPick(ray, one, 1, (const float (*)[3])busy, nb, pl, want, SC_GAP, -1000, 1500, s * 977u + k * 131u, o); if (r != 2) break; CK(!bad(o)); CK(ScGap(o, (const float (*)[3])busy, nb, SC_GAP)); CK(ScD2(o, pl) >= SC_PLAYER * SC_PLAYER); memcpy(busy[nb++], o, 12); }
        CK(nb >= 4); full += nb == 7; }
    printf("scatter_test: 7 of 7 placed in %d of 200 runs\n", full); CK(full > 100);
    { float o[3]; const float s2[3][3] = {{0, 0, 0}, {100, 0, 0}, {300, 0, 0}}, b2[1][3] = {{0, 0, 0}}; const float far_[3] = {9000, 0, 0};   // no line test: the nearest sample with the gap
      CK(ScPick(0, s2, 3, b2, 1, far_, want, SC_GAP, -1000, 1500, 5, o) == 1 && o[0] == 300); CK(ScPick(0, s2, 2, b2, 1, far_, want, SC_GAP, -1000, 1500, 5, o) == 0); CK(ScPick(ray, s2, 0, b2, 1, far_, want, SC_GAP, -1000, 1500, 5, o) == 0); }
    { float o[3]; const float up[1][3] = {{0, 300, 100}}; CK(ScPick(ray, up, 1, 0, 0, pl, want, SC_GAP, -1000, 1500, 5, o) == 1 && o[1] == 300); }   // the line test does not find the ground we know: not trusted
    {   // 2026-12-22: crows on a roof (height 480) next to soldiers on the ground (0): nobody goes up, however close the roof samples are to the plan
      const float s4[4][3] = {{0, 480, 0}, {120, 480, 90}, {-60, 480, -80}, {-900, 0, 300}}; float busy[16][3]; int nb = 0;
      for (uint32_t k = 0; k < 7; ++k) { float o[3]; const int r = ScPick(ray, s4, 4, (const float (*)[3])busy, nb, pl, want, SC_GAP, -350, 200, k * 7919u + 3u, o); if (!r) break; CK(o[1] < 100 && !bad(o) && ScGap(o, (const float (*)[3])busy, nb, SC_GAP)); memcpy(busy[nb++], o, 12); }
      CK(nb >= 4); float o[3]; CK(ScPick(ray, s4, 3, 0, 0, pl, want, SC_GAP, -350, 200, 5, o) == 0); }   // only roof samples: wait
    if (!fails) printf("scatter_test: all ok\n"); return fails ? 1 : 0;
}

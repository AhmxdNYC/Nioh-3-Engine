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
// flat ground at 0, a layer of it 4 m up from x 1000 on, and nothing below that layer from x 2000 on
static int rayL(const float a[3], const float b[3], int wide, float hit[3], float nrm[3]) { (void)wide; const float x = (a[0] + b[0]) / 2; int ok = 0; float by = 0; const int down = a[1] > b[1];
    for (int k = 0; k < 2; ++k) { const float y = k ? 400.0f : 0.0f; if (k ? x < 1000.0f : x > 2000.0f) continue; if ((a[1] - y) * (b[1] - y) > 0 || a[1] == b[1]) continue; if (!ok || (down ? y > by : y < by)) { ok = 1; by = y; } }
    if (!ok) return 0; hit[0] = x; hit[1] = by; hit[2] = (a[2] + b[2]) / 2; nrm[0] = nrm[2] = 0; nrm[1] = 1; return 1; }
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
    {   // the first wave of an ambush: straight in front of the camera, one after the other, also while you run
      for (int run = 0; run < 2; ++run) for (int y = -60; y <= 60; y += 15) { const float c[3] = {-300, 0, 2500}; float busy[8][3]; int nb = 0;
          for (int k = 0; k < 4; ++k) { int t = 0, r; float o[3]; while ((r = ScFrontStep(ray, c, (float)y - 30.0f, 20.0f * ((float)k - 1.5f), 700.0f, 0, run ? 280.0f : 0, (const float (*)[3])busy, nb, &t, o)) < 0) {} if (r != 1) continue;
              float d = atan2f(o[0] - c[0], o[2] - c[2]) * 57.2957795f - ((float)y - 30.0f); while (d < -180) d += 360; while (d > 180) d -= 360; const float l = sqrtf(ScD2(o, c)); CK(fabsf(d) <= SC_CONE + 0.5f && l >= 499.0f && l <= 1250.0f && !bad(o) && ScGap(o, (const float (*)[3])busy, nb, SC_GAP)); memcpy(busy[nb++], o, 12); }
          CK(nb >= 3); }
      { const float c[3] = {200, 0, 2500}; int t = 0, r; float o[3]; while ((r = ScFrontStep(ray, c, 90.0f, 0, 700.0f, 0, 0, 0, 0, &t, o)) < 0) {} CK(r == 0); }   // a wall 2 m in front of you: nowhere
      { const float c[3] = {0, 0, 200}; int t = 0, r, n = 0; float o[3]; while ((r = ScFrontStep(ray, c, 180.0f, 0, 700.0f, 0, 0, 0, 0, &t, o)) < 0) ++n; CK(r == 0 || !bad(o)); CK(n <= 44); } }   // a pit
    {   // popin.h: the plan lies 20 m beyond the ground we know, and nobody within 50 m of you: reached on foot, never through the wall, over the pit or up the hill
      const float s1[2][3] = {{-300, 0, 1000}, {0, 0, 1200}}, far_[3] = {-300, 0, 3000}, you[3] = {-300, 0, -2200}; float busy[8][3]; int nb = 0, n = 0; g_sc_far = 1; g_sc_pmin = 5000.0f;
      for (uint32_t k = 0; k < 6; ++k) { float o[3]; const int r = ScPick(ray, s1, 2, (const float (*)[3])busy, nb, you, far_, SC_GAP, -350, 200, k * 7919u + 3u, o); if (r != 2) break; ++n; CK(!bad(o) && sqrtf(ScD2(o, you)) >= 4999.0f && sqrtf(ScD2(o, far_)) <= 1001.0f && ScGap(o, (const float (*)[3])busy, nb, SC_GAP)); memcpy(busy[nb++], o, 12); }
      CK(n >= 4); { const float beyond[3] = {2000, 0, 1000}, y2[3] = {-4000, 0, 1000}; float o[3]; CK(ScPick(ray, s1, 2, 0, 0, y2, beyond, SC_GAP, -350, 200, 5, o) == 0); }   // the wall stands between
      g_sc_far = 0; g_sc_pmin = SC_PLAYER; }
    {   // clip_tick.h: below the ground, in it, or fine
      const float open[3] = {0, 0, 0}, cave[3] = {1500, 0, 0}, under[3] = {2500, 100, 0}, on[3] = {2500, 400, 0}, sunk[3] = {0, -80, 0}, air[3] = {0, 900, 0}, step[3] = {0, -40, 0};
      CK(!ScUnder(rayL, open) && ScUnder(rayL, cave) && ScUnder(rayL, under) && !ScUnder(rayL, on)); CK(ScBelow(rayL, open) == 0 && ScBelow(rayL, cave) == 0 && ScBelow(rayL, under) == 2 && ScBelow(rayL, on) == 0 && ScBelow(rayL, sunk) == 1 && ScBelow(rayL, air) == 0 && ScBelow(rayL, step) == 0);
      const float c[3] = {600, 0, 0}; int t = 0, r, in = 0, n = 0; float o[3]; g_sc_open = 1; for (int y = 0; y < 360; y += 30) { t = 0; while ((r = ScFrontStep(rayL, c, (float)y, 0, 900.0f, 0, 0, 0, 0, &t, o)) < 0) {} if (r == 1) { ++n; in += o[0] > 1000; } } CK(n >= 8 && !in);   // out in the open: nobody under the layer
      g_sc_open = 0; n = in = 0; for (int y = 60; y < 121; y += 30) { t = 0; while ((r = ScFrontStep(rayL, c, (float)y, 0, 900.0f, 0, 0, 0, 0, &t, o)) < 0) {} if (r == 1) { ++n; in += o[0] > 1000; } } CK(in); }   // you are in there too: allowed
    if (!fails) printf("scatter_test: all ok\n"); return fails ? 1 : 0;
}

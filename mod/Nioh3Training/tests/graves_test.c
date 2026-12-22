// graves_test.c - grave groups, the chance and the spot among the graves (graves.h), in a small made-up world: floor at 0 with a pit, a crate and a wall
#define RX_PURE_ONLY
#include <stdio.h>
#include "../src/graves.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
typedef struct { float lo[3], hi[3]; } Box;
static const Box W[] = {{{600, -50, -5000}, {640, 400, 5000}}, {{-500, 0, -150}, {-300, 120, 50}}};   // wall, crate
static int inPit(float x, float z) { return z < -500 && x < 550; }
static int ray(const float a[3], const float b[3], int wide, float h[3], float n[3]) {
    (void)wide; float bt = 2;
    for (int k = 0; k < 2; ++k) { float t0 = 0, t1 = 1; int ax = -1, ok = 1;
        for (int q = 0; q < 3 && ok; ++q) { const float dd = b[q] - a[q]; if (fabsf(dd) < 1e-4f) { if (a[q] < W[k].lo[q] || a[q] > W[k].hi[q]) ok = 0; continue; }
            float u = (W[k].lo[q] - a[q]) / dd, v = (W[k].hi[q] - a[q]) / dd; if (u > v) { const float s = u; u = v; v = s; } if (u > t0) { t0 = u; ax = q; } if (v < t1) t1 = v; if (t0 > t1) ok = 0; }
        if (ok && ax >= 0 && t0 < bt) { bt = t0; n[0] = n[1] = n[2] = 0; n[ax] = 1; } }
    if (a[1] > 0 && b[1] < 0) { const float t = a[1] / (a[1] - b[1]), x = a[0] + (b[0] - a[0]) * t, z = a[2] + (b[2] - a[2]) * t; if (t < bt && !inPit(x, z)) { bt = t; n[0] = n[2] = 0; n[1] = 1; } }
    if (bt > 1) return 0;
    for (int q = 0; q < 3; ++q) h[q] = a[q] + (b[q] - a[q]) * bt; return 1;
}
static float gapTo(const Box* w, const float* p) { const float x = p[0] < w->lo[0] ? w->lo[0] - p[0] : p[0] > w->hi[0] ? p[0] - w->hi[0] : 0, z = p[2] < w->lo[2] ? w->lo[2] - p[2] : p[2] > w->hi[2] ? p[2] - w->hi[2] : 0; return sqrtf(x * x + z * z); }
int main(void) {
    CK(GvChance(4, 5, 15, 10, 45) == 0 && GvChance(5, 5, 15, 10, 45) == 15 && GvChance(6, 5, 15, 10, 45) == 25 && GvChance(7, 5, 15, 10, 45) == 35 && GvChance(8, 5, 15, 10, 45) == 45 && GvChance(20, 5, 15, 10, 45) == 45);
    CK(GvRed(1) && GvRed(20) && !GvRed(21) && !GvRed(0) && !GvRed(33)); CK(GvBiwaKey(58874) && !GvBiwaKey(58875));
    {   // 5 around the origin, 4 far away, one 6 m up on a roof: the group is the 5
        const float p[10][3] = {{0, 0, 0}, {400, 0, 0}, {-400, 0, 300}, {0, 0, 700}, {200, 50, -300}, {9000, 0, 0}, {9300, 0, 0}, {9000, 0, 400}, {9200, 0, 300}, {100, 600, 100}}; uint8_t u[10] = {0}; float c[3];
        CK(GvGroup(p, u, 10, 1000, c) == 5 && fabsf(c[0]) < 1000 && fabsf(c[2]) < 1000); for (int i = 0; i < 5; ++i) u[i] = 1; CK(GvGroup(p, u, 10, 1000, c) == 4 && c[0] > 8500); for (int i = 0; i < 10; ++i) u[i] = 1; CK(GvGroup(p, u, 10, 1000, c) == 0); CK(GvGroup(p, u, 0, 1000, c) == 0); }
    {   // the real graves of 2026-12-22 10:32 (CH02_WORLD_SENGOKU04): 6 of these 9 stand in one 10 m circle, no single grave has more than 4 others within 10 m
        const float p[9][3] = {{295191, 10652, 248374}, {294790, 10688, 248092}, {294891, 10646, 247682}, {296699, 10688, 247204}, {295834, 10662, 248052}, {294809, 10630, 247274}, {296116, 10648, 248336}, {303897, 9988, 241060}, {302847, 9968, 247722}}; uint8_t u[9] = {0}; float c[3];
        CK(GvGroup(p, u, 9, 1000, c) == 6); int k = 0; for (int i = 0; i < 9; ++i) k += GvIn(p[i], c, 1000); CK(k == 6); }
    {   // his spot: tested ground, off the graves, in the group, never in the pit / crate / wall
        const float g[5][3] = {{0, 0, 0}, {350, 0, 100}, {-200, 0, 500}, {100, 0, 800}, {-600, 0, 300}}, pl[3] = {0, 0, 4000}; int ok = 0;
        for (uint32_t s = 1; s <= 300; ++s) { float o[3]; if (!GvSpot(ray, g, 5, 0, 0, pl, s, o)) continue; ++ok; float nd = 1e9f; for (int i = 0; i < 5; ++i) { const float d = sqrtf(ScD2(o, g[i])); if (d < nd) nd = d; }
            CK(nd >= 120 && nd <= 900 && fabsf(o[1]) < 2 && !inPit(o[0], o[2]) && gapTo(&W[0], o) > 50 && gapTo(&W[1], o) > 50 && o[0] < 600); }
        printf("graves_test: a spot in %d of 300 tries\n", ok); CK(ok > 200);
        float o[3]; CK(!GvSpot(0, g, 5, 0, 0, pl, 7, o));   // no line test: no Biwa
        const float air[5][3] = {{0, 900, 0}, {300, 900, 0}, {0, 900, 300}, {300, 900, 300}, {150, 900, 150}}; CK(!GvSpot(ray, air, 5, 0, 0, pl, 7, o));   // no ground under the graves
        const float pit[5][3] = {{0, 0, -900}, {300, 0, -900}, {0, 0, -1200}, {300, 0, -1200}, {150, 0, -1000}}; CK(!GvSpot(ray, pit, 5, 0, 0, pl, 7, o)); }
    printf(fails ? "graves_test: %d FAILED\n" : "graves_test: ALL OK\n", fails); return fails != 0;
}

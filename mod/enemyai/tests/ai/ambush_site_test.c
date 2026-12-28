// ambush_site_test.c - which ground does for an ambush (ai/ambush_site.h), in made-up worlds.
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
#include "../../ai/ambush_site.h"
static int fails, world;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
// 0 flat, 1 gentle slope (10 %), 2 steep (30 %: 7 m of height over the place), 3 a wall 5 m to the east, 4 a cliff 6 m to the north, 5 a cave with a low roof, 6 a corridor 5 m wide, 7 a pillar at 6 m, 8 a hole in the middle of nowhere 10 m west
static float H(float x, float z) { return world == 1 ? x * 0.10f : world == 2 ? x * 0.30f : world == 4 && z > 600 ? -900.0f : world == 8 && x < -950 && x > -1100 && fabsf(z) < 100 ? -500.0f : 0.0f; }
static int Solid(float x, float y, float z) { return (world == 3 && x > 500 && x < 560) || (world == 5 && y > 200) || (world == 6 && fabsf(x) > 250 && fabsf(x) < 330) || (world == 7 && fabsf(x) < 60 && fabsf(z - 600) < 60) || y < H(x, z); }
static int Ray(const float a[3], const float b[3], int wide, float h[3], float n[3]) {
    (void)wide; const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2]; const int N = (int)(sqrtf(dx * dx + dy * dy + dz * dz) / 5.0f) + 1; if (Solid(a[0], a[1], a[2])) return 0;
    for (int i = 1; i <= N; ++i) { const float t = (float)i / (float)N, x = a[0] + dx * t, y = a[1] + dy * t, z = a[2] + dz * t; if (!Solid(x, y, z)) continue; h[0] = x; h[2] = z; h[1] = H(x, z); const float gx = (H(x + 5, z) - H(x - 5, z)) / 10; n[0] = -gx; n[2] = 0; n[1] = y <= H(x, z) + 6 ? 1.0f / sqrtf(1 + gx * gx) : 0.0f; return 1; }
    return 0; }
static float wet = -1e30f; static int Water(const float p[3], float* y) { *y = wet; (void)p; return wet > -1e29f; }   // a flat lake at that height
static AsSite Look(int w) { world = w; AsSite s = {0, 0, 0, 1e30f, -1e30f}; const float c[3] = {0, 0, 0}; for (int k = 0; k < AS_DIRS; ++k) AsDir(Ray, c, k, &s); return s; }
int main(void) {
    static const int want[9] = {1, 1, 0, 1, 1, 0, 1, 1, 1};   // a wall or a cliff on one side, a pillar, a hole leave room enough (2026-12-23 20:12)
    for (int w = 0; w < 9; ++w) { const AsSite s = Look(w); printf("world %d: 8 m %d, 12 m %d, height %.0f cm -> %d\n", w, s.near_, s.far_, s.near_ ? s.hi - s.lo : 0, AsGood(&s)); if (AsGood(&s) != want[w]) { printf("FAIL world %d\n", w); ++fails; } }
    { const AsSite s = Look(0); CK(s.near_ == 8 && s.far_ == 8); }
    g_as_water = Water; { const AsSite s = Look(0); CK(AsGood(&s) && !s.wet); } wet = 30; { const AsSite s = Look(0); CK(AsGood(&s)); } wet = 60; { const AsSite s = Look(0); CK(!AsGood(&s) && s.wet == 8); }   // no water, a puddle, a lake bed
    wet = -10; { const AsSite s = Look(1); CK(s.wet >= 2 && s.near_ >= 4 && s.near_ + s.wet <= 8); } wet = -1e30f;   // a shore: the lower half of a slope lies under water
    { const AsSite s = Look(3); CK(!AsFront(&s, 90.0f) && !AsFront(&s, 100.0f) && AsFront(&s, -90.0f) && AsFront(&s, 270.0f) && AsFront(&s, 180.0f) && AsFront(&s, 3.0f)); }   // the wall is in the east: not while you look at it
    { const AsSite s = Look(4); CK(!AsFront(&s, 0.0f) && AsFront(&s, 180.0f) && AsFront(&s, 90.0f)); }
    { const AsSite s = Look(6); CK(AsTight(&s) && AsFront(&s, 0.0f) && AsFront(&s, 180.0f) && AsFront(&s, 40.0f) && !AsFront(&s, 90.0f)); const AsSite f = Look(0); CK(!AsTight(&f)); }   // a corridor: along it, not at its walls (2026-12-28)
    CK(AsPlaced(304923, 243219, 0x96) < 100.0f && AsPlaced(304923, 243219, 0xEA) > 6000.0f && AsPlaced(900000, 900000, 0x96) > 6000.0f);   // the gaki pair: on its own map only
    printf(fails ? "ambush_site_test: %d FAILED\n" : "ambush_site_test: OK\n", fails); return fails != 0;
}

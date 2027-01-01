// enemy_spot_test.c - training/enemies/enemy_spot.h: where spawned enemies stand, in a made-up world: a floor with a wall, a cliff, a ditch.
#include <stdio.h>
#define ES_PURE_ONLY
#include "../../training/enemies/enemy_spot.h"
static int bad, s_wallz = 100000, s_edge = 100000, s_hole, s_low;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++bad; } } while (0)
static float Floor(float x, float z) { (void)x; return z > (float)s_edge ? -5000.0f : s_low && z > 300 ? -100.0f : 0.0f; }
static int Ray(const float a[3], const float b[3], float h[3], float n[3]) {
    if (a[0] == b[0] && a[2] == b[2]) { const float f = Floor(a[0], a[2]); if (s_hole || f > a[1] || f < b[1]) return 0; h[0] = a[0]; h[1] = f; h[2] = a[2]; n[0] = n[2] = 0; n[1] = 1; return 1; }
    const float w = (float)s_wallz; if ((a[2] - w) * (b[2] - w) > 0) return 0;
    h[0] = a[0]; h[1] = a[1]; h[2] = w; n[0] = n[1] = 0; n[2] = 1; return 1;
}
static int Apart(float (*p)[3], int n) { for (int i = 0; i < n; ++i) for (int k = 0; k < i; ++k) if (hypotf(p[i][0] - p[k][0], p[i][2] - p[k][2]) < ES_GAP - 0.1f) return 0; return 1; }
int main(void) {
    const float pl[3] = {0, 0, 0}; float o[5][3]; int n;
    n = EsSpots(Ray, pl, 0, 1, 1, o); CHECK(n == 1 && fabsf(o[0][0]) < 1 && fabsf(o[0][2] - 650) < 1 && o[0][1] == 0);          // straight ahead
    n = EsSpots(Ray, pl, 1, 0, 1, o); CHECK(n == 1 && fabsf(o[0][0] - 650) < 1 && fabsf(o[0][2]) < 1);
    n = EsSpots(Ray, pl, 0, 1, 5, o); CHECK(n == 5 && Apart(o, 5)); for (int i = 0; i < n; ++i) CHECK(o[i][2] > 0);                 // five, all in front
    s_wallz = 400; n = EsSpots(Ray, pl, 0, 1, 5, o); CHECK(n == 5 && Apart(o, 5)); for (int i = 0; i < n; ++i) CHECK(o[i][2] < 400);   // nobody behind or in a wall
    s_wallz = 100000; s_edge = 400; n = EsSpots(Ray, pl, 0, 1, 5, o); CHECK(n == 5); for (int i = 0; i < n; ++i) CHECK(o[i][2] < 400 && o[i][1] == 0);   // nor over a cliff
    s_edge = 100000; s_low = 1; n = EsSpots(Ray, pl, 0, 1, 5, o); for (int i = 0; i < n; ++i) CHECK(o[i][2] <= 301 && o[i][1] == 0);   // nor down a step of 1 m
    s_low = 0; s_hole = 1; CHECK(EsSpots(Ray, pl, 0, 1, 5, o) == 0);
    printf("enemy_spot_test: %d failed\n", bad); return bad != 0;
}

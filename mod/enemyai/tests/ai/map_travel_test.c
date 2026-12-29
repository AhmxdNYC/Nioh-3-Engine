// map_travel_test.c - ai/map_travel.h, pure part: map cursor -> place, which mark, the shrine, who may, the spot beside the boss.
#define RX_PURE_ONLY 1
#include <stdio.h>
#include <stdlib.h>
#include "../../ai/elite.h"
#include "../../ai/ambush_site.h"
#include "../../ai/field_boss.h"
#include "../../ai/field_map.h"
#include "../../ai/map_travel.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
// worlds for the line test: flat at 0; with a wall, a hole, water or a roof
static int g_world;
static float Floor(float x, float z) { if (g_world == 2) return z > 1500 ? -9000.0f : 0; return g_world == 5 ? 0.1f * x : 0; }   // 2 = a drop on the +z side, 5 = a slope
static int Ray(const float* a, const float* b, int f, float* h, float* n) {
    (void)f; if (g_world == 9) return 0;
    if (g_world == 1 && (a[2] - 2000) * (b[2] - 2000) < 0) { const float t = (2000 - a[2]) / (b[2] - a[2]), y = a[1] + (b[1] - a[1]) * t; if (y < 600) { h[0] = a[0] + (b[0] - a[0]) * t; h[1] = y; h[2] = 2000; n[0] = n[1] = 0; n[2] = a[2] < 2000 ? -1.0f : 1.0f; return 1; } }   // 1 = a wall
    if (a[1] <= b[1]) return 0;
    if (g_world == 3 && fabsf(a[0]) < 400 && fabsf(a[2]) < 400 && a[1] > 1000 && b[1] < 1000) { h[0] = a[0]; h[1] = 1000; h[2] = a[2]; n[0] = n[2] = 0; n[1] = 1; return 1; }   // 3 = a roof 8 x 8 m, 10 m up
    const float ya = a[1] - Floor(a[0], a[2]), yb = b[1] - Floor(b[0], b[2]); if (ya < 0 || yb > 0) return 0; const float t = ya / (ya - yb); h[0] = a[0] + (b[0] - a[0]) * t; h[1] = a[1] + (b[1] - a[1]) * t; h[2] = a[2] + (b[2] - a[2]) * t; n[0] = n[2] = 0; n[1] = 1; return 1; }
static float D(const float* a, const float* b) { return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[2] - b[2]) * (a[2] - b[2])); }
int main(void) {
    FmView w = {204800, 204800, 2000, 2000, 100, -50, 102400, 102400}; float u, v, x, z; int seen = 0;
    for (int i = 0; i < FB_ALL; ++i) { const FbRow* r = FbR(i); FmSpot(&w, r->at[0][0], r->at[0][2], &u, &v); (void)MtPlace(&w, u, v, &x, &z); CK(fabsf(x - r->at[0][0]) < 5 && fabsf(z - r->at[0][2]) < 5); ++seen; }   // every boss there and back
    CK(seen == FB_ALL && MtPlace(&w, 100, -50, &x, &z) && !MtPlace(&w, 1200, 0, &x, &z)); w.sx = 0; CK(!MtPlace(&w, 0, 0, &x, &z));
    const float sp[3][2] = {{0, 0}, {40, 0}, {1e6f, 1e6f}}; CK(MtNear(sp, 3, 5, 5) == 0 && MtNear(sp, 3, 25, 0) == 1 && MtNear(sp, 3, 0, 31) == -1 && MtNear(sp, 3, 200, 200) == -1);
    CK(fabsf(MtBack("north")) < 0.1f && fabsf(MtBack("south")) > 179 && fabsf(MtBack("east") + 90) < 0.1f && fabsf(MtBack("west") - 90) < 0.1f && fabsf(MtBack("north-east") + 45) < 0.1f);   // he is north (-z) of the shrine: back = +z
    const float o[3] = {0, 0, 0}, e[3] = {100, 0, 0}; CK(fabsf(MtYaw(o, e) - 90) < 0.1f);
    MtShrine s[4] = {{1, {0, 0, 0}, 1}, {2, {5000, 0, 0}, 0}, {3, {5200, 900, 0}, 1}, {4, {90000, 0, 0}, 1}}; const float t[3] = {5000, 0, 100};
    CK(MtShrineOf(s, 4, t, 1) == 1 && MtShrineOf(s, 0, t, 1) == -1); s[0].open = s[1].open = s[2].open = s[3].open = 0; CK(MtShrineOf(s, 4, t, 1) == 1); s[1].at[1] = 3000; CK(MtShrineOf(s, 4, t, 1) == 2 && MtShrineOf(s, 4, t, 0) == 1);
    CK(!MtNo(0)); for (int b = 0; b < 9; ++b) CK(MtNo(1 << b) != 0); CK(!strcmp(MtNo(MT_COOP | MT_SHUT), "not in co-op"));
    CK(!MtOurs(0, 0, 0, 1) && !MtOurs(1, 1, 0, 1) && !MtOurs(1, 1, MT_COOP, 1) && MtOurs(1, 0, 0, 1) == 1 && MtOurs(1, 0, 0, 0) == 2); for (int b = 0; b < 9; ++b) CK(MtOurs(1, 0, 1 << b, 1) == 3);   // the map's confirm
    float p[3]; for (g_world = 0; g_world < 6; ++g_world) { if (g_world == 4) continue; const int k = MtBeside(Ray, o, 0, p); CK(k == 1); const float d = D(p, o); CK(d > 2800 && d < 4500 && fabsf(p[1] - Floor(p[0], p[2])) < 5); if (g_world == 1) CK(p[2] < 2000); if (g_world == 2) CK(p[2] < 1500); if (!g_world) CK(p[2] > 3900); }
    g_world = 9; CK(!MtBeside(Ray, o, 0, p) && !MtDry(Ray, o, p) && !MtFeet(Ray, o));
    g_world = 0; const float a[3] = {700, 0, 700}; CK(MtDry(Ray, a, p) == 1 && D(p, a) < 1 && MtFeet(Ray, a)); g_world = 3; const float r[3] = {0, 1000, 0}; CK(MtDry(Ray, r, p) && fabsf(p[1]) < 5);   // the game put you on the roof: down
    g_world = 2; const float h[3] = {0, 0, 1000}; CK(MtDry(Ray, h, p) && p[1] > -100);
    if (!fails) puts("map_travel_test: ok"); return fails != 0;
}

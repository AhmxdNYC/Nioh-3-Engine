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
static int g_world; static float g_wall = 2000;
static float g_edge = 1500, g_floor; static float Floor(float x, float z) { if (g_world == 6) return g_floor; if (g_world == 2) return z > g_edge ? -9000.0f : 0; return g_world == 5 ? 0.1f * x : 0; }   // 2 = a drop on the +z side, 5 = a slope
static int Ray(const float* a, const float* b, int f, float* h, float* n) {
    (void)f; if (g_world == 9) return 0;
    if (g_world == 1 && (a[2] - g_wall) * (b[2] - g_wall) < 0) { const float t = (g_wall - a[2]) / (b[2] - a[2]), y = a[1] + (b[1] - a[1]) * t; if (y < 600) { h[0] = a[0] + (b[0] - a[0]) * t; h[1] = y; h[2] = g_wall; n[0] = n[1] = 0; n[2] = a[2] < g_wall ? -1.0f : 1.0f; return 1; } }   // 1 = a wall
    if (a[1] <= b[1]) return 0;
    if (g_world == 3 && fabsf(a[0]) < 400 && fabsf(a[2]) < 400 && a[1] > 1000 && b[1] < 1000) { h[0] = a[0]; h[1] = 1000; h[2] = a[2]; n[0] = n[2] = 0; n[1] = 1; return 1; }   // 3 = a roof 8 x 8 m, 10 m up
    const float ya = a[1] - Floor(a[0], a[2]), yb = b[1] - Floor(b[0], b[2]); if (ya < 0 || yb > 0) return 0; const float t = ya / (ya - yb); h[0] = a[0] + (b[0] - a[0]) * t; h[1] = a[1] + (b[1] - a[1]) * t; h[2] = a[2] + (b[2] - a[2]) * t; n[0] = n[2] = 0; n[1] = 1; return 1; }
static float D(const float* a, const float* b) { return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[2] - b[2]) * (a[2] - b[2])); }
int main(void) {
    FmView w = {204800, 204800, 2000, 2000, 100, -50, 102400, 102400}; float u, v, x, z; int seen = 0;
    for (int i = 0; i < FB_ALL; ++i) { const FbRow* r = FbR(i); FmSpot(&w, r->at[0][0], r->at[0][2], &u, &v); (void)MtPlace(&w, u, v, &x, &z); CK(fabsf(x - r->at[0][0]) < 5 && fabsf(z - r->at[0][2]) < 5); ++seen; }   // every boss there and back
    CK(seen == FB_ALL && MtPlace(&w, 100, -50, &x, &z) && !MtPlace(&w, 1200, 0, &x, &z)); w.sx = 0; CK(!MtPlace(&w, 0, 0, &x, &z));
    const float sp[3][2] = {{0, 0}, {40, 0}, {1e6f, 1e6f}}; CK(MtNear(sp, 3, 5, 5, MT_SNAP) == 0 && MtNear(sp, 3, 25, 0, MT_SNAP) == 1 && MtNear(sp, 3, 0, 31, MT_SNAP) == -1 && MtNear(sp, 3, 200, 200, MT_SNAP) == -1 && MtNear(sp, 3, 0, 25, MT_POINT) == -1 && MtNear(sp, 3, 0, 15, MT_POINT) == 0);
    CK(MtMeans(0, 5, 0) && MtMeans(0, 19, 1e6f) && !MtMeans(0, 21, 1e6f) && !MtMeans(1, 5, 0) && MtMeans(1, 0, 5) && MtMeans(1, 3, 3) && !MtMeans(1, 1e6f, 0));   // the confirm button: our mark, unless a shrine is nearer; no mark = the game's own
    CK(fabsf(MtBack("north")) < 0.1f && fabsf(MtBack("south")) > 179 && fabsf(MtBack("east") + 90) < 0.1f && fabsf(MtBack("west") - 90) < 0.1f && fabsf(MtBack("north-east") + 45) < 0.1f);   // he is north (-z) of the shrine: back = +z
    const float o[3] = {0, 0, 0}, e[3] = {100, 0, 0}; CK(fabsf(MtYaw(o, e) - 90) < 0.1f);
    MtShrine s[4] = {{1, {0, 0, 0}, 1}, {2, {5000, 0, 0}, 0}, {3, {5200, 900, 0}, 1}, {4, {90000, 0, 0}, 1}}; const float t[3] = {5000, 0, 100};
    CK(MtShrineOf(s, 4, t, 1) == 1 && MtShrineOf(s, 0, t, 1) == -1); s[0].open = s[1].open = s[2].open = s[3].open = 0; CK(MtShrineOf(s, 4, t, 1) == 1); s[1].at[1] = 3000; CK(MtShrineOf(s, 4, t, 1) == 2 && MtShrineOf(s, 4, t, 0) == 1);
    CK(!MtNo(0)); for (int b = 0; b < 9; ++b) CK(MtNo(1 << b) != 0); CK(!strcmp(MtNo(MT_COOP | MT_SHUT), "not in co-op"));
    CK(!MtOurs(0, 0, 0, 1) && !MtOurs(1, 1, 0, 1) && !MtOurs(1, 1, MT_COOP, 1) && MtOurs(1, 0, 0, 1) == 1 && MtOurs(1, 0, 0, 0) == 2); for (int b = 0; b < 9; ++b) CK(MtOurs(1, 0, 1 << b, 1) == 3);   // the map's confirm
    float p[3]; for (g_world = 0; g_world < 6; ++g_world) { if (g_world == 4) continue; const int k = MtBeside(Ray, o, 0, p); CK(k == 1); const float d = D(p, o); CK(d > 1000 && d < 2100 && fabsf(p[1] - Floor(p[0], p[2])) < 5); if (g_world == 1) CK(p[2] < 2000); if (g_world == 2) CK(p[2] < 1500); if (!g_world) CK(p[2] > 1400); }
    for (g_wall = 400; g_wall < 1500; g_wall += 300) { g_world = 1; const int k = MtBeside(Ray, o, 0, p); CK(k == 1 && p[2] < g_wall - 20 && D(p, o) > 1000); } g_wall = 2000;   // a wall between: on his side of it, never in it or behind it
    for (g_edge = 500; g_edge < 1500; g_edge += 250) { g_world = 2; CK(MtBeside(Ray, o, 0, p) == 1 && p[2] < g_edge && fabsf(p[1]) < 5 && D(p, o) > 1000); } g_edge = 1500;   // a cliff: on his ground
    g_world = 0; for (int i = 0; i < FB_ALL; ++i) { const FbRow* r = FbR(i); const float w1[3] = {0, 0, 0}; CK(MtBeside(Ray, w1, r->yaw, p) == 1); const float q[3] = {r->at[0][0] + p[0], 0, r->at[0][2] + p[2]}; for (int a = 1; a < 4; ++a) CK(FbD(q, r->at[a]) > 500); CK(!FbKeep(r, q)); }   // beside every boss of ours: not on his company, not at the place of a boss of the mission
    g_world = 9; CK(!MtBeside(Ray, o, 0, p) && !MtDry(Ray, o, p) && !MtFeet(Ray, o));
    g_world = 0; const float a[3] = {700, 0, 700}; CK(MtDry(Ray, a, p) == 1 && D(p, a) < 1 && MtFeet(Ray, a)); g_world = 3; const float r[3] = {0, 1000, 0}; CK(MtDry(Ray, r, p) && fabsf(p[1]) < 5);   // the game put you on the roof: down
    g_world = 2; const float h[3] = {0, 0, 1000}; CK(MtDry(Ray, h, p) && p[1] > -100);
    // the spots of the walk map, for every boss of the field and of the missions, ours and the swapped ones: taken when the ground is there, the next one when the first is not, none when nothing is loaded or it lies deeper
    for (int i = 0; i < FB_ALL + FB_NSWAP + MB_NSWAP; ++i) { const int n = kFbLand[i].n; for (int k = 0; k < n; ++k) { g_world = 6; g_floor = kFbLand[i].at[k][1]; const int l = MtLand(Ray, i, p); CK(l >= 1 && l <= k + 1 && fabsf(p[1] - g_floor) < 5 && D(p, kFbLand[i].at[l - 1]) < 1); }
        if (n) { g_floor = kFbLand[i].at[0][1] + 100; CK(MtLand(Ray, i, p) == 1); g_floor = kFbLand[i].at[0][1] - 2000; CK(!MtLand(Ray, i, p)); } g_world = 9; CK(!MtLand(Ray, i, p)); }
    // what worked before still does: a shrine of the game's own choice goes the game's way, a locked one ours, in the field and in missions (the same call), another region is refused; the place under the cursor anywhere on a field map; a mark is never taken when a shrine is nearer
    CK(MtOurs(1, 1, 0, 1) == 0 && MtOurs(1, 0, 0, 1) == 1 && MtOurs(1, 0, 0, 0) == 2 && MtOurs(1, 0, MT_BAR, 1) == 3 && MtOurs(0, 0, 0, 1) == 0); w.sx = 204800; for (float a = -45; a <= 45; a += 9) for (float b = -45; b <= 45; b += 9) { CK(MtPlace(&w, 100 + a * 20, -50 + b * 20, &x, &z)); FmSpot(&w, x, z, &u, &v); CK(fabsf(u - 100 - a * 20) < 0.1f && fabsf(v + 50 - b * 20) < 0.1f); }
    CK(!MtMeans(1, 10, 5) && MtMeans(1, 5, 10) && !MtMeans(1, 25, 1e6f) && !MtMeans(0, 1e6f, 1e6f));
    // lava: never the ground of a journey, a dry spot beside it instead; elsewhere the same place is free
    { const float l[3] = {163899, 18112, 143550}; g_world = 6; g_floor = 18112; g_mt_map = 0x96; g_mt_ms = 0xF7F; CK(MtHurts(l) && !MtStand(Ray, l) && (!MtDry(Ray, l, p) || !MtHurts(p)) && (!MtBeside(Ray, l, 0, p) || !MtHurts(p))); g_mt_ms = 0; CK(!MtHurts(l) && MtStand(Ray, l)); }
    if (!fails) puts("map_travel_test: ok"); return fails != 0;
}

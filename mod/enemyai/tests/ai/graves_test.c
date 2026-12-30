// graves_test.c - grave groups, the chance and the spot among the graves (graves.h), in a small made-up world: floor at 0 with a pit, a crate and a wall
#define RX_PURE_ONLY
#include <stdio.h>
#include "../../ai/graves.h"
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
    CK(GvChance(4, 5, 15, 17, 65) == 0 && GvChance(5, 5, 15, 17, 65) == 15 && GvChance(6, 5, 15, 17, 65) == 32 && GvChance(7, 5, 15, 17, 65) == 49 && GvChance(8, 5, 15, 17, 65) == 65 && GvChance(20, 5, 15, 17, 65) == 65);
    CK(GvChance(1, 2, 15, 10, 65) == 0 && GvChance(2, 2, 15, 10, 65) == 15 && GvChance(4, 2, 15, 10, 65) == 35 && GvChance(5, 2, 15, 10, 65) == 45 && GvChance(7, 2, 15, 10, 65) == 65 && GvChance(20, 2, 15, 10, 65) == 65);   // the numbers of 2026-12-30
    CK(GvNeed(1, 2) == 1 && GvNeed(1, 3) == 2 && GvNeed(1, 6) == 3 && GvNeed(2, 5) == 1);
    CK(GvRed(1) && GvRed(20) && !GvRed(21) && !GvRed(0) && !GvRed(33)); CK(GvBiwaKey(58874) && !GvBiwaKey(58875));
    {   // 5 around the origin, 4 far away, one 6 m up on a roof: the group is the 5
        const float p[10][3] = {{0, 0, 0}, {400, 0, 0}, {-400, 0, 300}, {0, 0, 700}, {200, 50, -300}, {9000, 0, 0}, {9300, 0, 0}, {9000, 0, 400}, {9200, 0, 300}, {100, 600, 100}}; uint8_t u[10] = {0}; float c[3];
        CK(GvGroup(p, u, 10, 1000, c) == 5 && fabsf(c[0]) < 1000 && fabsf(c[2]) < 1000); for (int i = 0; i < 5; ++i) u[i] = 1; CK(GvGroup(p, u, 10, 1000, c) == 4 && c[0] > 8500); for (int i = 0; i < 10; ++i) u[i] = 1; CK(GvGroup(p, u, 10, 1000, c) == 0); CK(GvGroup(p, u, 0, 1000, c) == 0); }
    // 4 within 10 m, or 5 within 20 m, whichever comes first (user 2026-12-23)
    { const float a[7][3] = {{0, 0, 0}, {600, 0, 0}, {0, 0, 600}, {600, 0, 600}, {50000, 0, 0}, {51900, 0, 0}, {50900, 0, 900}}; uint8_t u[7] = {0}; float c[3]; int k = 0; CK(GvNextGroup(a, u, 7, 4, 1000, 5, 2000, c, &k) == 1 && k == 4 && c[0] < 1000); for (int i = 0; i < 4; ++i) u[i] = 1; CK(GvNextGroup(a, u, 7, 4, 1000, 5, 2000, c, &k) == 0);
      const float b[5][3] = {{0, 0, 0}, {3800, 0, 0}, {1900, 0, 1800}, {1900, 0, -1800}, {1900, 0, 0}}; uint8_t v[5] = {0}; CK(GvNextGroup(b, v, 5, 4, 1000, 5, 2000, c, &k) == 2 && k == 5); CK(GvNextGroup(b, v, 5, 4, 1000, 0, 2000, c, &k) == 0 && GvNextGroup(b, v, 4, 4, 1000, 5, 2000, c, &k) == 0); }
    {   // the real graves of 2026-12-22 10:32 (CH02_WORLD_SENGOKU04): 6 of these 9 stand in one 10 m circle, no single grave has more than 4 others within 10 m
        const float p[9][3] = {{295191, 10652, 248374}, {294790, 10688, 248092}, {294891, 10646, 247682}, {296699, 10688, 247204}, {295834, 10662, 248052}, {294809, 10630, 247274}, {296116, 10648, 248336}, {303897, 9988, 241060}, {302847, 9968, 247722}}; uint8_t u[9] = {0}; float c[3];
        CK(GvGroup(p, u, 9, 1000, c) == 6); int k = 0; for (int i = 0; i < 9; ++i) k += GvIn(p[i], c, 1000); CK(k == 6); }
    {   // no Biwa in or near a boss arena (user 2026-12-22 11:11): the start of every story / side mission / duel fight of the arena table, and 25 m around it
        static const float f[111][4] = {{11591, 20979, 103190, 0xEA}, {11874, 20979, 102995, 0xEA}, {12315, 20980, 103110, 0xEA}, {12318, 20979, 102700, 0xEA}, {12555, 20998, 102606, 0xEA}, {19311, 15144, 98387, 0xEA}, {22362, 12392, 26009, 0xEA}, {22954, 12401, 25814, 0xEA}, {25093, 11422, 89258, 0xEA}, {28885, 12048, 68588, 0xEA}, {38423, 15296, 122506, 0xEA}, {56549, 10004, 51766, 0xEA}, {57815, 10020, 37168, 0xEA}, {68452, 10396, 143336, 0xEA}, {72921, 10502, 139678, 0xEA}, {74493, 15173, 124442, 0xEA}, {75426, 1262, 39489, 0x39}, {75426, 1262, 39489, 0xDF}, {75839, 3685, 54982, 0xDF}, {76121, 1270, 38381, 0xDF}, {76162, 3560, 55677, 0xDF}, {76599, 1269, 37570, 0xDF}, {79335, 16759, 113430, 0xD8}, {79970, 3521, 54072, 0x59}, {83636, 20011, 124386, 0xEA}, {87945, 3489, 66989, 0x59}, {89848, 35280, 127383, 0xD8}, {90505, 35270, 128180, 0xD8}, {91024, 33206, 82130, 0x59}, {116553, 29802, 218341, 0xE0}, {116553, 30135, 218341, 0xE0}, {123245, 22395, 249074, 0xE0}, {123268, 22390, 248830, 0xE0}, {132642, 6454, 227057, 0x96}, {139484, 24384, 202280, 0xE0}, {145760, 11300, 239615, 0xB1}, {154087, 6159, 242017, 0x96}, {159879, 20101, 221296, 0xE0}, {160646, 11418, 180094, 0x35}, {160879, 11396, 179768, 0x35}, {160886, 11409, 180046, 0x35}, {161940, 11384, 180940, 0x35}, {162548, 16771, 149573, 0x96}, {163307, 15890, 162511, 0x96}, {169386, 19421, 134520, 0x96}, {169667, 19421, 134589, 0x96}, {171624, 17823, 148104, 0x96}, {174461, 11567, 177318, 0x35}, {174476, 11418, 176675, 0x35}, {174511, 11418, 176858, 0x35}, {175941, 8256, 152969, 0x35}, {176965, 14458, 178991, 0xEA}, {177517, 16769, 226238, 0xE0}, {178570, 16752, 179661, 0xEA}, {178794, 5365, 263550, 0xE0}, {179059, 5362, 263688, 0xE0}, {180675, 12383, 179365, 0xEA}, {180758, 23844, 217417, 0xE0}, {181133, 28310, 139609, 0xE0}, {181182, 28305, 140145, 0xE0}, {181655, 8636, 205335, 0x35}, {184800, 7300, 260460, 0xB1}, {189511, 6767, 118323, 0x35}, {190826, 7943, 197081, 0x96}, {191532, 11492, 199322, 0x96}, {191681, 11429, 199518, 0x96}, {194729, 7038, 235611, 0x35}, {196672, 11886, 249158, 0x96}, {197214, 22500, 99453, 0x96}, {198049, 5498, 283319, 0x96}, {198137, 5509, 283571, 0x96}, {198824, 16551, 224915, 0x96}, {200027, 3000, 124800, 0x8E}, {200173, 2971, 124409, 0x8E}, {201824, 3019, 216927, 0x35}, {204630, 12393, 236640, 0x96}, {204719, 12393, 236547, 0x96}, {204749, 12393, 236322, 0x96}, {204760, 12393, 236124, 0x96}, {204802, 12393, 236165, 0x96}, {205700, 4190, 302760, 0x96}, {207487, 15558, 136889, 0x96}, {207594, 6029, 142970, 0x8E}, {207698, 6034, 143132, 0x8E}, {215666, 28805, 275465, 0xE0}, {216991, 15002, 218472, 0xB1}, {219004, 13627, 269679, 0xB1}, {220519, 10763, 248250, 0xB1}, {220853, 9592, 178132, 0x35}, {221005, 9549, 178130, 0x35}, {221299, 9582, 178181, 0x35}, {223235, 21616, 265947, 0xE0}, {223401, 21614, 265944, 0xE0}, {223747, 10747, 194764, 0xB1}, {228751, 33001, 269913, 0xE0}, {231615, 7955, 212020, 0x35}, {238868, 11646, 229625, 0xB1}, {241286, 14027, 112933, 0x35}, {248075, 23872, 96015, 0x35}, {248364, 23897, 95632, 0x35}, {249363, 10136, 251949, 0x96}, {249857, 23608, 79884, 0x59}, {250051, 23595, 79483, 0x59}, {262205, 12411, 233233, 0xB1}, {262208, 12411, 232682, 0xB1}, {285045, 17151, 178711, 0x96}, {286866, 23357, 104632, 0x96}, {295338, 16316, 124574, 0x96}, {297862, 20713, 112447, 0x96}, {335411, 10105, 206734, 0x4B}, {336153, 10107, 206736, 0x4B}};   // x y z map
        for (int i = 0; i < 111; ++i) for (int k = 0; k < 9; ++k) { const float q[3] = {f[i][0] + (k ? 2500 * cosf(k * 0.7854f) : 0), f[i][1], f[i][2] + (k ? 2500 * sinf(k * 0.7854f) : 0)}; if (GvArena(q, 4000, (int)f[i][3]) < 0 || GvArena(q, 4000, 0) < 0) { printf("FAIL fight %d k %d\n", i, k); ++fails; } }
        // the open field groups he is meant for stay free: the group of 6 beside the roaming boss (CH02_WORLD_SENGOKU04), and the other graves of that day
        const float o[5][3] = {{295312, 10675, 248072}, {287634, 10662, 245767}, {290227, 9896, 239504}, {307455, 10616, 258612}, {313051, 9966, 264877}}; for (int i = 0; i < 5; ++i) CK(GvArena(o[i], 4000, 0x96) == -1);
        // another floor 90 m higher is not the arena
        int nz = 0; for (int i = 0; i < AZ_N; ++i) { const float q[3] = {kArenaZone[i].x, kArenaZone[i].y + 9000, kArenaZone[i].z}; nz += GvArena(q, 0, 0) == i; } CK(nz == 0); }
    {   // his spot: tested ground, off the graves, in the group, never in the pit / crate / wall
        const float g[5][3] = {{0, 0, 0}, {350, 0, 100}, {-200, 0, 500}, {100, 0, 800}, {-600, 0, 300}}, pl[3] = {0, 0, 4000}; int ok = 0;
        for (uint32_t s = 1; s <= 300; ++s) { float o[3]; if (!GvSpot(ray, g, 5, 0, 0, pl, s, 3, o)) continue; ++ok; float nd = 1e9f; for (int i = 0; i < 5; ++i) { const float d = sqrtf(ScD2(o, g[i])); if (d < nd) nd = d; }
            CK(nd >= 120 && nd <= 900 && fabsf(o[1]) < 2 && !inPit(o[0], o[2]) && gapTo(&W[0], o) > 50 && gapTo(&W[1], o) > 50 && o[0] < 600); }
        printf("graves_test: a spot in %d of 300 tries\n", ok); CK(ok > 200);
        {   // pairs and threes (2026-12-30): 3 m and 19 m apart
            const float a[2][3] = {{0, 0, 300}, {300, 0, 300}}, b[2][3] = {{-1300, 0, 400}, {500, 0, 400}}; int na = 0, nb = 0, old = 0;
            for (uint32_t s = 1; s <= 300; ++s) { float o[3]; na += GvSpot(ray, a, 2, 0, 0, pl, s, GvNeed(1, 2), o); nb += GvSpot(ray, b, 2, 0, 0, pl, s, GvNeed(1, 2), o); old += GvSpot(ray, b, 2, 0, 0, pl, s, 3, o); }
            printf("graves_test: pairs, a spot in %d and %d of 300 tries (with the old rule %d)\n", na, nb, old); CK(na > 200 && nb > 200); }
        float o[3]; CK(!GvSpot(0, g, 5, 0, 0, pl, 7, 3, o));   // no line test: no Biwa
        const float air[5][3] = {{0, 900, 0}, {300, 900, 0}, {0, 900, 300}, {300, 900, 300}, {150, 900, 150}}; CK(!GvSpot(ray, air, 5, 0, 0, pl, 7, 3, o));   // no ground under the graves
        const float pit[5][3] = {{0, 0, -900}, {300, 0, -900}, {0, 0, -1200}, {300, 0, -1200}, {150, 0, -1000}}; CK(!GvSpot(ray, pit, 5, 0, 0, pl, 7, 3, o)); }
    printf(fails ? "graves_test: %d FAILED\n" : "graves_test: ALL OK\n", fails); return fails != 0;
}

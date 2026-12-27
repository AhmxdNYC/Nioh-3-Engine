// unstick_test.c - unstick.h in a made-up world of boxes. gcc -O1 -I. tests/ai/unstick_test.c -lm
#define RX_PURE_ONLY
#include <stdio.h>
#include <stdlib.h>
#include "../../ai/unstick.h"
static int fails, n; static long rays;
#define CK(c, ...) do { ++n; if (!(c)) { printf("FAIL line %d: %s ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); ++fails; } } while (0)
typedef struct { float x0, z0, x1, z1, h; } Box; static Box B[64]; static int nb; static int hole;
static float Fl(float x, float z) { if (hole && z > 150 && z < 250 && x > -400 && x < 100) return -900; for (int i = 0; i < nb; ++i) if (x > B[i].x0 && x < B[i].x1 && z > B[i].z0 && z < B[i].z1) return B[i].h; return 0; }
static int Ray(const float a[3], const float b[3], int wide, float h[3], float nr[3]) { (void)wide; ++rays;
    if (fabsf(a[0] - b[0]) < 1 && fabsf(a[2] - b[2]) < 1) { const float f = Fl(a[0], a[2]); if ((a[1] - f) * (b[1] - f) > 0) return 0; h[0] = a[0]; h[1] = f; h[2] = a[2]; nr[0] = nr[2] = 0; nr[1] = 1; return 1; }
    const int m = (int)(hypotf(a[0] - b[0], a[2] - b[2]) / 4) + 1; for (int i = 0; i <= m; ++i) { const float q = (float)i / m, x = a[0] + (b[0] - a[0]) * q, y = a[1] + (b[1] - a[1]) * q, z = a[2] + (b[2] - a[2]) * q; if (y < Fl(x, z)) { h[0] = x; h[1] = y; h[2] = z; nr[0] = nr[1] = 0; nr[2] = 1; return 1; } } return 0; }
static void Add(float x0, float z0, float x1, float z1, float h) { const Box b = {x0, z0, x1, z1, h}; B[nb++] = b; }
static UsJob j; static int steps, most;
static int Go(float gx, float gz, float r, const UsBlk* bl, int k) { const float a[3] = {0, 0, 0}, g[3] = {gx, 0, gz}; UsStart(&j, a, g, r, bl, k); int s; steps = 0; most = 0; do { const int b = j.rays; s = UsStep(&j, Ray, 0, 60); if (j.rays - b > most) most = j.rays - b; ++steps; } while (!s && steps < 2000); if (s < 0 && j.cell == US_CELL) { UsStart(&j, a, g, r, bl, k); j.cell = US_FINE; do { s = UsStep(&j, Ray, 0, 60); ++steps; } while (!s && steps < 4000); } return s; }
static int Legal(float r) { float p[3] = {0, 0, 0}; for (int i = 0; i < j.n; ++i) { const float* q = j.pt[i]; const int m = (int)(hypotf(q[0] - p[0], q[2] - p[2]) / 5) + 1; for (int k = 0; k <= m; ++k) { const float t = (float)k / m, x = p[0] + (q[0] - p[0]) * t, z = p[2] + (q[2] - p[2]) * t; if (fabsf(Fl(x, z)) > 45 || UsBlocked(&j, x * 1.0001f, z)) return 0; } memcpy(p, q, 12); } (void)r; return 1; }
static float Len(void) { float s = 0, x = 0, z = 0; for (int i = 0; i < j.n; ++i) { s += hypotf(j.pt[i][0] - x, j.pt[i][2] - z); x = j.pt[i][0]; z = j.pt[i][2]; } return s; }
int main(void) {
    #define SAY(name) printf("%-34s %s, %d points, %.1f m, %d line tests in %d steps\n", name, s > 0 ? "way" : "none", j.n, Len() / 100, j.rays, steps)
    int s; Add(-150, 60, 150, 90, 300); s = Go(0, 900, 40, 0, 0); SAY("a wall 3 m wide"); CK(s == 1 && Legal(40) && Len() < 700, "%d", s); CK(j.pt[j.n - 1][2] > 200, "behind it");
    nb = 0; Add(-600, 60, 80, 90, 300); Add(200, 60, 700, 90, 300); s = Go(-100, 700, 40, 0, 0); SAY("a door 1.2 m wide beside him"); CK(s == 1 && Legal(40), "%d", s);
    s = Go(-100, 700, 75, 0, 0); SAY("the same, somebody 1.5 m wide"); CK(s == -1 || Legal(75), "%d", s);
    { int miss = 0; for (int q = -60; q < 60; q += 3) { nb = 0; Add(-900, 60, 60 + q, 90, 300); Add(190 + q, 60, 900, 90, 300); s = Go(-100, 700, 40, 0, 0); miss += s != 1 || !Legal(40); } printf("a door 1.3 m wide, 40 places: %d not found\n", miss); CK(!miss, "%d", miss); }
    nb = 0; Add(-900, 60, 900, 90, 300); s = Go(0, 700, 40, 0, 0); SAY("a closed door in a long wall"); CK(s == -1, "%d", s);
    nb = 0; Add(-200, 100, 200, 130, 300); Add(-200, -200, -170, 130, 300); Add(170, -200, 200, 130, 300); s = Go(0, 900, 40, 0, 0); SAY("out of a dead end, back first"); CK(s == 1 && Legal(40), "%d", s);
    nb = 0; Add(-60, 80, 60, 200, 90); s = Go(0, 600, 40, 0, 0); SAY("a cart"); CK(s == 1 && Legal(40) && Len() < 560, "%d", s);
    nb = 0; { const UsBlk b[1] = {{0, 76, 36, 65, 0}}; s = Go(0, 600, 40, b, 1); SAY("something the line test misses"); CK(s == 1 && Legal(40) && j.n > 1, "%d", s); }
    { UsBlk b[6]; for (int i = 0; i < 6; ++i) { b[i].x = -200.0f + 80 * i; b[i].z = 120; b[i].r = 70; b[i].lx = b[i].lz = 0; } s = Go(0, 700, 40, b, 6); SAY("a row of six others"); CK(s == 1 && Legal(40), "%d", s); }
    hole = 1; s = Go(0, 600, 40, 0, 0); SAY("round a hole"); CK(s == 1 && Legal(40), "%d", s); hole = 0;
    // 2026-12-26 22:03: the rope between the stone posts of a shrine, you 0.6 m behind it, he 1 m before it. Five posts, 4.6 m wide
    nb = 0; Add(-230, 90, 230, 110, 130); s = Go(0, 165, 40, 0, 0); SAY("a fence, you right behind it"); CK(s == 1 && Legal(40) && hypotf(j.pt[j.n - 1][0], j.pt[j.n - 1][2] - 165) < 90, "%d", s);
    s = Go(60, 175, 40, 0, 0); SAY("the same, a little to the side"); CK(s == 1 && Legal(40), "%d", s);
    nb = 0; for (int i = -2; i <= 2; ++i) Add(100.0f * i - 15, 90, 100.0f * i + 15, 110, 130); { const UsBlk b[1] = {{0, 100, 36, 215, 0}}; s = Go(0, 165, 40, b, 1); SAY("the same, the line test sees the posts only"); CK(s == 1 && Legal(40) && hypotf(j.pt[j.n - 1][0], j.pt[j.n - 1][2] - 165) < 90, "%d", s); }
    CK(UsBy(165, 0, 0, 0) && UsBy(165, 0, 1, 1) && !UsBy(165, 1, 0, 0) && UsBy(165, 1, 1, 0) && !UsBy(165, 1, 1, 1) && !UsBy(100, 1, 1, 0) && !UsBy(300, 0, 1, 0), "%d", 0); CK(UsPast(600) == 520 && UsPast(160) == 80 && UsPast(100) == 50 && UsPast(60) == 45, "%d", 0); nb = 0;
    s = Go(0, 600, 40, 0, 0); SAY("open ground"); CK(s == 1 && j.n == 1, "%d %d", s, j.n);
    srand(5); int way = 0, bad = 0, worst = 0; double all = 0; for (int q = 0; q < 1500; ++q) { nb = 0; for (int i = 0; i < 14; ++i) { const float x = (float)(rand() % 1100 - 550), z = (float)(rand() % 700 - 150), w = 30.0f + rand() % 200, d = 20.0f + rand() % 120; if (x < 60 && x + w > -60 && z < 60 && z + d > -60) continue; Add(x, z, x + w, z + d, 120 + rand() % 300); } s = Go((float)(rand() % 600 - 300), 800, 40, 0, 0); way += s == 1; if (s == 1 && !Legal(40)) ++bad; if (j.rays > worst) worst = j.rays; all += j.rays; CK(most < 60 + 1400, "%d", most); }
    CK(!bad && way > 1200, "%d bad, %d ways", bad, way); printf("1500 random places: %d ways, %d through something, %.0f line tests on average, %d at most\n%d checks, %d failed\n", way, bad, all / 1500, worst, n, fails); return fails != 0; }

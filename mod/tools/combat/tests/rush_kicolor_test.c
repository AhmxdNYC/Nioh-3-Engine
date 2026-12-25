// Boss Rush: the heat on the boss Ki bar (rush_kicolor_calc.h: may it show, is the decision fresh; ki_creep_calc.h: look, movement, vertices).
// Pure, offline:  py -m ziglang cc -target x86_64-windows-gnu tests/rush_kicolor_test.c -o build/rush_kicolor_test.exe && build/rush_kicolor_test.exe
// The bar is drawn here as the graphics card does it (vertex colours run straight between the vertices, bar x tint ^ 0.37, alpha over the game's
// own pixels) from the very vertices the mod writes, and compared with the mock the user picked. Then the movement, and the restore rules.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../rush_speed.h"
#include "../rush_kicolor_calc.h"
static int checks, fails;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
// ---- the mock ("2 Creep", ki2.gif), in its own words: x along the visible fill, heat(base, p); with the deeper colours asked for after the first fights
static const double kHeat[3][3] = {{255, 138, 72}, {255, 100, 24}, {255, 34, 48}};
static void Mock(double p, double u, const double base[3], double o[3]) {
    double k = (u - (1 - p * 1.35)) / 0.35; k = k < 0 ? 0 : k > 1 ? 1 : k; const double q = k * (0.45 + 0.55 * p);
    static const double at[3][2] = {{0.12, 0.36}, {0.36, 0.62}, {0.62, 0.92}}; memcpy(o, base, 3 * sizeof *o);
    for (int i = 0; i < 3; ++i) if (q > at[i][0]) { double t = (q - at[i][0]) / (at[i][1] - at[i][0]); double r[3]; N3KcMix(i ? kHeat[i - 1] : base, kHeat[i], t > 1 ? 1 : t, r); memcpy(o, r, sizeof r); }
}
// ---- the bar as drawn. The strip under the heat is white here (255), so the numbers are the mock's; W pixels wide.
enum { W = 840 };
static void Stock(double x, double o[3]) { static const double l[3] = {189, 196, 240}, r[3] = {161, 176, 189}; for (int i = 0; i < 3; ++i) o[i] = l[i] + (r[i] - l[i]) * x; }
static void Source(uint8_t q[N3KC_QUAD]) {  // the game's fill quad as measured: 881 x 12
    for (int v = 0; v < 4; ++v) { float f[11] = {v & 1 ? 440.5f : -440.5f, v & 2 ? -6.0f : 6.0f, 0, v & 1 ? 0.857f : 0.212f, v & 2 ? 0.120f : 0.0625f, 0, 0, 0, 0, 0, 7}; const uint32_t c = 0xFFFFFFFFu; memcpy(&f[9], &c, 4); memcpy(q + v * N3KC_VERT, f, sizeof f); }
}
static int Draw(double p, double len, double px[W][3]) {  // returns the quads
    N3KcStop s[N3KC_STOPS]; const int n = N3KcStops(p, len, s); uint8_t src[N3KC_QUAD], out[N3KC_QUAD]; Source(src);
    for (int x = 0; x < W; ++x) Stock((x + 0.5) / W, px[x]);
    CHECK(n <= N3KC_STOPS && n != 1); if (n) CHECK(s[n - 1].x == 1);
    float edge = 0;
    for (int i = 0; i + 1 < n; ++i) {
        N3KcQuad(src, &s[i], &s[i + 1], 1, 3, out); float v[4][11]; memcpy(v, out, sizeof v);
        CHECK(v[0][0] <= v[1][0] && v[0][0] == v[2][0] && v[1][0] == v[3][0] && v[0][1] == 6 && v[2][1] == -6 && v[0][10] == 3 && (!i || v[0][0] == edge));  // side by side, no gap, no overlap
        edge = v[1][0]; CHECK(fabs((v[0][3] - 0.212) / 0.645 - (v[0][0] + 440.5) / 881) < 1e-4);                                                           // the texture stays in its place
        const uint8_t *a = (const uint8_t*)&v[0][9], *b = (const uint8_t*)&v[1][9]; CHECK(!memcmp(a, &v[2][9], 4) && !memcmp(b, &v[3][9], 4));
        for (int x = 0; x < W; ++x) {
            const double at = (x + 0.5) / W * 881 - 440.5; if (at < v[0][0] || at >= v[1][0]) continue;
            const double t = (at - v[0][0]) / (v[1][0] - v[0][0]), al = (a[3] + (b[3] - a[3]) * t) / 255;
            for (int k = 0; k < 3; ++k) px[x][k] = px[x][k] * (1 - al) + N3KcSeen(a[k] + (b[k] - a[k]) * t, 255) * al;
        }
    }
    return n ? n - 1 : 0;
}
static void Lab(const double c[3], double o[3]) {
    const double r = N3KcLin(c[0]), g = N3KcLin(c[1]), b = N3KcLin(c[2]); double f[3] = {(0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047, 0.2126 * r + 0.7152 * g + 0.0722 * b, (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883};
    for (int i = 0; i < 3; ++i) f[i] = f[i] > 0.008856 ? cbrt(f[i]) : 7.787 * f[i] + 16.0 / 116;
    o[0] = 116 * f[1] - 16; o[1] = 500 * (f[0] - f[1]); o[2] = 200 * (f[1] - f[2]);
}
static double LabDist(const double a[3], const double b[3]) { double x[3], y[3]; Lab(a, x); Lab(b, y); return sqrt(pow(x[0] - y[0], 2) + pow(x[1] - y[1], 2) + pow(x[2] - y[2], 2)); }
// blue, violet, cyan, green or yellow: more colourful than the bar itself in a hue that is not salmon .. red
static int Wrong(const double c[3], const double stock[3]) {
    double a[3], s[3]; Lab(c, a); Lab(stock, s); const double hue = atan2(a[2], a[1]) * 57.29578;
    return hypot(a[1], a[2]) > hypot(s[1], s[2]) + 1 && !(hue > -10 && hue < 72);
}
static void Look(void) {
    static double px[W][3], was[W][3]; double worst = 0, sum = 0, wp = 0, wl = 0, wx = 0; long seen = 0; int most = 0, wrong = 0; static const double lens[] = {1, 0.92, 0.75, 0.62, 0.5, 0.33, 0.2, 0.1, 0.05};
    for (int l = 0; l < 9; ++l) for (int i = 0; i <= 200; ++i) {
        const double p = i / 200.0, len = lens[l]; const int q = Draw(p, len, px); if (q > most) most = q;
        for (int x = 0; x < (int)(W * len); ++x) {
            double base[3], m[3]; Stock((x + 0.5) / W, base);
            if (Wrong(px[x], base)) ++wrong;
            Mock(p, (x + 0.5) / W / len, base, m); const double d = LabDist(px[x], m); sum += d; ++seen; if (d > worst) { worst = d; wp = p; wl = len; wx = (x + 0.5) / W / len; }
        }
    }
    printf("look: %ld pixels against the mock, difference on average %.2f, at most %.1f (pressure %.2f, length %.2f, at %.2f) (Lab); at most %d quads; %d pixels of a wrong hue\n", seen, sum / (double)seen, worst, wp, wl, wx, most, wrong);
    CHECK(sum / (double)seen < 1.5 && worst < 6 && wrong == 0 && most <= N3KC_STOPS - 1);
    // at rest: nothing at all; at full pressure: all of it red, at any length
    for (double p = 0; p <= 0.06; p += 0.01) CHECK(!N3KcAny(p) && Draw(p, 0.8, px) == 0);
    CHECK(N3KcAny(0.07)); (void)Draw(0.07, 1, px); double b[3]; Stock(1, b); printf("look: just above rest (0.07) the very end differs %.1f from the bar's own\n", LabDist(px[W - 1], b)); CHECK(LabDist(px[W - 1], b) < 12);
    for (int l = 0; l < 9; ++l) { Draw(1, lens[l], px); for (int x = 0; x < W; ++x) CHECK(LabDist(px[x], kHeat[2]) < 2); }
    // more pressure = never less heat, and never a jump (0.002 at a time); what is drawn depends on the pressure alone, so it goes back as it came
    double jump = 0; Draw(0, 0.9, was);
    for (int i = 1; i <= 500; ++i) { Draw(i / 500.0, 0.9, px); for (int x = 0; x < (int)(W * 0.9); ++x) jump = fmax(jump, LabDist(px[x], was[x])); memcpy(was, px, sizeof px); }
    printf("look: 0.002 more pressure changes a pixel by at most %.1f (Lab)\n", jump); CHECK(jump < 5);  // the smallest steps a vertex colour has, in the blue of the orange
    for (double p = 0; p <= 1; p += 0.01) for (double u = 0; u < 1; u += 0.05) CHECK(N3KcHeatAt(p + 0.01, u) >= N3KcHeatAt(p, u) && N3KcHeatAt(p, u + 0.05) >= N3KcHeatAt(p, u));
}
// ---- how much is shown for how hard he presses: parts of the fill, as a player sees them
static void Seen(double p, double* any, double* red) {  // clearly not the bar's own colour / red
    static double px[W][3]; int a = 0, r = 0; Draw(p, 0.8, px); const int n = (int)(W * 0.8);
    for (int x = 0; x < n; ++x) { double b[3]; Stock((x + 0.5) / W, b); a += LabDist(px[x], b) > 25; r += LabDist(px[x], kHeat[2]) < 30; }
    *any = (double)a / n; *red = (double)r / n;
}
static void Levels(void) {
    double a, r, was = 0;
    CHECK(N3KcLook(0) == 0 && N3KcLook(-1) == 0 && N3KcLook(NAN) == 0 && N3KcLook(2) == 1 && N3KcLook(0.001) >= 0.3);
    for (double p = 0.01; p <= 1; p += 0.01) { const double l = N3KcLook(p); CHECK(l >= was); if (p > 0.015) CHECK(l - was < 0.02); was = l; }
    static const struct { double p, a0, a1, r0, r1; const char* n; } k[] = {{0.05, 0.22, 0.4, 0, 0.2, "wave begins"}, {0.15, 0.25, 0.42, 0, 0.25, "calm attack"}, {0.30, 0.35, 0.50, 0, 0.35, "probing"}, {0.55, 0.45, 0.65, 0.15, 0.5, "building"}, {0.85, 0.95, 1, 0.75, 1, "rush"}, {0.95, 1, 1, 0.95, 1, "full rush"}};
    for (int i = 0; i < 6; ++i) { Seen(N3KcLook(k[i].p), &a, &r); printf("level: %-18s pressure %.2f shows heat on %3.0f %% of the fill, red on %3.0f %%\n", k[i].n, k[i].p, a * 100, r * 100); CHECK(a >= k[i].a0 && a <= k[i].a1 && r >= k[i].r0 && r <= k[i].r1); }
}
static double Press(double t) {  // the 12 s fight of the mock
    static const double P[13][2] = {{0, .08}, {2, .12}, {3.2, .4}, {4.4, .6}, {5.0, .85}, {7.0, 1}, {7.5, 1}, {8.4, .28}, {9.1, .22}, {9.6, .8}, {10.6, .95}, {11.3, .4}, {12, .08}}; t = fmod(t, 12);
    for (int i = 0; i < 12; ++i) if (t <= P[i + 1][0]) { double u = (t - P[i][0]) / (P[i + 1][0] - P[i][0]); u = u * u * (3 - 2 * u); return P[i][1] + (P[i + 1][1] - P[i][1]) * u; }
    return 0.08;
}
// ---- the movement at 30 .. 240 frames a second: per second it is the same, a frame never moves more than its share
static void Moves(void) {
    static double px[W][3], was[W][3]; static const int fps[4] = {30, 60, 120, 240}; double full[4], after[4];
    for (int f = 0; f < 4; ++f) {
        const double dt = 1000.0 / fps[f], cap = N3KC_RATE * dt / 1000 + 1e-9, down = N3KC_CLEAR_RATE * dt / 1000 + 1e-9; N3KcMove m; memset(&m, 0, sizeof m); double t = 5000, most = 0, fall = 0, step = 0, late = 0;
        // the pressure jumps 0 -> 1 -> 0 -> 0.6 -> 0.1 and the Ki drops from 90 % to 40 % at one moment
        full[f] = after[f] = -1; Draw(0, 0.9, was);
        for (int i = 0; i < fps[f] * 8; ++i, t += dt) {
            const double s = i / (double)fps[f], want = s < 0.5 ? 0 : s < 2.5 ? 1 : s < 5 ? 0 : s < 6.5 ? 0.6 : 0.1, p0 = m.p, ki = s < 2 ? 0.9 : 0.4;
            const int on = N3KcStep(&m, want, ki, t); if (want > 0) most = fmax(most, fabs(m.p - p0)); else { fall = fmax(fall, p0 - m.p); CHECK(m.p <= p0); }
            if (full[f] < 0 && s >= 0.5 && m.p > 0.97) full[f] = s - 0.5;
            if (after[f] < 0 && s >= 2.5 && !on) after[f] = s - 2.5;
            CHECK(on == N3KcAny(m.p) && m.p >= 0 && m.p <= 1);
            if (on) Draw(m.p, m.len, px); else Draw(0, 1, px);
            for (int x = 0; x < (int)(W * ki); ++x) { const double d = LabDist(px[x], was[x]); if (want > 0) step = fmax(step, d); } memcpy(was, px, sizeof px);
        }
        CHECK(most <= cap && fall <= down); for (int i = 0; i < fps[f] * 3; ++i, t += dt) N3KcStep(&m, 0, 0.4, t); CHECK(m.p == 0);
        // the mock's fight: how far behind it runs
        memset(&m, 0, sizeof m); for (int i = 0; i < fps[f] * 24; ++i, t += dt) { N3KcStep(&m, Press(i / (double)fps[f]), 0.8, t); if (i > fps[f]) late = fmax(late, fabs(m.p - Press(i / (double)fps[f]))); }
        printf("%3d fps: a jump of the pressure takes %.2f s to all red, %.2f s from all red to a clean bar; one frame moves at most %.4f up, %.4f down; worst pixel step %.1f (Lab, %.0f a second); in the mock's fight at most %.2f behind\n", fps[f], full[f], after[f], most, fall, step, step * fps[f], late);
        CHECK(full[f] > 0.5 && full[f] < 1.1 && after[f] >= 0.18 && after[f] <= 0.32 && step < 2600.0 / fps[f] + 4 && late < 0.2);
    }
    for (int f = 1; f < 4; ++f) CHECK(fabs(full[f] - full[0]) < 0.07 && fabs(after[f] - after[0]) < 0.07);  // the same on every PC
    // a hitch: half a second without a frame moves no more than 50 ms would
    N3KcMove m; memset(&m, 0, sizeof m); N3KcStep(&m, 1, 0.9, 1000); CHECK(m.p == 0 && m.len == 0.9); N3KcStep(&m, 1, 0.9, 1500); CHECK(m.p <= N3KC_RATE * 0.05 + 1e-9);
    // time that stands still or runs back, bad values
    const double p0 = m.p; N3KcStep(&m, 1, 0.9, 1500); CHECK(m.p == p0); N3KcStep(&m, 1, 0.9, 900); CHECK(m.p == p0); N3KcStep(&m, NAN, -1, 950); CHECK(m.p >= 0 && m.p <= p0); N3KcStep(&m, 9, 7, 1000); CHECK(m.p <= 1 && m.len <= 1);
    // Ki loss alone: at any steady pressure a hit that takes a third of the bar never jumps; and what is left of the bar is warm to its very end soon after
    double worst = 0, end = 0;
    for (int i = 1; i <= 20; ++i) {
        const double p = i / 20.0; double t = 0; memset(&m, 0, sizeof m); for (; t < 3000; t += 1000.0 / 60) N3KcStep(&m, p, 0.8, t);
        Draw(m.p, m.len, was); for (int k = 0; k < 40; ++k, t += 1000.0 / 60) { N3KcStep(&m, p, 0.5, t); Draw(m.p, m.len, px); for (int x = 0; x < (int)(W * 0.5); ++x) worst = fmax(worst, LabDist(px[x], was[x])); memcpy(was, px, sizeof px); }
        double base[3], mock[3]; Stock(0.5, base); Mock(m.p, 1, base, mock); end = fmax(end, LabDist(px[W / 2 - 1], mock));
    }
    printf("Ki loss of 30 %% of the bar in one hit, steady pressure, 60 fps: worst pixel step %.1f, then the visible end is %.1f from the mock (Lab)\n", worst, end); CHECK(worst < 30 && end < 6);
    // a new bar starts at rest and at its own length
    memset(&m, 0, sizeof m); CHECK(!N3KcStep(&m, 1, 0.3, 77777) && m.p == 0 && m.len == 0.3);
}
int main(void) {
    for (int k = -1; k < 8; ++k) CHECK(N3RkVisual(k, 0) == N3RK_STOCK && N3RkVisual(k, 1) == N3RK_STOCK);  // an announced attack speed changes nothing
    int why = -1;
    for (int k = N3R_NONE; k <= N3R_TEMPO; ++k) CHECK(N3RkWant(1, 1, 1, 500, k, 0, &why) == N3RK_HEAT && why == N3RK_WHY_EVENT);  // whatever the speed, the pressure decides
    CHECK(N3RkWant(0, 1, 1, 500, N3R_FAST, 0, &why) == N3RK_STOCK && why == N3RK_WHY_OFF);
    CHECK(N3RkWant(1, 0, 1, 500, N3R_OD, 0, &why) == N3RK_STOCK && why == N3RK_WHY_NOT_LIVE);   // run over / between bosses / loading
    CHECK(N3RkWant(1, 1, 0, 500, N3R_OD, 0, &why) == N3RK_STOCK && why == N3RK_WHY_NO_PLAYER);  // left / no player
    CHECK(N3RkWant(1, 1, 1, 0, N3R_SLOW, 0, &why) == N3RK_STOCK && why == N3RK_WHY_DEAD);       // dead
    CHECK(N3RkWant(0, 0, 0, 0, N3R_OD, 0, &why) == N3RK_STOCK && why == N3RK_WHY_OFF);          // off wins
    CHECK(N3RkWant(1, 1, 1, 1, N3R_TEMPO, 1, 0) == N3RK_HEAT);                                    // why may be NULL
    // render side: fresh only, Ki-break gold first, bad values stock
    CHECK(N3RkPaint(N3RK_HEAT, 1000, 1000, 0) == N3RK_HEAT && N3RkPaint(N3RK_HEAT, 1000, 1000 + N3RK_STALE_MS, 0) == N3RK_HEAT);
    CHECK(N3RkPaint(N3RK_HEAT, 1000, 1001 + N3RK_STALE_MS, 0) == N3RK_STOCK);  // the tick stopped: stock
    CHECK(N3RK_STALE_MS >= 1000);                                              // a 0.5-0.9 s pump hitch keeps the heat
    CHECK(N3RkPaint(N3RK_HEAT, 1000, 1010, 1) == N3RK_STOCK);                  // the Ki-break gold owns the bar
    CHECK(N3RkPaint(N3RK_HEAT, 0, 10, 0) == N3RK_STOCK && N3RkPaint(7, 1000, 1000, 0) == N3RK_STOCK && N3RkPaint(-1, 1000, 1000, 0) == N3RK_STOCK && N3RkPaint(N3RK_STOCK, 1000, 1000, 0) == N3RK_STOCK);
    CHECK(N3RkPaint(N3RK_HEAT, 0xFFFFFF00u, 0x40u, 0) == N3RK_HEAT);           // GetTickCount wrap
    {   // test12 flicker: the game thread's stamp is GetTickCount() | 1, the render thread may read the same (even) tick or an older one
        CHECK(N3RkPaint(N3RK_HEAT, 1000u | 1u, 1000u, 0) == N3RK_HEAT);       // even tick T: at = T + 1 > now = T (was stock: 0xFFFFFFFF old)
        CHECK(N3RkPaint(N3RK_HEAT, 1016u | 1u, 1000u, 0) == N3RK_HEAT);           // stamped in the next tick after the reader took now
        CHECK(N3RkPaint(N3RK_HEAT, 0x00000001u, 0xFFFFFFF0u, 0) == N3RK_HEAT); // the same across the GetTickCount wrap
        CHECK(N3RkPaint(N3RK_HEAT, 1000u + 1u + N3RK_AHEAD_MS, 1000u, 0) == N3RK_STOCK);  // a stamp far in the future = garbage = stock
        CHECK(N3RkFresh(1001u, 1000u) && !N3RkFresh(0, 1000u) && N3RkFresh(1000u, 1000u + N3RK_STALE_MS) && !N3RkFresh(1000u, 1001u + N3RK_STALE_MS));
        CHECK(N3TickWithin(1000u, 1016u, 250) && N3TickWithin(1250u, 1000u, 250) && !N3TickWithin(1251u, 1000u, 250) && !N3TickWithin(0u, 0x80000000u, 250));
        // the walk buckets, in order
        CHECK(N3RkWalkWhy(1, 0, 1, 1) == N3RK_WALK_PAINTED && N3RkWalkWhy(0, 1, 0, 0) == N3RK_WALK_STALE && N3RkWalkWhy(1, 1, 0, 0) == N3RK_WALK_GOLD
              && N3RkWalkWhy(1, 0, 0, 0) == N3RK_WALK_NO_ROW && N3RkWalkWhy(1, 0, 1, 0) == N3RK_WALK_NO_FILL);
        // A live-like run: GetTickCount in 15.625 ms steps, the game thread stamps at 20 Hz (game ticks at 120 Hz), the UI walks at
        // ~97 fps with jitter. Every frame inside a coloured event must paint. The old unsigned age left ~8-9 % of them stock
        // (measured live 02:54-03:08: 9.3 % of rendered frames never counted as colour walks).
        uint32_t at = 0; int frames = 0, stockNew = 0, stockOld = 0; uint64_t nextGame = 0, nextFrame = 0; uint32_t seed = 12345;
        for (uint64_t us = 0; us < 60000000ull; us += 100) {  // 60 s in 0.1 ms steps
            const uint32_t tick = (uint32_t)(us / 15625ull * 15625ull / 1000ull) + 0x7FFFF000u;  // GetTickCount: 15.6 ms steps, wraps nearby
            if (us >= nextGame) { at = tick | 1u; seed = seed * 1103515245u + 12345u; nextGame = us + 46000 + (seed >> 16) % 8000; }  // RushKiTick (game thread, ~20 Hz)
            if (us >= nextFrame) {                                          // GoldWalk (render thread)
                seed = seed * 1103515245u + 12345u; nextFrame = us + 9000 + (seed >> 16) % 3500;  // 9.0-12.5 ms frames
                ++frames;
                if (N3RkPaint(N3RK_HEAT, at, tick, 0) != N3RK_HEAT) ++stockNew;
                if (!(at && (uint32_t)(tick - at) <= N3RK_STALE_MS)) ++stockOld;  // the test11 rule
            }
        }
        CHECK(frames > 5000 && stockNew == 0);
        CHECK(stockOld * 100 > frames * 4 && stockOld * 100 < frames * 15);  // the old rule reproduces the live miss rate (4-15 %)
        printf("flicker sim: %d frames, stock frames new rule %d, old rule %d (%.1f %%)\n", frames, stockNew, stockOld, 100.0 * stockOld / frames);
    }
    CHECK(!strcmp(N3RkName(N3RK_STOCK), "stock") && strstr(N3RkName(N3RK_HEAT), "heat") && strstr(N3RkWhyName(N3RK_WHY_DEAD), "dead"));
    Look(); Levels(); Moves();
    printf("rush_kicolor_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}

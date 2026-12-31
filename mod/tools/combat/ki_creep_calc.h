// ki_creep_calc.h - Boss Rush: heat creeps over the boss Ki bar as he presses harder (the user's pick, 24 Dec, mock "2 Creep", colours deepened since). Pure C, no game
// access; tests/rush_kicolor_test.c. Glue: combat_kibar.h.
// At rest the bar is the game's own. As the pressure (0 .. 1) rises, heat comes in from the end of the fill towards its start: light orange, orange,
// red, with a soft front about a third of the fill wide; at full pressure all of it is red. It goes back the same way.
// The game's own fill quad is never touched: the heat is a row of quads drawn over it (N3KcStops: the places where the colour bends, N3KcQuad: the
// vertices, cut from the game's quad). The light orange fades in by alpha over the game's own pixels, so any boss's bar colour can be underneath.
#ifndef N3_KI_CREEP_CALC_H
#define N3_KI_CREEP_CALC_H
#include <math.h>
#include <stdint.h>
#include <string.h>
// The game shows bar x tint ^ 0.37 (measured on real screenshots), so a colour needs this vertex tint. A tint of 0 shows 0 and 1 already 13 %:
// never 0, or the colour jumps there; else the nearest shown value.
#define N3KC_GAMMA 0.37
static inline double N3KcSeen(double tint, double bar) { return bar * pow(tint / 255.0, N3KC_GAMMA); }  // what the screen shows (tests)
static inline uint8_t N3KcTint1(double c) {
    if (c >= 255) return 255;
    if (c <= N3KcSeen(1, 255)) return 1;
    const int lo = (int)(255.0 * pow(c / 255.0, 1.0 / N3KC_GAMMA));
    return (uint8_t)(lo < 255 && N3KcSeen(lo + 1, 255) - c < c - N3KcSeen(lo, 255) ? lo + 1 : lo);
}
// ---- the colours: mixed in OKLab, so nothing between them turns grey, brown or yellow
// (24 Dec, after the first fights with it: a pale salmon tip was hard to see on the lavender bar, so it starts deeper and is red sooner)
static const double kN3KcHeat[3][3] = {{255, 138, 72}, {255, 100, 24}, {255, 34, 48}};   // light orange, orange, red
static const double kN3KcAt[4] = {0.12, 0.36, 0.62, 0.92};                               // heat: nothing yet, light orange, orange, red
static inline double N3KcLin(double v) { v /= 255; return v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4); }
static inline double N3KcUnlin(double v) { v = v <= 0 ? 0 : v >= 1 ? 1 : v; return 255 * (v <= 0.0031308 ? v * 12.92 : 1.055 * pow(v, 1 / 2.4) - 0.055); }
static inline void N3KcToOk(const double c[3], double o[3]) {
    const double r = N3KcLin(c[0]), g = N3KcLin(c[1]), b = N3KcLin(c[2]);
    const double l = cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b), m = cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b), s = cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    o[0] = 0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s; o[1] = 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s; o[2] = 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s;
}
static inline void N3KcMix(const double a[3], const double b[3], double t, double out[3]) {
    double x[3], y[3], o[3]; N3KcToOk(a, x); N3KcToOk(b, y);
    for (int i = 0; i < 3; ++i) o[i] = x[i] + (y[i] - x[i]) * t;
    double l = o[0] + 0.3963377774 * o[1] + 0.2158037573 * o[2], m = o[0] - 0.1055613458 * o[1] - 0.0638541728 * o[2], s = o[0] - 0.0894841775 * o[1] - 1.2914855480 * o[2];
    l *= l * l; m *= m * m; s *= s * s;
    out[0] = N3KcUnlin(4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s); out[1] = N3KcUnlin(-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s); out[2] = N3KcUnlin(-0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s);
}
// ---- the shape along the visible fill: u = 0 its start, 1 its end
#define N3KC_FRONT 0.35  /* the soft front, as a part of the fill */
#define N3KC_REACH 1.35  /* 1 + the front: at pressure 1 the last of it is off the start */
// ---- a speed event of the boss (rush_event.h): 0 = none, the colour goes with the pressure as below; else one colour for the whole event, that runs back towards the end of the fill as the
// event runs out, and beats softly in time with his speed (set by combat_kistate.h, read by the same thread)
static int g_n3kcEv; static double g_n3kcBeat = 1;                            // 1 slower, 2 faster, 3 a lot faster; how much of the colour shows now
static const double kN3KcEv[4][3] = {{255, 100, 24}, {92, 188, 255}, {255, 128, 40}, {255, 34, 48}};       // -, ice blue, orange, red
static const double kN3KcHz[4] = {1, 0.7, 1.4, 2.3};                          // beats a second: under three, and never fully out
static inline void N3KcEvent(int kind, double ms) { g_n3kcEv = kind; g_n3kcBeat = kind > 0 && kind < 4 ? 0.84 + 0.16 * sin(ms * 0.0062831853 * kN3KcHz[kind]) : 1; }
// ---- a mark over that (rush_mark.h): 1 = the gap, green; 2 = he left an attack early, purple. One plain colour from the start of the fill to `left` (1 .. 0) of it, the game's own bar behind
// it: it runs out from the end of the fill towards its start. Said anew for each frame (N3KcMark), taken by N3KcStep: not said = none.
static const double kN3KcMark[3][3] = {{0, 0, 0}, {70, 235, 130}, {190, 90, 255}};
#define N3KC_MARK_EDGE 0.008
static int g_n3kcSaid, g_n3kcMark; static double g_n3kcSaidLeft, g_n3kcLeft;
static inline void N3KcMark(int kind, double left) { g_n3kcSaid = (kind == 1 || kind == 2) && left > 0 ? kind : 0; g_n3kcSaidLeft = left > 1 ? 1 : left; }
static inline double N3KcTop(double p) { return g_n3kcEv ? 1 : 0.45 + 0.55 * p; }            // the heat behind the front
static inline double N3KcHeatAt(double p, double u) { double k = (u - 1 + N3KC_REACH * p) / N3KC_FRONT; k = k < 0 ? 0 : k > 1 ? 1 : k; return k * N3KcTop(p); }
static inline double N3KcWhere(double p, double heat) { return 1 - N3KC_REACH * p + N3KC_FRONT * heat / N3KcTop(p); }  // where the front has this heat
typedef struct N3KcStop { double x, a, c[3]; } N3KcStop;                       // x = 0 .. 1 along the whole bar, a = how much of the colour covers the game's own
#define N3KC_STOPS 14
static inline void N3KcHeat(double q, N3KcStop* s) {
    const double* at = kN3KcAt;
    s->a = q <= at[0] ? 0 : q >= at[1] ? 1 : (q - at[0]) / (at[1] - at[0]);
    if (g_n3kcEv) { s->a *= g_n3kcBeat; memcpy(s->c, kN3KcEv[g_n3kcEv & 3], sizeof s->c); return; }
    if (q <= at[1]) memcpy(s->c, kN3KcHeat[0], sizeof s->c);
    else if (q <= at[2]) N3KcMix(kN3KcHeat[0], kN3KcHeat[1], (q - at[1]) / (at[2] - at[1]), s->c);
    else N3KcMix(kN3KcHeat[1], kN3KcHeat[2], q >= at[3] ? 1 : (q - at[2]) / (at[3] - at[2]), s->c);
}
static inline int N3KcAny(double p) { return N3KcHeatAt(p, 1) > kN3KcAt[0]; }  // is there any heat to see
// The stops of pressure p on a fill that is `len` (0 .. 1) of the bar long. Between two stops the colour runs straight. The last one is the bar's own
// end: the game cuts the bar where the Ki ends, so there is never a gap. 0 = nothing to draw.
static inline int N3KcStops(double p, double len, N3KcStop s[N3KC_STOPS]) {
    static const double knots[] = {0.18, 0.24, 0.30, 0.36, 0.42, 0.49, 0.55, 0.62, 0.70, 0.80, 0.92};
    if (g_n3kcMark && len > 0) {
        const double x = g_n3kcLeft * len, to = x + N3KC_MARK_EDGE * len; int k = 0;
        for (int i = 0; i < 4; ++i) { memcpy(s[i].c, kN3KcMark[g_n3kcMark], sizeof s[i].c); s[i].a = i < 2; }
        s[0].x = 0; s[1].x = 1; if (g_n3kcLeft >= 0.995 || x >= 0.999) return 2;   // all of it
        s[1].x = x; k = 2; s[k++].x = to < 1 ? to : 1; if (to < 1) s[k++].x = 1;
        return k;
    }
    if (!N3KcAny(p) || !(len > 0)) return 0;
    double first = N3KcWhere(p, kN3KcAt[0]), end = N3KcWhere(p, N3KcTop(p)); int n = 0;
    if (first < 0) first = 0;
    if (end > 1) end = 1;
    if (end > first) {
        N3KcHeat(N3KcHeatAt(p, first), &s[n]); s[n++].x = first * len;
        for (int i = 0; i < (int)(sizeof knots / sizeof *knots); ++i) {
            const double u = knots[i] < N3KcTop(p) ? N3KcWhere(p, knots[i]) : 2;
            if (u > first + 1e-4 && u < end - 1e-4) { N3KcHeat(knots[i], &s[n]); s[n++].x = u * len; }
        }
    } else end = 0;  // the front is off the start: one colour
    N3KcHeat(N3KcHeatAt(p, end), &s[n]); s[n++].x = end * len;
    if (s[n - 1].x < 1) { s[n] = s[n - 1]; s[n++].x = 1; }
    return n;
}
// ---- how much to show (0 .. 1, the p of the shape above) for how hard he presses while a wave runs. His pressure starts low and is seldom near 1; the
// bar has to say more: a clean bar = the player's slow time, go; heat = careful. So any attack of a wave is hot at the end of the fill, building covers
// about half of it, a rush all of it in red. Press 0 = nothing (slow time, a Ki break, no fight).
static inline double N3KcLook(double press) {
    static const double x[6] = {0, 0.15, 0.35, 0.55, 0.85, 0.95}, y[6] = {0.30, 0.34, 0.42, 0.52, 0.90, 1};
    if (!(press > 0)) return 0;
    if (g_n3kcEv) return press > 1 ? 1 : press;                             // how much of the event is left
    for (int i = 1; i < 6; ++i) if (press < x[i]) return y[i - 1] + (y[i] - y[i - 1]) * (press - x[i - 1]) / (x[i] - x[i - 1]);
    return 1;
}
// ---- the movement: what the bar shows follows that, never faster than this, and never jumps after a hitch
#define N3KC_RATE 1.8       /* per second: the whole way takes at least 0.55 s */
#define N3KC_FOLLOW_MS 80.0
#define N3KC_CLEAR_RATE 4.0  /* with nothing to show the bar is clean soon: slow time is short, and all of it counts */
#define N3KC_CLEAR_MS 25.0
#define N3KC_LEN_MS 90.0    /* the length the heat is measured on follows the Ki, so a big Ki hit does not move the colours at once */
#define N3KC_STEP_MS 50.0
typedef struct N3KcMove { double p, len, at; int on; } N3KcMove;
// now in ms. ki = the visible part of the bar, 0 .. 1 (below 0 = not known). Returns 1 = there is heat to draw.
static inline int N3KcStep(N3KcMove* m, double pressure, double ki, double now) {
    double dt = m->on ? now - m->at : 0; dt = dt < 0 ? 0 : dt > N3KC_STEP_MS ? N3KC_STEP_MS : dt;
    const double want = pressure > 0 ? pressure > 1 ? 1 : pressure : 0, most = (g_n3kcEv ? 6.0 : want > 0 ? N3KC_RATE : N3KC_CLEAR_RATE) * dt / 1000, full = ki < 0 ? 1 : ki < 0.02 ? 0.02 : ki > 1 ? 1 : ki;
    double d = (want - m->p) * (1 - exp(-dt / (want > 0 && !g_n3kcEv ? N3KC_FOLLOW_MS : N3KC_CLEAR_MS))); d = d > most ? most : d < -most ? -most : d;
    if (!m->on || !N3KcAny(m->p)) m->len = full;                               // nothing to see yet: start at the right length
    else m->len += (full - m->len) * (1 - exp(-dt / N3KC_LEN_MS));
    m->p += d; if (want == 0 && m->p < 1e-4) m->p = 0;
    m->at = now; m->on = 1; g_n3kcMark = g_n3kcSaid; g_n3kcLeft = g_n3kcSaidLeft; g_n3kcSaid = 0;   // the heat goes on underneath, so it is there at once afterwards
    return g_n3kcMark || N3KcAny(m->p);
}
// ---- the vertices: the game's quad is 4 x 11 floats (x y z, three u v pairs, RGBA, quad number), left / right / left / right
#define N3KC_VERT 0x2C
#define N3KC_QUAD (4 * N3KC_VERT)
static inline void N3KcQuad(const uint8_t src[N3KC_QUAD], const N3KcStop* a, const N3KcStop* b, float opacity, float number, uint8_t out[N3KC_QUAD]) {
    for (int v = 0; v < 4; ++v) {
        float l[11], r[11], o[11]; memcpy(l, src + (v & 2) * N3KC_VERT, sizeof l); memcpy(r, src + ((v & 2) + 1) * N3KC_VERT, sizeof r);
        const N3KcStop* s = v & 1 ? b : a;
        for (int i = 0; i < 9; ++i) o[i] = (float)(l[i] + (r[i] - l[i]) * s->x);
        const double al = ((const uint8_t*)&l[9])[3], ar = ((const uint8_t*)&r[9])[3], alpha = (al + (ar - al) * s->x) * s->a * opacity;
        uint8_t c[4] = {N3KcTint1(s->c[0]), N3KcTint1(s->c[1]), N3KcTint1(s->c[2]), (uint8_t)(alpha <= 0 ? 0 : alpha >= 255 ? 255 : alpha + 0.5)};
        memcpy(&o[9], c, 4); o[10] = number; memcpy(out + v * N3KC_VERT, o, sizeof o);
    }
}
#endif

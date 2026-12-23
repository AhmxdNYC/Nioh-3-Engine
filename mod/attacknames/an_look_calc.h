// an_look_calc.h - the settings' ranges, and where the lines go for a window size (pure; tests/an_calc_test.c).
#ifndef N3_AN_LOOK_CALC_H
#define N3_AN_LOOK_CALC_H
#include <stdint.h>
#include "../common/picture_geom.h"
#include "an_list_calc.h"

typedef struct { const char* key; int def, lo, hi, step, back; } AoSpec;  // back 1 = a value outside the range means the default
enum { AOS_ON, AOS_SIZE, AOS_X, AOS_Y, AOS_LINES, AOS_LIFE, AOS_SHIFT, AOS_N };
static const AoSpec k_ao_spec[AOS_N] = {
    {"On", 0, 0, 1, 1, 0},        // the overlay itself, off until the player turns it on
    {"Size", 26, 16, 36, 2, 0},   // text height in pixels at 1080p, grows with the resolution
    {"X", 790, 0, 950, 10, 1},    // left end of the text column, in 1/1000 of the 16:9 picture
    {"Y", 200, 0, 950, 10, 1},    // top
    {"Lines", 4, 1, AO_MAX, 1, 1},
    {"LifeMs", 8000, 2000, 30000, 1000, 1},  // game time: a pause keeps the list
    {"HotKeyShift", 1, 0, 1, 1, 0},
};
static inline int AoSetting(int i, int v) {
    const AoSpec* s = &k_ao_spec[i];
    if (s->back && (v < s->lo || v > s->hi)) return s->def;
    if (v < s->lo) v = s->lo;
    if (v > s->hi) v = s->hi;
    return i == AOS_SIZE ? s->lo + (v - s->lo) / s->step * s->step : v;
}

#define AO_TEXT_W_EM 19  // the usual text column in text heights
#define AO_SURF_W_EM 30  // the drawing surface: a longer name is pulled left and still ends at the same right edge
typedef struct { int textPx, pitch, padX, padY, bar, w, h, colX, right, minX; } AoLook;
static inline AoLook AoLookFor(int fontPx, int lines, int size) {  // fontPx = BnGeom's, 22 at 1080p
    AoLook k;
    k.textPx = fontPx * size / 22 > 10 ? fontPx * size / 22 : 10;
    k.pitch = k.textPx * 13 / 10; k.padX = k.textPx * 2 / 3; k.padY = k.textPx / 3; k.bar = k.textPx / 9 > 2 ? k.textPx / 9 : 2;
    k.w = k.textPx * AO_SURF_W_EM; k.h = 2 * k.padY + k.pitch * (lines < 1 ? 1 : lines);
    k.right = k.w - k.padX;
    k.colX = k.w - k.textPx * AO_TEXT_W_EM + k.padX;
    k.minX = k.padX / 2 + k.bar + k.padX / 2;
    return k;
}
// where a line nw pixels long starts inside the surface
static inline int AoLineX(const AoLook* k, int nw) { int x = k->colX; if (x + nw > k->right) x = k->right - nw; return x < k->minX ? k->minX : x; }
// top left of the surface in the window: it never leaves the 16:9 picture on the right
static inline void AoPlace(int W, int H, int xPm, int yPm, const AoLook* k, int* ox, int* oy) {
    const BnGeo at = BnGeom(W, H, xPm, yPm), end = BnGeom(W, H, 0, 0);
    int right = at.x - k->padX + k->textPx * AO_TEXT_W_EM;
    if (right > W - end.x - k->textPx / 2) right = W - end.x - k->textPx / 2;
    *ox = right - k->w < 0 ? 0 : right - k->w;
    *oy = at.top;
}
#endif

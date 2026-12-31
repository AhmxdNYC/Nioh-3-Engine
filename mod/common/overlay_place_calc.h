// overlay_place_calc.h - size, position and opacity of an overlay: what the four rows say, how they step, and the maths (pure, C and C++;
// tests/overlay_place_test.c). An overlay declares itself once with an N3OvpSpec; overlay_place.h reads, saves and applies it.
// How to make an overlay: OVERLAYS.md next to this file.
#ifndef N3_OVERLAY_PLACE_CALC_H
#define N3_OVERLAY_PLACE_CALC_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "picture_geom.h"

enum { N3OVP_SIZE, N3OVP_X, N3OVP_Y, N3OVP_OPACITY, N3OVP_N };                 // the rows, in the order they are shown
enum { N3OVP_NEAR = 0, N3OVP_BACK = 1, N3OVP_SNAP = 2 };                    // rule: a value outside the range is the nearest end, or (BACK) the default; SNAP = down to a whole step
enum { N3OVP_PCT, N3OVP_PX1080, N3OVP_MILLE, N3OVP_PLACE_PCT };                // the unit of a value: %, text pixels at 1080p, 1/1000 of the picture, % of the picture
typedef struct { const char* key; int def, lo, hi, step, unit, rule; } N3OvpVal;
typedef struct { const char *sec, *name; N3OvpVal v[N3OVP_N]; } N3OvpSpec;     // name "" = the only overlay of its mod, else what stands before the row's name

// One value each. A key that is in players' files keeps its name, range and meaning.
#define N3OVP_SIZE_PCT(key, def, lo, hi) {key, def, lo, hi, 10, N3OVP_PCT, N3OVP_NEAR}
#define N3OVP_SIZE_PX(key, def, rule) {key, def, 16, 36, 2, N3OVP_PX1080, rule}
#define N3OVP_AT(key, def) {key, def, 0, 950, 10, N3OVP_MILLE, N3OVP_BACK}              // 1/1000 of the 16:9 picture (BnGeom)
#define N3OVP_SEE(key, def) {key, def, 20, 100, 10, N3OVP_PCT, N3OVP_NEAR}
#define N3OVP_DRAWN 92                                                         // % of a text panel's window: what N3StrokeWindow always drew (235 of 255)
// a text panel in the 16:9 picture, 22 px text at 1080p
#define N3OVP_TEXT_PANEL(sec, name, size, x, xDef, y, yDef, opacity) \
    {sec, name, {N3OVP_SIZE_PCT(size, 100, 50, 300), N3OVP_AT(x, xDef), N3OVP_AT(y, yDef), N3OVP_SEE(opacity, N3OVP_DRAWN)}}

static inline int N3OvpTake(const N3OvpVal* s, int v) {  // a value out of the ini
    if (v < s->lo || v > s->hi) return s->rule & N3OVP_BACK ? s->def : v < s->lo ? s->lo : s->hi;
    return s->rule & N3OVP_SNAP ? s->lo + (v - s->lo) / s->step * s->step : v;
}
static inline int N3OvpStep(const N3OvpVal* s, int v, int dir) {  // Left / Right = one step, A (0) = the default; the menu's slider rows do the same (n3manifest.h Step)
    if (!dir) return s->def;
    v += dir < 0 ? -s->step : s->step;
    return v < s->lo ? s->lo : v > s->hi ? s->hi : v;
}
static inline uint8_t N3OvpAlphaOf(int pct) { return (uint8_t)(pct <= 0 ? 0 : pct >= 100 ? 255 : (pct * 255 + 50) / 100); }

// ---- the rows' words
static inline void N3OvpLabel(const N3OvpSpec* s, int i, char* out, size_t n) {
    static const char* const big[N3OVP_N] = {"Size", "Horizontal Position", "Vertical Position", "Opacity"};
    static const char* const small[N3OVP_N] = {"size", "horizontal position", "vertical position", "opacity"};
    if (s->name[0]) snprintf(out, n, "%s: %s", s->name, small[i]); else snprintf(out, n, "%s", big[i]);
}
static inline void N3OvpText(const N3OvpSpec* s, int i, int v, char* out, size_t n) {  // a value on a page a mod draws itself
    const N3OvpVal* k = &s->v[i];
    if (k->unit == N3OVP_PLACE_PCT && v < 0) snprintf(out, n, "Auto");
    else if (k->unit == N3OVP_MILLE) snprintf(out, n, "%d.%d %%", v / 10, v % 10);
    else snprintf(out, n, k->unit == N3OVP_PX1080 ? "%d" : "%d %%", v);
}
static inline void N3OvpHelp(const N3OvpSpec* s, int i, char* out, size_t n) {
    const N3OvpVal* k = &s->v[i];
    if (i == N3OVP_SIZE && k->unit == N3OVP_PX1080) snprintf(out, n, "Text height in pixels at 1080p (scales with screen resolution; %d = default).", k->def);
    else if (i == N3OVP_SIZE) snprintf(out, n, "Overlay size in %s (%d = default).", k->unit == N3OVP_MILLE ? "0.1% screen steps" : "percent", k->def);
    else if (i == N3OVP_OPACITY) snprintf(out, n, k->def == 100 ? "Overlay opacity in percent (100 = fully opaque)." : "Overlay opacity in percent (100 = fully opaque, %d = default).", k->def);
    else snprintf(out, n, "%s position from %s in %s (%d = default).", i == N3OVP_X ? "Horizontal" : "Vertical", i == N3OVP_X ? "left to right" : "top to bottom", k->unit == N3OVP_MILLE ? "0.1% screen steps" : "percent", k->def);
}
// The four rows as they stand in the mod's manifest.ini ("[Row]": the menu's tab and Mod Forge show them), or in mod/settings/catalog.json for a mod that
// draws its own page (json 1: only Mod Forge reads them there). tests/overlay_rows_check.h compares the file with this. Returns the length.
static inline int N3OvpRows(const N3OvpSpec* s, int json, char* out, size_t n) {
    size_t at = 0;
    for (int i = 0; i < N3OVP_N && at < n; ++i) {
        const N3OvpVal* k = &s->v[i];
        char label[64], help[160];
        N3OvpLabel(s, i, label, sizeof label); N3OvpHelp(s, i, help, sizeof help);
        at += (size_t)snprintf(out + at, n - at, json
            ? "%s{\"section\": \"%s\", \"key\": \"%s\", \"label\": \"%s\", \"default\": \"%d\", \"kind\": \"number\", \"lo\": %d, \"hi\": %d, \"step\": %d, \"help\": \"%s\"}"
            : "%s[Row]\nType=slider\nSection=%s\nKey=%s\nLabel=%s\nDefault=%d\nMin=%d\nMax=%d\nStep=%d\nHelp=%s\n",
            !i ? "" : json ? ",\n" : "\n", s->sec, k->key, label, k->def, k->lo, k->hi, k->step, help);
    }
    return (int)at;
}

// ---- where it goes
// BnGeom's place, the text size % of its own; 100 = BnGeom itself.
static inline BnGeo N3OvpGeom(int W, int H, int xPm, int yPm, int size) {
    BnGeo g = BnGeom(W, H, xPm, yPm);
    if (size == 100) return g;
    g.fontPx = (int)((int64_t)g.fontPx * size / 100); if (g.fontPx < 10) g.fontPx = 10;
    g.pitch = g.fontPx + 2;
    return g;
}
// Left (or top) edge of something len long at pos in a window of ext. usual = its length at the default size: made bigger it is pushed back so that it does not
// leave the window, but at the default size nothing moves, wherever the player has put it.
static inline int N3OvpKeep(int pos, int len, int usual, int ext) {
    const int end = pos + usual > ext ? pos + usual : ext;
    if (pos + len > end) pos = end - len;
    return pos < 0 && len > usual ? 0 : pos;
}
#endif

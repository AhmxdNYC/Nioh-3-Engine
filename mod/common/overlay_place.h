// overlay_place.h - an overlay's size, position and opacity as the player set them: read, clamped, applied while the game runs, saved. Static tool header, C and C++.
// OVERLAYS.md says how to use it. The words, ranges and maths: overlay_place_calc.h.
//   static const N3OvpSpec k_place = N3OVP_TEXT_PANEL("MyMod", "", "Size", "X", 830, "Y", 220, "Opacity");
//   static N3Ovp g_place = {&k_place};
//   where the ini is read (start, and when the file changed): N3OvpLoad(&g_place, ini);
//   drawing thread: static LONG seen; if (N3OvpNew(&g_place, &seen)) paint again;   const BnGeo g = N3OvpPanel(&g_place, W, H, MyWidth, lines);   N3OvpAlpha(&g_place)
// One thread loads, any thread reads.
#ifndef N3_OVERLAY_PLACE_H
#define N3_OVERLAY_PLACE_H
#include <windows.h>
#include "overlay_place_calc.h"
#define N3OVP_FN static __attribute__((unused))

typedef struct { const N3OvpSpec* s; volatile LONG v[N3OVP_N]; volatile LONG ver; char ini[MAX_PATH]; } N3Ovp;  // ver 0 = not read yet: the defaults

N3OVP_FN int N3OvpGet(const N3Ovp* o, int i) { return o->ver ? (int)o->v[i] : o->s->v[i].def; }
// Reads the four keys. 1 = something is different now.
N3OVP_FN int N3OvpLoad(N3Ovp* o, const char* ini) {
    int now[N3OVP_N], changed = !o->ver;
    if (o->ini != ini) snprintf(o->ini, sizeof o->ini, "%s", ini);
    for (int i = 0; i < N3OVP_N; ++i) {
        const N3OvpVal* k = &o->s->v[i];
        now[i] = N3OvpTake(k, (int)GetPrivateProfileIntA(o->s->sec, k->key, k->def, ini));
        changed |= now[i] != o->v[i];
    }
    if (!changed) return 0;
    for (int i = 0; i < N3OVP_N; ++i) InterlockedExchange(&o->v[i], now[i]);
    InterlockedIncrement(&o->ver);
    return 1;
}
// A row of a page the mod draws itself: applied at once and saved. Returns the value taken.
N3OVP_FN int N3OvpSet(N3Ovp* o, int i, int v) {
    const N3OvpVal* k = &o->s->v[i];
    char t[16];
    v = v < k->lo ? k->lo : v > k->hi ? k->hi : v;
    for (int j = 0; j < N3OVP_N && !o->ver; ++j) o->v[j] = o->s->v[j].def;
    InterlockedExchange(&o->v[i], v);
    InterlockedIncrement(&o->ver);
    snprintf(t, sizeof t, "%d", v);
    if (o->ini[0]) WritePrivateProfileStringA(o->s->sec, k->key, t, o->ini);
    return v;
}
N3OVP_FN int N3OvpNew(const N3Ovp* o, LONG* seen) { const LONG v = o->ver; if (v == *seen) return 0; *seen = v; return 1; }  // 1 = changed since the last call with this `seen`
N3OVP_FN BYTE N3OvpAlpha(const N3Ovp* o) { return N3OvpAlphaOf(N3OvpGet(o, N3OVP_OPACITY)); }  // for N3StrokeWindowAlpha / a BLENDFUNCTION
// A text panel of `lines` lines, width(fontPx) wide, in the W x H window: its top left, text height and line pitch.
N3OVP_FN BnGeo N3OvpPanel(const N3Ovp* o, int W, int H, int (*width)(int fontPx), int lines) {
    const int x = N3OvpGet(o, N3OVP_X), y = N3OvpGet(o, N3OVP_Y);
    const BnGeo usual = BnGeom(W, H, x, y);
    BnGeo g = N3OvpGeom(W, H, x, y, N3OvpGet(o, N3OVP_SIZE));
    g.x = N3OvpKeep(g.x, width(g.fontPx), width(usual.fontPx), W);
    g.top = N3OvpKeep(g.top, g.pitch * lines, usual.pitch * lines, H);
    return g;
}
#endif

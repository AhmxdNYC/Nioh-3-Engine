// panel_beside.h - a mod's own overlay window (always over the mod menu) stands beside the menu while the menu covers its place, with one line that says so, and goes
// back when the menu closes. Used by every panel that is a window: DPS Meter, Boss HP / Ki numbers, Arts Proficiency, Frame Meter, Negative Ki. A layer of the overlay
// service lies under the menu and needs nothing. No menu, or one that cannot tell its place (before overlay v7 / N3OV_PANEL_MENU): the panel stays.
#pragma once
#include "ef_svc.h"
#include "picture_geom.h"
#include "../shared/gdi_stroke_text.h"
#define N3_BESIDE_NOTE "(its place is under the menu)"
#define N3_BESIDE_SMALL "(its place is under the menu, shown smaller)"
// r = the open menu (x, y, w, h and the size of the picture they are measured in), all 0 = nothing to step aside for.
N3EF_FN void N3MenuPlace(int r[6]) {
    const N3EfFns* f = N3Ef();
    memset(r, 0, 6 * sizeof *r);
    if (f->panel_at && f->panel_at(N3OV_PANEL_MENU, r) != 1) memset(r, 0, 6 * sizeof *r);
}
// Left edge of the panel (x, y, *w, h) in the W x H window. *aside = 1: it is not at its own place, *w has room for the note and the caller adds one line for it.
N3EF_FN int N3PanelBeside(int x, int y, int* w, int h, int W, int H, int fontPx, int* aside) {
    int r[6]; N3MenuPlace(r);
    const int own = BnBesideMenu(x, y, *w, h, r, W, H, fontPx, aside), note = N3StrokeWidth(fontPx) * (int)(sizeof N3_BESIDE_NOTE - 1);
    if (!*aside || *w >= note) return own;
    *w = note;
    return BnBesideMenu(x, y, note, h, r, W, H, fontPx, aside);
}
N3EF_FN void N3BesideNote(HDC dc, int x, int y, int fontPx, const char* note) {
    SetTextColor(dc, RGB(255, 200, 90)); N3StrokeText(dc, x, y, note, (int)strlen(note), fontPx, N3StrokeWidth(fontPx));
}

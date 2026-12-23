// an_draw.h - draws the list in the Style Meter's text look (common/style_text.h: Georgia bold italic, black drop shadow), one weight
// thinner than its pop-ups. The colour says what a move is: gold = martial art or weapon skill, purple = Transformed Art, cream = basic
// move, grey = no name known. Newest on top; a new line slides in from the right while the older ones move down one row.
// Look by Zack7214 (public v2.0.28). No game reads: tests/an_draw_test.c draws the same pixels.
#ifndef N3_AN_DRAW_H
#define N3_AN_DRAW_H
#include <windows.h>
#include <stdint.h>
#include "an_look_calc.h"
#include "../common/style_text.h"
#include "../common/gdi_dib.h"

static inline uint32_t AoKindRgb(int kind) {
    return kind == AO_L_MA ? SM_POP_GOLD : kind == AO_L_TA ? 0xD38CFFu : kind == AO_L_BASIC ? 0xECE8DEu : 0xA8A8AAu;
}
static inline double AoEaseOut(double u) { if (u < 0) u = 0; if (u > 1) u = 1; const double v = 1.0 - u; return 1.0 - v * v * v; }
static void AoFillRect(uint32_t* px, int W, int H, int x0, int y0, int x1, int y1, uint32_t col, float a) {
    const unsigned al = (unsigned)(a * 255.f + .5f);
    for (int y = y0 < 0 ? 0 : y0; al && y < y1 && y < H; ++y)
        for (int x = x0 < 0 ? 0 : x0; x < x1 && x < W; ++x) SmPxOver(&px[y * W + x], (col >> 16) & 255, (col >> 8) & 255, col & 255, al);
}
static void AoDrawLine(uint32_t* px, int W, int H, HDC dc, uint32_t* mask, int MH, const AoLook* k, const AoLine* l, int row, double in, float al) {
    const int n = (int)strlen(l->name); SIZE sz = {0, 0};
    memset(mask, 0, (size_t)W * MH * 4);
    TextOutA(dc, 1, 0, l->name, n); GetTextExtentPoint32A(dc, l->name, n, &sz); GdiFlush();
    int x0 = AoLineX(k, sz.cx), top = k->padY + row * k->pitch;
    if (row) top -= (int)((1.0 - in) * k->pitch);
    else { al *= (float)in; x0 += (int)((1.0 - in) * k->textPx * 1.6); }
    const uint32_t col = AoKindRgb(l->kind);
    AoFillRect(px, W, H, x0 - k->padX / 2 - k->bar, top + k->textPx / 6, x0 - k->padX / 2, top + k->textPx + k->textPx / 8, col, al * .9f);
    SmPopOver(px, W, H, mask, W, MH, x0, top, SM_POP_SHADOW_PX, col, 0, al);
    if (row) return;
    const int y = top + k->textPx + k->textPx / 5, xe = x0 + sz.cx + k->textPx;  // a hairline under the newest line, fading to the right
    for (int x = x0; x < xe && x < W; ++x) AoFillRect(px, W, H, x, y, x + 1, y + 1, col, al * .55f * (1.f - (float)(x - x0) / (float)(xe - x0)));
}
// px = k->w x k->h premultiplied BGRA, cleared here. Returns the number of lines drawn.
static int AoRender(uint32_t* px, const AoLook* k, const AoList* a, double now, int lines, double lifeMs) {
    const int MH = k->textPx * 3 / 2 + 2;
    int alive = 0; void* mask = 0;
    memset(px, 0, (size_t)k->w * k->h * 4);
    HDC dc = CreateCompatibleDC(0);
    HBITMAP bm = dc ? N3Dib32(dc, k->w, MH, &mask) : 0;
    HFONT fn = CreateFontW(-k->textPx, 0, 0, 0, FW_BOLD, TRUE, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Georgia");
    if (bm && mask && fn) {
        const HGDIOBJ ob = SelectObject(dc, bm), of = SelectObject(dc, fn);
        const double in = AoEaseOut(a->n ? (now - a->l[0].t) / AO_IN_MS : 1.0);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
        for (int i = 0; i < a->n && i < lines; ++i) {
            const int f = AoFade(now - a->l[i].t, lifeMs);
            if (f) { ++alive; AoDrawLine(px, k->w, k->h, dc, (uint32_t*)mask, MH, k, &a->l[i], i, in, (float)f / 255.f); }
        }
        SelectObject(dc, of); SelectObject(dc, ob);
    }
    if (fn) DeleteObject(fn);
    if (bm) DeleteObject(bm);
    if (dc) DeleteDC(dc);
    return alive;
}
#endif

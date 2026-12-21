// human 2026-12-20: Attack names overlay panel, in the Style Meter's text look (mod/shared/style_text.h: Georgia italic, black
// +2/+2 drop shadow at 75 %, premultiplied per-pixel alpha), but a THINNER weight than the meter's heavy pop-ups (human: "similar font
// as the style meter but maybe thinner") and at most 4 lines (human: "maybe 4 at most"). No game reads, so the offline preview
// tools/ao_preview.c renders the very same pixels.
// human 2026-12-20 v3: "remove the grey part to indicate what type it is ... make it slightly bigger and closer thickness to the
// style meter": no type / weapon tag any more (colour alone tells the kind), text 7/5 of the base font (30 px at 1080p, was 26),
// FW_BOLD (700) between the old regular (400) and the meter's FW_HEAVY (900).
// Newest line on top; gold = martial art, purple = Transformed Art, blue = other skill, cream = basic move (the meter's letter colour),
// grey = no name. A thin bar in the line's colour sits left of each line.
// Motion like the meter's pop-ups: a new line slides in from the right and fades in (AO_IN_MS), the older lines glide down one row;
// older rows are dimmer; each line fades out over the second half of LifeMs (AoFade).
#ifndef N3_ATTACK_OVERLAY_DRAW_H
#define N3_ATTACK_OVERLAY_DRAW_H
#include <stdint.h>
#include "attack_overlay.h"
#include "../shared/style_text.h"
#define AO_LINES_DEF 4      // [AttackOverlay] Lines default (human: 4 at most)
#define AO_IN_MS 180.0      // slide / fade-in of a new line (game ms)
#define AO_TEXT_W_EM 19     // the usual text column, in text-px units (fits "Mountain Breaker: Lightning"; no tag since v3)
// human 2026-12-20 v5 ("Switch Stance: Retribution went off screen ... make it smaller"): text 11/10 of the base font (24 px at 1080p,
// was 30). The drawing surface is AO_SURF_W_EM wide and right-anchored: usual lines start at the column's left edge, a line longer
// than the column is pulled left so it ends at the same right edge, and the whole surface is clamped inside the 16:9 picture (AoPlace).
// human 2026-12-20 v6 ("make the font a bit smaller"): 24/25 of the base font (21 px at 1080p, was 24), same rendering + fit.
#define AO_SURF_W_EM 30     // surface width in text-px units: room for the longest name (AO_NAME - 1 chars) pulled left
// human 2026-12-20 v7 ("make it bigger, and add an option in the menu to adjust the size"; "default bigger ... but not too big"):
// [AttackOverlay] Size = text px at 1080p (AO_SIZE_MIN..AO_SIZE_MAX in AO_SIZE_STEP steps, default 26, was a fixed 21), scaled with the
// resolution like before; F10 row "Attack names size". Same rendering + fit (the surface and the column grow with the text).
#define AO_SIZE_DEF 26
#define AO_SIZE_MIN 16
#define AO_SIZE_MAX 36
#define AO_SIZE_STEP 2
static volatile long g_ao_size = AO_SIZE_DEF;
static int AoSizeClamp(int v) { if (v < AO_SIZE_MIN) v = AO_SIZE_MIN; if (v > AO_SIZE_MAX) v = AO_SIZE_MAX; return AO_SIZE_MIN + (v - AO_SIZE_MIN) / AO_SIZE_STEP * AO_SIZE_STEP; }
static uint32_t AoKindRgb(int kind) {
    return kind == AO_L_MA ? SM_POP_GOLD : kind == AO_L_TA ? 0xD38CFFu : kind == AO_L_SKILL ? 0x7CD0FFu
         : kind == AO_L_BASIC ? 0xECE8DEu : 0xA8A8AAu;
}
// sizes from the 1080p-scaled base font px (BnGeom fontPx, 22 at 1920x1080)
typedef struct { int textPx, tagPx, pitch, padX, padY, bar, w, h, colX, right, minX; } AoLook;
static AoLook AoLookFor(int fontPx, int lines) {
    AoLook k; const int sz = AoSizeClamp((int)g_ao_size); k.textPx = fontPx * sz / 22 > 10 ? fontPx * sz / 22 : 10;  // v7: fontPx is 22 at 1080p (BnGeom) k.tagPx = k.textPx * 7 / 10 > 10 ? k.textPx * 7 / 10 : 10;
    k.pitch = k.textPx * 13 / 10; k.padX = k.textPx * 2 / 3; k.padY = k.textPx / 3; k.bar = k.textPx / 9 > 2 ? k.textPx / 9 : 2;
    if (lines < 1) lines = 1;
    k.w = k.textPx * AO_SURF_W_EM; k.h = 2 * k.padY + k.pitch * lines;
    k.right = k.w - k.padX;                           // no text past this column
    k.colX = k.w - k.textPx * AO_TEXT_W_EM + k.padX;  // usual line start (the old panel's text x)
    k.minX = k.padX / 2 + k.bar + k.padX / 2;         // leftmost text start (the bar still fits left of it)
    return k;
}
// where a line of advance width nw starts inside the surface
static int AoLineX(const AoLook* k, int nw) { int x = k->colX; if (x + nw > k->right) x = k->right - nw; if (x < k->minX) x = k->minX; return x; }
// Surface top-left in the game client (W x H). [AttackOverlay] X / Y = the usual text column's top-left in 1/1000 of the 16:9 picture
// (as before); the surface ends where that column ends, pulled left so it never leaves the picture (margin half a text height).
static void AoPlace(int W, int H, int xPm, int yPm, int fontPx, int lines, int* ox, int* oy) {
    if (W < 1) W = 1; if (H < 1) H = 1;
    if (xPm < 0) xPm = 0; if (xPm > 950) xPm = 950; if (yPm < 0) yPm = 0; if (yPm > 950) yPm = 950;
    int pw = W, ph = (int)((int64_t)W * 9 / 16); if (ph > H) { ph = H; pw = (int)((int64_t)H * 16 / 9); }
    const int px0 = (W - pw) / 2, py0 = (H - ph) / 2, pr = px0 + pw;
    const AoLook k = AoLookFor(fontPx, lines);
    int right = px0 + (int)((int64_t)pw * xPm / 1000) - k.padX + k.textPx * AO_TEXT_W_EM;  // the old panel's right edge
    if (right > pr - k.textPx / 2) right = pr - k.textPx / 2;
    int x = right - k.w; if (x < 0) x = 0;
    *ox = x; *oy = py0 + (int)((int64_t)ph * yPm / 1000);
}
static double AoEaseOut(double u) { if (u < 0) u = 0; if (u > 1) u = 1; const double v = 1.0 - u; return 1.0 - v * v * v; }
// human 2026-12-20 v4 "make it exactly like the style meter font, just slightly thinner": the meter's own pop-up text path (style_text.h:
// GDI ANTIALIASED_QUALITY coverage mask, SmPopOver black +2/+2 shadow at 75 %, premultiplied, integer pixels) with its font call, one
// weight step down: SmPopFont asks FW_HEAVY, which GDI serves as Georgia Bold Italic plus its synthetic emboldening (+1 px stroke);
// FW_BOLD is the very same Georgia Bold Italic glyphs without that extra pixel = "slightly thinner".
static HFONT AoFont(int px) { return CreateFontW(-px, 0, 0, 0, FW_BOLD, TRUE, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Georgia"); }
// one string into the white-on-black coverage mask (mpx MW x MH, cleared); returns its advance width in px
static int AoMask(HDC mdc, uint32_t* mpx, int MW, int MH, HFONT f, const char* s, int n) {
    memset(mpx, 0, (size_t)MW * MH * 4);
    HGDIOBJ of = SelectObject(mdc, f); SetBkMode(mdc, TRANSPARENT); SetTextColor(mdc, RGB(255, 255, 255));
    TextOutA(mdc, 1, 0, s, n); SIZE sz = {0, 0}; GetTextExtentPoint32A(mdc, s, n, &sz); GdiFlush();
    SelectObject(mdc, of);
    return sz.cx;
}
static void AoFillRect(uint32_t* px, int W, int H, int x0, int y0, int x1, int y1, uint32_t col, float a) {
    const unsigned al = (unsigned)(a * 255.f + .5f); if (!al) return;
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < H; ++y) for (int x = x0 < 0 ? 0 : x0; x < x1 && x < W; ++x)
        SmPxOver(&px[y * W + x], (col >> 16) & 255, (col >> 8) & 255, col & 255, al);
}
// Renders the panel into px (W x H premultiplied BGRA, cleared here). Returns the number of lines still visible.
static int AoRender(uint32_t* px, int W, int H, const AoList* a, double now, int lines, double lifeMs, int fontPx) {
    memset(px, 0, (size_t)W * H * 4);
    if (lines > AO_MAX) lines = AO_MAX;
    const AoLook k = AoLookFor(fontPx, lines);
    const int MW = W, MH = k.textPx * 3 / 2 + 2;
    HDC scr = GetDC(0), mdc = CreateCompatibleDC(scr); void* mv = 0; HBITMAP mb = 0; int alive = 0;
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = MW; bi.bmiHeader.biHeight = -MH; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    if (mdc) mb = CreateDIBSection(mdc, &bi, DIB_RGB_COLORS, &mv, 0, 0);
    HFONT fn = AoFont(k.textPx);
    if (mb && mv && fn) {
        HGDIOBJ ob = SelectObject(mdc, mb); uint32_t* mpx = (uint32_t*)mv;
        const double newAge = a->n ? now - a->l[0].t : 1e9;
        const double in = AoEaseOut(newAge / AO_IN_MS);  // 0 -> 1 while the newest line arrives
        const int so = SM_POP_SHADOW_PX;  // the meter's shadow offset exactly
        static const float rowA[4] = {1.f, 1.f, 1.f, 1.f};  // v4: no row dimming (it read as blur); lines only fade with age
        for (int i = 0; i < a->n && i < lines; ++i) {
            const AoLine* l = &a->l[i];
            const int f = AoFade(now - l->t, lifeMs); if (!f) continue;
            ++alive;
            float al = (float)f / 255.f * (i < 4 ? rowA[i] : rowA[3]);
            int dx = 0, dy = 0;
            if (i == 0) { al *= (float)in; dx = (int)((1.0 - in) * k.textPx * 1.6); }
            else dy = -(int)((1.0 - in) * k.pitch);  // the older rows glide down one row as the new one comes in
            char nm[AO_NAME]; snprintf(nm, sizeof nm, "%s", l->name);
            const int nn = (int)strlen(nm);
            SIZE ext = {0, 0}; { HGDIOBJ of = SelectObject(mdc, fn); GetTextExtentPoint32A(mdc, nm, nn, &ext); SelectObject(mdc, of); }
            const int top = k.padY + i * k.pitch + dy, x0 = AoLineX(&k, ext.cx) + dx;
            const uint32_t col = AoKindRgb(l->kind);
            AoFillRect(px, W, H, x0 - k.padX / 2 - k.bar, top + k.textPx / 6, x0 - k.padX / 2, top + k.textPx + k.textPx / 8, col, al * .9f);  // the line's bar
            const int nw = AoMask(mdc, mpx, MW, MH, fn, nm, nn);
            SmPopOver(px, W, H, mpx, MW, MH, x0, top, so, col, 0, al);
            if (i == 0) {  // a hairline under the newest line, its colour fading to the right (the meter's gauge feel)
                const int y = top + k.textPx + k.textPx / 5, xe = x0 + nw + k.textPx;
                for (int x = x0; x < xe && x < W; ++x) AoFillRect(px, W, H, x, y, x + 1, y + 1, col, al * .55f * (1.f - (float)(x - x0) / (float)(xe - x0)));
            }
        }
        SelectObject(mdc, ob);
    }
    if (fn) DeleteObject(fn);
    if (mb) DeleteObject(mb);
    if (mdc) DeleteDC(mdc);
    ReleaseDC(0, scr);
    return alive;
}
// 1 while a line is still arriving (the draw thread repaints at frame rate then, else 4 times a second for the fade)
static int AoAnimating(const AoList* a, double now) { return a->n && now - a->l[0].t >= 0 && now - a->l[0].t < AO_IN_MS + 40.0; }
#endif

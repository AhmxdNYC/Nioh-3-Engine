// style_text.h - the Style Meter's text look, shared: its premultiplied pixel 'over', the text coverage-mask composite (shadow + fill),
// the pop-up font (Georgia heavy italic), its colours and drop shadow, and the gear-rarity gradients (Ethereal red -> orange -> gold).
// Used by style_meter_draw.h (the meter, its pop-ups) and by Nioh3EngineFix's Boss Rush HUD (overlay/osd/rushhud.h), so both draw
// text the same way. common/ (was shared/style_text.h; rule 12: a Style Meter edit rebuilds only the Style Meter). Plain C, compiles as C++ too. Needs windows.h (GDI) and stdint.h before it.
#ifndef STYLE_TEXT_H
#define STYLE_TEXT_H
#include <string.h>

// the meter's pop-up text colours (style_meter_draw.h SmComposePops): value warm gold, bonus white-silver, a loss red
#define SM_POP_GOLD 0xFFD27Au
#define SM_POP_SILVER 0xE6EAF0u
#define SM_POP_LOSS 0xFF5A4Au
// its drop shadow: the same mask, black, +2,+2 (1080p px) at 75 %
#define SM_POP_SHADOW_A 0.75f
#define SM_POP_SHADOW_PX 2

// premultiplied 'over' of one pixel
static inline void SmPxOver(uint32_t* d, unsigned r, unsigned g, unsigned b, unsigned a) {
    if (!a) return; const uint32_t dv = *d; const unsigned inv = 255 - a;
    const unsigned rr = r * a / 255 + ((dv >> 16) & 0xFF) * inv / 255, gg = g * a / 255 + ((dv >> 8) & 0xFF) * inv / 255,
                   bb = b * a / 255 + (dv & 0xFF) * inv / 255, al = a + (dv >> 24) * inv / 255;
    *d = (al > 255 ? 255u : al) << 24 | (rr > 255 ? 255u : rr) << 16 | (gg > 255 ? 255u : gg) << 8 | (bb > 255 ? 255u : bb);
}
// premultiplied 'over' of one text coverage mask (tpx R channel, white-on-black GDI text) at (ox, oy), colour col, opacity a
static void SmMaskOver(uint32_t* px, int W, int H, const uint32_t* tpx, int TW, int TH, int ox, int oy, uint32_t col, float a) {
    if (a <= 0.f) return;
    const unsigned cr = (col >> 16) & 0xFF, cg = (col >> 8) & 0xFF, cb = col & 0xFF;
    for (int y = 0; y < TH; ++y) {
        const int yy = oy + y; if (yy < 0 || yy >= H) continue;
        for (int x = 0; x < TW; ++x) {
            const unsigned cov = tpx[y * TW + x] & 0xFF; if (!cov) continue;
            const int xx = ox + x; if (xx < 0 || xx >= W) continue;
            const unsigned sa = (unsigned)(cov * a + 0.5f); if (!sa) continue;
            SmPxOver(&px[yy * W + xx], cr, cg, cb, sa);
        }
    }
}
// colour between a and b (0xRRGGBB) at u (0..1)
static inline uint32_t SmRgbLerp(uint32_t a, uint32_t b, float u) {
    if (u < 0.f) u = 0.f; if (u > 1.f) u = 1.f;
    const float ar = (float)((a >> 16) & 255), ag = (float)((a >> 8) & 255), ab = (float)(a & 255);
    const unsigned r = (unsigned)(ar + ((float)((b >> 16) & 255) - ar) * u), g = (unsigned)(ag + ((float)((b >> 8) & 255) - ag) * u),
                   bl = (unsigned)(ab + ((float)(b & 255) - ab) * u);  // truncated, as the meter always did (same pixels)
    return (r << 16) | (g << 8) | bl;
}
// a 3-stop ramp at t (0..1): k[0] -> k[1] -> k[2]
static inline uint32_t SmRamp3(const uint32_t* k, float t) {
    if (t < 0.f) t = 0.f; if (t > 1.f) t = 1.f;
    return t < 0.5f ? SmRgbLerp(k[0], k[1], t * 2.f) : SmRgbLerp(k[1], k[2], (t - 0.5f) * 2.f);
}
// Nioh's gear-rarity gradients the meter uses for SS (Divine) and SSS (Ethereal), top -> bottom
static const uint32_t sm_ramp_divine[3] = {0x9CF5A8u, 0x5FD86Au, 0x2E9E48u};
static const uint32_t sm_ramp_ethereal[3] = {0xE0303Au, 0xFF6A3Du, 0xFFB347u};
// the mask composited with a vertical colour ramp: row y gets SmRamp3(k, (y - y0) / (y1 - y0)) (y in mask rows, the ink's top / bottom)
static void SmMaskOverRamp(uint32_t* px, int W, int H, const uint32_t* tpx, int TW, int TH, int ox, int oy, const uint32_t* k, int y0, int y1, float a) {
    if (a <= 0.f) return;
    for (int y = 0; y < TH; ++y) {
        const int yy = oy + y; if (yy < 0 || yy >= H) continue;
        const uint32_t col = SmRamp3(k, y1 > y0 ? (float)(y - y0) / (float)(y1 - y0) : 0.f);
        const unsigned cr = (col >> 16) & 0xFF, cg = (col >> 8) & 0xFF, cb = col & 0xFF;
        for (int x = 0; x < TW; ++x) {
            const unsigned cov = tpx[y * TW + x] & 0xFF; if (!cov) continue;
            const int xx = ox + x; if (xx < 0 || xx >= W) continue;
            const unsigned sa = (unsigned)(cov * a + 0.5f); if (!sa) continue;
            SmPxOver(&px[yy * W + xx], cr, cg, cb, sa);
        }
    }
}
// the first / last mask row with ink (0 / 0 when empty): a gradient spans the letters, not the font cell
static void SmMaskInkRows(const uint32_t* tpx, int TW, int TH, int* y0, int* y1) {
    *y0 = 0; *y1 = 0; int first = -1, last = -1;
    for (int y = 0; y < TH; ++y) { int ink = 0; for (int x = 0; x < TW && !ink; ++x) ink = (tpx[y * TW + x] & 0xFF) != 0; if (ink) { if (first < 0) first = y; last = y; } }
    if (first >= 0) { *y0 = first; *y1 = last; }
}
// the pop-up font: Georgia heavy italic (GDI falls back to Georgia Bold Italic), antialiased, `px` pixels tall
static HFONT SmPopFont(int px) {
    return CreateFontW(-px, 0, 0, 0, FW_HEAVY, TRUE, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Georgia");
}
// the pop-up look in one call: the mask's +so,+so black shadow at SM_POP_SHADOW_A, then the fill (flat col, or the ramp k when k != 0)
static void SmPopOver(uint32_t* px, int W, int H, const uint32_t* tpx, int TW, int TH, int ox, int oy, int so, uint32_t col, const uint32_t* k, float a) {
    SmMaskOver(px, W, H, tpx, TW, TH, ox + so, oy + so, 0x000000u, a * SM_POP_SHADOW_A);
    if (k) { int y0, y1; SmMaskInkRows(tpx, TW, TH, &y0, &y1); SmMaskOverRamp(px, W, H, tpx, TW, TH, ox, oy, k, y0, y1, a); }
    else SmMaskOver(px, W, H, tpx, TW, TH, ox, oy, col, a);
}
#endif

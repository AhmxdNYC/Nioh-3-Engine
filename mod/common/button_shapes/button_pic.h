// button_pic.h - a button as every overlay of ours shows it (the Input Display's shapes and colours, by the kind of controller, or a key cap), and text beside it, into
// a picture in memory. Shared by Combo Trials and the Roguelike's moves. No game reads. Draws into g_ctPic; one translation unit, one drawing thread.
#pragma once
#include <windows.h>
#include <stdint.h>
#include <cmath>
#include "button_codes.h"
#include "../style_text.h"
#include "../gdi_dib.h"

namespace osd { static void DrawRect(float x, float y, float w, float h, uint32_t abgr); }  // what button_shapes.h draws with: into the picture below
#include "button_shapes.h"
#include "input_row.h"

static struct { uint32_t* px; int w, h, y0, y1, fade; } g_ctPic;  // the drawing thread's; only rows y0 to y1 are drawn on, fade = 0..255
static void osd::DrawRect(float x, float y, float w, float h, uint32_t c) {
    const int x0 = (int)(x + .5f), y0 = (int)(y + .5f), x1 = (int)(x + w + .5f), y1 = (int)(y + h + .5f);
    for (int j = y0 < g_ctPic.y0 ? g_ctPic.y0 : y0; j < y1 && j < g_ctPic.y1; ++j)
        for (int i = x0 < 0 ? 0 : x0; i < x1 && i < g_ctPic.w; ++i) SmPxOver(&g_ctPic.px[j * g_ctPic.w + i], c & 255, c >> 8 & 255, c >> 16 & 255, (c >> 24) * (unsigned)g_ctPic.fade / 255);
}

#define CT_WHITE 0xEFE9DEu     // (0xRRGGBB) input_row::kText
#define CT_MUTED 0xC9C2B6u
typedef struct { HDC dc; HBITMAP bm; HGDIOBJ old; uint32_t* mask; int w, h; HFONT name, caps, head, sub, note; } CtText;
static void CtRound(float x, float y, float w, float h, float r, uint32_t c) {  // anti-aliased corners
    for (int j = 0; j < (int)h; ++j)
        for (int i = 0, run = 0; i < (int)w; i += run) {
            const float px = (float)i + .5f, py = (float)j + .5f;
            const float dx = px < r ? r - px : px > w - r ? px - (w - r) : 0, dy = py < r ? r - py : py > h - r ? py - (h - r) : 0;
            float cov = dx > 0 && dy > 0 ? r + .5f - std::sqrt(dx * dx + dy * dy) : 1.f;
            cov = cov < 0 ? 0 : cov > 1 ? 1 : cov;
            run = px > r && px < w - r ? (int)(w - r) - i : 1;
            if (run < 1) run = 1;
            if (cov > 0) osd::DrawRect(x + (float)i, y + (float)j, (float)run, 1, ((uint32_t)((float)(c >> 24) * cov) << 24) | (c & 0xFFFFFFu));
        }
}
// Text with its left edge at x (center: middle), middle at cy, at most maxW wide (cut with dots). Returns its width.
static int CtSay(CtText* t, HFONT f, const char* s, int x, int cy, int maxW, uint32_t rgb, int shadow, int center) {
    RECT r = {1, 0, maxW + 1 < t->w ? maxW + 1 : t->w, t->h};
    SIZE sz = {0, 0};
    SelectObject(t->dc, f);
    GetTextExtentPoint32A(t->dc, s, (int)strlen(s), &sz);
    if (sz.cx > maxW) sz.cx = maxW;
    const int th = sz.cy + 2 < t->h ? sz.cy + 2 : t->h;  // no more of the mask than the text needs
    memset(t->mask, 0, (size_t)t->w * th * 4);
    DrawTextA(t->dc, s, -1, &r, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    GdiFlush();
    const int ox = (center ? x - sz.cx / 2 : x) - 1, oy = cy - sz.cy / 2 - g_ctPic.y0;
    uint32_t* const to = g_ctPic.px + (size_t)g_ctPic.y0 * g_ctPic.w;
    const float a = (float)g_ctPic.fade / 255.f;
    if (shadow) SmMaskOver(to, g_ctPic.w, g_ctPic.y1 - g_ctPic.y0, t->mask, t->w, th, ox + shadow, oy + shadow, 0, .75f * a);
    SmMaskOver(to, g_ctPic.w, g_ctPic.y1 - g_ctPic.y0, t->mask, t->w, th, ox, oy, rgb, a);
    return sz.cx;
}
static void CtPsSymbol(float cx, float cy, float d, int code, uint32_t c) {  // Cross, Circle, Square, Triangle as strokes
    static const hint_shapes::Seg4 cross[] = {{0, 0, 1, 1}, {1, 0, 0, 1}}, square[] = {{.05f, .05f, .95f, .05f}, {.95f, .05f, .95f, .95f}, {.95f, .95f, .05f, .95f}, {.05f, .95f, .05f, .05f}},
                                   tri[] = {{.5f, 0, 1, .9f}, {1, .9f, 0, .9f}, {0, .9f, .5f, 0}};
    const float s = d * .44f, x = cx - s * .5f, y = cy - s * .5f, lw = d * .085f < 1.3f ? 1.3f : d * .085f;
    if (code == CTB_A) hint_shapes::StrokeSegs(cross, 2, x, y, s, s, lw, c);
    else if (code == CTB_X) hint_shapes::StrokeSegs(square, 4, x, y, s, s, lw, c);
    else if (code == CTB_Y) hint_shapes::StrokeSegs(tri, 3, x, y - d * .02f, s, s, lw, c);
    else {
        hint_shapes::Seg4 ring[16];
        for (int i = 0; i < 16; ++i) {
            const float a = (float)i * .3926991f, b = a + .3926991f;
            ring[i] = {.5f + .52f * std::cos(a), .5f + .52f * std::sin(a), .5f + .52f * std::cos(b), .5f + .52f * std::sin(b)};
        }
        hint_shapes::StrokeSegs(ring, 16, x, y, s, s, lw, c);
    }
}
static int CtTextW(HDC dc, HFONT f, const char* s) { SIZE z = {0, 0}; SelectObject(dc, f); GetTextExtentPoint32A(dc, s, (int)strlen(s), &z); return z.cx; }
static int CtCapW(CtText* t, const char* s, int icon) { const int w = CtTextW(t->dc, t->caps, s) + icon / 2; return w > icon ? w : icon; }
static int CtCap(CtText* t, const char* s, int x, int cy, int icon) {  // a word on a key cap
    const int w = CtCapW(t, s, icon), h = icon * 9 / 10;
    CtRound((float)x, (float)(cy - h / 2), (float)w, (float)h, (float)icon * .2f, 0xFF5A5550u);
    CtRound((float)x + 1, (float)(cy - h / 2) + 1, (float)w - 2, (float)h - 2, (float)icon * .2f, 0xFF222528u);
    CtSay(t, t->caps, s, x + w / 2, cy, w, CT_WHITE, 0, 1);
    return w;
}
static const char* CtCapWord(uint16_t code, char* t, size_t n) {  // what stands on a key cap
    switch (code) {
    case CT_KEY | 1: return "LMB"; case CT_KEY | 2: return "RMB"; case CT_KEY | 4: return "MMB"; case CT_KEY | 5: return "M4"; case CT_KEY | 6: return "M5";
    case CT_KEY | 0xA0: case CT_KEY | 0xA1: return "Shift"; case CT_KEY | 0xA2: case CT_KEY | 0xA3: return "Ctrl"; case CT_KEY | 0xA4: case CT_KEY | 0xA5: return "Alt";
    case CT_KEY | 0xBA: return ";"; case CT_KEY | 0xBB: return "="; case CT_KEY | 0xBC: return ","; case CT_KEY | 0xBD: return "-"; case CT_KEY | 0xBE: return "."; case CT_KEY | 0xBF: return "/";
    case CT_KEY | 0xC0: return "`"; case CT_KEY | 0xDB: return "["; case CT_KEY | 0xDC: return "\\"; case CT_KEY | 0xDD: return "]"; case CT_KEY | 0xDE: return "'";
    }
    CtButtonName(code, t, n);
    return !strncmp(t, "Key-", 4) ? t + 4 : t;
}
// One button; style 0 Xbox, 1 PlayStation, 2 Nintendo (common/pad_family.h).
static int CtButtonW(CtText* t, uint16_t code, int icon) {
    char b[24];
    return code >= CTB_LB && code <= CTB_RT ? icon * 3 / 2 : code < CT_KEY ? icon : CtCapW(t, CtCapWord(code, b, sizeof b), icon);
}
static void CtButton(CtText* t, uint16_t code, int style, int x, int cy, int icon) {
    static const uint8_t arrow[4] = {1, 5, 7, 3};
    const float fx = (float)x, fy = (float)cy, d = (float)icon;
    if (code <= CTB_RIGHT) { CtRound(fx, fy - d * .5f, d, d, d * .25f, input_row::kCap); hint_shapes::Arrow(arrow[code], fx + d * .15f, fy - d * .35f, d * .7f, input_row::kCapText); return; }
    if (code == CTB_L3 || code == CTB_R3) { hint_shapes::StickCap(style, code == CTB_R3, fx, fy, d, input_row::kCap, input_row::kStickRim, input_row::kCapText); return; }
    if (code >= CTB_LB && code <= CTB_RT) { hint_shapes::ShoulderCap(style, code - CTB_LB, fx, fy, d, input_row::kCap, input_row::kCapText, .72f); return; }
    if (code >= CTB_A && code <= CTB_Y) {  // a dark disc with the letter in its colour, as in the Input Display
        static const uint32_t xb[4] = {0x6FC95C, 0xF25A50, 0x4D97F0, 0xF0C33C}, ps[4] = {0xFFF0A050, 0xFF5050F0, 0xFFC888F0, 0xFF80D060};
        const int i = code - CTB_A;
        CtRound(fx, fy - (float)(icon / 2), d, d, d * .5f, 0xFF221D1Cu);
        if (style == 1) { CtPsSymbol(fx + d * .5f, fy - (float)(icon / 2) + d * .5f, d, code, ps[i]); return; }
        const char s[2] = {(style == 2 ? "BAYX" : "ABXY")[i], 0};
        CtSay(t, t->caps, s, x + icon / 2, cy, icon * 2, style == 2 ? 0xFFFFFFu : xb[i], 0, 1);
        return;
    }
    char b[24];
    CtCap(t, CtCapWord(code, b, sizeof b), x, cy, icon);
}
static HFONT CtFont(int px, int bold) { return CreateFontW(-px, 0, 0, 0, bold ? FW_BOLD : FW_SEMIBOLD, FALSE, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, bold ? L"Segoe UI" : L"Segoe UI Semibold"); }

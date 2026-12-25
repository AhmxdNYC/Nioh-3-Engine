// ct_draw.h - draws the strip: the Input Display's list twice side by side, the trial (with the names of its moves) and what the player pressed. Numbers, arrows,
// shoulder buttons, sticks, sizes and colours are the Input Display's own (common/button_shapes). No game reads; tests/ct_draw_test.cpp draws the same pixels.
#pragma once
#include <windows.h>
#include <stdint.h>
#include "ct_look_calc.h"
#include "../common/style_text.h"
#include "../common/gdi_dib.h"

namespace osd { static void DrawRect(float x, float y, float w, float h, uint32_t abgr); }  // what button_shapes.h draws with: into the picture below
#include "../common/button_shapes/button_shapes.h"
#include "../common/button_shapes/input_row.h"

static struct { uint32_t* px; int w, h, y0, y1, fade; } g_ctPic;  // the drawing thread's; only rows y0 to y1 are drawn on, fade = 0..255
static void osd::DrawRect(float x, float y, float w, float h, uint32_t c) {
    const int x0 = (int)(x + .5f), y0 = (int)(y + .5f), x1 = (int)(x + w + .5f), y1 = (int)(y + h + .5f);
    for (int j = y0 < g_ctPic.y0 ? g_ctPic.y0 : y0; j < y1 && j < g_ctPic.y1; ++j)
        for (int i = x0 < 0 ? 0 : x0; i < x1 && i < g_ctPic.w; ++i) SmPxOver(&g_ctPic.px[j * g_ctPic.w + i], c & 255, c >> 8 & 255, c >> 16 & 255, (c >> 24) * (unsigned)g_ctPic.fade / 255);
}

// (0xAABBGGRR) every second row a little lighter, in the green ones, too
static const uint32_t k_ct_back[5][2] = {{0, 0x16FFFFFFu}, {0x8CB8AEA8u, 0x8CB8AEA8u}, {0xD9468C26u, 0xD94F9A2Fu}, {0xE62A2AB0u, 0xE62A2AB0u}, {0xF01E8FD8u, 0xF01E8FD8u}};  // [CTM_*]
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
static int CtKeysW(CtText* t, const CtKeysOf* k, int from, int icon) {
    if (!k->press) return icon;
    if (k->btn.code == CT_NONE) return CtCapW(t, k_ct_cap[k->word], icon);
    int w = CtButtonW(t, k->btn.code, icon);
    for (int i = from; i < k->btn.n; ++i) w += CtButtonW(t, k->btn.held[i], icon) + icon / 8;
    return w;
}
static int CtKeys(CtText* t, const CtKeysOf* k, int style, int x, int cy, int icon, int maxW) {  // returns the width
    int from = 0;
    if (!k->press) { osd::DrawRect((float)(x + icon * 3 / 10), (float)cy - 1, (float)(icon * 4 / 10), 2, input_row::kText); return icon; }
    if (k->btn.code == CT_NONE) return CtCap(t, k_ct_cap[k->word], x, cy, icon);
    while (from < k->btn.n && CtKeysW(t, k, from, icon) > maxW) ++from;  // more buttons at once than any step has: the last ones are shown
    const int w = CtKeysW(t, k, from, icon);
    for (int i = from; i <= k->btn.n; ++i) { const uint16_t c = i < k->btn.n ? k->btn.held[i] : k->btn.code; CtButton(t, c, style, x, cy, icon); x += CtButtonW(t, c, icon) + icon / 8; }
    return w;
}
static void CtTime(int ms, int right, int cy, const CtLook* k) {  // right = where the last digit ends
    char n[8];
    if (ms == CTN_NOTHING) return;
    if (ms == CTN_DASH) { osd::DrawRect((float)(right - k->gh * 6 / 10), (float)cy - 1, (float)(k->gh * 6 / 10), 2, input_row::kText); return; }
    snprintf(n, sizeof n, "%d", ms > 9999 ? 9999 : ms);
    input_row::Number(n, (float)right - input_row::NumberW((int)strlen(n), (float)k->gh), (float)(cy - k->row / 2), (float)k->row, (float)k->gh, input_row::kText);
}
static HFONT CtFont(int px, int bold) { return CreateFontW(-px, 0, 0, 0, bold ? FW_BOLD : FW_SEMIBOLD, FALSE, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, bold ? L"Segoe UI" : L"Segoe UI Semibold"); }
// The big text: as large as fits next to the name, between these two.
static HFONT CtBigFont(const CtLook* k, int step) { return CtFont(k->text * (170 - step * 10) / 100, 1); }
#define CT_BIG_STEPS 4
static HFONT CtNoteFont(const CtLook* k) { return CtFont(k->text * 75 / 100, 0); }
static int CtTextOpen(CtText* t, const CtLook* k) {
    void* bits = 0;
    memset(t, 0, sizeof *t);
    t->w = k->w; t->h = k->text * 3;
    t->dc = CreateCompatibleDC(0);
    t->bm = t->dc ? N3Dib32(t->dc, t->w, t->h, &bits) : 0;
    t->name = CtFont(k->text * 82 / 100, 0); t->caps = CtFont(k->text * 70 / 100, 1); t->head = CtFont(k->text * 93 / 100, 0); t->sub = CtFont(k->text * 78 / 100, 0); t->note = CtFont(k->text * 60 / 100, 0);
    if (!t->bm || !bits || !t->name || !t->caps || !t->head || !t->sub || !t->note) return 0;
    t->mask = (uint32_t*)bits;
    t->old = SelectObject(t->dc, t->bm);
    SetBkMode(t->dc, TRANSPARENT); SetTextColor(t->dc, RGB(255, 255, 255));
    return 1;
}
static void CtTextClose(CtText* t) {
    if (t->dc) { SelectObject(t->dc, GetStockObject(SYSTEM_FONT)); if (t->old) SelectObject(t->dc, t->old); }
    for (HFONT f : {t->name, t->caps, t->head, t->sub, t->note}) if (f) DeleteObject(f);
    if (t->bm) DeleteObject(t->bm);
    if (t->dc) DeleteDC(t->dc);
}
static int CtGap(const CtLook* k) { return k->text * 6 / 10; }                          // between the name and the big text
static int CtHeadMax(const CtLook* k) { return k->text * 9; }                           // a longer name is cut
static int CtKeysAt(const CtLook* k) { return k->pad + k->num + k->pad + k->icon + k->pad / 2; }  // from the side's left edge to the buttons
// The widths, from the whole trial: they stay the same as long as it is played. sub = 1: the line under the head has to fit whole.
static void CtMeasure(CtLook* k, const CtTrial* t, const CtMap* map, const CtView* v) {
    CtText x;
    const int max = k->w;
    if (CtTextOpen(&x, k)) {
        int left = 0, keys = k->icon, i;
        for (i = 0; i < t->n; ++i) {
            const CtKeysOf b = CtKeysFrom(&t->s[i].press, map);
            const int w = CtKeysW(&x, &b, 0, k->icon), n = CtTextW(x.dc, x.name, t->s[i].name);
            if (w > keys) keys = w;
            if (w + n > left) left = w + n;
        }
        left += CtKeysAt(k) + 2 * k->pad;
        if (v->play) { const int cap = k->pad + k->num + k->pad + CtTextW(x.dc, x.note, "Trial") + 3 * k->pad + CtTextW(x.dc, x.note, "One by one") + k->pad; if (cap > left) left = cap; }
        const int right = v->play ? CtKeysAt(k) + keys + k->pad : 0;
        int head = CtTextW(x.dc, x.head, v->head), need;
        if (v->play) {
            HFONT big = CtBigFont(k, 1), note = CtNoteFont(k);
            if (head > CtHeadMax(k)) head = CtHeadMax(k);
            need = 2 * k->pad + head + 2 * CtGap(k) + CtTextW(x.dc, big, k_ct_verdict[CTV_EARLY]) + k->pad + CtTextW(x.dc, note, "1234 ms");
            SelectObject(x.dc, x.name); DeleteObject(big); DeleteObject(note);
        } else { const int s = CtTextW(x.dc, x.sub, v->sub); need = 2 * k->pad + (s > head + k->text ? s : head + k->text); }
        k->w = left + right > need ? left + right : need;
        if (k->w > max) k->w = max;
        k->left = k->w - right;
    }
    CtTextClose(&x);
}
static void CtHeader(CtText* t, const CtLook* k, const CtView* v) {
    int x = k->pad, big = 0, note = 0, nameW = k->w - 2 * k->pad;
    HFONT fb = 0, fn = 0;
    if (v->rec) { const float d = (float)(k->text * 6 / 10); CtRound((float)x, (float)(k->text * 7 / 10) - d * .5f, d, d, d * .5f, 0xFF3A3AE0u); x += k->text; }
    if (v->big[0]) {  // it goes first: what is left is for the name
        const int own = CtTextW(t->dc, t->head, v->head), sub = CtTextW(t->dc, t->sub, v->sub), full = own > sub ? own : sub;
        fn = CtNoteFont(k); note = v->ms[0] ? CtTextW(t->dc, fn, v->ms) + k->pad : 0;
        for (int i = 0; i < CT_BIG_STEPS; ++i) {
            const HFONT f = CtBigFont(k, i);
            big = CtTextW(t->dc, f, v->big);
            SelectObject(t->dc, t->name); if (fb) DeleteObject(fb);
            fb = f;
            if (big + note <= k->w - 2 * k->pad - 2 * CtGap(k) - full) break;
        }
        nameW = k->w - 2 * k->pad - 2 * CtGap(k) - big - note;
        if (nameW > full) nameW = full;
    }
    CtSay(t, t->head, v->head, x, k->text * 7 / 10, nameW - (x - k->pad), CT_WHITE, 1, 0);
    CtSay(t, t->sub, v->sub, k->pad, k->text * 17 / 10, nameW, CT_MUTED, 1, 0);
    if (fb) {
        const int from = k->pad + nameW + CtGap(k), room = k->w - k->pad - from, at = from + (room - big - note) / 2;
        CtSay(t, fb, v->big, at, k->top / 2, k->w, v->bad ? 0xFF7A70u : v->gold ? 0xFFD54Au : 0x6FE898u, 2, 0);
        if (note) CtSay(t, fn, v->ms, at + big + k->pad, k->top / 2 + k->text * 3 / 10, k->w, CT_WHITE, 1, 0);
        SelectObject(t->dc, t->name);
        DeleteObject(fb); DeleteObject(fn);
    }
}
// px = k->w x k->h premultiplied BGRA, cleared here. 1 = drawn.
static int CtRender(uint32_t* px, const CtLook* k, const CtView* v, int style) {
    CtText t;
    g_ctPic.px = px; g_ctPic.w = k->w; g_ctPic.h = k->h; g_ctPic.y0 = 0; g_ctPic.y1 = k->h; g_ctPic.fade = 255;
    memset(px, 0, (size_t)k->w * k->h * 4);
    const int ok = CtTextOpen(&t, k);
    if (ok) {
        const int list = k->top + k->cap, mid = k->top + k->cap / 2;
        osd::DrawRect(0, 0, (float)k->w, (float)k->h, input_row::kPanel);
        CtHeader(&t, k, v);
        for (int side = 0; side <= v->play && v->n; ++side) {
            const int x = side ? k->left : 0, r = x + k->pad + k->num;
            CtSay(&t, t.note, "ms", r - CtTextW(t.dc, t.note, "ms"), mid, k->num, 0xA39C90u, 0, 0);
            CtSay(&t, t.note, side ? "You" : v->play ? "Trial" : "Steps", r + k->pad, mid, k->w, CT_MUTED, 0, 0);
        }
        if (v->mode[0]) CtSay(&t, t.note, v->mode, k->left - k->pad - CtTextW(t.dc, t.note, v->mode), mid, k->w, 0xFFD27Au, 0, 0);
        g_ctPic.y0 = list;
        for (int i = 0; i <= v->n; ++i) {
            const CtRow* r = &v->r[i];
            const int top = list + (int)((i - v->off) * k->row + .5), cy = top + k->row / 2;
            if (!r->name[0] || top >= k->h || top + k->row <= list) continue;
            osd::DrawRect(0, (float)top, (float)k->w, (float)k->row, k_ct_back[r->mark][(v->first + i) & 1]);
            const int kx = CtKeysAt(k), end = v->play ? k->left : k->w;
            CtTime(r->ms, k->pad + k->num, cy, k);
            static const uint8_t arrow[CT_DIR_N] = {0, 1, 5, 7, 3};
            const int ax = k->pad + k->num + k->pad;
            if (r->k.press) input_row::Dir(arrow[r->k.dir], (float)ax, (float)cy - (float)k->icon * .5f, (float)k->icon, input_row::kText);
            const int nx = kx + CtKeys(&t, &r->k, style, kx, cy, k->icon, end - kx - k->pad) + k->pad;
            CtSay(&t, t.name, r->name, nx, cy, end - nx - k->pad / 2, CT_WHITE, 1, 0);
            if (!v->play || !r->has) continue;
            if (r->has == 2) g_ctPic.fade = 110;  // pressed, but no answer to this step
            CtTime(r->youMs, k->left + k->pad + k->num, cy, k);
            input_row::Dir(arrow[r->you.dir], (float)(k->left + ax), (float)cy - (float)k->icon * .5f, (float)k->icon, input_row::kText);
            CtKeys(&t, &r->you, style, k->left + kx, cy, k->icon, k->w - k->left - kx - k->pad / 2);
            g_ctPic.fade = 255;
        }
        g_ctPic.y0 = 0;
        if (v->play) osd::DrawRect((float)k->left - 1, (float)k->top, 2, (float)(k->h - k->top), 0xFF373A3Bu);
    }
    CtTextClose(&t);
    return ok;
}

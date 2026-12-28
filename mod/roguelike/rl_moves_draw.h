// rl_moves_draw.h - Roguelike: paints the moves (rl_moves_calc.h) into memory: the buttons as every overlay of ours shows them (common/button_shapes/button_pic.h), the
// name right behind them. Three looks: text on the game with a dark edge around it, the same on a dark box, all in one row. tests/rl_moves_test.cpp paints the same pixels.
#pragma once
#include "../common/button_shapes/button_pic.h"
#include "rl_moves_calc.h"

enum { kMvLookPlain = 0, kMvLookBox, kMvLookRow, kMvLooks };
struct MvGeo { int row, icon, text, pad, gap; };  // gap: between the last button and the name
inline MvGeo MvGeoOf(int H) {  // H = 1080 for 100 % on a 1080 screen
    const auto P = [H](int v) { const int p = (v * H + 540) / 1080; return p < 1 ? 1 : p; };
    MvGeo g; g.row = P(31); g.icon = P(24); g.text = P(19) < 11 ? 11 : P(19); g.pad = P(12); g.gap = P(9); return g;
}
struct MvPaint {
    CtText t; bool ok = false; MvGeo g; bool dry = false;  // dry: only measured
    MvPaint(int H, int w) : g(MvGeoOf(H)) {
        void* bits = nullptr;
        memset(&t, 0, sizeof t);
        t.w = w; t.h = g.text * 2;
        t.dc = CreateCompatibleDC(nullptr); t.bm = t.dc ? N3Dib32(t.dc, t.w, t.h, &bits) : nullptr;
        if (!t.bm || !bits) return;
        t.mask = (uint32_t*)bits; t.old = SelectObject(t.dc, t.bm);
        SetBkMode(t.dc, TRANSPARENT); SetTextColor(t.dc, RGB(255, 255, 255));
        t.name = CtFont(g.text, 0); t.caps = CtFont(g.text * 78 / 100, 1); t.head = CtFont(g.text * 21 / 20, 1); t.note = CtFont(g.text * 78 / 100, 0);
        ok = t.name && t.caps && t.head && t.note;
    }
    ~MvPaint() {
        if (t.dc) { SelectObject(t.dc, GetStockObject(SYSTEM_FONT)); if (t.old) SelectObject(t.dc, t.old); }
        for (HFONT f : {t.name, t.caps, t.head, t.note}) if (f) DeleteObject(f);
        if (t.bm) DeleteObject(t.bm);
        if (t.dc) DeleteDC(t.dc);
    }
    MvPaint(const MvPaint&) = delete;
    int Say(HFONT f, const char* s, int x, int cy, uint32_t rgb) {  // with a dark edge all around: readable on snow and on water
        SIZE sz = {0, 0}; SelectObject(t.dc, f); GetTextExtentPoint32A(t.dc, s, (int)strlen(s), &sz);
        if (dry) return sz.cx;
        const int e = g.text / 14 < 1 ? 1 : g.text / 14, th = sz.cy + 2 < t.h ? sz.cy + 2 : t.h, ox = x - 2, oy = cy - sz.cy / 2; RECT r = {2, 0, t.w, t.h};
        memset(t.mask, 0, (size_t)t.w * th * 4);
        DrawTextA(t.dc, s, -1, &r, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
        GdiFlush();
        const float a = (float)g_ctPic.fade / 255.f; const int tw = sz.cx + 4 < t.w ? sz.cx + 4 : t.w; (void)tw;
        for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) if (i || j) SmMaskOver(g_ctPic.px, g_ctPic.w, g_ctPic.h, t.mask, t.w, th, ox + i * e, oy + j * e, 0, i && j ? .4f : .6f);
        SmMaskOver(g_ctPic.px, g_ctPic.w, g_ctPic.h, t.mask, t.w, th, ox + e, oy + 2 * e, 0, .5f);
        SmMaskOver(g_ctPic.px, g_ctPic.w, g_ctPic.h, t.mask, t.w, th, ox, oy, rgb, a);
        return sz.cx;
    }
    int Key(const rl::MvKey& k, int style, int x, int cy) {
        const int w = k.code == CT_NONE ? CtCapW(&t, k.word, g.icon) : CtButtonW(&t, k.code, g.icon);
        if (dry) return w;
        if (k.code == CT_NONE) CtCap(&t, k.word, x, cy, g.icon); else CtButton(&t, k.code, style, x, cy, g.icon);
        return w;
    }
    int Then(int x, int cy) {  // a small arrow head: first this, then that
        const int h = g.icon * 3 / 10, w = h * 6 / 10, gap = g.icon / 5; const float lw = (float)g.icon * .09f < 1.4f ? 1.4f : (float)g.icon * .09f;
        static const hint_shapes::Seg4 s[2] = {{0, 0, 1, .5f}, {1, .5f, 0, 1}};
        if (!dry) for (int k = 1; k >= 0; --k) hint_shapes::StrokeSegs(s, 2, (float)(x + gap + k), (float)(cy - h / 2 + k), (float)w, (float)h, k ? lw * 1.6f : lw, k ? 0xB0000000u : 0xFFDEE9EFu);
        return w + 2 * gap;
    }
    int LineWide(const rl::MvLine& l, int style) { dry = true; const int w = Line(l, style, 0, 0); dry = false; return w; }
    int Line(const rl::MvLine& l, int style, int x, int cy) {  // returns where it ends
        const uint8_t full = 255; g_ctPic.fade = l.dim ? 185 : full;
        if (l.lit && !dry) CtRound((float)(x - g.gap / 2), (float)(cy - g.row / 2 + 1), (float)(LineWide(l, style) + g.gap), (float)(g.row - 2), (float)g.row * .2f, 0xA01A6E9Eu);  // it works right now
        for (int i = 0, tight = 1; i < l.n; ++i) {
            const rl::MvTok& k = l.tok[i];
            if (k.kind == rl::kMvtWith) { x += g.icon / 8; tight = 1; continue; }
            if (k.kind == rl::kMvtThen) { x += Then(x, cy); tight = 1; continue; }
            if (!tight) x += g.icon / 4;
            x += k.kind == rl::kMvtWord ? Say(t.note, k.key.word, x, cy, 0xE2DDD2) : Key(k.key, style, x, cy);
            tight = 0;
        }
        x += g.gap + Say(t.name, l.name, x + g.gap, cy, l.lit ? 0xFFE9A8 : 0xF6F2EA);
        if (l.note[0]) x += g.gap * 9 / 10 + Say(t.note, l.note, x + g.gap * 9 / 10, cy + g.text / 16, 0xDAD5CB);
        g_ctPic.fade = full;
        return x;
    }
    int Title(const rl::MvPic& p, int x, int cy) {
        if (p.weapon[0]) x += Say(t.head, p.weapon, x, cy, 0xF3CF7A);
        if (p.weapon[0] && p.stance[0]) { const int d = g.text / 4; if (!dry) { CtRound((float)(x + d * 2 - 1), (float)(cy - d / 2), (float)d + 2, (float)d + 2, (float)d * .5f + 1, 0xA0000000u); CtRound((float)(x + d * 2), (float)(cy - d / 2 + 1), (float)d, (float)d, (float)d * .5f, 0xFF7ACFF3u); } x += d * 5; }
        if (p.stance[0]) x += Say(t.head, p.stance, x, cy, 0xF3CF7A);
        return x;
    }
    bool Has(const rl::MvPic& p) const { return p.weapon[0] || p.stance[0]; }
    void All(const rl::MvPic& p, int look, int* w, int* h) {  // measures (dry) or draws
        const int rule = g.row / 4; int x = g.pad, y = look == kMvLookPlain ? 0 : g.pad / 2, most = 0;
        const auto end = [&](int e) { if (e > most) most = e; };
        if (look == kMvLookRow) {  // the arts of this moment only, side by side
            for (int i = 0; i < p.n; ++i) if (!p.line[i].dim) { x = Line(p.line[i], p.style, x, y + g.row / 2) + g.pad * 2; end(x - g.pad); }
            y += g.row;
        } else {
            if (Has(p)) { end(Title(p, x, y + g.row / 2) + g.pad); y += g.row; }
            for (int i = 0; i < p.n; ++i) {
                if (p.line[i].rule && look == kMvLookBox) { if (!dry) osd::DrawRect((float)x, (float)(y + rule / 2), (float)(*w - 2 * x), 1, 0x40FFFFFFu); y += rule; }
                end(Line(p.line[i], p.style, x, y + g.row / 2) + g.pad); y += g.row;
            }
        }
        if (look != kMvLookPlain) y += g.pad / 2;
        if (dry) { *w = most; *h = most ? y : 0; }
    }
};
// ---- the move he is learning, on top of the others: the same buttons and letters, about twice as big, the stance and what is still to do below it. So wide that it stays
// in the left part of the screen, away from the player and the boss's bar; a long one gets smaller instead ----
constexpr int kMvBigMost = 210, kMvBigWide = 36;  // % of the usual size; % of the picture's width (16:9)
struct MvBig { int H, w, h; };
inline MvBig MvBigOf(const rl::MvPic& p, int H) {
    MvBig b = {0, 0, 0}; if (!p.big.n) return b;
    for (int pct = kMvBigMost; pct >= 100; pct -= 10) {
        MvPaint d(H * pct / 100, 8); if (!d.ok) return b;
        d.dry = true; const int line = d.g.pad + d.Line(p.big, p.style, 0, 0), note = d.g.pad + d.Say(d.t.note, p.bigNote, 0, 0, 0);
        b.H = H * pct / 100; b.w = (line > note ? line : note) + d.g.pad; b.h = d.g.row + d.g.row * 7 / 10 + d.g.pad;
        if (b.w <= H * 16 / 9 * kMvBigWide / 100) break;
    }
    return b;
}
// The picture's size, then the picture itself: w x h premultiplied BGRA, cleared here. false = nothing to show, or Windows gave no memory
inline bool MvSize(const rl::MvPic& p, int look, int H, int* w, int* h) {
    MvPaint d(H, 8); *w = *h = 0;
    if (!d.ok || (!p.n && !p.big.n)) return false;
    d.dry = true; if (p.n) d.All(p, look, w, h);
    const MvBig b = MvBigOf(p, H); if (b.w > *w) *w = b.w;
    *h += b.h; *w += 4;
    return *w > 4 && *w < 4096 && *h > 0 && *h < 4096;
}
inline bool MvDraw(uint32_t* px, int w, int h, const rl::MvPic& p, int look, int H) {
    MvPaint d(H, w);
    if (!d.ok) return false;
    g_ctPic.px = px; g_ctPic.w = w; g_ctPic.h = h; g_ctPic.y0 = 0; g_ctPic.y1 = h; g_ctPic.fade = 255;
    memset(px, 0, (size_t)w * h * 4);
    const MvBig b = MvBigOf(p, H);
    if (look != kMvLookPlain) { osd::DrawRect(0, 0, (float)w, (float)h, 0xC0100E0Eu); if (look == kMvLookBox) osd::DrawRect(0, 0, (float)(d.g.pad / 4), (float)h, 0xFF5CB7E0u); else osd::DrawRect(0, (float)(h - 2), (float)w, 2, 0xFF5CB7E0u); }
    if (b.h) {
        MvPaint m(b.H, w); if (!m.ok) return false;
        const int x = d.g.pad, y = m.g.pad / 2; m.Line(p.big, p.style, x, y + m.g.row / 2);
        m.Say(m.t.note, p.bigNote, x, y + m.g.row + m.g.row * 3 / 10, p.bigWait ? 0xF3CF7A : 0xDAD5CB);
    }
    if (p.n) { g_ctPic.px = px + (size_t)w * b.h; g_ctPic.h = h - b.h; g_ctPic.y1 = h - b.h; h -= b.h; d.All(p, look, &w, &h); }
    return true;
}

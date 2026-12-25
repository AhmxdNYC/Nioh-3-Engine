// run_cards_draw.h - the picture of a choice: wide rows under each other, the one the player is on lit in gold, above them the head, below them a line about it and the buttons.
// Any PickFaces will do: cards, doors, weapons, finds, what comes after a death. Three rows in one column, or eight in two. Every line keeps to its place: a name too long
// for the big letters gets the small ones, and nothing lies on what stands at the right end. Draws into memory only; common/tests/rush_picks_draw_test.cpp draws the same pixels.
#pragma once
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "style_text.h"
#include "gdi_dib.h"
#include "run_cards_offer_calc.h"
#include "run_cards_icons_calc.h"

constexpr int kPkPlaces = 8;
struct PkView {
    n3run::PickFace face[kPkPlaces];
    int sel = 1, places = 0;               // places: how many rows, 0 = three. More than four stand in two columns, the first half on the left
    char head[48] = "Choose one";
    char next[96] = "";                    // under the head
    char list[320] = "";                   // under the rows, two lines at most
    char score[64] = "", foot[48] = "";    // the bottom, left and right
    char take[16] = "A";
};
inline void PkSet(PkView& v, int i, const n3run::PickFace& f) { v.face[i] = f; }
constexpr int kPkW = 1340, kPkH = 974;     // at 1080 lines
constexpr int kPkY = 46;                   // where it starts, of 1000 of the window's height

inline int PkPx(int v, int H) { const int p = (v * H + 540) / 1080; return p < 1 ? 1 : p; }
struct PkArt {
    uint32_t* px; int w, h, H;
    HDC dc; HBITMAP bm; HGDIOBJ old; uint32_t* mask;
    int cut = 0;  // so many texts did not fit their place
    int P(int v) const { return PkPx(v, H); }
    void Box(int x, int y, int bw, int bh, uint32_t rgb, unsigned a) { Shade(x, y, bw, bh, rgb, a, rgb, a); }
    void Shade(int x, int y, int bw, int bh, uint32_t c0, unsigned a0, uint32_t c1, unsigned a1) {  // from left to right
        for (int i = x < 0 ? 0 : x; px && i < x + bw && i < w; ++i) {
            const float t = (float)(i - x) / (float)bw;
            const uint32_t c = SmRgbLerp(c0, c1, t);
            const unsigned a = (unsigned)((float)a0 + ((float)a1 - (float)a0) * t + .5f);
            for (int j = y < 0 ? 0 : y; j < y + bh && j < h; ++j) SmPxOver(&px[j * w + i], c >> 16 & 255, c >> 8 & 255, c & 255, a);
        }
    }
    void Frame(int x, int y, int bw, int bh, int t, uint32_t rgb, unsigned a) {
        Box(x, y, bw, t, rgb, a); Box(x, y + bh - t, bw, t, rgb, a);
        Box(x, y + t, t, bh - 2 * t, rgb, a); Box(x + bw - t, y + t, t, bh - 2 * t, rgb, a);
    }
    // text in a box, cut with dots if it is too long; how: DT_LEFT / DT_CENTER / DT_RIGHT, DT_WORDBREAK. Only the box is touched: the picture is as big as the screen
    void Say(HFONT f, const char* s, int x, int y, int bw, int bh, UINT how, uint32_t rgb, float a = 1.f) {
        wchar_t t[400];
        if (!s[0] || bw <= 0 || !MultiByteToWideChar(CP_UTF8, 0, s, -1, t, 400)) return;
        if (how & DT_WORDBREAK) { SelectObject(dc, f); RECT q = {0, 0, bw, 0}; DrawTextW(dc, t, -1, &q, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX); cut += q.bottom > bh || q.right > bw; }
        else cut += Wide(f, s) > bw;
        if (!px) return;
        const int so = P(2), x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y, x1 = x + bw < w ? x + bw : w, y1 = y + bh < h ? y + bh : h;
        for (int j = y0; j < y1; ++j) if (x1 > x0) memset(mask + (size_t)j * w + x0, 0, (size_t)(x1 - x0) * 4);
        SelectObject(dc, f);
        RECT r = {x, y, x + bw, y + bh};
        DrawTextW(dc, t, -1, &r, how | DT_NOPREFIX | DT_END_ELLIPSIS | (how & DT_WORDBREAK ? DT_EDITCONTROL : DT_SINGLELINE | DT_VCENTER));
        GdiFlush();
        for (int go = 0; go < 2; ++go) for (int j = y0; j < y1; ++j) for (int i = x0; i < x1; ++i) {
            const unsigned c = mask[(size_t)j * w + i] & 255;
            if (!c) continue;
            const int d = go ? 0 : so;
            if (i + d >= w || j + d >= h) continue;
            const uint32_t col = go ? rgb : 0;
            SmPxOver(&px[(size_t)(j + d) * w + i + d], col >> 16 & 255, col >> 8 & 255, col & 255, (unsigned)((float)c * (go ? a : .75f * a) + .5f));
        }
    }
    int Wide(HFONT f, const char* s) {
        wchar_t t[400]; RECT r = {};
        if (!s[0] || !MultiByteToWideChar(CP_UTF8, 0, s, -1, t, 400)) return 0;
        SelectObject(dc, f);
        DrawTextW(dc, t, -1, &r, DT_CALCRECT | DT_NOPREFIX | DT_SINGLELINE);
        return r.right;
    }
    int Beside(HFONT f, const char* right, int bw) { const int r = Wide(f, right); return r ? bw - r - P(12) : bw; }  // the room a line has with this text at its right end
    // a shape (run_cards_icons_calc.h) in its ring, d wide
    void Icon(int icon, int x, int y, int d, uint32_t rgb) {
        if (!px) return;
        const float R = (float)d / 2;
        const auto ring = [&](float r0, float r1, uint32_t c, unsigned al) {
            for (int j = 0; j < d; ++j) for (int i = 0; i < d; ++i) {
                const int xx = x + i, yy = y + j;
                if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
                const float q = sqrtf(((float)i + .5f - R) * ((float)i + .5f - R) + ((float)j + .5f - R) * ((float)j + .5f - R));
                float in = r1 - q + .5f, out = q - r0 + .5f;
                in = in < 0 ? 0 : in > 1 ? 1 : in; out = out < 0 ? 0 : out > 1 ? 1 : out;
                SmPxOver(&px[(size_t)yy * w + xx], c >> 16 & 255, c >> 8 & 255, c & 255, (unsigned)((float)al * in * out + .5f));
            }
        };
        ring(-1.f, R - .5f, 0, 145);
        ring(R - 1.f - (float)P(4), R - 1.f, rgb, 255);
        const char* s = n3run::PickIconShape(icon);
        if (!s[0]) return;
        constexpr int k = 4;  // so many points for one, each way
        const int g = d * 62 / 100, n = g * k;
        void* bits = nullptr;
        HDC m = CreateCompatibleDC(nullptr);
        HBITMAP b = m ? N3Dib32(m, n, n, &bits) : nullptr;
        if (b && bits) {
            const HGDIOBJ was = SelectObject(m, b);
            memset(bits, 0, (size_t)n * n * 4);
            SetPolyFillMode(m, WINDING);
            PkShape(m, s, (float)n / 100.f);
            GdiFlush();
            const uint32_t* q = (const uint32_t*)bits;
            const int gx = x + (d - g) / 2, gy = y + (d - g) / 2;
            for (int j = 0; j < g; ++j) for (int i = 0; i < g; ++i) {
                int c = 0;
                for (int v = 0; v < k; ++v) for (int u = 0; u < k; ++u) c += (q[(size_t)(j * k + v) * n + i * k + u] & 255) != 0;
                if (c && gx + i >= 0 && gy + j >= 0 && gx + i < w && gy + j < h) SmPxOver(&px[(size_t)(gy + j) * w + gx + i], rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, (unsigned)c * 255 / (k * k));
            }
            SelectObject(m, was);
        }
        if (b) DeleteObject(b);
        if (m) DeleteDC(m);
    }
    static bool PkShape(HDC m, const char* s, float z) {  // false = a word it does not know
        float turn = 0, wide = 0; bool cut = false, open = false, ok = true;
        const auto end = [&] {
            if (!open) return;
            EndPath(m); open = false;
            const COLORREF c = cut ? 0 : RGB(255, 255, 255);
            const LOGBRUSH lb = {BS_SOLID, c, 0};
            const HPEN pen = wide > 0 ? ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND, (DWORD)(wide * z + .5f), &lb, 0, nullptr) : nullptr;
            const HBRUSH br = wide > 0 ? nullptr : CreateSolidBrush(c);
            const HGDIOBJ was = SelectObject(m, wide > 0 ? (HGDIOBJ)pen : (HGDIOBJ)br);
            if (wide > 0) StrokePath(m); else FillPath(m);
            SelectObject(m, was);
            DeleteObject(wide > 0 ? (HGDIOBJ)pen : (HGDIOBJ)br);
        };
        const auto num = [&] { char* e = nullptr; const float f = (float)strtod(s, &e); if (e == s) ok = false; s = e; return f; };
        float lx = 0, ly = 0;
        const auto at = [&](float x, float y) { const float a = turn * 3.14159265f / 180.f, dx = x - 50, dy = y - 50; const POINT p = {(LONG)((50 + dx * cosf(a) - dy * sinf(a)) * z + .5f), (LONG)((50 + dx * sinf(a) + dy * cosf(a)) * z + .5f)}; return p; };
        const auto curve = [&](float a, float b, float c, float d, float x, float y) { const POINT p[3] = {at(a, b), at(c, d), at(x, y)}; PolyBezierTo(m, p, 3); lx = x; ly = y; };
        for (; ok && *s;) {
            const char c = *s++;
            if (c == ' ') continue;
            if (c == 'f' || c == 'F' || c == 's' || c == 'S') { end(); cut = c == 'F' || c == 'S'; wide = c == 's' || c == 'S' ? num() : 0; BeginPath(m); open = true; }
            else if (c == 'T') { end(); turn = num(); }
            else if (!open) ok = false;
            else if (c == 'M' || c == 'L') { lx = num(); ly = num(); const POINT p = at(lx, ly); if (c == 'M') MoveToEx(m, p.x, p.y, nullptr); else LineTo(m, p.x, p.y); }
            else if (c == 'C') { float v[6]; for (float& q : v) q = num(); curve(v[0], v[1], v[2], v[3], v[4], v[5]); }
            else if (c == 'Q') { float v[4]; for (float& q : v) q = num(); curve(lx + (v[0] - lx) * 2 / 3, ly + (v[1] - ly) * 2 / 3, v[2] + (v[0] - v[2]) * 2 / 3, v[3] + (v[1] - v[3]) * 2 / 3, v[2], v[3]); }
            else if (c == 'O') {
                const float x = num(), y = num(), r = num(), e = r * .5523f; const POINT p = at(x + r, y);
                MoveToEx(m, p.x, p.y, nullptr);
                curve(x + r, y + e, x + e, y + r, x, y + r); curve(x - e, y + r, x - r, y + e, x - r, y); curve(x - r, y - e, x - e, y - r, x, y - r); curve(x + e, y - r, x + r, y - e, x + r, y);
                CloseFigure(m);
            } else if (c == 'Z') CloseFigure(m);
            else ok = false;
        }
        end();
        return ok;
    }
};
inline uint32_t PkKindRgb(int kind) { return kind == n3run::kPkBuff ? 0x7FD08A : kind == n3run::kPkDeal ? 0xECC15C : kind == n3run::kPkCurse ? 0xE0584E : 0xC9C4B8; }
inline int PkCols(int places) { return places > 4 ? 2 : 1; }
struct PkRowAt { int x, y, w, h; };
inline PkRowAt PkRowOf(const PkArt& a, int places, int i) {  // the same places for the painter and its test
    if (places > 4) { const int tall = (places + 1) / 2, cw = a.P(646), rh = a.P(148); return {i < tall ? a.P(18) : a.w - a.P(18) - cw, a.P(142) + i % tall * (rh + a.P(20)), cw, rh}; }
    const int rw = a.P(1290), rh = a.P(201); return {(a.w - rw) / 2, a.P(142) + i * (rh + a.P(27)), rw, rh};
}
struct PkFonts { HFONT head, sub, name, slim, text, note, tag, tiny; };
inline void PkRow(PkArt& a, const PkFonts& f, const n3run::PickFace& c, const PkRowAt& at, bool on, bool dense) {
    const uint32_t rgb = PkKindRgb(c.kind);
    int x = at.x, y = at.y, w = at.w, h = at.h;
    if (on) { const int g = a.P(dense ? 6 : 15); x -= g; w += 2 * g; y -= a.P(3); h += 2 * a.P(3); a.Shade(x, y, w, h, 0x4A3714, 246, 0x2A2010, 230); a.Frame(x, y, w, h, a.P(4), 0xFFD77A, 255); }
    else a.Shade(x, y, w, h, 0x17120E, 242, 0x17120E, 204);
    const int in = a.P(dense ? 20 : 39), d = a.P(dense ? 100 : 138), gap = a.P(dense ? 18 : 34), tx = at.x + in + d + gap;
    a.Icon(c.icon, at.x + in, at.y + (at.h - d) / 2, d, rgb);
    int right = a.Wide(f.tag, c.tag);
    const int r2 = a.Wide(f.tiny, c.right), room0 = at.w - in - d - gap - in;
    if (r2 > right) right = r2;
    if (right > room0 * 2 / 5) right = room0 * 2 / 5;
    const int rx = at.x + at.w - in - right, room = room0 - (right ? right + a.P(24) : 0), l1 = a.P(dense ? 28 : 34);
    const int ry = at.y + (at.h - l1 * (c.right[0] ? 2 : 1)) / 2;
    a.Say(f.tag, c.tag, rx, ry, right, l1, DT_RIGHT, rgb);
    a.Say(f.tiny, c.right, rx, ry + l1, right, l1, DT_RIGHT, 0xAAAAAA);
    const int nh = a.P(dense ? 40 : 56), th = a.P(dense ? 31 : 42), qh = a.P(dense ? 30 : 36);
    // a text too long for one line gets smaller letters or a second line; both, if something stands below it
    const bool wide = a.Wide(f.text, c.text) > room, less = wide && c.foot[0], two = wide && (!less || a.Wide(f.note, c.text) > room);
    const int tall = (two ? 2 : 1) * (less ? qh : th);
    int ty = at.y + (at.h - nh - tall - (c.foot[0] ? qh : 0) - (c.keys[0] ? qh : 0)) / 2;
    a.Say(a.Wide(f.name, c.name) > room ? f.slim : f.name, c.name, tx, ty, room, nh, DT_LEFT, 0xFFFFFF);
    a.Say(less ? f.note : f.text, c.text, tx, ty += nh, room, tall, two ? DT_LEFT | DT_WORDBREAK : DT_LEFT, on ? 0xF1EAD8 : 0xDDDDDD);
    a.Say(f.note, c.foot, tx, ty + tall, room, qh, DT_LEFT, 0xB9B3A6);
    a.Say(a.Wide(f.tag, c.keys) > room0 ? f.tiny : f.tag, c.keys, tx, ty + tall + (c.foot[0] ? qh : 0), room0, qh, DT_LEFT, 0xF0CE86);  // below the two words at the right end
}
// fills w x h (PkPx of kPkW x kPkH) premultiplied BGRA pixels. false = Windows gave no memory. cut: how many texts did not fit; px nullptr = only that is asked
inline bool PkPaint(uint32_t* px, int w, int h, int H, const PkView& v, int* cut = nullptr) {
    PkArt a = {px, w, h, H, CreateCompatibleDC(nullptr), nullptr, nullptr, nullptr};
    void* bits = nullptr;
    a.bm = a.dc ? N3Dib32(a.dc, px ? w : 1, px ? h : 1, &bits) : nullptr;
    if (!a.bm || !bits) { if (a.bm) DeleteObject(a.bm); if (a.dc) DeleteDC(a.dc); return false; }
    a.old = SelectObject(a.dc, a.bm);
    a.mask = (uint32_t*)bits;
    SetBkMode(a.dc, TRANSPARENT);
    SetTextColor(a.dc, RGB(255, 255, 255));
    const int places = v.places > 0 && v.places <= kPkPlaces ? v.places : n3run::kPickOffer;
    const bool dense = places > 4;
    const auto font = [&](int p, int weight, bool it, const wchar_t* face) { const int z = a.P(p); return CreateFontW(-(z < 9 ? 9 : z), 0, 0, 0, weight, it, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, face); };
    const PkFonts f = {font(54, FW_BOLD, true, L"Georgia"), font(27, FW_NORMAL, false, L"Segoe UI"), font(dense ? 31 : 42, FW_BOLD, false, L"Georgia"), font(dense ? 25 : 33, FW_BOLD, false, L"Georgia"),
                       font(dense ? 23 : 30, FW_NORMAL, false, L"Segoe UI"), font(dense ? 21 : 25, FW_NORMAL, false, L"Segoe UI"), font(dense ? 21 : 25, FW_BOLD, false, L"Segoe UI"), font(dense ? 19 : 23, FW_SEMIBOLD, false, L"Segoe UI")};
    if (px) memset(px, 0, (size_t)w * h * 4);
    a.Say(f.head, v.head, 0, 0, w, a.P(70), DT_CENTER, 0xF7D283);
    a.Say(f.sub, v.next, 0, a.P(72), w, a.P(40), DT_CENTER, 0xD6D2C8);
    for (int go = 0; go < 2; ++go) for (int i = 0; i < places; ++i) if ((i == v.sel) == (go == 1)) PkRow(a, f, v.face[i], PkRowOf(a, places, i), go == 1, dense);  // the lit one last: it is a little bigger
    a.Say(f.sub, v.list, a.P(60), a.P(838), w - a.P(120), a.P(78), DT_CENTER | DT_WORDBREAK, 0xF0DFB4);
    char t[96];
    snprintf(t, sizeof t, dense ? "Arrows / D-pad: choose      %s: take" : "Up / Down: choose      %s: take", v.take);
    a.Say(f.sub, t, w / 4, a.P(926), w / 2, a.P(42), DT_CENTER, 0xDDDDDD);
    a.Say(f.tiny, v.score, a.P(24), a.P(928), w / 4, a.P(38), DT_LEFT, 0xAAAAAA);
    a.Say(f.tiny, v.foot, w - w / 4 - a.P(24), a.P(928), w / 4, a.P(38), DT_RIGHT, 0xAAAAAA);
    if (cut) *cut = a.cut;
    SelectObject(a.dc, a.old);
    for (HFONT q : {f.head, f.sub, f.name, f.slim, f.text, f.note, f.tag, f.tiny}) DeleteObject(q);
    DeleteObject(a.bm); DeleteDC(a.dc);
    return true;
}

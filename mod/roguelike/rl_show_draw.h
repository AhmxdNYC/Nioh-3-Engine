// rl_show_draw.h - Roguelike: the HUD of a fight, painted into memory only: room, who is left, time, the cards. The choices and the end card are the common picture
// (common/run_cards_draw.h). tests/rl_page_test.cpp paints the same pixels.
#pragma once
#include "../common/run_cards_draw.h"

struct RlHudPic { char room[32], time[24], title[64], left[64], line[8][64]; int n; };       // line: the cards, one each. All of these are compared byte by byte: start from {}
constexpr int kRlHudW = 330;
inline int RlHudTall(const RlHudPic& p) { return 92 + (p.n ? 8 + 20 * p.n : 0); }

struct RlPaint {  // the surface and the fonts of one picture; ok = Windows gave the memory
    PkArt a; bool ok = false; HFONT name = nullptr, body = nullptr, tiny = nullptr;
    RlPaint(uint32_t* px, int w, int h, int H) : a{px, w, h, H, CreateCompatibleDC(nullptr), nullptr, nullptr, nullptr} {
        void* bits = nullptr;
        a.bm = a.dc ? N3Dib32(a.dc, w, h, &bits) : nullptr;
        if (!a.bm || !bits) return;
        a.old = SelectObject(a.dc, a.bm); a.mask = (uint32_t*)bits;
        SetBkMode(a.dc, TRANSPARENT); SetTextColor(a.dc, RGB(255, 255, 255));
        const auto font = [&](int p, int weight, bool it, const wchar_t* face) { const int z = a.P(p); return CreateFontW(-(z < 9 ? 9 : z), 0, 0, 0, weight, it, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, face); };
        name = font(24, FW_HEAVY, true, L"Georgia"); body = font(17, FW_NORMAL, false, L"Segoe UI"); tiny = font(15, FW_SEMIBOLD, false, L"Segoe UI");
        memset(px, 0, (size_t)w * h * 4);
        ok = true;
    }
    ~RlPaint() {
        if (ok) SelectObject(a.dc, a.old);
        for (HFONT f : {name, body, tiny}) if (f) DeleteObject(f);
        if (a.bm) DeleteObject(a.bm);
        if (a.dc) DeleteDC(a.dc);
    }
    RlPaint(const RlPaint&) = delete;
};
inline bool RlPaintHud(uint32_t* px, int w, int h, int H, const RlHudPic& p) {
    RlPaint d(px, w, h, H); PkArt& a = d.a;
    if (!d.ok) return false;
    const int x = a.P(14), iw = w - 2 * x;
    a.Box(0, 0, w, h, 0x0B0A0A, 150); a.Box(w - a.P(3), 0, a.P(3), h, SM_POP_GOLD, 220);
    a.Say(d.name, p.room, x, a.P(6), iw * 2 / 3, a.P(32), DT_LEFT, SM_POP_GOLD);
    a.Say(d.name, p.time, x + iw / 2, a.P(6), iw - iw / 2, a.P(32), DT_RIGHT, SM_POP_SILVER);
    a.Say(d.body, p.title, x, a.P(38), iw, a.P(24), DT_LEFT, 0xEFE9DE);
    a.Say(d.tiny, p.left, x, a.P(62), iw, a.P(22), DT_LEFT, 0xB9BEC6);
    for (int i = 0; i < p.n; ++i) a.Say(d.tiny, p.line[i], x, a.P(92 + 20 * i), iw, a.P(20), DT_LEFT, 0xE8C36A);
    return true;
}

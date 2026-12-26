// cf_hud.cpp - Combat Flow: the picture of the three weapon slots, in the overlay's own layer (recordings show it), else in a window of its own
// (common/pic_layer.h). Buttons as every overlay of ours shows them (common/button_shapes/button_pic.h). All sizes follow the 16:9 picture's height.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../n3engine/src/core_api.h"
#include "../common/overlay_wnd.h"
#include "../common/picture_geom.h"
#include "../common/button_shapes/button_pic.h"
#include "../shared/abi/overlay_abi.h"
#include "../shared/abi/menustate_abi.h"
#include "../shared/abi/gamestate_abi.h"
#include "../common/game_menu.h"
#include "../common/pic_layer.h"
#include "cf_hud.h"

namespace {
struct Look {
    int pad, row, icon, name, small, dia, gap;
    explicit Look(int H) {
        const auto P = [H](int v) { const int p = (v * H + 540) / 1080; return p < 1 ? 1 : p; };
        pad = P(12); row = P(28); icon = P(22); name = P(19) < 11 ? 11 : P(19); small = P(16) < 10 ? 10 : P(16); dia = P(8) < 4 ? 4 : P(8); gap = P(8);
    }
};
uint32_t Rgb(int col) {  // 0xRRGGBB
    return col == EWH_COL_HEADER ? 0xC8A86B : col == EWH_COL_ACTIVE ? 0xFFD872 : col == EWH_COL_NEXT ? 0xA6DCEE : col == EWH_COL_DIM ? 0x9AA0A6 : 0xECE6D6;
}
struct Pen {
    CtText t; bool ok = false; Look k;
    Pen(int H, int w) : k(H) {
        void* bits = nullptr;
        memset(&t, 0, sizeof t);
        t.w = w; t.h = k.name * 2;
        t.dc = CreateCompatibleDC(nullptr);
        t.bm = t.dc ? N3Dib32(t.dc, t.w, t.h, &bits) : nullptr;
        if (!t.bm || !bits) return;
        t.mask = (uint32_t*)bits; t.old = SelectObject(t.dc, t.bm);
        SetBkMode(t.dc, TRANSPARENT); SetTextColor(t.dc, RGB(255, 255, 255));
        t.name = CtFont(k.name, 1); t.caps = CtFont(k.name * 78 / 100, 1); t.note = CtFont(k.small, 0);
        ok = t.name && t.caps && t.note;
    }
    ~Pen() {
        if (t.dc) { SelectObject(t.dc, GetStockObject(SYSTEM_FONT)); if (t.old) SelectObject(t.dc, t.old); }
        for (HFONT f : {t.name, t.caps, t.note}) if (f) DeleteObject(f);
        if (t.bm) DeleteObject(t.bm);
        if (t.dc) DeleteDC(t.dc);
    }
    Pen(const Pen&) = delete;
    int KeysW() { return CtButtonW(&t, CTB_RB, k.icon) + k.gap / 2 + CtButtonW(&t, CTB_UP, k.icon) + k.gap; }
    HFONT FontOf(const EwHudModel& m, int i) { return i == m.activeRow ? t.name : t.note; }
    int LineW(const EwHudModel& m, int i) { return (m.key[i] ? KeysW() : 0) + CtTextW(t.dc, FontOf(m, i), m.lines[i]); }
};
void Diamond(int cx, int cy, int r, int state) {
    const uint32_t fill = state == EWH_DM_ACTIVE ? 0xF566D4FFu : state == EWH_DM_NEXT ? 0x73D4B86Cu : 0x59202428u;  // 0xAABBGGRR
    const uint32_t rim = state == EWH_DM_ACTIVE ? 0xFFB8F0FFu : state == EWH_DM_NEXT ? 0xF2F4E0A8u : state == EWH_DM_NORMAL ? 0xF290B4C4u : 0x80645E5Au;
    for (int dy = -r; dy <= r; ++dy) {
        const int n = r - abs(dy);
        if (n > 1) osd::DrawRect((float)(cx - n + 2), (float)(cy + dy), (float)(2 * n - 3), 1, fill);
        const int e = n < 2 ? n + 1 : 2;
        osd::DrawRect((float)(cx - n), (float)(cy + dy), (float)e, 1, rim);
        osd::DrawRect((float)(cx + n - e + 1), (float)(cy + dy), (float)e, 1, rim);
    }
}
void Size(Pen& p, const EwHudModel& m, int* w, int* h) {
    int most = p.k.dia * 14;
    for (int i = 0; i < m.nLines; ++i) { const int l = p.LineW(m, i); if (l > most) most = l; }
    *w = most + 2 * p.k.pad + 2;
    *h = m.nLines * p.k.row + p.k.pad + (m.hudStyle == EWH_STYLE_DIAMONDS ? p.k.dia * 3 : 0);
}
void Draw(uint32_t* px, int w, int h, const EwHudModel& m, int H, int pad) {
    Pen p(H, w);
    g_ctPic.px = px; g_ctPic.w = w; g_ctPic.h = h; g_ctPic.y0 = 0; g_ctPic.y1 = h; g_ctPic.fade = 255;
    memset(px, 0, (size_t)w * h * 4);
    if (!p.ok) return;
    const Look& k = p.k;
    CtRound(0, 0, (float)w, (float)h, (float)k.gap, 0xB04E9BC2u);
    CtRound(1, 1, (float)w - 2, (float)h - 2, (float)k.gap, 0xC00C0E10u);
    int y = k.pad / 2;
    if (m.hudStyle == EWH_STYLE_DIAMONDS) {
        const int cy = y + k.dia + k.gap / 2, step = k.dia * 4;
        osd::DrawRect((float)(w / 2 - step), (float)cy, (float)(2 * step), 1, 0x594C94B8u);
        for (int i = 0; i < 3; ++i) Diamond(w / 2 + (i - 1) * step, cy, k.dia, m.diamond[i]);
        y += k.dia * 3;
    }
    for (int i = 0; i < m.nLines; ++i, y += k.row) {
        const int cy = y + k.row / 2;
        int x = k.pad;
        if (m.hudStyle == EWH_STYLE_LIST && i == m.activeRow) osd::DrawRect(1, (float)y, (float)(w - 2), (float)k.row, 0x2E328AB8u);
        if (m.key[i]) {
            CtButton(&p.t, CTB_RB, pad, x, cy, k.icon); x += CtButtonW(&p.t, CTB_RB, k.icon) + k.gap / 2;
            CtButton(&p.t, CTB_UP, pad, x, cy, k.icon); x += CtButtonW(&p.t, CTB_UP, k.icon) + k.gap;
        }
        CtSay(&p.t, p.FontOf(m, i), m.lines[i], x, cy, w - x, Rgb(m.color[i]), 1, 0);
    }
}

N3PicLayer g_pic;
bool g_held;
struct Ctx { const EwHudModel* m; int H, pad; };
void Paint(uint32_t* px, int w, int h, void* c) { const Ctx* k = (const Ctx*)c; Draw(px, w, h, *k->m, k->H, k->pad); }
}  // namespace

extern "C" void CfHudShow(const CfHudLinks* l, const EwHudModel* m, int corner, int changed) {
    static int W, HH, lastPad = -1;
    g_pic.ov = (const N3OverlayApi*)l->overlay; g_pic.ms = (const N3MenuStateApi*)l->menuState; g_pic.gs = (const N3GameStateApi*)l->gameState;
    g_pic.id = N3OV_LAYER_WEAPONS; g_pic.cls = L"N3CombatFlowWeapons"; g_pic.log = l->log; g_held = true;
    const HWND game = m && m->nLines ? N3PicGameWindow() : nullptr;
    RECT c;
    if (!game || !GetClientRect(game, &c)) { N3PicHide(&g_pic); return; }
    int H = c.right * 9 / 16; if (H > c.bottom) H = c.bottom;
    const int pad = g_pic.ms && N3_SVC_HAS(g_pic.ms, N3MenuStateApi, button_style) && g_pic.ms->button_style ? g_pic.ms->button_style() : 0;
    const Ctx k = {m, H, pad < 0 || pad > 2 ? 0 : pad};
    int w, h, x, y;
    { Pen p(H, 8); if (!p.ok) { N3PicHide(&g_pic); return; } Size(p, *m, &w, &h); }
    if (w > c.right) w = c.right;
    EwHudPlace(corner, c.right, c.bottom, w, h, &x, &y);
    const bool paint = changed || c.right != W || c.bottom != HH || k.pad != lastPad || !N3PicUp(&g_pic);
    W = c.right; HH = c.bottom; lastPad = k.pad;
    N3PicShow(&g_pic, game, x, y, w, h, paint, Paint, (void*)&k);
}
extern "C" void CfHudDrop(void) { if (g_held) N3PicDrop(&g_pic); g_held = false; }
extern "C" int CfHudPaintTest(uint32_t* px, int cap, const EwHudModel* m, int H, int pad, int* w, int* h) {
    { Pen p(H, 8); if (!p.ok) return 0; Size(p, *m, w, h); }
    if (*w * *h > cap) return 0;
    Draw(px, *w, *h, *m, H, pad);
    return 1;
}

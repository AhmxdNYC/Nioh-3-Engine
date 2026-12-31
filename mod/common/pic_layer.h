// pic_layer.h - one picture of a mod on the game: in the overlay tool's own layer (so recordings of the game show it), else in a
// click-through window over the game. Shared by Attack Names and Combo Trials (moved out of attacknames.cpp, same behaviour).
// It hides by the menu's one rule for overlays, and during a load. Needs overlay_wnd.h, gdi_dib.h, game_menu.h, shared/abi/overlay_abi.h and
// shared/abi/menustate_abi.h before it. C++. One N3PicLayer belongs to one thread, which pumps messages.
#pragma once
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct N3PicLayer {
    const N3OverlayApi* ov;    // null = no overlay tool: always the window
    const N3MenuStateApi* ms;  // null = no mod menu: only a game menu hides it
    const N3GameStateApi* gs;  // null = loads and game menus are not known. The caller holds the service
    int id;                    // N3OV_LAYER_*
    const wchar_t* cls;        // window class
    void (*log)(const char* fmt, ...);
    int see;                   // opacity in % (overlay_place.h), 0 = not set: 100. The picture itself is not painted again for it
    int lay;                   // our layer is up
    bool layNo;                // this overlay does not know our layer
    HWND wnd; bool wndUp; RECT at; int wndSee;
    uint32_t* px; size_t cap;
};
typedef void (*N3PicPaint)(uint32_t* px, int w, int h, void* ctx);  // fills w x h premultiplied BGRA pixels; clears them itself

static HWND N3PicGameWindow() {  // the game's window while it is in front, else null
    const HWND h = GetForegroundWindow();
    DWORD pid = 0;
    RECT r;
    if (!h || !GetWindowThreadProcessId(h, &pid) || pid != GetCurrentProcessId() || IsIconic(h) || (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) return nullptr;
    return GetClientRect(h, &r) && r.right >= 400 && r.bottom >= 300 ? h : nullptr;
}
static void N3PicHideLayer(N3PicLayer* p) { if (p->lay) { p->ov->layer_hide(p->id); p->lay = 0; } }
static void N3PicHideWindow(N3PicLayer* p) { if (p->wndUp) { ShowWindow(p->wnd, SW_HIDE); p->wndUp = false; } }
static void N3PicHide(N3PicLayer* p) { N3PicHideLayer(p); N3PicHideWindow(p); }
static bool N3PicLoading(const N3PicLayer* p) {
    N3GameState s = {};
    s.size = sizeof s;
    return p->gs && p->gs->get(&s) && (s.on & N3GS_LOADING);
}
static bool N3PicHidden(const N3PicLayer* p) {  // a load, or a menu (the mod menu's "hide overlays" switches decide when there is one)
    N3GameState s = {};
    s.size = sizeof s;
    const int have = p->gs ? p->gs->get(&s) : 0;
    if (have && (s.on & N3GS_LOADING)) return true;
    return p->ms && p->ms->overlay_hide ? p->ms->overlay_hide() != 0 : N3GmOf(&s, have, N3GS_GATE_OVERLAY) > 0;
}
static void N3PicDrop(N3PicLayer* p) {  // everything away; the caller lets go of gs itself
    N3PicHideLayer(p);
    if (p->wnd) {
        DestroyWindow(p->wnd);
        p->wnd = nullptr; p->wndUp = false;
        UnregisterClassW(p->cls, GetModuleHandleW(nullptr));
    }
    free(p->px); p->px = nullptr; p->cap = 0;
    p->ov = nullptr; p->ms = nullptr;
}
static bool N3PicLive(const N3PicLayer* p) { return p->ov && !p->layNo && p->ov->layer_live && p->ov->layer_live(); }
static bool N3PicUp(const N3PicLayer* p) { return N3PicLive(p) ? p->lay != 0 : p->wndUp; }  // false = the next picture has to be painted
static int N3PicSee(const N3PicLayer* p) { return p->see > 0 && p->see < 100 ? p->see : 100; }
static bool N3PicToLayer(N3PicLayer* p, int x, int y, int w, int h, const RECT& c, bool paint, N3PicPaint fn, void* ctx) {
    if (paint) fn(p->px, w, h, ctx);
    const int ok = p->ov->layer_set(p->id, x, y, w, h, c.right, c.bottom, paint ? p->px : nullptr, w * 4, (float)N3PicSee(p) / 100.f);
    if (ok) { p->lay = 1; return true; }
    p->lay = 0;
    if (paint) { p->layNo = true; p->log("the overlay tool refused the layer (an older version?): drawing in a window of its own"); }
    return false;
}
static void N3PicToWindow(N3PicLayer* p, const RECT& at, int w, int h, bool paint, N3PicPaint fn, void* ctx) {
    if (!p->wnd && !(p->wnd = N3OverlayCreate(p->cls))) return;
    if (!p->wndUp || memcmp(&at, &p->at, sizeof at)) {
        SetWindowPos(p->wnd, HWND_TOPMOST, at.left, at.top, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        p->at = at; p->wndUp = true; paint = true;
    }
    const int see = N3PicSee(p);
    if (!paint && see == p->wndSee) return;
    p->wndSee = see;
    BLENDFUNCTION b = {AC_SRC_OVER, 0, (BYTE)((see * 255 + 50) / 100), AC_SRC_ALPHA};
    if (!paint) { UpdateLayeredWindow(p->wnd, nullptr, nullptr, nullptr, nullptr, nullptr, 0, &b, ULW_ALPHA); return; }
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bm = dc ? N3Dib32(dc, w, h, &bits) : nullptr;
    if (bm && bits) {
        const HGDIOBJ old = SelectObject(dc, bm);
        fn((uint32_t*)bits, w, h, ctx);
        GdiFlush();
        POINT o = {0, 0}; SIZE sz = {w, h};
        UpdateLayeredWindow(p->wnd, nullptr, nullptr, &sz, dc, &o, 0, &b, ULW_ALPHA);
        SelectObject(dc, old);
    }
    if (bm) DeleteObject(bm);
    if (dc) DeleteDC(dc);
}
// Shows the picture at x, y in the client area of the game's window (null = the game is not in front), or hides it. paint = it changed; else the last one is kept up.
static void N3PicShow(N3PicLayer* p, HWND game, int x, int y, int w, int h, bool paint, N3PicPaint fn, void* ctx) {
    if (!game || N3PicHidden(p)) { N3PicHide(p); return; }
    RECT c; POINT o = {0, 0};
    GetClientRect(game, &c); ClientToScreen(game, &o);
    const size_t need = (size_t)w * h * 4;
    if (need > p->cap) { free(p->px); p->px = (uint32_t*)malloc(need); p->cap = p->px ? need : 0; p->lay = 0; paint = true; if (!p->px) return; }
    if (N3PicLive(p) && (N3PicToLayer(p, x, y, w, h, c, paint, fn, ctx) || (!paint && N3PicToLayer(p, x, y, w, h, c, true, fn, ctx)))) { N3PicHideWindow(p); return; }
    N3PicHideLayer(p);
    const RECT at = {o.x + x, o.y + y, o.x + x + w, o.y + y + h};
    N3PicToWindow(p, at, w, h, paint, fn, ctx);
}

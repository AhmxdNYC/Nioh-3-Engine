// sc_overlay.cpp - the soul core overlay window (TASK #137000 / #137007 / #138501), moved from Boss Rematch's ui.cpp (tools plan S25).
// Its own small layered topmost window and thread, bottom left of the game window. Hidden while a game menu or the mod menu
// is open (the mod menu's rule, without one the GameState tool for game menus), the game is not in front or minimized, Soul Cores is off on the Mods
// page, or there is nothing to show. Lines and look come from sc_menu.cpp (ScOverlayLines / ScOverlayLook).
#include "sc_addon.h"
#include "sc_menu.h"

#include <atomic>
#include <cstdio>
#include <cstring>

#include "../shared/gdi_stroke_text.h"
#include "../common/panel_beside.h"
#include "../common/game_menu.h"
#include "../shared/abi/menustate_abi.h"
#include "../shared/loader_ctx.h"

namespace addon {
namespace {
// The game's main window: a visible, unowned window of this process at least 320 px wide that is not one of our overlays.
bool IsGameWindow(HWND h, HWND ours1, HWND ours2) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || h == ours1 || h == ours2 || !IsWindowVisible(h) || GetWindow(h, GW_OWNER)) return false;
    RECT r;
    GetClientRect(h, &r);
    return r.right - r.left >= 320;
}
const N3MenuStateApi* MenuState() {
    const Nioh3CoreApi* core = ScCore();
    if (!NIOH3_CORE_HAS_V4(core)) return nullptr;
    uint32_t sz = 0;
    const auto* ms = (const N3MenuStateApi*)core->svc_get(N3_MENUSTATE_SVC, 1, &sz);  // v1 fields only
    if (ms && sz >= sizeof(N3MenuStateApi)) return ms;
    static std::atomic<bool> said{false};  // the menu may load after this mod: missing only once the loader is done
    if (core->ctx_get(N3CTX_LOADER_DONE, 0) == 1 && !said.exchange(true)) Log("SOULCORES: no 'menustate' service (the Menu & Overlay tool is missing or off): no mod menu; the GameState tool says when the overlay hides");
    return nullptr;
}
// human #156704: hidden while a game menu or the mod menu is open: the mod menu's rule with the player's switches,
// without a mod menu the GameState tool
bool OverlayHide() {
    const N3MenuStateApi* ms = MenuState();
    const char* why;
    const bool hide = N3OverlayHideNow("SoulCores overlay", ms ? ms->overlay_hide : nullptr, &why) != 0;
    if (why) Log("SOULCORES: %s: the overlay stays on screen while a game menu is open", why);
    return hide;
}
}  // namespace

// TASK #137000 (human #136998 / #137004): soul core overlay, bottom left of the game window. Its own small layered topmost window and thread,
// so it needs no overlay service. Hidden while a menu is open (OverlayHide), the game is not in front or minimized,
// or there is nothing to show. Text is the menu's stroke font on the toast panel colour; redrawn only when a line changes.
namespace scov {
HWND g_wnd = nullptr, g_gameWnd = nullptr;
HANDLE g_kick = CreateEventW(nullptr, FALSE, FALSE, nullptr);  // TASK #137007: F2 / F3 / F4 wake the thread at once
char g_lines[3][64] = {};  // two of the overlay, one for the note beside the menu
uint32_t g_colors[3] = {};
int g_n = 0, g_px = 20, g_adv = 10, g_box = 1, g_bold = 0;
uint32_t g_panel = 0x181210;
BOOL CALLBACK FindGameOv(HWND h, LPARAM) {
    if (!IsGameWindow(h, g_wnd, nullptr)) return TRUE;
    g_gameWnd = h; return FALSE;
}
void PaintOv(HDC dc, int w, int h) {
    HBRUSH key = CreateSolidBrush(RGB(255, 0, 255)); RECT all = {0, 0, w, h}; FillRect(dc, &all, key); DeleteObject(key);
    if (g_box) { HBRUSH bg = CreateSolidBrush(g_panel & 0xFFFFFF); FillRect(dc, &all, bg); DeleteObject(bg); }
    const int lh = g_px + g_px / 5, pad = g_px / 3, o = g_px / 14 > 1 ? g_px / 14 : 1;
    for (int i = 0; i < g_n; ++i) {
        const int x = pad, y = pad + i * lh, len = (int)strlen(g_lines[i]);
        if (!g_box) {  // TASK #137007: no panel -> a dark outline keeps the text readable on any background (the style meter's look)
            SetTextColor(dc, RGB(0, 0, 0));
            static const int d[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, 1}, {-1, 1}, {1, -1}};
            for (const auto& k : d) N3StrokeText(dc, x + k[0] * o + (g_bold ? o : 0) * (k[0] > 0), y + k[1] * o, g_lines[i], len, g_px, g_adv);
        }
        SetTextColor(dc, g_colors[i] & 0xFFFFFF);
        N3StrokeText(dc, x, y, g_lines[i], len, g_px, g_adv);
        if (g_bold) N3StrokeText(dc, x + o, y, g_lines[i], len, g_px, g_adv);  // Bold: the strokes once more, one step right
    }
}
// TASK #138501 (human #138497): 'Game' font = the style meter's in-game letters (Nioh3Training style_meter_draw.h SmGameLetter: Cambria,
// cream 0xECE6D6, soft black shadow at 70%), drawn as per-pixel alpha (premultiplied) so the anti-aliased edges never blend with a colour key.
// The yokai name is cream; the ' | S / FS / T / TM' tag keeps the line's theme colour.
constexpr uint32_t kGameCream = 0xD6E6EC;  // COLORREF of the style meter's SM_GAME_TEXT_RGB 0xECE6D6
HFONT GameFont(int px) { return CreateFontW(-px, 0, 0, 0, FW_NORMAL, FALSE, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Cambria"); }
int GameMeasure(const char* s, int px) {
    HDC dc = CreateCompatibleDC(nullptr); HFONT f = GameFont(px); int cx = 0;
    if (dc && f) { HGDIOBJ of = SelectObject(dc, f); SIZE sz = {}; GetTextExtentPoint32A(dc, s, (int)strlen(s), &sz); cx = sz.cx; SelectObject(dc, of); }
    if (f) DeleteObject(f);
    if (dc) DeleteDC(dc);
    return cx;
}
inline void PmOver(uint32_t& d, uint32_t rgb, float a) {  // premultiplied src-over into BGRA; rgb = COLORREF
    if (a <= 0.f) return;
    const float r = (float)(rgb & 255), g = (float)((rgb >> 8) & 255), b = (float)((rgb >> 16) & 255), k = 1.f - a;
    const float db = (float)(d & 255), dg = (float)((d >> 8) & 255), dr = (float)((d >> 16) & 255), da = (float)(d >> 24);
    d = ((uint32_t)(da * k + 255.f * a + .5f) << 24) | ((uint32_t)(dr * k + r * a + .5f) << 16) | ((uint32_t)(dg * k + g * a + .5f) << 8) |
        (uint32_t)(db * k + b * a + .5f);
}
// PaintGameOv helpers (split #164808)
static __forceinline void PgoFree(const HFONT& f, const HBITMAP& mb, const HBITMAP& bm, const HDC& mdc, const HDC& dc, const HDC& scr) {
    if (f) DeleteObject(f);
    if (mb) DeleteObject(mb);
    if (bm) DeleteObject(bm);
    DeleteDC(mdc); DeleteDC(dc); ReleaseDC(nullptr, scr);
}
void PaintGameOv(HWND wnd, BYTE alpha) {
    RECT r; GetClientRect(wnd, &r); const int w = r.right, h = r.bottom; if (w <= 0 || h <= 0) return;
    HDC scr = GetDC(nullptr), dc = CreateCompatibleDC(scr), mdc = CreateCompatibleDC(scr);
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    uint32_t *bits = nullptr, *mask = nullptr;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0), mb = CreateDIBSection(mdc, &bi, DIB_RGB_COLORS, (void**)&mask, nullptr, 0);
    HFONT f = GameFont(g_px);
    if (bm && mb && f && bits && mask) {
        HGDIOBJ ob = SelectObject(dc, bm), omb = SelectObject(mdc, mb), of = SelectObject(mdc, f);
        memset(bits, 0, (size_t)w * h * 4);
        if (g_box) for (size_t i = 0; i < (size_t)w * h; ++i) PmOver(bits[i], g_panel & 0xFFFFFF, 0.62f);
        SetBkMode(mdc, TRANSPARENT); SetTextColor(mdc, RGB(255, 255, 255));
        const int lh = g_px + g_px / 4, pad = g_px / 3, so = g_px / 16 > 1 ? g_px / 16 : 1;
        for (int i = 0; i < g_n; ++i) {
            memset(mask, 0, (size_t)w * h * 4);
            const char* line = g_lines[i]; const char* bar = strstr(line, " | ");
            SIZE all = {}, nm = {}; GetTextExtentPoint32A(mdc, line, (int)strlen(line), &all);
            if (bar) GetTextExtentPoint32A(mdc, line, (int)(bar - line), &nm); else nm = all;
            const int x0 = (w - all.cx) / 2, y0 = pad + i * lh;  // each line centred
            TextOutA(mdc, x0, y0, line, (int)strlen(line)); GdiFlush();
            const int split = x0 + nm.cx;
            for (int pass = 0; pass < 2; ++pass)  // 0 = soft shadow (+so, +so) and a faint outline, 1 = the letters
                for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
                    const uint32_t m = mask[(size_t)y * w + x];
                    const unsigned c8 = (m & 255) > ((m >> 8) & 255) ? (m & 255) : ((m >> 8) & 255);
                    if (!c8) continue;
                    const float c = c8 / 255.f;
                    if (pass == 0) {
                        if (x + so < w && y + so < h) PmOver(bits[(size_t)(y + so) * w + x + so], 0, 0.7f * c);
                        static const int d[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
                        for (const auto& k : d) {
                            const int xx = x + k[0], yy = y + k[1];
                            if (xx >= 0 && yy >= 0 && xx < w && yy < h) PmOver(bits[(size_t)yy * w + xx], 0, 0.35f * c);
                        }
                    } else {
                        PmOver(bits[(size_t)y * w + x], x < split ? kGameCream : (g_colors[i] & 0xFFFFFF), c);
                    }
                }
        }
        POINT origin = {0, 0}; SIZE size = {w, h}; BLENDFUNCTION blend = {AC_SRC_OVER, 0, alpha, AC_SRC_ALPHA};
        UpdateLayeredWindow(wnd, scr, nullptr, &size, dc, &origin, 0, &blend, ULW_ALPHA);
        SelectObject(mdc, of); SelectObject(mdc, omb); SelectObject(dc, ob);
    }
    PgoFree(f, mb, bm, mdc, dc, scr);
}
LRESULT CALLBACK OvProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProcW(h, m, w, l);
}
DWORD WINAPI OvThread(void*) {
    WNDCLASSEXW wc = {sizeof(wc)};
    wc.lpfnWndProc = OvProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"Nioh3SoulCoresOverlay";
    RegisterClassExW(&wc);
    g_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP,
                            0, 0, 10, 10, nullptr, nullptr, wc.hInstance, nullptr);
    if (!g_wnd) { Log("SoulCoreOverlay: window could not be created (%lu)", GetLastError()); return 0; }
    Log("SoulCoreOverlay: ready ([Menu] SoulCoreOverlay, TASK #137000)");
    bool shown = false; RECT last = {};
    char was[3][64] = {}; uint32_t wasC[3] = {}; int wasN = -1, wasPx = 0;
    int wasLook[7] = {};
    for (;;) {
        WaitForSingleObject(g_kick, 250);  // TASK #137007: F2 / F3 / F4 set it
        MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        if (!g_gameWnd || !IsWindow(g_gameWnd)) { g_gameWnd = nullptr; EnumWindows(FindGameOv, 0); }
        char lines[3][64] = {}; uint32_t colors[3] = {};
        // human #144039 ('Soul core overlay broke not showing at all'): live 01:25 the foreground window was this overlay window itself
        // (class Nioh3BossRematchSoulCoreOverlay then, pid of the game), so 'game in front' was false and the overlay stayed hidden; keys went to it too.
        // A launcher/focus helper that activates the game process's first visible top-level window can pick it. The overlay must never hold
        // the focus: hand it straight back to the game window (we are the foreground process, so SetForegroundWindow is allowed).
        HWND fgw = GetForegroundWindow();
        if (fgw == g_wnd && g_gameWnd && IsWindow(g_gameWnd)) {
            const BOOL back = SetForegroundWindow(g_gameWnd);
            static int focusLogs = 0;
            if (focusLogs < 20) { ++focusLogs; Log("SoulCoreOverlay: the overlay window had the focus; handed it back to the game window (%s)", back ? "ok" : "refused"); }
            fgw = GetForegroundWindow();
        }
        const bool fg = g_gameWnd && !IsIconic(g_gameWnd) && (fgw == g_gameWnd || fgw == g_wnd);
        const bool hidden = OverlayHide();  // human #156704: over a game menu or the mod menu
        int n = 0;
        if (fg && !hidden && ModOn()) {
            n = ScOverlayLines(lines, colors, 2);  // Boss Rush has its own HUD (the overlay), not this window
        }
        if (n <= 0) { if (shown) { ShowWindow(g_wnd, SW_HIDE); shown = false; } continue; }
        RECT cr; GetClientRect(g_gameWnd, &cr); POINT o = {0, 0}; ClientToScreen(g_gameWnd, &o);
        if (cr.right <= 0 || cr.bottom <= 0) continue;
        int look[7] = {}; ScOverlayLook(look);  // TASK #137007: size %, x / y per-mille, opacity %, box, font, panel
        const int base = cr.bottom / 54 < 14 ? 14 : cr.bottom / 54;  // 20 px at 1080p, the menu's size
        const int px = base * look[0] / 100 < 8 ? 8 : base * look[0] / 100;
        const bool game = look[5] == 3;  // TASK #138501: the style meter's letters
        const int adv = look[5] == 1 ? N3StrokeWidth(px) * 6 / 5 : N3StrokeWidth(px), bold = look[5] == 2;
        const int ol = game ? 2 + 2 * (px / 16 > 1 ? px / 16 : 1) : look[4] ? 0 : 2 * (px / 14 > 1 ? px / 14 : 1);  // room for the outline / shadow
        const int lh = game ? px + px / 4 : px + px / 5, pad = px / 3;
        int x = 0, y = 0, w = 0, h = 0;
        const auto place = [&] {  // where the settings put it, client coordinates
            int wmax = 0;
            for (int i = 0; i < n; ++i) { const int cx = game ? GameMeasure(lines[i], px) : N3StrokeMeasure((int)strlen(lines[i]), px, adv).cx; if (cx > wmax) wmax = cx; }
            w = wmax + 2 * pad + ol + (bold ? px / 14 + 1 : 0); h = n * lh + 2 * pad + (game ? ol : 0);
            // TASK #138501: x = the overlay's centre (under the game's left item HUD by default), y = its bottom edge
            x = (int)((long long)cr.right * look[1] / 1000) - w / 2; y = (int)((long long)cr.bottom * look[2] / 1000) - h;
            if (x + w > cr.right) x = cr.right - w;
            if (x < 0) x = 0;
            if (y < 0) y = 0;
        };
        place();
        int aside = 0, bw = w;
        N3PanelBeside(x, y, &bw, h, cr.right, cr.bottom, px, &aside);
        if (aside) {  // on its own page the open mod menu covers that spot: beside the menu, with one line that says so (common/panel_beside.h)
            snprintf(lines[n], sizeof lines[n], "%s", N3_BESIDE_NOTE); colors[n++] = RGB(255, 200, 90);
            place();
            x = N3PanelBeside(x, y, &w, h, cr.right, cr.bottom, px, &aside);
        }
        x += o.x; y += o.y;
        const RECT want = {x, y, x + w, y + h};
        const bool changed = n != wasN || px != wasPx || memcmp(lines, was, sizeof was) || memcmp(colors, wasC, sizeof wasC) || memcmp(look, wasLook, sizeof look);
        if (!shown || memcmp(&want, &last, sizeof last)) {
            SetWindowPos(g_wnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            last = want; shown = true;
        }
        if (changed || wasN < 0) {
            memcpy(g_lines, lines, sizeof g_lines); memcpy(g_colors, colors, sizeof g_colors); g_n = n; g_px = px;
            g_adv = adv; g_box = look[4]; g_bold = bold; g_panel = (uint32_t)look[6];
            const int op = look[3] < 20 ? 20 : look[3] > 100 ? 100 : look[3];
            if (game) PaintGameOv(g_wnd, (BYTE)((op * 255 + 50) / 100));  // TASK #138501
            else N3StrokeWindowAlpha(g_wnd, PaintOv, (BYTE)((op * 255 + 50) / 100));  // TASK #137543: rounded, 92% = 235 like #137000
            memcpy(was, lines, sizeof was); memcpy(wasC, colors, sizeof wasC); wasN = n; wasPx = px; memcpy(wasLook, look, sizeof look);
        }
    }
}
}  // namespace scov
void ScOverlayKick() { if (scov::g_kick) SetEvent(scov::g_kick); }
void ScOverlayStart() {
    if (HANDLE ov = CreateThread(nullptr, 0, scov::OvThread, nullptr, 0, nullptr)) CloseHandle(ov);  // TASK #137000
}
}  // namespace addon
// crouchcancel.c (C): the crouch cancel panel asks the mod menu's rule; no menu mod = it stays.
extern "C" int ScOverlayHiddenAny(void) {
    const N3MenuStateApi* ms = addon::MenuState();
    return ms && ms->overlay_hide ? ms->overlay_hide() : 0;
}

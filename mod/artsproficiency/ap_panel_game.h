// Arts Proficiency Info panel (TASK #197465, human #197461), built into Nioh3ArtsProficiency.dll (mod/artsproficiency).
// Batch F: the DLL runs its own tracker (common/ap_tracker.h: g_ap, g_ap_lock, g_ap_ver, g_ap_ok, step settings), no Training.
// Click-through topmost layered GDI window on the right of the game picture, own thread, hidden while the game is not in front,
// a menu is open (on this mod's own page it stays, beside the menu: common/panel_beside.h) or the Mods page has the mod off. [ArtsProficiency] Info (default 0) and ap_place.h.
#include "../common/ap_track_calc.h"
#include "../shared/gdi_stroke_text.h"
#include "../common/panel_beside.h"
#include "../common/overlay_place.h"  // size, position, opacity
#include "ap_place.h"
static volatile LONG g_ap_info, g_ap_thread;
static N3Ovp g_ap_place = {&k_ap_place};
static char g_ap_ini[MAX_PATH];
static HWND g_ap_wnd, g_ap_game;
static DWORD WINAPI ApThread(LPVOID p);
static void ApPanelLoadIni(const char* ini) {
    snprintf(g_ap_ini, sizeof g_ap_ini, "%s", ini);
    InterlockedExchange(&g_ap_info, GetPrivateProfileIntA("ArtsProficiency", "Info", 0, ini) ? 1 : 0);
    N3OvpLoad(&g_ap_place, ini);
    Log("ARTS PROFICIENCY: [ArtsProficiency] Info %d (panel at %d / %d of 1000)", (int)g_ap_info, N3OvpGet(&g_ap_place, N3OVP_X), N3OvpGet(&g_ap_place, N3OVP_Y));
}
static void ApPanelTick(void) {
    if (g_ap_info && !g_ap_thread && InterlockedExchange(&g_ap_thread, 1) == 0) { HANDLE t = CreateThread(0, 0, ApThread, 0, 0, 0); if (t) CloseHandle(t); else Log("ARTS PROFICIENCY: draw thread failed (%lu)", GetLastError()); }
}
static int ApInfoGet(void) { return (int)g_ap_info; }
static int ApInfoSet(int on) {
    InterlockedExchange(&g_ap_info, on ? 1 : 0);
    if (g_ap_ini[0]) WritePrivateProfileStringA("ArtsProficiency", "Info", on ? "1" : "0", g_ap_ini);
    Log("ARTS PROFICIENCY: info panel %s (mod menu)", on ? "on" : "off");
    return (int)g_ap_info;
}
#define AP_KEY RGB(255, 0, 255)
static int g_ap_W, g_ap_H, g_ap_aside;
static int ApWidth(int fontPx) { return N3StrokeWidth(fontPx) * 24; }
static void ApPaint(HDC dc, int w, int h) {
    ApTrack a; AcquireSRWLockShared(&g_ap_lock); a = g_ap; ReleaseSRWLockShared(&g_ap_lock);
    { RECT r = {0, 0, w, h}; HBRUSH b = CreateSolidBrush(AP_KEY); FillRect(dc, &r, b); DeleteObject(b); }
    char l[AP_LINES][48]; ApLines(&a, ApPct10(&a, g_cfg_ap_step_ms, g_cfg_ap_step_pct10), l);
    const BnGeo g = N3OvpPanel(&g_ap_place, g_ap_W, g_ap_H, ApWidth, AP_LINES); const int adv = N3StrokeWidth(g.fontPx);
    for (int i = 0; i < AP_LINES; ++i) {
        const COLORREF c = i == 0 ? (a.active ? RGB(255, 205, 90) : RGB(170, 170, 170)) : i == 1 && a.active ? RGB(255, 225, 150) : RGB(235, 230, 225);
        SetTextColor(dc, c); N3StrokeText(dc, 0, i * g.pitch, l[i], (int)strlen(l[i]), g.fontPx, adv);
    }
    if (g_ap_aside) N3BesideNote(dc, 0, AP_LINES * g.pitch, g.fontPx, N3_BESIDE_NOTE);
}
static BOOL CALLBACK ApFind(HWND h, LPARAM lp) { (void)lp;
    DWORD pid; GetWindowThreadProcessId(h, &pid); if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || h == g_ap_wnd || GetWindow(h, GW_OWNER)) return TRUE;
    wchar_t cls[64]; if (GetClassNameW(h, cls, 64) && !wcsncmp(cls, L"Nioh3Training", 13)) return TRUE;  // the mod's other overlay windows
    RECT r; GetClientRect(h, &r); if (r.right < 400 || r.bottom < 300) return TRUE;
    g_ap_game = h; return FALSE;
}
static LRESULT CALLBACK ApProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; BeginPaint(h, &ps);
        __try { N3StrokeWindowAlpha(h, ApPaint, N3OvpAlpha(&g_ap_place)); } __except (EXCEPTION_EXECUTE_HANDLER) { n3_stroke_layered = 0; }
        EndPaint(h, &ps); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static DWORD WINAPI ApThread(LPVOID p) {
    (void)p;
    WNDCLASSEXW wc = {sizeof wc}; wc.lpfnWndProc = ApProc; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"Nioh3TrainingArtsProficiency";
    RegisterClassExW(&wc);
    g_ap_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 100, 10, 0, 0, wc.hInstance, 0);
    if (!g_ap_wnd) { Log("ARTS PROFICIENCY: overlay window failed (%lu), panel not drawn", GetLastError()); return 0; }
    Log("ARTS PROFICIENCY: overlay window ready");
    int shown = 0; LONG lastVer = -1, placeVer = 0; RECT last = {0};
    for (;;) {
        Sleep(50);
        MSG msg; while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        if (!g_ap_game || !IsWindow(g_ap_game)) { g_ap_game = 0; EnumWindows(ApFind, 0); }
        const uint8_t* gs = GameState();
        const int want = g_ap_info && g_ap_ok == 1 && PlayerChar() && !(gs && gs[2]) && g_ap_game && !IsIconic(g_ap_game) && GetForegroundWindow() == g_ap_game && !MtOverlayHidden() && MtModOn();
        if (!want) { if (shown) { ShowWindow(g_ap_wnd, SW_HIDE); shown = 0; } continue; }
        RECT cr; GetClientRect(g_ap_game, &cr); POINT o = {0, 0}; ClientToScreen(g_ap_game, &o);
        g_ap_W = cr.right; g_ap_H = cr.bottom;
        const BnGeo g = N3OvpPanel(&g_ap_place, cr.right, cr.bottom, ApWidth, AP_LINES);
        int ww = ApWidth(g.fontPx); const int px = N3PanelBeside(g.x, g.top, &ww, g.pitch * AP_LINES, cr.right, cr.bottom, g.fontPx, &g_ap_aside), wh = g.pitch * (AP_LINES + g_ap_aside);
        RECT want_r = {o.x + px, o.y + g.top, o.x + px + ww, o.y + g.top + wh};
        if (!shown || memcmp(&want_r, &last, sizeof last)) {
            SetWindowPos(g_ap_wnd, HWND_TOPMOST, want_r.left, want_r.top, ww, wh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            last = want_r; shown = 1; lastVer = -1;
        }
        const LONG v = g_ap_ver; if ((v != lastVer) | N3OvpNew(&g_ap_place, &placeVer)) { lastVer = v; InvalidateRect(g_ap_wnd, 0, FALSE); }
    }
}

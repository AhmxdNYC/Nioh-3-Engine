// ap_fx_preview.h - the colour preview of the ki colour rows: a bar at the bottom of the game picture for a few seconds after a colour row
// changed, from the effect's dark parts to its brightest ones, as ap_fx_calc.h will paint them. Click-through GDI window on its own thread,
// made at the first change. Needs Log, MtModOn.
#ifndef N3_AP_FX_PREVIEW_H
#define N3_AP_FX_PREVIEW_H
#include "ap_fx_calc.h"
enum { APFX_SHOW_MS = 4000, APFX_STEPS = 64 };
static volatile LONG g_fxp_color, g_fxp_until, g_fxp_thread;
static HWND g_fxp_game;
static BOOL CALLBACK ApFxPreviewFind(HWND h, LPARAM lp) { (void)lp;  // the game's own window
    DWORD pid; GetWindowThreadProcessId(h, &pid); if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || GetWindow(h, GW_OWNER)) return TRUE;
    wchar_t cls[64]; if (GetClassNameW(h, cls, 64) && !wcsncmp(cls, L"Nioh3Training", 13)) return TRUE;  // the mods' overlay windows
    RECT r; GetClientRect(h, &r); if (r.right < 400 || r.bottom < 300) return TRUE;
    g_fxp_game = h; return FALSE;
}
static LRESULT CALLBACK ApFxPreviewProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; const HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        const uint32_t c = (uint32_t)g_fxp_color;
        for (int i = 0; i < APFX_STEPS; ++i) {
            const uint8_t m = (uint8_t)(i * 255 / (APFX_STEPS - 1)); uint8_t p[4] = {m, m, m, 255}; ApFxBytes(c, p);
            const RECT s = {r.right * i / APFX_STEPS, 0, r.right * (i + 1) / APFX_STEPS, r.bottom};
            const HBRUSH b = CreateSolidBrush(RGB(p[2], p[1], p[0])); FillRect(dc, &s, b); DeleteObject(b);
        }
        FrameRect(dc, &r, (HBRUSH)GetStockObject(WHITE_BRUSH));
        EndPaint(h, &ps); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static DWORD WINAPI ApFxPreviewThread(LPVOID p) {
    (void)p;
    WNDCLASSEXW wc = {sizeof wc}; wc.lpfnWndProc = ApFxPreviewProc; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"Nioh3TrainingCombatColors";
    RegisterClassExW(&wc);
    const HWND w = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 10, 10, 0, 0, wc.hInstance, 0);
    if (!w) { Log("ARTS PROFICIENCY KI COLOUR: preview window failed (%lu)", GetLastError()); return 0; }
    SetLayeredWindowAttributes(w, 0, 255, LWA_ALPHA);
    LONG drawn = 0; int shown = 0;
    for (;;) {
        Sleep(shown ? 30 : 100);
        MSG m; while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        int want = (LONG)(GetTickCount() - (DWORD)g_fxp_until) < 0;
        if (want && (!g_fxp_game || !IsWindow(g_fxp_game))) { g_fxp_game = 0; EnumWindows(ApFxPreviewFind, 0); }
        const HWND game = g_fxp_game;
        want = want && game && !IsIconic(game) && GetForegroundWindow() == game && MtModOn();
        if (want) {
            RECT r; POINT o = {0, 0}; GetClientRect(game, &r); ClientToScreen(game, &o);
            const int cw = r.right / 4, ch = r.bottom / 24;
            SetWindowPos(w, HWND_TOPMOST, o.x + (r.right - cw) / 2, o.y + r.bottom - 3 * ch, cw, ch, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            if (!shown || drawn != g_fxp_color) { drawn = g_fxp_color; InvalidateRect(w, 0, FALSE); }
        } else if (shown) ShowWindow(w, SW_HIDE);
        shown = want;
    }
}
static void ApFxPreviewShow(uint32_t color) {
    InterlockedExchange(&g_fxp_color, (LONG)color); InterlockedExchange(&g_fxp_until, (LONG)(GetTickCount() + APFX_SHOW_MS));
    if (!g_fxp_thread && InterlockedExchange(&g_fxp_thread, 1) == 0) { const HANDLE t = CreateThread(0, 0, ApFxPreviewThread, 0, 0, 0); if (t) CloseHandle(t); }
}
#endif

// pulse.h - purple screen-edge pulse (user 2026-12-16 14:47): a brief vignette flash when an enemy turns cursed (second wind).
// Own click-through layered window over the game client area, per-pixel-alpha vignette, global alpha follows a short envelope.
#pragma once
static int g_pu_on = 1, g_pu_ms = 1100; static volatile DWORD g_pu_t0; static volatile LONG g_pu_thread;
static HWND g_pu_wnd, g_pu_game;
static BOOL CALLBACK PuFind(HWND h, LPARAM lp) { (void)lp; DWORD pid; GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || h == g_pu_wnd || h == g_fd_wnd || (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TRANSPARENT)) return TRUE;  /* 2.0.28: the meters are other mods: skip every click-through overlay */
    RECT r; GetClientRect(h, &r); if (r.right < 400 || r.bottom < 300) return TRUE; g_pu_game = h; return FALSE; }
static LRESULT CALLBACK PuProc(HWND h, UINT m, WPARAM w, LPARAM l) { if (m == WM_NCHITTEST) return HTTRANSPARENT; return DefWindowProcW(h, m, w, l); }
static float PuEnv(DWORD el, DWORD total) {   // quick rise (110 ms), brief hold, ease-out fade; two soft beats feel like a heartbeat
    if (el >= total) return 0.0f; const float t = (float)el / (float)total; const float up = el < 110 ? (float)el / 110.0f : 1.0f;
    const float fade = 1.0f - t; const float beat = 0.82f + 0.18f * cosf(t * 6.2832f * 2.0f);
    return up * fade * fade * beat;
}
static DWORD WINAPI PulseThread(LPVOID x) { (void)x;
    WNDCLASSEXW wc = {sizeof wc}; wc.lpfnWndProc = PuProc; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"Nioh3TrainingPulse"; RegisterClassExW(&wc);
    g_pu_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 100, 100, 0, 0, wc.hInstance, 0);
    if (!g_pu_wnd) { Log("PULSE: overlay window failed (%lu), off", GetLastError()); g_pu_on = 0; return 0; }
    HDC scr = GetDC(0), mem = CreateCompatibleDC(scr); HBITMAP bmp = 0; uint32_t* px = 0; int bw = 0, bh = 0; DWORD seen = 0; int shown = 0;
    for (;;) {
        Sleep(15); MSG msg; while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        const DWORD t0 = g_pu_t0, now = GetTickCount(); const DWORD total = (DWORD)g_pu_ms;
        if (!t0 || now - t0 >= total) { if (shown) { ShowWindow(g_pu_wnd, SW_HIDE); shown = 0; } continue; }
        if (!g_pu_game || !IsWindow(g_pu_game)) { g_pu_game = 0; EnumWindows(PuFind, 0); }
        if (!g_pu_game || IsIconic(g_pu_game)) continue;
        RECT r; GetClientRect(g_pu_game, &r); POINT o = {0, 0}; ClientToScreen(g_pu_game, &o); const int w = r.right, h = r.bottom; if (w < 64 || h < 64) continue;
        if (w != bw || h != bh || !bmp) {   // (re)build the vignette: purple, alpha rises toward the edges and corners
            if (bmp) { SelectObject(mem, GetStockObject(NULL_BRUSH)); DeleteObject(bmp); }
            BITMAPINFO bi = {0}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
            bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, (void**)&px, 0, 0); if (!bmp || !px) { bmp = 0; continue; } SelectObject(mem, bmp); bw = w; bh = h;
            for (int y = 0; y < h; ++y) for (int xx = 0; xx < w; ++xx) {
                const float nx = ((float)xx + 0.5f) / (float)w * 2.0f - 1.0f, ny = ((float)y + 0.5f) / (float)h * 2.0f - 1.0f;
                float e = sqrtf(nx * nx * 0.55f + ny * ny * 0.85f) ; float a = (e - 0.45f) / 0.55f; a = a < 0 ? 0 : a > 1 ? 1 : a; a = a * a * (3.0f - 2.0f * a);
                const float rr = 0.62f, gg = 0.16f, bb = 0.95f;   // purple
                px[y * w + xx] = ((uint32_t)(a * 235.0f) << 24) | ((uint32_t)(rr * a * 235.0f) << 16) | ((uint32_t)(gg * a * 235.0f) << 8) | (uint32_t)(bb * a * 235.0f);   // premultiplied ARGB
            }
        }
        const float env = PuEnv(now - t0, total); BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)(env * 255.0f + 0.5f), AC_SRC_ALPHA};
        POINT src = {0, 0}, pos = o; SIZE sz = {w, h};
        if (!shown) { SetWindowPos(g_pu_wnd, HWND_TOPMOST, o.x, o.y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW); shown = 1; }
        UpdateLayeredWindow(g_pu_wnd, scr, &pos, &sz, mem, &src, 0, &bf, ULW_ALPHA); (void)seen;
    }
}
static void PulseFire(const char* why) {
    if (!g_pu_on) return; g_pu_t0 = GetTickCount() | 1;
    if (InterlockedCompareExchange(&g_pu_thread, 1, 0) == 0) CreateThread(0, 0, PulseThread, 0, 0, 0);
    Log("PULSE: purple screen-edge pulse (%s), %d ms", why, g_pu_ms);
}

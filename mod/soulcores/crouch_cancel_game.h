// Crouch cancel trainer, game side (human 2026-12-10; pure logic: crouch_cancel.h). Part of Nioh3SoulCores.dll only (crouchcancel.c; S25:
// nothing of it is Training's). OFF by default: Nioh3SoulCores.ini [CrouchCancel] On = 0 (Soul Cores tab > "Crouch cancel"). Read only,
// nothing is written to the game and no input is touched.
//  - CcFeedIn (Frames tool feed, game thread, the tool's lock held): the player's action id, its "opened a hit window" flag and the game
//    clock from the Frames tool's player row (pauses, the mod menu pause and loads do not count). crouchcancel.c asks the tool for the
//    player row only while this is on.
//  - Ids: [CrouchCancel] ThrowIds / ContinueIds / CrouchIds / MaxMs (the style meter's crouch-cancel rule, common/tmtm.h; Soul Cores' copy).
//  - the panel: a click-through topmost layered GDI window like the DPS meter, own thread, hidden while the game is not in front or the
//    mod menu is open. [CrouchCancel] X / Y = its top-left in 1/1000 of the 16:9 picture (default 830 / 560, under the AP panel).
#include "crouch_cancel.h"
static CcTrain g_cc; static SRWLOCK g_cc_lock = SRWLOCK_INIT;
static volatile LONG g_cc_ver, g_cc_thread;  // g_cc_on: crouchcancel.c (the Frames feed gate)
static int g_cfg_cc_x = 830, g_cfg_cc_y = 560, g_cfg_cc_timeout = CC_TIMEOUT_MS;
static char g_cc_ini[MAX_PATH];
static HWND g_cc_wnd, g_cc_game;
static DWORD WINAPI CcThread(LPVOID p);
static void CcLoadIni(const char* ini) {
    snprintf(g_cc_ini, sizeof g_cc_ini, "%s", ini);
    CcReset(&g_cc);
    InterlockedExchange(&g_cc_on, GetPrivateProfileIntA("CrouchCancel", "On", 0, ini) ? 1 : 0);
    g_cfg_cc_x = (int)GetPrivateProfileIntA("CrouchCancel", "X", 830, ini); if (g_cfg_cc_x < 0 || g_cfg_cc_x > 950) g_cfg_cc_x = 830;
    g_cfg_cc_y = (int)GetPrivateProfileIntA("CrouchCancel", "Y", 560, ini); if (g_cfg_cc_y < 0 || g_cfg_cc_y > 950) g_cfg_cc_y = 560;
    g_cfg_cc_timeout = (int)GetPrivateProfileIntA("CrouchCancel", "TimeoutMs", CC_TIMEOUT_MS, ini); if (g_cfg_cc_timeout < 100 || g_cfg_cc_timeout > 10000) g_cfg_cc_timeout = CC_TIMEOUT_MS;
    Log("CROUCH CANCEL: [CrouchCancel] On %d (panel at %d / %d of 1000), attack must start within %d ms of the crouch (read-only)",
        (int)g_cc_on, g_cfg_cc_x, g_cfg_cc_y, g_cfg_cc_timeout);
}
static void CcFeedIn(const SmTmtmCfg* cfg, double gms, uint32_t act, int hitOpened) {  // Frames tool feed, its lock held
    if (!g_cc_on) return;
    AcquireSRWLockExclusive(&g_cc_lock);
    const int r = CcStep(&g_cc, cfg, gms, act, hitOpened, g_cfg_cc_timeout);
    const CcTrain c = g_cc;
    ReleaseSRWLockExclusive(&g_cc_lock);
    static int wasWaiting;
    if (c.waiting != wasWaiting || r) InterlockedIncrement(&g_cc_ver);
    wasWaiting = c.waiting;
    static int nl;
    if (r == 1 && nl++ < 2000) Log("CROUCH CANCEL: crouch -> attack act 0x%X in %d f (%d ms); best %d f, average %.1f f over %d", act, c.last, c.lastMs, c.best, c.sumF / c.n, c.n);
    if (r == 2 && nl++ < 2000) Log("CROUCH CANCEL: no attack within %d ms of the crouch (%d so far)", g_cfg_cc_timeout, c.miss);
    if (!g_cc_thread && InterlockedExchange(&g_cc_thread, 1) == 0) { HANDLE t = CreateThread(0, 0, CcThread, 0, 0, 0); if (t) CloseHandle(t); else Log("CROUCH CANCEL: draw thread failed (%lu)", GetLastError()); }
}
static int CcGet(void) { return (int)g_cc_on; }
static int CcSet(int on) {
    const LONG was = InterlockedExchange(&g_cc_on, on ? 1 : 0);
    if (on && !was) { AcquireSRWLockExclusive(&g_cc_lock); CcReset(&g_cc); ReleaseSRWLockExclusive(&g_cc_lock); InterlockedIncrement(&g_cc_ver); }  // fresh numbers each time it is turned on
    if (g_cc_ini[0]) WritePrivateProfileStringA("CrouchCancel", "On", on ? "1" : "0", g_cc_ini);
    Log("CROUCH CANCEL: %s (mod menu)", on ? "on" : "off");
    return (int)g_cc_on;
}
#define CC_KEY RGB(255, 0, 255)
static int g_cc_W, g_cc_H, g_cc_aside;  // aside: shown beside the menu (common/panel_beside.h)
static void CcPaint(HDC dc, int w, int h) {
    CcTrain c;
    AcquireSRWLockShared(&g_cc_lock); c = g_cc; ReleaseSRWLockShared(&g_cc_lock);
    { RECT r = {0, 0, w, h}; HBRUSH b = CreateSolidBrush(CC_KEY); FillRect(dc, &r, b); DeleteObject(b); }
    char l[CC_LINES][48]; CcLines(&c, l);
    const BnGeo g = BnGeom(g_cc_W, g_cc_H, g_cfg_cc_x, g_cfg_cc_y); const int adv = N3StrokeWidth(g.fontPx);
    for (int i = 0; i < CC_LINES; ++i) {
        COLORREF col = RGB(235, 230, 225);
        if (i == 0) col = RGB(120, 200, 255);
        else if (i == 1 && c.have) col = c.lastMiss ? RGB(170, 170, 170) : c.last <= c.best ? RGB(110, 255, 110) : RGB(255, 225, 150);  // green = your best
        SetTextColor(dc, col); N3StrokeText(dc, 0, i * g.pitch, l[i], (int)strlen(l[i]), g.fontPx, adv);
    }
    if (g_cc_aside) N3BesideNote(dc, 0, CC_LINES * g.pitch, g.fontPx, N3_BESIDE_NOTE);
}
static BOOL CALLBACK CcFind(HWND h, LPARAM lp) { (void)lp;
    DWORD pid; GetWindowThreadProcessId(h, &pid); if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || h == g_cc_wnd || GetWindow(h, GW_OWNER)) return TRUE;
    wchar_t cls[64]; if (GetClassNameW(h, cls, 64) && (!wcsncmp(cls, L"Nioh3Training", 13) || !wcsncmp(cls, L"Nioh3SoulCores", 14))) return TRUE;  // the mods' other overlay windows
    RECT r; GetClientRect(h, &r); if (r.right < 400 || r.bottom < 300) return TRUE;
    g_cc_game = h; return FALSE;
}
static LRESULT CALLBACK CcProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; BeginPaint(h, &ps);
        __try { N3StrokeWindow(h, CcPaint); } __except (EXCEPTION_EXECUTE_HANDLER) { n3_stroke_layered = 0; }
        EndPaint(h, &ps); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static DWORD WINAPI CcThread(LPVOID p) {
    (void)p;
    WNDCLASSEXW wc = {sizeof wc}; wc.lpfnWndProc = CcProc; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"Nioh3SoulCoresCrouchCancel";
    RegisterClassExW(&wc);
    g_cc_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 100, 10, 0, 0, wc.hInstance, 0);
    if (!g_cc_wnd) { Log("CROUCH CANCEL: overlay window failed (%lu), panel not drawn", GetLastError()); return 0; }
    Log("CROUCH CANCEL: overlay window ready");
    int shown = 0; LONG lastVer = -1; RECT last = {0};
    for (;;) {
        Sleep(50);
        MSG msg; while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        if (!g_cc_game || !IsWindow(g_cc_game)) { g_cc_game = 0; EnumWindows(CcFind, 0); }
        const uint8_t* gs = GameState();
        const int want = g_cc_on && PlayerChar() && !(gs && gs[2]) && g_cc_game && !IsIconic(g_cc_game) && GetForegroundWindow() == g_cc_game && !ScOverlayHiddenAny();
        if (!want) { if (shown) { ShowWindow(g_cc_wnd, SW_HIDE); shown = 0; } continue; }
        RECT cr; GetClientRect(g_cc_game, &cr); POINT o = {0, 0}; ClientToScreen(g_cc_game, &o);
        g_cc_W = cr.right; g_cc_H = cr.bottom;
        const BnGeo g = BnGeom(cr.right, cr.bottom, g_cfg_cc_x, g_cfg_cc_y);
        int ww = N3StrokeWidth(g.fontPx) * 26; const int px = N3PanelBeside(g.x, g.top, &ww, g.pitch * CC_LINES, cr.right, cr.bottom, g.fontPx, &g_cc_aside), wh = g.pitch * (CC_LINES + g_cc_aside);
        RECT want_r = {o.x + px, o.y + g.top, o.x + px + ww, o.y + g.top + wh};
        if (!shown || memcmp(&want_r, &last, sizeof last)) {
            SetWindowPos(g_cc_wnd, HWND_TOPMOST, want_r.left, want_r.top, ww, wh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            last = want_r; shown = 1; lastVer = -1;
        }
        const LONG v = g_cc_ver;
        if (v != lastVer) { lastVer = v; InvalidateRect(g_cc_wnd, 0, FALSE); }
    }
}

// human 2026-12-15 (overnight training-tools brainstorm): Ki Pulse timing trainer, game side (pure logic ki_pulse.h, panel ki_pulse_draw.h).
// OFF by default: [KiPulseTrainer] On = 0 (mod menu Player > Player Training Tools > "Ki Pulse timing"). Read only: nothing is written to
// the game and no input is touched; the pulse is seen from the game's own Ki window timer, so any controller / keyboard works and
// Controller features can stay OFF.
//  - KptFeed (FpTick, game thread, FpLock held): the player's Ki window timer K+0x74, Ki st+0xAC and after-time K+0x7C
//    (K = [actor+0x3A0]+0x98, the frame meter's proven reads #36095 / #36086), once per tick.
//  - Panel: drawn into the game's frames through the overlay (layer 3) like the style meter / Beyond Infinity, so OBS Game Capture records
//    it; else a click-through topmost window. [KiPulseTrainer] X / Y = top-left in 1/1000 of the 16:9 picture (default 560 / 420).
#include "ki_pulse.h"
#include "../common/panel_beside.h"
#include "ki_pulse_draw.h"
static KptTrain g_kpt; static SRWLOCK g_kpt_lock = SRWLOCK_INIT;
static volatile LONG g_kpt_ver, g_kpt_thread;  // g_kpt_on: declared in training_entry_cover.h next to g_bif_on (the probe gates read it)
static int g_cfg_kpt_x = 560, g_cfg_kpt_y = 420;
static char g_kpt_ini[MAX_PATH];
static HWND g_kpt_wnd, g_kpt_game;
static int g_kpt_W, g_kpt_H;
static DWORD WINAPI KptThread(LPVOID p);
static void KptLoadIni(const char* ini) {
    snprintf(g_kpt_ini, sizeof g_kpt_ini, "%s", ini);
    AcquireSRWLockExclusive(&g_kpt_lock); KptReset(&g_kpt); ReleaseSRWLockExclusive(&g_kpt_lock);
    InterlockedExchange(&g_kpt_on, GetPrivateProfileIntA("KiPulseTrainer", "On", 0, ini) ? 1 : 0);
    g_cfg_kpt_x = (int)GetPrivateProfileIntA("KiPulseTrainer", "X", 560, ini); if (g_cfg_kpt_x < 0 || g_cfg_kpt_x > 950) g_cfg_kpt_x = 560;
    g_cfg_kpt_y = (int)GetPrivateProfileIntA("KiPulseTrainer", "Y", 420, ini); if (g_cfg_kpt_y < 0 || g_cfg_kpt_y > 950) g_cfg_kpt_y = 420;
    Log("KI PULSE TRAINER: [KiPulseTrainer] On %d (panel at %d / %d of 1000), perfect = window timer <= %.0f (+%.0f slop) of %.0f (read-only)",
        (int)g_kpt_on, g_cfg_kpt_x, g_cfg_kpt_y, KPT_PERFECT_MAX, KPT_SLOP, KPT_OPEN_MAX);
}
static __attribute__((noinline)) int KptRead(uint64_t actor, float* t74, float* ki, float* t7c) {
    uint64_t st = 0;
    if (!actor || !Rd64((uintptr_t)actor + 0x3A0, &st) || !st) return 0;
    __try { *t74 = *(volatile float*)(st + 0x98 + 0x74); *ki = *(volatile float*)(st + 0xAC); *t7c = *(volatile float*)(st + 0x98 + 0x7C); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
static void KptFeed(void) {  // FpTick, FpLock held
    if (!g_kpt_on) return;
    const uint64_t a = g_fp[FP_PL].valid && g_fp[FP_PL].a ? g_fp[FP_PL].a : PlayerChar();
    float t74 = -1.f, ki = 0.f, t7c = 0.f;
    if (!KptRead(a, &t74, &ki, &t7c)) return;
    AcquireSRWLockExclusive(&g_kpt_lock);
    const float before = g_kpt.liveT74;
    const int ev = KptStep(&g_kpt, g_fp_gms, t74, ki, t7c);
    const KptTrain k = g_kpt;
    ReleaseSRWLockExclusive(&g_kpt_lock);
    if (ev != KPT_EV_NONE || before != k.liveT74) InterlockedIncrement(&g_kpt_ver);
    static int nl;
    if (ev >= KPT_EV_PERFECT && nl++ < 4000)
        Log("KI PULSE TRAINER: %s at timer %.1f (%.0f ms before the perfect part; rate %.3f /ms) | perfect %d/%d, early %d, missed %d",
            ev == KPT_EV_PERFECT ? "PERFECT" : ev == KPT_EV_EARLY ? "early" : "no pulse, window ran out", k.last.t74, k.last.earlyMs, k.rate,
            k.perfects, k.pulses, k.early, k.missed);
    if (!g_kpt_thread && InterlockedExchange(&g_kpt_thread, 1) == 0) { HANDLE th = CreateThread(0, 0, KptThread, 0, 0, 0); if (th) CloseHandle(th); else Log("KI PULSE TRAINER: draw thread failed (%lu)", GetLastError()); }
}
N3T_API int Nioh3Training_KptGet(void) { return (int)g_kpt_on; }
N3T_API int Nioh3Training_KptSet(int on) {
    const LONG was = InterlockedExchange(&g_kpt_on, on ? 1 : 0);
    if (on && !was) { AcquireSRWLockExclusive(&g_kpt_lock); KptReset(&g_kpt); ReleaseSRWLockExclusive(&g_kpt_lock); InterlockedIncrement(&g_kpt_ver); }
    if (g_kpt_ini[0]) WritePrivateProfileStringA("KiPulseTrainer", "On", on ? "1" : "0", g_kpt_ini);
    Log("KI PULSE TRAINER: %s (mod menu)", on ? "on" : "off");
    return (int)g_kpt_on;
}
static int g_kpt_aside;  // the own window stands beside the menu (common/panel_beside.h); the layer lies under it
static void KptPaint(HDC dc, int w, int h) {
    KptTrain k; AcquireSRWLockShared(&g_kpt_lock); k = g_kpt; ReleaseSRWLockShared(&g_kpt_lock);
    const BnGeo g = BnGeom(g_kpt_W, g_kpt_H, g_cfg_kpt_x, g_cfg_kpt_y);
    KptPaintAt(dc, w, h, &k, g.fontPx, g.pitch);
    if (g_kpt_aside) N3BesideNote(dc, 0, KPT_LINES * g.pitch, g.fontPx, N3_BESIDE_NOTE);
}
static BOOL CALLBACK KptFind(HWND h, LPARAM lp) { (void)lp;
    DWORD pid; GetWindowThreadProcessId(h, &pid); if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || h == g_kpt_wnd || GetWindow(h, GW_OWNER)) return TRUE;
    wchar_t cls[64]; if (GetClassNameW(h, cls, 64) && !wcsncmp(cls, L"Nioh3Training", 13)) return TRUE;
    RECT r; GetClientRect(h, &r); if (r.right < 400 || r.bottom < 300) return TRUE;
    g_kpt_game = h; return FALSE;
}
static LRESULT CALLBACK KptProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; BeginPaint(h, &ps);
        __try { N3StrokeWindow(h, KptPaint); } __except (EXCEPTION_EXECUTE_HANDLER) { n3_stroke_layered = 0; }
        EndPaint(h, &ps); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
#define KPT_LAYER 3
static int KptLayerDraw(int x, int y, int w, int h, int refW, int refH) {
    HDC scr = GetDC(0), dc = CreateCompatibleDC(scr); BITMAPINFO bi; memset(&bi, 0, sizeof bi); unsigned* bits = 0; int ok = 0;
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, 0, 0);
    if (bm && bits) {
        HGDIOBJ old = SelectObject(dc, bm);
        n3_stroke_layered = 1; __try { KptPaint(dc, w, h); } __except (EXCEPTION_EXECUTE_HANDLER) { } n3_stroke_layered = 0; GdiFlush();
        for (size_t i = 0; i < (size_t)w * h; ++i) if (!(bits[i] >> 24)) bits[i] = (bits[i] & 0xffffff) == 0xff00ff ? 0 : bits[i] | 0xff000000;
        ok = p_bifLayerSet(KPT_LAYER, x, y, w, h, refW, refH, bits, w * 4, 235.f / 255.f);
        SelectObject(dc, old);
    }
    if (bm) DeleteObject(bm);
    DeleteDC(dc); ReleaseDC(0, scr);
    return ok;
}
static DWORD WINAPI KptThread(LPVOID p) {
    (void)p;
    WNDCLASSEXW wc = {sizeof wc}; wc.lpfnWndProc = KptProc; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"Nioh3TrainingKiPulse";
    RegisterClassExW(&wc);
    g_kpt_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 100, 10, 0, 0, wc.hInstance, 0);
    if (!g_kpt_wnd) { Log("KI PULSE TRAINER: overlay window failed (%lu), panel not drawn", GetLastError()); return 0; }
    int shown = 0, layShown = 0, layBad = 0, saidLay = -1; LONG lastVer = -1; RECT last = {0};
    for (;;) {
        Sleep(15);
        MSG msg; while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        if (!g_kpt_game || !IsWindow(g_kpt_game)) { g_kpt_game = 0; EnumWindows(KptFind, 0); }
        const uint8_t* gs = GameState();
        const int want = g_kpt_on && PlayerChar() && !(gs && gs[2]) && g_kpt_game && !IsIconic(g_kpt_game) && GetForegroundWindow() == g_kpt_game && !N3OverlayHidden();
        const int lay = !layBad && BifLayerOk();
        if (!want || lay) { if (shown) { ShowWindow(g_kpt_wnd, SW_HIDE); shown = 0; } }
        if (!want || !lay) { if (layShown) { BifLayerHide(KPT_LAYER); layShown = 0; } }
        if (!want) continue;
        RECT cr; GetClientRect(g_kpt_game, &cr); POINT o = {0, 0}; ClientToScreen(g_kpt_game, &o);
        g_kpt_W = cr.right; g_kpt_H = cr.bottom;
        const BnGeo g = BnGeom(cr.right, cr.bottom, g_cfg_kpt_x, g_cfg_kpt_y);
        int ww = N3StrokeWidth(g.fontPx) * KPT_TOTAL_COLS, wh = g.pitch * KPT_LINES;
        const LONG v = g_kpt_ver;
        if (lay) {
            g_kpt_aside = 0;
            if (v == lastVer && layShown) { p_bifLayerSet(KPT_LAYER, g.x, g.top, ww, wh, cr.right, cr.bottom, 0, 0, 235.f / 255.f); continue; }  // keep alive
            const int ok = KptLayerDraw(g.x, g.top, ww, wh, cr.right, cr.bottom);
            if (ok != saidLay) { saidLay = ok; Log(ok ? "KI PULSE TRAINER: drawing into the game's frames through the overlay (OBS Game Capture records it)"
                                                     : "KI PULSE TRAINER: the overlay has no free layer (older version) - own window"); }
            if (!ok) { layBad = 1; continue; }
            layShown = 1; lastVer = v; continue;
        }
        const int px = N3PanelBeside(g.x, g.top, &ww, wh, cr.right, cr.bottom, g.fontPx, &g_kpt_aside); wh += g_kpt_aside * g.pitch;
        RECT want_r = {o.x + px, o.y + g.top, o.x + px + ww, o.y + g.top + wh};
        if (!shown || memcmp(&want_r, &last, sizeof last)) {
            SetWindowPos(g_kpt_wnd, HWND_TOPMOST, want_r.left, want_r.top, ww, wh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            last = want_r; shown = 1; lastVer = -1;
        }
        if (v != lastVer) { lastVer = v; InvalidateRect(g_kpt_wnd, 0, FALSE); }
    }
}

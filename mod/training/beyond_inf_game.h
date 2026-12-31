// human 2026-12-15: Beyond Infinity timing overlay, game side (pure logic: beyond_inf.h). OFF by default: [BeyondInfinity] On = 0 (mod menu
// Player > Player Training Tools > "Beyond Infinity timing"). Read only: nothing is written to the game and no input is touched.
//  - Presses (2026-12-15): from the game's own per-button frames-held counters (BifGameInput), any controller, Controller features
//    ON or OFF; the controller read below is only the fallback when that object cannot be read.
//  - BifFeed (FpTick, game thread, FpLock held, after SmFeed): the player's action id and run key from the FRAMEPROBE player entry,
//    the game clock g_fp_gms, and this tick's new button / key presses (any button: the style meter's own per-tick read g_sm_pressN when
//    the style meter runs, else one read here with the same functions). Pad presses need Controller features ON (XInput); keyboard always.
//  - Panel: one trainer bar per timed press (user 2026-12-15: "a bar that starts moving and hits the green target"): while a section runs
//    a white line sweeps across its bar from the section start; press as it crosses the green target zone (bright green while inside).
//    The zone is the game's perfect window for that press, hard-coded from the user's log (beyond_inf.h kBifWinLo / kBifWinHi; no
//    learning since 2026-12-15). Your press stays on the bar (green good / red bad) and the text says early / late against the window.
//    [BeyondInfinity] X / Y = its top-left in 1/1000 of the 16:9 picture (default 560 / 560).
//  - Ids: [BeyondInfinity] StartIds (default 25411 fists, 25247 Talon, 25285 Talon fire); each weapon: bad parts start+1..+7, good start+8..+11.
#include "../common/panel_beside.h"
#include "beyond_inf.h"
#include "../shared/gdi_stroke_text.h"
#include "../boss_numbers/boss_numbers.h"
#include "../shared/n3modules.h"
static BifTrain g_bif; static BifCfg g_bic; static SRWLOCK g_bif_lock = SRWLOCK_INIT;
static volatile LONG g_bif_ver, g_bif_thread, g_bif_input;  // g_bif_on: declared in training_entry_cover.h next to g_kpt_on
static int g_cfg_bif_x = 560, g_cfg_bif_y = 560;
static double g_bif_gms, g_bif_wall;  // game ms and wall ms of the last BifFeed (under g_bif_lock): the draw thread moves the line between ticks
static char g_bif_ini[MAX_PATH];
static HWND g_bif_wnd, g_bif_game;
static DWORD WINAPI BifThread(LPVOID p);
static double BifWallMs(void) {
    static LARGE_INTEGER freq;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    return freq.QuadPart ? (double)now.QuadPart * 1000.0 / (double)freq.QuadPart : (double)GetTickCount64();
}
static int BifParseIds(const char* s, uint32_t out[16]) {
    int n = 0;
    while (s && *s && n < 16) {
        while (*s == ' ' || *s == ',' || *s == '\t') ++s;
        if (!*s) break;
        char* e = 0; unsigned long v = strtoul(s, &e, 0);
        if (e == s) { ++s; continue; }
        if (v) out[n++] = (uint32_t)v;
        s = e;
    }
    return n;
}
typedef int (*BifEfLayerSetFn)(int, int, int, int, int, int, int, const void*, int, float);
typedef void (*BifEfLayerHideFn)(int);
static BifEfLayerSetFn p_bifLayerSet;
static BifEfLayerHideFn p_bifLayerHide;
static int BifLayerOk(void) {
    if (p_bifLayerSet) return 1;
    static DWORD last; const DWORD now = GetTickCount();
    if (last && now - last < 1000) return 0;
    last = now;
    p_bifLayerSet = (BifEfLayerSetFn)N3Ef()->layer_set;  // overlay service
    p_bifLayerHide = (BifEfLayerHideFn)N3Ef()->layer_hide;
    return p_bifLayerSet != 0;
}
static void BifLayerHide(int id) { if (p_bifLayerHide) p_bifLayerHide(id); }
static void BifLoadIni(const char* ini) {
    snprintf(g_bif_ini, sizeof g_bif_ini, "%s", ini);
    BifCfgDefaults(&g_bic);
    char tb[128]; uint32_t ids[16];
    GetPrivateProfileStringA("BeyondInfinity", "StartIds", "", tb, sizeof tb, ini);  // optional: start ids, one per weapon (default fists, Talon, Talon fire)
    { const int n = BifParseIds(tb, ids); if (n > 0) { g_bic.nStart = n < BIF_MAX_STARTS ? n : BIF_MAX_STARTS; for (int i = 0; i < g_bic.nStart; ++i) g_bic.start[i] = ids[i]; } }
    AcquireSRWLockExclusive(&g_bif_lock); BifReset(&g_bif); ReleaseSRWLockExclusive(&g_bif_lock);
    InterlockedExchange(&g_bif_on, GetPrivateProfileIntA("BeyondInfinity", "On", 0, ini) ? 1 : 0);
    g_cfg_bif_x = (int)GetPrivateProfileIntA("BeyondInfinity", "X", 560, ini); if (g_cfg_bif_x < 0 || g_cfg_bif_x > 950) g_cfg_bif_x = 560;
    g_cfg_bif_y = (int)GetPrivateProfileIntA("BeyondInfinity", "Y", 560, ini); if (g_cfg_bif_y < 0 || g_cfg_bif_y > 950) g_cfg_bif_y = 560;
    Log("BEYOND INFINITY: [BeyondInfinity] On %d (panel at %d / %d of 1000), %d versions, starts %u %u %u, windows %.0f..%.0f / %.0f..%.0f / %.0f..%.0f / %.0f..%.0f ms (read-only)",
        (int)g_bif_on, g_cfg_bif_x, g_cfg_bif_y, g_bic.nStart, g_bic.start[0], g_bic.nStart > 1 ? g_bic.start[1] : 0, g_bic.nStart > 2 ? g_bic.start[2] : 0,
        kBifWinLo[0], kBifWinHi[0], kBifWinLo[1], kBifWinHi[1], kBifWinLo[2], kBifWinHi[2], kBifWinLo[3], kBifWinHi[3]);
}
// human 2026-12-15 (option 2): the press time from the GAME's own input state, not the controller: works with Controller features OFF,
// any pad, Bluetooth or keyboard, and touches no device. The player's input object (EngineFix holdkeygap #167486, shipped):
// ctrl = [[player+0x3B0]+8], input = [ctrl+0x18] ?: [ctrl+0x10]; +0xA4 = dword[256] frames held per button id (the game's
// key test reads these for its transitions). Read only. Returns -1 when unreadable (then the controller read is used).
static __attribute__((noinline)) int BifGameInput(int* firstId) {
    static uint32_t last[BIF_GAME_BTNS]; static uint64_t lastInp; static int nlog;
    uint64_t a = PlayerChar(), ai = 0, ctrl = 0, inp = 0; uint32_t c[BIF_GAME_BTNS];
    if (!a || !Rd64(a + 0x3B0, &ai) || !ai || !Rd64(ai + 8, &ctrl) || !ctrl) return -1;
    if (!Rd64(ctrl + 0x18, &inp) || !inp) { if (!Rd64(ctrl + 0x10, &inp) || !inp) return -1; }
    if (inp < 0x10000 || (inp & 7)) return -1;
    __try { memcpy(c, (const void*)(inp + 0xA4), sizeof c); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    if (inp != lastInp) {  // a new object (load, respawn): take its counts as the baseline, no presses
        memcpy(last, c, sizeof last); lastInp = inp;
        if (nlog++ < 20) Log("BEYOND INFINITY: reading presses from the game's input object %p (read only, any controller)", (void*)inp);
        *firstId = -1; return 0;
    }
    return BifGamePresses(c, last, firstId);
}
static void BifFeed(void) {  // FpTick, FpLock held, after SmFeed
    if (!g_bif_on) return;
    const int pl = g_fp[FP_PL].valid;
    const uint32_t act = pl && g_fp[FP_PL].run.act != 0xFFFFFFFFu ? g_fp[FP_PL].run.act : 0;
    const uint64_t run = pl ? ((uint64_t)g_fp[FP_PL].run.f0 << 32 | act) : 0;
    int presses = 0, gid = -1;
    const int gp = BifGameInput(&gid);  // always read, so its baseline stays current
    if (gp >= 0) presses = gp;
    if (presses > 0 && !g_bif_input) InterlockedExchange(&g_bif_input, 1);
    AcquireSRWLockExclusive(&g_bif_lock);
    int k; const int ev = BifStep(&g_bif, &g_bic, g_fp_gms, act, run, presses, &k);
    g_bif_gms = g_fp_gms; g_bif_wall = BifWallMs();
    const BifTrain b = g_bif;
    ReleaseSRWLockExclusive(&g_bif_lock);
    if (ev != BIF_EV_NONE || presses > 0) InterlockedIncrement(&g_bif_ver);
    static int ng;
    if (gid >= 0) { if (g_bif.sec >= 0 && ng++ < 400) Log("BEYOND INFINITY: game button 0x%02X pressed at %.0f ms into part %d", gid, g_fp_gms - b.t0, b.sec + 1); }
    static int nl;
    if (ev != BIF_EV_NONE && nl++ < 4000) {
        const BifChain* ch = BifShown(&b);
        if (ev == BIF_EV_START) Log("BEYOND INFINITY: start (act %u), try %d", act, b.tries);
        else if (k >= 0) Log("BEYOND INFINITY: press %d at %.0f ms (+%d more) -> %s, section %.0f ms, next act %u | window %.0f..%.0f ms | perfect %d/%d",
            k + 1, ch->press[k], ch->extra[k], ev == BIF_EV_PERFECT ? "PERFECT" : ev == BIF_EV_GOOD ? "good" : ev == BIF_EV_BAD ? (BifSide(&b, k, ch->press[k])[0] == 'l' ? "BAD (late)" : "BAD (early)")
            : ch->press[k] < 0 ? "stopped (no press)" : BifSide(&b, k, ch->press[k])[0] == 'e' ? "stopped (pressed far too early)" : "stopped (late)", ch->dur[k], act,
            kBifWinLo[k], kBifWinHi[k], b.perfects, b.tries);
    }
    if (!g_bif_thread && InterlockedExchange(&g_bif_thread, 1) == 0) { HANDLE t = CreateThread(0, 0, BifThread, 0, 0, 0); if (t) CloseHandle(t); else Log("BEYOND INFINITY: draw thread failed (%lu)", GetLastError()); }
}
N3T_API int Nioh3Training_BifGet(void) { return (int)g_bif_on; }
N3T_API int Nioh3Training_BifSet(int on) {
    const LONG was = InterlockedExchange(&g_bif_on, on ? 1 : 0);
    if (on && !was) {  // fresh counters each time it is turned on; the learned window stays
        AcquireSRWLockExclusive(&g_bif_lock);
        BifTrain keep = g_bif; BifReset(&g_bif);
        for (int k = 0; k < BIF_PRESSES; ++k) { g_bif.goodLo[k] = keep.goodLo[k]; g_bif.goodHi[k] = keep.goodHi[k]; g_bif.goodN[k] = keep.goodN[k];
            g_bif.badEarly[k] = keep.badEarly[k]; g_bif.badLate[k] = keep.badLate[k]; g_bif.badN[k] = keep.badN[k]; g_bif.goodDur[k] = keep.goodDur[k]; }
        g_bif.learnedVer = keep.learnedVer;
        ReleaseSRWLockExclusive(&g_bif_lock); InterlockedIncrement(&g_bif_ver);
    }
    if (g_bif_ini[0]) WritePrivateProfileStringA("BeyondInfinity", "On", on ? "1" : "0", g_bif_ini);
    Log("BEYOND INFINITY: %s (mod menu)", on ? "on" : "off");
    return (int)g_bif_on;
}
#define BIF_KEY RGB(255, 0, 255)
#define BIF_TEXT_COLS 24  // text column (chars) before the bars
#define BIF_BAR_COLS 30   // bar width (chars)
static int g_bif_W, g_bif_H, g_bif_aside;  // aside: the own window stands beside the menu (common/panel_beside.h); the layer lies under it
static void BifRect(HDC dc, int x0, int y0, int x1, int y1, COLORREF c) { if (x1 <= x0) x1 = x0 + 1; RECT r = {x0, y0, x1, y1}; HBRUSH b = CreateSolidBrush(c); FillRect(dc, &r, b); DeleteObject(b); }
static void BifPaint(HDC dc, int w, int h) {
    BifTrain b; double gms, wall;
    AcquireSRWLockShared(&g_bif_lock); b = g_bif; gms = g_bif_gms; wall = g_bif_wall; ReleaseSRWLockShared(&g_bif_lock);
    BifRect(dc, 0, 0, w, h, BIF_KEY);
    char l[BIF_LINES][64]; BifLines(&b, (int)g_bif_input, l);
    const BnGeo g = BnGeom(g_bif_W, g_bif_H, g_cfg_bif_x, g_cfg_bif_y); const int adv = N3StrokeWidth(g.fontPx);
    const BifChain* ch = BifShown(&b);
    if (g_bif_aside) N3BesideNote(dc, 0, BIF_LINES * g.pitch, g.fontPx, N3_BESIDE_NOTE);
    for (int i = 0; i < BIF_LINES; ++i) {
        COLORREF col = RGB(235, 230, 225);
        if (i == 0) col = RGB(120, 200, 255);
        else if (i >= 1 && i <= BIF_PRESSES) { const int r = ch->res[i - 1]; col = r == BIF_R_GOOD ? RGB(110, 255, 110) : r == BIF_R_BAD ? RGB(255, 110, 100) : r == BIF_R_DROP ? RGB(170, 170, 170) : col; }
        else if (i == 5 && ch->done) col = ch->perfect ? RGB(255, 215, 80) : RGB(255, 150, 120);
        SetTextColor(dc, col); N3StrokeText(dc, 0, i * g.pitch, l[i], (int)strlen(l[i]), g.fontPx, adv);
    }
    // Trainer bars, one per timed press, 0 .. scale ms from the section start. Green = the game's perfect window (fixed, BifTarget). In the running section a white line sweeps from the left at the game's speed: press
    // as it crosses the green. Your press stays on the bar (green good / red bad / white not judged yet).
    double scale = 1200.0, tlo[BIF_PRESSES], thi[BIF_PRESSES];
    for (int k = 0; k < BIF_PRESSES; ++k) {
        BifTarget(&b, k, 0, &tlo[k], &thi[k]);
        if (thi[k] > scale) scale = thi[k];  // the fixed windows only: the bars NEVER rescale (user 2026-12-15: a late press moved them)
    }
    scale *= 1.12;
    const int live = ch == &b.cur && !ch->done && b.sec >= 0 && b.sec < BIF_PRESSES;
    double el = -1;
    if (live) { double ex = BifWallMs() - wall; if (ex < 0) ex = 0; if (ex > 50) ex = 50; el = gms - b.t0 + ex; if (el < 0) el = 0; if (el > scale) el = scale; }
    const int x0 = adv * BIF_TEXT_COLS, bw = adv * BIF_BAR_COLS, bh = g.pitch * 7 / 10 > 5 ? g.pitch * 7 / 10 : 5;
    for (int k = 0; k < BIF_PRESSES; ++k) {
        const int y0 = (1 + k) * g.pitch + (g.pitch - bh) / 2, y1 = y0 + bh;
        #define BX(ms) (x0 + (int)(((ms) < scale ? (ms) : scale) / scale * bw))  // past the end: drawn at the right edge
        const int act = live && k == b.sec, in = act && el >= tlo[k] && el <= thi[k];
        BifRect(dc, x0, y0, x0 + bw, y1, act ? RGB(55, 55, 66) : RGB(36, 36, 42));                          // the section
        if (act) BifRect(dc, x0, y0, BX(el), y1, RGB(80, 80, 96));                                            // time gone by
        BifRect(dc, BX(tlo[k]), y0, BX(thi[k]) + 2, y1, in ? RGB(120, 255, 130) : act ? RGB(40, 190, 70) : RGB(35, 140, 55));
        if (act) BifRect(dc, BX(el) - 1, y0 - 4, BX(el) + 2, y1 + 4, RGB(255, 255, 255));                      // the sweeping line
        if (ch->press[k] >= 0) { const int r = ch->res[k]; const COLORREF pc = r == BIF_R_GOOD ? RGB(120, 255, 120) : r == BIF_R_BAD ? RGB(255, 80, 70) : RGB(255, 230, 90);
            BifRect(dc, BX(ch->press[k]) - 2, y0 - 4, BX(ch->press[k]) + 3, y1 + 4, pc); }
        #undef BX
    }
}
static BOOL CALLBACK BifFind(HWND h, LPARAM lp) { (void)lp;
    DWORD pid; GetWindowThreadProcessId(h, &pid); if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || h == g_bif_wnd || GetWindow(h, GW_OWNER)) return TRUE;
    wchar_t cls[64]; if (GetClassNameW(h, cls, 64) && !wcsncmp(cls, L"Nioh3Training", 13)) return TRUE;  // the mod's other overlay windows
    RECT r; GetClientRect(h, &r); if (r.right < 400 || r.bottom < 300) return TRUE;
    g_bif_game = h; return FALSE;
}
static LRESULT CALLBACK BifProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; BeginPaint(h, &ps);
        __try { N3StrokeWindow(h, BifPaint); } __except (EXCEPTION_EXECUTE_HANDLER) { n3_stroke_layered = 0; }
        EndPaint(h, &ps); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
// user 2026-12-15: the panel must show on OBS. Like the style meter (SmLayerOk, [StyleMeter] DrawInGame), the finished image goes to
// the overlay (Menu & Overlay), which draws it into the game's own frames (layer 2; it has 4 layers since this change, older ones 2 -> the
// call fails and the topmost window is used as before). The layer is hidden after 1 s without a refresh, so it is re-stamped each loop.
#define BIF_LAYER 2
static int BifLayerDraw(int x, int y, int w, int h, int refW, int refH) {
    HDC scr = GetDC(0), dc = CreateCompatibleDC(scr); BITMAPINFO bi; memset(&bi, 0, sizeof bi); unsigned* bits = 0; int ok = 0;
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, 0, 0);
    if (bm && bits) {
        HGDIOBJ old = SelectObject(dc, bm);
        n3_stroke_layered = 1; __try { BifPaint(dc, w, h); } __except (EXCEPTION_EXECUTE_HANDLER) { } n3_stroke_layered = 0; GdiFlush();
        for (size_t i = 0; i < (size_t)w * h; ++i) if (!(bits[i] >> 24)) bits[i] = (bits[i] & 0xffffff) == 0xff00ff ? 0 : bits[i] | 0xff000000;  // as N3StrokeWindow
        ok = p_bifLayerSet(BIF_LAYER, x, y, w, h, refW, refH, bits, w * 4, 235.f / 255.f);
        SelectObject(dc, old);
    }
    if (bm) DeleteObject(bm);
    DeleteDC(dc); ReleaseDC(0, scr);
    return ok;
}
static DWORD WINAPI BifThread(LPVOID p) {
    (void)p;
    WNDCLASSEXW wc = {sizeof wc}; wc.lpfnWndProc = BifProc; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"Nioh3TrainingBeyondInfinity";
    RegisterClassExW(&wc);
    g_bif_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 100, 10, 0, 0, wc.hInstance, 0);
    if (!g_bif_wnd) { Log("BEYOND INFINITY: overlay window failed (%lu), panel not drawn", GetLastError()); return 0; }
    Log("BEYOND INFINITY: overlay window ready");
    int shown = 0, moving = 0, layShown = 0, layBad = 0, saidLay = -1; LONG lastVer = -1; RECT last = {0};
    for (;;) {
        Sleep(moving ? 15 : 30);
        MSG msg; while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        if (!g_bif_game || !IsWindow(g_bif_game)) { g_bif_game = 0; EnumWindows(BifFind, 0); }
        const uint8_t* gs = GameState();
        const int want = g_bif_on && PlayerChar() && !(gs && gs[2]) && g_bif_game && !IsIconic(g_bif_game) && GetForegroundWindow() == g_bif_game && !N3OverlayHidden();
        const int lay = !layBad && BifLayerOk();
        if (!want || lay) { if (shown) { ShowWindow(g_bif_wnd, SW_HIDE); shown = 0; } }
        if (!want || !lay) { if (layShown) { BifLayerHide(BIF_LAYER); layShown = 0; } }
        if (!want) continue;
        RECT cr; GetClientRect(g_bif_game, &cr); POINT o = {0, 0}; ClientToScreen(g_bif_game, &o);
        g_bif_W = cr.right; g_bif_H = cr.bottom;
        const BnGeo g = BnGeom(cr.right, cr.bottom, g_cfg_bif_x, g_cfg_bif_y);
        int ww = N3StrokeWidth(g.fontPx) * (BIF_TEXT_COLS + BIF_BAR_COLS + 1), wh = g.pitch * BIF_LINES;
        AcquireSRWLockShared(&g_bif_lock); moving = g_bif.cur.reached && !g_bif.cur.done && g_bif.sec >= 0 && g_bif.sec < BIF_PRESSES; ReleaseSRWLockShared(&g_bif_lock);
        const LONG v = g_bif_ver;
        if (lay) {
            g_bif_aside = 0;  // into the game's frames (OBS Game Capture records it); redrawn every loop (cheap), which also keeps the layer alive
            const int ok = BifLayerDraw(g.x, g.top, ww, wh, cr.right, cr.bottom);
            if (ok != saidLay) { saidLay = ok; Log(ok ? "BEYOND INFINITY: drawing into the game's frames through the overlay (OBS Game Capture records it)"
                                                     : "BEYOND INFINITY: the overlay has no free layer (older version) - own window, not recorded by OBS Game Capture"); }
            if (!ok) { layBad = 1; continue; }
            layShown = 1; lastVer = v; continue;
        }
        const int px = N3PanelBeside(g.x, g.top, &ww, wh, cr.right, cr.bottom, g.fontPx, &g_bif_aside); wh += g_bif_aside * g.pitch;
        RECT want_r = {o.x + px, o.y + g.top, o.x + px + ww, o.y + g.top + wh};
        if (!shown || memcmp(&want_r, &last, sizeof last)) {
            SetWindowPos(g_bif_wnd, HWND_TOPMOST, want_r.left, want_r.top, ww, wh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            last = want_r; shown = 1; lastVer = -1;
        }
        if (v != lastVer || moving) { lastVer = v; InvalidateRect(g_bif_wnd, 0, FALSE); }  // the line moves every frame while a section runs
    }
}

// human 2026-12-03: Boss HP / Ki numbers on screen, game side. Included by training.c after negki_meter_game.h (uses g_bv_live of boss_vitals_game.h,
// sampled every tick by BvSlotTick: HP the bar shows (NOFIN reserve excluded) and Ki). Read only, nothing is written to the game.
// Drawing: like the negative Ki meter, a click-through topmost layered GDI window over the game, own thread. Shown while [Practice] BossNumbers = 1,
// Practice is live, a Training / Boss Match boss slot has a live boss, the game is the foreground window and no menu is open (on Training's own pages it stays, beside the menu: common/panel_beside.h).
// human 2026-12-18: also the game's own HUD boss bars (missions, Carnage / Depths, Picture Scroll bosses the native slots do not admit):
// BnHudRows reads HP / Ki straight from each HUD boss actor (status +0x50 / +0x58 / +0xAC / +0xB0, read only) into the free rows.
// Shift + Equals (KeyBossNumbers, boss_hotkeys_game.h) toggles BossNumbers.
// Ini: [Practice] BossNumbers 0/1 (default 0, Boss page row 'Boss HP / Ki numbers'), BossNumbersX (672), BossNumbersY (66) in 1/1000 of the 16:9 picture.
#include "boss_numbers.h"
#include "../common/panel_beside.h"
typedef struct { int show; uint64_t hc, hm; float kc, km; } BnRow;
static BnRow g_bn[N3T_SLOTS]; static SRWLOCK g_bn_lock = SRWLOCK_INIT;
static volatile LONG g_bn_ver, g_bn_thread, g_bn_any; static int g_cfg_bn_x = 672, g_cfg_bn_y = 66;
static HWND g_bn_wnd, g_bn_game;
static DWORD WINAPI BnThread(LPVOID p);
static void BnLoadIni(const char* ini) {
    g_cfg_bn_x = (int)GetPrivateProfileIntA("Practice", "BossNumbersX", 672, ini); if (g_cfg_bn_x < 0 || g_cfg_bn_x > 950) g_cfg_bn_x = 672;
    g_cfg_bn_y = (int)GetPrivateProfileIntA("Practice", "BossNumbersY", 66, ini); if (g_cfg_bn_y < 0 || g_cfg_bn_y > 950) g_cfg_bn_y = 66;
    Log("BOSS NUMBERS: [Practice] BossNumbers %d, BossNumbersX %d / 1000, BossNumbersY %d / 1000 (read-only, GDI overlay window)", g_pst.v[PS_BOSS_NUMBERS], g_cfg_bn_x, g_cfg_bn_y);
}
static int KbCollect(uint64_t* out, int max, uint32_t* who);  // training.c: actors on the game's HUD boss HP bar
// human 2026-12-18: HUD boss bars not covered by a slot row (mission / Carnage bosses). Read only; a dead boss or one with no max HP is skipped.
static __attribute__((noinline)) int BnHudRows(BnRow* rows, uint64_t* used, int nUsed) {
    uint64_t act[8]; const int n = KbCollect(act, 8, 0); int any = 0;
    for (int i = 0; i < n; ++i) {
        const uint64_t a = act[i]; if (!a || a == PlayerChar()) continue;
        int dup = 0; for (int k = 0; k < nUsed; ++k) if (used[k] == a) dup = 1; if (dup) continue;
        uint64_t st = 0, hc = 0, hm = 0; float kc = 0, km = 0; int dead = 0;
        if (!Rd64(a + 0x3A0, &st) || !st) continue;
        __try { hm = *(volatile uint64_t*)(st + 0x50); hc = *(volatile uint64_t*)(st + 0x58); dead = *(volatile int32_t*)(st + 0x48) == 1;
                kc = *(volatile float*)(st + 0xAC); km = *(volatile float*)(st + 0xB0); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        if (dead || !BnSane(hc, hm, kc, km)) continue;
        int s = 0; while (s < N3T_SLOTS && rows[s].show) ++s; if (s >= N3T_SLOTS) break;
        rows[s].show = 1; rows[s].hc = hc; rows[s].hm = hm; rows[s].kc = kc; rows[s].km = km; any = 1;
        if (nUsed < 8) used[nUsed++] = a;
    }
    return any;
}
static void BnTick(int live) {
    const int on = g_pst.v[PS_BOSS_NUMBERS] != 0;
    BnRow rows[N3T_SLOTS]; memset(rows, 0, sizeof rows); int any = 0;
    uint64_t used[8]; int nUsed = 0;
    for (int s = 0; s < N3T_SLOTS && s < BV_SLOTS; ++s) {
        if (!on || !live || !g_bv_live[s].live || !BvActor(s) || !g_bv_live[s].hm) continue;
        rows[s].show = 1; rows[s].hc = g_bv_live[s].hc; rows[s].hm = g_bv_live[s].hm; rows[s].kc = g_bv_live[s].kc; rows[s].km = g_bv_live[s].km; any = 1;
        if (nUsed < 8) used[nUsed++] = BvActor(s);
    }
    {   // human 2026-12-18: mission / Carnage HUD bosses; a load (GameState [2]) calls BnTick(0) and is skipped here
        const uint8_t* gs = GameState();
        if (on && gs && !gs[2] && PlayerChar()) { __try { any |= BnHudRows(rows, used, nUsed); } __except (EXCEPTION_EXECUTE_HANDLER) { } }
    }
    AcquireSRWLockExclusive(&g_bn_lock); memcpy(g_bn, rows, sizeof rows); ReleaseSRWLockExclusive(&g_bn_lock);
    InterlockedExchange(&g_bn_any, any); InterlockedIncrement(&g_bn_ver);
    if (any && !g_bn_thread && InterlockedExchange(&g_bn_thread, 1) == 0) { HANDLE t = CreateThread(0, 0, BnThread, 0, 0, 0); if (t) CloseHandle(t); else Log("BOSS NUMBERS: draw thread failed (%lu)", GetLastError()); }
}
#define BN_KEY RGB(255, 0, 255)
static int g_bn_W, g_bn_H, g_bn_aside;
static int BnCount(const BnRow* rows) { int n = 0; for (int s = 0; s < N3T_SLOTS; ++s) n += rows[s].show != 0; return n; }
static void BnPaint(HDC dc, int w, int h) {
    BnRow rows[N3T_SLOTS]; AcquireSRWLockShared(&g_bn_lock); memcpy(rows, g_bn, sizeof rows); ReleaseSRWLockShared(&g_bn_lock);
    { RECT r = {0, 0, w, h}; HBRUSH b = CreateSolidBrush(BN_KEY); FillRect(dc, &r, b); DeleteObject(b); }
    const BnGeo g = BnGeom(g_bn_W, g_bn_H, g_cfg_bn_x, g_cfg_bn_y);
    const int multi = BnCount(rows) > 1; int row = 0;
    for (int s = 0; s < N3T_SLOTS; ++s) {
        const BnRow* r = &rows[s]; if (!r->show) continue;
        char l1[80], l2[80]; BnLines(multi ? (char)('A' + s) : 0, r->hc, r->hm, r->kc, r->km, l1, sizeof l1, l2, sizeof l2);
        const int y = row * g.pitch * 2, adv = N3StrokeWidth(g.fontPx);
        SetTextColor(dc, RGB(240, 225, 225)); N3StrokeText(dc, 0, y, l1, (int)strlen(l1), g.fontPx, adv);
        SetTextColor(dc, RGB(205, 185, 245)); N3StrokeText(dc, 0, y + g.pitch, l2, (int)strlen(l2), g.fontPx, adv);
        ++row;
    }
    if (g_bn_aside) N3BesideNote(dc, 0, row * g.pitch * 2, g.fontPx, N3_BESIDE_NOTE);
}
static BOOL CALLBACK BnFind(HWND h, LPARAM lp) { (void)lp;
    DWORD pid; GetWindowThreadProcessId(h, &pid); if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TRANSPARENT) || h == g_bn_wnd || h == g_fd_wnd || GetWindow(h, GW_OWNER)) return TRUE;  // other mods' overlays are click-through
    RECT r; GetClientRect(h, &r); if (r.right < 400 || r.bottom < 300) return TRUE;
    g_bn_game = h; return FALSE;
}
static LRESULT CALLBACK BnProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; BeginPaint(h, &ps);
        __try { N3StrokeWindow(h, BnPaint); } __except (EXCEPTION_EXECUTE_HANDLER) { n3_stroke_layered = 0; }
        EndPaint(h, &ps); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static DWORD WINAPI BnThread(LPVOID p) {
    (void)p;
    WNDCLASSEXW wc = {sizeof wc}; wc.lpfnWndProc = BnProc; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"Nioh3TrainingBossNumbers";
    RegisterClassExW(&wc);
    g_bn_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 100, 10, 0, 0, wc.hInstance, 0);
    if (!g_bn_wnd) { Log("BOSS NUMBERS: overlay window failed (%lu), numbers not drawn", GetLastError()); return 0; }
    Log("BOSS NUMBERS: overlay window ready");
    int shown = 0; LONG lastVer = -1; RECT last = {0};
    for (;;) {
        Sleep(50);
        MSG msg; while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        if (!g_bn_game || !IsWindow(g_bn_game)) { g_bn_game = 0; EnumWindows(BnFind, 0); }
        BnRow rows[N3T_SLOTS]; AcquireSRWLockShared(&g_bn_lock); memcpy(rows, g_bn, sizeof rows); ReleaseSRWLockShared(&g_bn_lock);
        const int n = BnCount(rows);
        const int want = g_pst.v[PS_BOSS_NUMBERS] && g_bn_any && n && g_bn_game && !IsIconic(g_bn_game) && GetForegroundWindow() == g_bn_game && !N3OverlayHidden();
        if (!want) { if (shown) { ShowWindow(g_bn_wnd, SW_HIDE); shown = 0; } continue; }
        RECT cr; GetClientRect(g_bn_game, &cr); POINT o = {0, 0}; ClientToScreen(g_bn_game, &o);
        const BnGeo g = BnGeom(cr.right, cr.bottom, g_cfg_bn_x, g_cfg_bn_y);
        // the window starts at the text's left / top; BnPaint draws in window space, so hand it a geometry shifted to x 0 / top 0
        g_bn_W = cr.right; g_bn_H = cr.bottom;
        int ww = g.fontPx * 20; const int px = N3PanelBeside(g.x, g.top, &ww, g.pitch * 2 * n, cr.right, cr.bottom, g.fontPx, &g_bn_aside), wh = g.pitch * (2 * n + g_bn_aside);
        RECT want_r = {o.x + px, o.y + g.top, o.x + px + ww, o.y + g.top + wh};
        if (!shown || memcmp(&want_r, &last, sizeof last)) {
            SetWindowPos(g_bn_wnd, HWND_TOPMOST, want_r.left, want_r.top, ww, wh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            last = want_r; shown = 1; lastVer = -1;
        }
        const LONG v = g_bn_ver; if (v != lastVer) { lastVer = v; InvalidateRect(g_bn_wnd, 0, FALSE); }
    }
}

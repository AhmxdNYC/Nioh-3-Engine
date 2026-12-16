// human 2026-12-07: Arts Proficiency (AP) tracking + "Arts Proficiency Info" panel, game side (pure logic: ap_track.h).
// Reads only (nothing is written to the game): every pump tick on the game thread, the player's AP status object via the game's own
// lookup 357818(char, 0x36D8) (status list [char+0x3A0]+0x3300), its +0x10 chain clock and +0xA0 martial art count.
// The tracker always runs (the style meter's AP points multiplier and the result card's AP rows use it); the panel is drawn only while
// [ArtsProficiency] Info = 1 (default 0; mod menu Player > "Arts Proficiency Info"): a click-through topmost layered GDI window on the
// right side of the game picture, own thread, hidden while the game is not in front or the mod menu is open.
// Run reset (longest / total): a death, a load (no player / loading screen) here; a boss fight start from the style meter glue (ApNewRun).
#include "ap_track.h"
#include "../../shared/gdi_stroke_text.h"
#include "boss_numbers.h"  // BnGeom: the 16:9 picture geometry and font size
static ApTrack g_ap; static SRWLOCK g_ap_lock = SRWLOCK_INIT;   // g_ap: game thread writes; the draw thread copies it under the lock
static volatile LONG g_ap_info, g_ap_ver, g_ap_thread;            // [ArtsProficiency] Info
static int g_ap_ok = -1;                                          // -1 not checked, 1 game code as expected, 0 differs (tracking off)
static int g_cfg_ap_step_ms = AP_STEP_MS, g_cfg_ap_step_pct10 = AP_STEP_PCT10, g_cfg_ap_x = 830, g_cfg_ap_y = 400;
static char g_ap_ini[MAX_PATH];
static HWND g_ap_wnd, g_ap_game;
static DWORD WINAPI ApThread(LPVOID p);
static void ApLoadIni(const char* ini) {
    snprintf(g_ap_ini, sizeof g_ap_ini, "%s", ini);
    InterlockedExchange(&g_ap_info, GetPrivateProfileIntA("ArtsProficiency", "Info", 0, ini) ? 1 : 0);
    char b[32]; GetPrivateProfileStringA("ArtsProficiency", "StepPct", "1.5", b, sizeof b, ini);
    const double pct = atof(b); g_cfg_ap_step_pct10 = pct >= 0.0 && pct <= 100.0 ? (int)(pct * 10.0 + 0.5) : AP_STEP_PCT10;
    const int sec = (int)GetPrivateProfileIntA("ArtsProficiency", "StepSec", 10, ini); g_cfg_ap_step_ms = sec >= 1 && sec <= 600 ? sec * 1000 : AP_STEP_MS;
    g_cfg_ap_x = (int)GetPrivateProfileIntA("ArtsProficiency", "InfoX", 838, ini); if (g_cfg_ap_x < 0 || g_cfg_ap_x > 950) g_cfg_ap_x = 830;
    g_cfg_ap_y = (int)GetPrivateProfileIntA("ArtsProficiency", "InfoY", 400, ini); if (g_cfg_ap_y < 0 || g_cfg_ap_y > 950) g_cfg_ap_y = 400;
    Log("ARTS PROFICIENCY: [ArtsProficiency] Info %d (panel at %d / %d of 1000), points x+%.1f %% per %d s of a chain (read-only)",
        (int)g_ap_info, g_cfg_ap_x, g_cfg_ap_y, g_cfg_ap_step_pct10 / 10.0, g_cfg_ap_step_ms / 1000);
}
static int ApCodeOk(void) {
    if (g_ap_ok >= 0) return g_ap_ok;
    static const uint8_t look_v202[] = {0x48, 0x8B, 0x89, 0xA0, 0x03, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x74, 0x0C, 0x48, 0x81, 0xC1, 0x00, 0x33, 0x00, 0x00, 0xE9};
    static const uint8_t look_dlc2[] = {0x48, 0x8B, 0x89, 0xA0, 0x03, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x74, 0x0C, 0x48, 0x81, 0xC1, 0x40, 0x34, 0x00, 0x00, 0xE9};
    const uint32_t r = Grva(0x357818); int ok = 0;
    if (r) { __try { const void* p = (const void*)(B + r); ok = !memcmp(p, look_v202, sizeof look_v202) || !memcmp(p, look_dlc2, sizeof look_dlc2); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; } }
    g_ap_ok = ok;
    Log("ARTS PROFICIENCY: %s", ok ? "game code as expected, tracking on" : "game code differs (357818): tracking off");
    return ok;
}
// Starts a new run (boss fight start): called by the style meter glue on the game thread.
static void ApNewRun(const char* why) {
    if (!g_ap.chains && !g_ap.active && g_ap.totalMs <= 0) return;
    Log("ARTS PROFICIENCY: new run (%s): longest %.1f s, total %.1f s, %u chain(s) so far", why, g_ap.longestMs / 1000.0, g_ap.totalMs / 1000.0, g_ap.chains);
    AcquireSRWLockExclusive(&g_ap_lock); ApRunReset(&g_ap); ReleaseSRWLockExclusive(&g_ap_lock);
    InterlockedIncrement(&g_ap_ver);
}
// Points multiplier of the current chain, tenths of a % (style meter: SmAdd).
static int ApPctNow(void) { return ApPct10(&g_ap, g_cfg_ap_step_ms, g_cfg_ap_step_pct10); }
static void ApTick(void) {
    if (!ApCodeOk()) return;
    const uint64_t me = PlayerChar(); const uint8_t* gs = GameState();
    static int wasDead, hadPlayer;
    uint64_t obj = 0; float frames = 0.f; int mas = 0, dead = 0;
    if (me && !(gs && gs[2])) {
        uint64_t c = 1, mx = 0; ActorDeadNow(me, &dead, &c, &mx);
        __try {
            obj = ((uint64_t (*)(uint64_t, uint32_t))(B + Grva(0x357818)))(me, 0x36D8);
            if (obj) { frames = *(volatile float*)(obj + 0x10); mas = *(volatile int*)(obj + 0xA0); }
        } __except (EXCEPTION_EXECUTE_HANDLER) { obj = 0; }
    }
    const int hasPlayer = me && !(gs && gs[2]);
    const int newRun = (dead && !wasDead) || (hadPlayer && !hasPlayer);
    wasDead = dead; hadPlayer = hasPlayer;
    AcquireSRWLockExclusive(&g_ap_lock);
    const int lv0 = g_ap.level, r = ApStep(&g_ap, obj != 0, frames, mas);
    ReleaseSRWLockExclusive(&g_ap_lock);
    if (r > 0) Log("ARTS PROFICIENCY: chain %u started (level %d)", g_ap.chains, g_ap.level);
    else if (r < 0) Log("ARTS PROFICIENCY: chain ended; longest this run %.1f s, total %.1f s", g_ap.longestMs / 1000.0, g_ap.totalMs / 1000.0);
    else if (g_ap.active && g_ap.level != lv0) Log("ARTS PROFICIENCY: level %d at %.1f s", g_ap.level, g_ap.chainMs / 1000.0);
    if (newRun) ApNewRun(dead ? "death" : "load / left the area");
    InterlockedIncrement(&g_ap_ver);
    if (g_ap_info && !g_ap_thread && InterlockedExchange(&g_ap_thread, 1) == 0) { HANDLE t = CreateThread(0, 0, ApThread, 0, 0, 0); if (t) CloseHandle(t); else Log("ARTS PROFICIENCY: draw thread failed (%lu)", GetLastError()); }
}
N3T_API int Nioh3Training_ApInfoGet(void) { return (int)g_ap_info; }
N3T_API int Nioh3Training_ApInfoSet(int on) {
    InterlockedExchange(&g_ap_info, on ? 1 : 0);
    if (g_ap_ini[0]) WritePrivateProfileStringA("ArtsProficiency", "Info", on ? "1" : "0", g_ap_ini);
    Log("ARTS PROFICIENCY: info panel %s (mod menu)", on ? "on" : "off");
    return (int)g_ap_info;
}
#define AP_KEY RGB(255, 0, 255)
static int g_ap_W, g_ap_H;
static void ApPaint(HDC dc, int w, int h) {
    ApTrack a; AcquireSRWLockShared(&g_ap_lock); a = g_ap; ReleaseSRWLockShared(&g_ap_lock);
    { RECT r = {0, 0, w, h}; HBRUSH b = CreateSolidBrush(AP_KEY); FillRect(dc, &r, b); DeleteObject(b); }
    char l[AP_LINES][48]; ApLines(&a, ApPct10(&a, g_cfg_ap_step_ms, g_cfg_ap_step_pct10), l);
    const BnGeo g = BnGeom(g_ap_W, g_ap_H, g_cfg_ap_x, g_cfg_ap_y); const int adv = N3StrokeWidth(g.fontPx);
    for (int i = 0; i < AP_LINES; ++i) {
        const COLORREF c = i == 0 ? (a.active ? RGB(255, 205, 90) : RGB(170, 170, 170)) : i == 1 && a.active ? RGB(255, 225, 150) : RGB(235, 230, 225);
        SetTextColor(dc, c); N3StrokeText(dc, 0, i * g.pitch, l[i], (int)strlen(l[i]), g.fontPx, adv);
    }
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
        __try { N3StrokeWindow(h, ApPaint); } __except (EXCEPTION_EXECUTE_HANDLER) { n3_stroke_layered = 0; }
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
    int shown = 0; LONG lastVer = -1; RECT last = {0};
    for (;;) {
        Sleep(50);
        MSG msg; while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        if (!g_ap_game || !IsWindow(g_ap_game)) { g_ap_game = 0; EnumWindows(ApFind, 0); }
        const uint8_t* gs = GameState();
        const int want = g_ap_info && g_ap_ok == 1 && PlayerChar() && !(gs && gs[2]) && g_ap_game && !IsIconic(g_ap_game) && GetForegroundWindow() == g_ap_game && !GateMenuOpen();
        if (!want) { if (shown) { ShowWindow(g_ap_wnd, SW_HIDE); shown = 0; } continue; }
        RECT cr; GetClientRect(g_ap_game, &cr); POINT o = {0, 0}; ClientToScreen(g_ap_game, &o);
        g_ap_W = cr.right; g_ap_H = cr.bottom;
        const BnGeo g = BnGeom(cr.right, cr.bottom, g_cfg_ap_x, g_cfg_ap_y);
        const int ww = N3StrokeWidth(g.fontPx) * 24, wh = g.pitch * AP_LINES;
        RECT want_r = {o.x + g.x, o.y + g.top, o.x + g.x + ww, o.y + g.top + wh};
        if (!shown || memcmp(&want_r, &last, sizeof last)) {
            SetWindowPos(g_ap_wnd, HWND_TOPMOST, want_r.left, want_r.top, ww, wh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            last = want_r; shown = 1; lastVer = -1;
        }
        const LONG v = g_ap_ver; if (v != lastVer) { lastVer = v; InvalidateRect(g_ap_wnd, 0, FALSE); }
    }
}

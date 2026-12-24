// human 2026-12-08: DPS meter, game side (pure logic: dps_meter.h). OFF by default: [DpsMeter] On = 0 (mod menu Player > "DPS meter").
// TASK #197455 (human #197448): built only into Nioh3DpsMeter.dll (mod/dpsmeter/dpsmeter.c). Training feeds the hits through
// training/dps_access.h; g_pst_atk_ok / g_hpdmg_hooked / g_dps_on / ActorDeadNow / GateMenuOpen come from Training's DpsHost.
// Read only, nothing is written to the game. While on:
//  - DpsHpEvent (from NfHpDamage, the game thread's HP damage call): a hit whose attacker (325F40(hit)) is the player and whose victim
//    is not the player counts with its raw damage = the number the game shows on screen (before any mod damage scaling).
//  - DpsTick (pump): a game clock in ms = the engine's own per-tick time (G = [4759910]: ticks G+0x610 x 1000 x time scale G+0x624 /
//    fps G+0x614), so pauses and loading screens do not count; the fight ends after IdleSec with no hit, on a death or a load.
//  - the panel: a click-through topmost layered GDI window (same kind as the Arts Proficiency panel), own thread, hidden while the game
//    is not in front or the mod menu is open.
#include "dps_meter.h"
#include "../shared/meter_onoff.h"  // human 2026-12-19: loaded = on, the Mods page ([Mods] DpsMeter) is the only on/off
#include "../shared/gdi_stroke_text.h"
#include "../boss_numbers/boss_numbers.h"  // BnGeom: the 16:9 picture geometry and font size
static DpsMeter g_dps; static SRWLOCK g_dps_lock = SRWLOCK_INIT;
static volatile LONG g_dps_ver, g_dps_thread;  // g_dps_on: Training's flag (practice_stats_game.h, the Ki hook reads it), via DpsHost
static double g_dps_clock;                    // game ms (game thread writes, draw thread reads under the lock)
static int g_cfg_dps_x = 830, g_cfg_dps_y = 160, g_cfg_dps_idle_ms = DPS_IDLE_MS, g_cfg_dps_win_ms = DPS_WIN_MS;
static char g_dps_ini[MAX_PATH];
static HWND g_dps_wnd, g_dps_game;
static DWORD WINAPI DpsThread(LPVOID p);
static int g_dps_sess = -1;  // session latch (shared/meter_onoff.h): decided once, changed live only by the Mods page (DpsSetOn)
static int DpsOnNow(const char* ini) {
    return N3MeterOnLoad(&g_dps_sess, ini, "DpsMeter", "On", GetPrivateProfileIntA("DpsMeter", "On", 0, ini) ? 1 : 0, "OnFromModsV", "DpsMeter");
}
static void DpsLoadIni(const char* ini) {
    snprintf(g_dps_ini, sizeof g_dps_ini, "%s", ini);
    InterlockedExchange(&g_dps_on, DpsOnNow(ini));
    g_cfg_dps_x = (int)GetPrivateProfileIntA("DpsMeter", "X", 830, ini); if (g_cfg_dps_x < 0 || g_cfg_dps_x > 950) g_cfg_dps_x = 830;
    g_cfg_dps_y = (int)GetPrivateProfileIntA("DpsMeter", "Y", 220, ini); if (g_cfg_dps_y < 0 || g_cfg_dps_y > 950) g_cfg_dps_y = 160;
    const int idle = (int)GetPrivateProfileIntA("DpsMeter", "IdleSec", 15, ini); g_cfg_dps_idle_ms = idle >= 1 && idle <= 600 ? idle * 1000 : DPS_IDLE_MS;
    const int win = (int)GetPrivateProfileIntA("DpsMeter", "WindowSec", 5, ini); g_cfg_dps_win_ms = win >= 1 && win <= 60 ? win * 1000 : DPS_WIN_MS;
    const int tsec = (int)GetPrivateProfileIntA("DpsMeter", "TimerSec", 0, ini);  // human 2026-12-10 DPS timer (0 = off)
    AcquireSRWLockExclusive(&g_dps_lock); DpsSetTimer(&g_dps, tsec > 0 && tsec <= 600 ? tsec * 1000 : 0); ReleaseSRWLockExclusive(&g_dps_lock);
    Log("DPS METER: timer %d s (0 = off)", g_dps.timerMs / 1000);
    Log("DPS METER: [DpsMeter] On %d (panel at %d / %d of 1000), fight ends after %d s with no hit, rolling window %d s (read-only)",
        (int)g_dps_on, g_cfg_dps_x, g_cfg_dps_y, g_cfg_dps_idle_ms / 1000, g_cfg_dps_win_ms / 1000);
}
// TASK #197455: the DPS Meter tab (Mods/DpsMeter/manifest.ini) writes [DpsMeter] straight to the ini; pick that up at most twice a
// second when the file changed. A changed TimerSec re-arms the timer like the Player page row does; other keys just take effect.
static void DpsIniPoll(void) {
    static DWORD last; static FILETIME seen; const DWORD now = GetTickCount();
    if (!g_dps_ini[0] || now - last < 500) return;
    last = now;
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExA(g_dps_ini, GetFileExInfoStandard, &fa)) return;
    if (!seen.dwLowDateTime && !seen.dwHighDateTime) { seen = fa.ftLastWriteTime; return; }
    if (!CompareFileTime(&seen, &fa.ftLastWriteTime)) return;
    seen = fa.ftLastWriteTime;
    const int on = DpsOnNow(g_dps_ini);  // [DpsMeter] On is no switch any more (human 2026-12-19): the latch, set by the Mods page
    if (on != (int)g_dps_on) { InterlockedExchange(&g_dps_on, on); Log("DPS METER: %s", on ? "on" : "off"); }
    int x = (int)GetPrivateProfileIntA("DpsMeter", "X", 830, g_dps_ini); g_cfg_dps_x = x >= 0 && x <= 950 ? x : 830;
    int y = (int)GetPrivateProfileIntA("DpsMeter", "Y", 220, g_dps_ini); g_cfg_dps_y = y >= 0 && y <= 950 ? y : 160;
    const int idle = (int)GetPrivateProfileIntA("DpsMeter", "IdleSec", 15, g_dps_ini); g_cfg_dps_idle_ms = idle >= 1 && idle <= 600 ? idle * 1000 : DPS_IDLE_MS;
    const int win = (int)GetPrivateProfileIntA("DpsMeter", "WindowSec", 5, g_dps_ini); g_cfg_dps_win_ms = win >= 1 && win <= 60 ? win * 1000 : DPS_WIN_MS;
    int tsec = (int)GetPrivateProfileIntA("DpsMeter", "TimerSec", 0, g_dps_ini); if (tsec < 0 || tsec > 600) tsec = 0;
    if (tsec * 1000 != g_dps.timerMs) {
        AcquireSRWLockExclusive(&g_dps_lock); DpsSetTimer(&g_dps, tsec * 1000); DpsEnd(&g_dps); g_dps.timedDone = 0; ReleaseSRWLockExclusive(&g_dps_lock);
        Log("DPS METER: timer %d s (ini)", tsec);
    }
    InterlockedIncrement(&g_dps_ver);
}
static void DpsHpEvent(uint64_t hp, int raw, uint64_t hit) {
    if (!g_dps_on || raw <= 0 || !hp || !hit || !g_pst_atk_ok) return;
    const uint64_t me = PlayerChar(); uint64_t st = 0;
    if (!me) return;
    if (Rd64(me + 0x3A0, &st) && st && st + 0x38 == hp) return;  // the player's own HP: a hit taken
    uint64_t atk = 0; __try { atk = ((uint64_t (*)(uint64_t))GrFn(0x325F40))(hit); } __except (EXCEPTION_EXECUTE_HANDLER) { atk = 0; }
    if (atk != me) return;  // the player's hits only (not a guardian spirit / ally)
    AcquireSRWLockExclusive(&g_dps_lock);
    const int r = DpsHit(&g_dps, g_dps_clock, raw, g_cfg_dps_win_ms);
    ReleaseSRWLockExclusive(&g_dps_lock);
    if (r) { static int fl; if (fl++ < 2000) Log("DPS METER: fight %u started (first hit %d)", g_dps.fights, raw); }
    InterlockedIncrement(&g_dps_ver);
}
// Ki damage call (PstKiDamage, the hook on the game's KiDamage 844604 at 329E9D) whose amount really changed the target's Ki.
// amt = the game's own amount (before any mod Ki scaling). The player's hits only, never Ki taken by the player.
static void DpsKiEvent(uint64_t K, float amt, uint64_t hit) {
    if (!g_dps_on || !(amt > 0.f) || !K || !hit || !g_pst_atk_ok) return;
    const uint64_t me = PlayerChar(); uint64_t st = 0;
    if (!me) return;
    if (Rd64(me + 0x3A0, &st) && st && st + 0x98 == K) return;  // Ki the player lost
    if (((uint64_t (*)(uint64_t))GrFn(0x325F40))(hit) != me) return;
    AcquireSRWLockExclusive(&g_dps_lock);
    const int r = DpsKi(&g_dps, g_dps_clock, amt);
    ReleaseSRWLockExclusive(&g_dps_lock);
    if (r) { static int fl; if (fl++ < 2000) Log("DPS METER: fight %u started (first hit Ki only, %.1f Ki)", g_dps.fights, amt); }
    InterlockedIncrement(&g_dps_ver);
}
static void DpsEndLog(const char* why) {
    static int el; if (el++ >= 2000) return;
    Log("DPS METER: fight %u ended (%s): %.0f DPS, %.0f KDPS (%.0f Ki), %lld damage in %.1f s, %u hits, biggest %d, peak %d s %.0f", g_dps.fights, why, DpsValue(&g_dps), DpsKiValue(&g_dps), g_dps.ki,
        (long long)g_dps.total, DpsSpanMs(&g_dps) / 1000.0, g_dps.hits, g_dps.maxHit, g_cfg_dps_win_ms / 1000, g_dps.peakWin * 1000.0 / g_cfg_dps_win_ms);
}
static void DpsTick(void) {
    // the hits come from the shared HP damage hook (329890) and Ki damage hook (329E9D); they install on first use (same as the style meter)
    if (!g_hpdmg_hooked) HpDmgHookInstall("DPS meter (human 2026-12-08)");
    if (g_hpdmg_hooked == 1 && g_pst_atk_ok && !g_pst_ki_hooked) PstKiHookInstall();
    { static int warned; if (!warned && g_hpdmg_hooked == 2) { warned = 1; Log("DPS METER: the HP damage hook could not be installed (game code differs): no hits will count"); } }
    static uint32_t lastCnt; static int seeded, wasDead, hadPlayer;
    uint64_t g = 0;
    if (GrRd64(Grva(0x4759910), &g) && g) {
        uint32_t cnt = 0; double eng = -1.0;
        __try {
            const uint32_t d = TrIsDlc2() ? 8u : 0u;
            cnt = *(volatile uint32_t*)(g + 0x610 + d);
            const int fps = *(volatile int32_t*)(g + 0x614 + d); const float ts = *(volatile float*)(g + 0x624 + d);
            if (fps > 0 && fps <= 1000 && ts >= 0.0f && ts < 16.0f) eng = 1000.0 * (double)ts / (double)fps;
        } __except (EXCEPTION_EXECUTE_HANDLER) { eng = -1.0; }
        const uint32_t k = cnt - lastCnt;
        if (seeded && k > 0 && k <= 8 && eng >= 0) { AcquireSRWLockExclusive(&g_dps_lock); g_dps_clock += eng * k; ReleaseSRWLockExclusive(&g_dps_lock); }
        lastCnt = cnt; seeded = 1;
    }
    const uint64_t me = PlayerChar(); const uint8_t* gs = GameState();
    int dead = 0;
    if (me && !(gs && gs[2])) { uint64_t c = 1, mx = 0; ActorDeadNow(me, &dead, &c, &mx); }
    const int hasPlayer = me && !(gs && gs[2]);
    const char* why = 0;
    static LONG frSeen; const int fresh = N3FreshRoundEdge(&frSeen);  // user 2026-12-22: Training [Summon] FreshRound
    AcquireSRWLockExclusive(&g_dps_lock);
    if (fresh) { const uint32_t f = g_dps.fights; DpsInit(&g_dps); g_dps.fights = f; why = "round reset (FreshRound): numbers cleared"; }
    else if (dead && !wasDead) { if (DpsEnd(&g_dps)) why = "death"; }
    else if (hadPlayer && !hasPlayer) { if (DpsEnd(&g_dps)) why = "load / left the area"; }
    else if (DpsTimerTick(&g_dps, g_dps_clock)) why = "timer ran out";  // human 2026-12-10 DPS timer
    else if (DpsIdle(&g_dps, g_dps_clock, g_cfg_dps_idle_ms)) why = "no hit for a while";
    ReleaseSRWLockExclusive(&g_dps_lock);
    wasDead = dead; hadPlayer = hasPlayer;
    if (why) DpsEndLog(why);
    InterlockedIncrement(&g_dps_ver);
    if (!g_dps_thread && InterlockedExchange(&g_dps_thread, 1) == 0) { HANDLE t = CreateThread(0, 0, DpsThread, 0, 0, 0); if (t) CloseHandle(t); else Log("DPS METER: draw thread failed (%lu)", GetLastError()); }
}
// human 2026-12-19: live on/off from the Mods page (Nioh3DpsMeter_SetOn, shared/meter_onoff_abi.h). want 1 / 0 / -1 flip / -2 query.
// This session only: [Mods] DpsMeter (written by the Mods page / Mod Forge) is the switch that persists.
static int DpsSetOn(int want) {
    if (g_dps_sess < 0) { if (want == -2) return (int)g_dps_on; g_dps_sess = g_dps_on ? 1 : 0; }
    const int was = g_dps_sess > 0, v = MeterOnLive(&g_dps_sess, want);
    InterlockedExchange(&g_dps_on, v);
    if (v != was) { Log("DPS METER: %s (Mods page, this session)", v ? "on" : "off"); InterlockedIncrement(&g_dps_ver); }
    return v;
}
N3T_API int Nioh3Training_DpsGet(void) { return (int)g_dps_on; }
N3T_API int Nioh3Training_DpsSet(int on) { return DpsSetOn(on ? 1 : 0); }  // no menu row uses it any more; live only (old callers)
// human 2026-12-10 DPS timer: seconds of a fixed-length DPS test (0 = off). Menu Player > "DPS timer" cycles Off / 10 / 30 / 60 / 120 s.
N3T_API int Nioh3Training_DpsTimerGet(void) { return g_dps.timerMs / 1000; }
N3T_API int Nioh3Training_DpsTimerSet(int sec) {
    if (sec < 0 || sec > 600) sec = 0;
    AcquireSRWLockExclusive(&g_dps_lock);
    DpsSetTimer(&g_dps, sec * 1000);
    DpsEnd(&g_dps); g_dps.timedDone = 0;  // a running fight / test ends; the next hit starts with the new setting
    ReleaseSRWLockExclusive(&g_dps_lock);
    char b[16]; snprintf(b, sizeof b, "%d", sec);
    if (g_dps_ini[0]) WritePrivateProfileStringA("DpsMeter", "TimerSec", b, g_dps_ini);
    InterlockedIncrement(&g_dps_ver);
    Log("DPS METER: timer %d s (mod menu)", sec);
    return sec;
}
#define DPS_KEY RGB(255, 0, 255)
static int g_dps_W, g_dps_H;
static void DpsPaint(HDC dc, int w, int h) {
    static DpsMeter d; double now;  // static: the ring is big
    AcquireSRWLockShared(&g_dps_lock); d = g_dps; now = g_dps_clock; ReleaseSRWLockShared(&g_dps_lock);
    { RECT r = {0, 0, w, h}; HBRUSH b = CreateSolidBrush(DPS_KEY); FillRect(dc, &r, b); DeleteObject(b); }
    char l[DPS_LINES][48]; DpsLines(&d, now, g_cfg_dps_win_ms, l);
    const BnGeo g = BnGeom(g_dps_W, g_dps_H, g_cfg_dps_x, g_cfg_dps_y); const int adv = N3StrokeWidth(g.fontPx);
    for (int i = 0; i < DPS_LINES; ++i) {
        const COLORREF c = i == 0 ? (d.active ? RGB(255, 120, 90) : RGB(170, 170, 170)) : RGB(235, 230, 225);
        SetTextColor(dc, c); N3StrokeText(dc, 0, i * g.pitch, l[i], (int)strlen(l[i]), g.fontPx, adv);
    }
}
static BOOL CALLBACK DpsFind(HWND h, LPARAM lp) { (void)lp;
    DWORD pid; GetWindowThreadProcessId(h, &pid); if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || h == g_dps_wnd || GetWindow(h, GW_OWNER)) return TRUE;
    wchar_t cls[64]; if (GetClassNameW(h, cls, 64) && !wcsncmp(cls, L"Nioh3Training", 13)) return TRUE;  // the mod's other overlay windows
    RECT r; GetClientRect(h, &r); if (r.right < 400 || r.bottom < 300) return TRUE;
    g_dps_game = h; return FALSE;
}
static LRESULT CALLBACK DpsProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; BeginPaint(h, &ps);
        __try { N3StrokeWindow(h, DpsPaint); } __except (EXCEPTION_EXECUTE_HANDLER) { n3_stroke_layered = 0; }
        EndPaint(h, &ps); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static DWORD WINAPI DpsThread(LPVOID p) {
    (void)p;
    WNDCLASSEXW wc = {sizeof wc}; wc.lpfnWndProc = DpsProc; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"Nioh3TrainingDpsMeter";
    RegisterClassExW(&wc);
    g_dps_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 100, 10, 0, 0, wc.hInstance, 0);
    if (!g_dps_wnd) { Log("DPS METER: overlay window failed (%lu), panel not drawn", GetLastError()); return 0; }
    Log("DPS METER: overlay window ready");
    int shown = 0; LONG lastVer = -1; RECT last = {0}; DWORD lastPaint = 0;
    for (;;) {
        Sleep(50);
        MSG msg; while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        if (!g_dps_game || !IsWindow(g_dps_game)) { g_dps_game = 0; EnumWindows(DpsFind, 0); }
        const uint8_t* gs = GameState();
        const int want = g_dps_on && PlayerChar() && !(gs && gs[2]) && g_dps_game && !IsIconic(g_dps_game) && GetForegroundWindow() == g_dps_game && !GateMenuOpen();
        if (!want) { if (shown) { ShowWindow(g_dps_wnd, SW_HIDE); shown = 0; } continue; }
        RECT cr; GetClientRect(g_dps_game, &cr); POINT o = {0, 0}; ClientToScreen(g_dps_game, &o);
        g_dps_W = cr.right; g_dps_H = cr.bottom;
        const BnGeo g = BnGeom(cr.right, cr.bottom, g_cfg_dps_x, g_cfg_dps_y);
        const int ww = N3StrokeWidth(g.fontPx) * 30, wh = g.pitch * DPS_LINES;
        RECT want_r = {o.x + g.x, o.y + g.top, o.x + g.x + ww, o.y + g.top + wh};
        if (!shown || memcmp(&want_r, &last, sizeof last)) {
            SetWindowPos(g_dps_wnd, HWND_TOPMOST, want_r.left, want_r.top, ww, wh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            last = want_r; shown = 1; lastVer = -1;
        }
        // repaint on a new hit / state change, and at most 4 times a second otherwise (the rolling window moves with time)
        const LONG v = g_dps_ver; const DWORD now = GetTickCount();
        if (v != lastVer && (lastVer == -1 || now - lastPaint >= 250)) { lastVer = v; lastPaint = now; InvalidateRect(g_dps_wnd, 0, FALSE); }
    }
}

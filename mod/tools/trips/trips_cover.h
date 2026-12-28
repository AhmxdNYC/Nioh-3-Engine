// trips_cover.h - the trip cover core: fade to black around a trip, the entry loading screen, the trip label (C1 slice 2).
// MOVED from Training's training_entry_cover.h (lines cited below are the pre-move file); Training's old names forward here
// (training/trips_access.h). Training-only reads became host hooks (trips_host.h, each edit marked "host edit"); with Training off
// they read their defaults (no return home, no native entry cover, no Picture Scroll trip, no cross-world switch).
// Stays in Training: the native-entry EntryCover*, the Picture Scroll cover, LessonNote, BhStart/BhTick, ByTick, Roster*, FadeInPlaceOk,
// PsFarTick, RhLoadScreen / return home, the Fight now / KeepGear exports.
#pragma once
// ---- training_entry_cover.h:1-10 (settings, the fade's state)
// ---- arena switch transition. Own topmost click-through layered window (like Boss Rematch's menu, no graphics hook): fades to black around the swap and holds
// until the new arena has settled (boss spawned, stage state 5, no placeable loads in flight, quiet for FadeStableMs) instead of showing the 20-35 s streaming pop-in.
// Same-world Fight now: black first (FadeOutMs), then the in-place swap, then hold, then FadeInMs. Cross-world: black from the call, hold through the world switch + swap + settle.
static int g_cfg_fade = 1, g_cfg_fade_out = 250, g_cfg_fade_in = 400, g_cfg_fade_min = 800, g_cfg_fade_stable = 500, g_cfg_fade_max = 60000;
// the settle check also waited for EVERY loaded cell's placeable loads (open-world streaming, 26-44 s on the Ally) while the boss was
// already live (7-30 s fighting in the dark). [Fade] AreaWaitMs (default 1500): once the boss is spawned, the player released and the stage ready, wait at
// most this long for the area objects, then fade in anyway (streaming pop-in at the edges is visible, the fight is not hidden). 0 = old behaviour (wait for all).
static int g_cfg_fade_areawait = 500;  // pc 05:29: 1500 left the boss live 2.2 s under black; 500 + the stable window counted from ready -> ~0.5 s
static volatile LONG g_fd_want, g_fd_alpha;   // want: overlay target (1 = black); alpha 0..255 as drawn
static N3TripFade g_fd;  // host edit: the struct is N3TripFade (shared/abi/trips_host_abi.h), same fields. Phase 2 = waiting for the world/swap then the settle check; rushArena: Boss Rush swap into this arena (RushSwapImpl)
static int RushSwapImpl(uint32_t bossMission, uint32_t arenaMission);  // trips_rush.h (was training_fightnow.h)
static HWND g_fd_wnd, g_fd_game;
static DWORD g_fd_tPl;
static int g_fd_ok;  // overlay available: the overlay service (D3D, drawn in the game's own frame) or the fallback GDI window
static int (*p_osdFade)(int, int), (*p_osdAlpha)(void);
static int (*p_osdLoad)(int, const char*, const char*);  // host edit: the entry loading screen's own binding (Training keeps its own for Return's screen)
// ---- training_entry_cover.h:25-30 (the entry loading screen)
// #64994: Fight now / Boss Match used to show the hosted transition cover. ac0f933f (2026-10-15) stopped that whenever
// Nioh3Training_FightNow is present, because the cover waits for a native mission load the in-place swap never does.
// [ArenaSwap] EntryLoadScreen = 1 (default) shows the same screen as Return (title + moving bar + stage) until
// the player can move: Return's end (FadeSettled for StableMs) after the swap has actually started. 0 = black fade only.
static int g_cfg_entry_ls = 1, g_el_miss;
static int g_sc_up;    // it is up while the game saves before the trip (trips_save_cover.h): only that takes it down, or the trip's own screen takes over
static int g_el_held;  // a run's change of arena has the loading screen (trips_run_move.h RmCover): it takes it down itself
static N3TripEntryLs g_el;  // host edit: N3TripEntryLs (trips_host_abi.h), same fields. Title / stage: load_screen's two lines (overlay service)
// ---- training_entry_cover.h:32-81 (the trip label; Nioh3Training_TripLabel's body is the service's label(): TripLabelSet)
// the screen names the mode being loaded (trip_label_calc.h): "Loading Boss Rush: <run>" / "Boss Match: <boss>" /
// "Training: <name>", then "Arena: <arena>". Training's own view of the trip (the export that started it, names from the arena table)
// plus, when it names this trip, the label Boss Rematch sent just before (Nioh3Training_TripLabel, ../shared/trip_label_abi.h: the
// run's name, k/N, its display names). An older Boss Rematch sends none: Training's own view; neither: a generic line.
#include "trip_label_calc.h"  // moved with this code: tools/trips/trip_label_calc.h
static SRWLOCK g_tl_lock = SRWLOCK_INIT;
static N3TripLabel g_tl_sent; static DWORD g_tl_sentAt;  // the last label Boss Rematch sent (g_tl_lock)
static N3TripLabel g_tl_own; static DWORD g_tl_ownAt;    // Training's own view of the trip started last (game thread)
static void TripOwnSet(int mode, uint32_t bossMission, uint32_t arenaMission, const char* why) {
    memset(&g_tl_own, 0, sizeof g_tl_own);
    g_tl_own.size = sizeof g_tl_own; g_tl_own.version = N3TRIPLABEL_VERSION; g_tl_own.mode = mode;
    g_tl_own.bossMission = bossMission; g_tl_own.arenaMission = arenaMission;
    const ArenaRow* rb = bossMission ? FindRow(bossMission) : 0;
    const ArenaRow* ra = arenaMission ? FindRow(arenaMission) : 0;
    if (rb) N3TlCopyName(g_tl_own.boss, sizeof g_tl_own.boss, rb->name);
    if (ra) N3TlCopyName(g_tl_own.arena, sizeof g_tl_own.arena, ra->name);
    g_tl_ownAt = GetTickCount();
    Log("TRIP %s: mode %d, boss 0x%X '%s', arena 0x%X '%s'", why, mode, bossMission, g_tl_own.boss, arenaMission, g_tl_own.arena);
}
// Boss Rematch (any thread): what the next trip is. null = forget the last one. 1 = kept.
static int TripLabelSet(const N3TripLabel* l) {  // host edit: was N3T_API int Nioh3Training_TripLabel (Training forwards it here)
    if (!l) { AcquireSRWLockExclusive(&g_tl_lock); memset(&g_tl_sent, 0, sizeof g_tl_sent); ReleaseSRWLockExclusive(&g_tl_lock); return 1; }
    if (!N3TlValid(l)) { Log("TRIP label refused (size %u, version %u, mode %d)", l->size, l->size >= 12 ? l->version : 0, l->size >= 12 ? l->mode : -1); return 0; }
    N3TripLabel c; memset(&c, 0, sizeof c); memcpy(&c, l, l->size < sizeof c ? l->size : sizeof c);  // an older sender's missing fields stay empty, a newer one's extra fields are not read
    c.size = sizeof c; c.run[sizeof c.run - 1] = 0; c.boss[sizeof c.boss - 1] = 0; c.arena[sizeof c.arena - 1] = 0; c.what[sizeof c.what - 1] = 0;
    AcquireSRWLockExclusive(&g_tl_lock); g_tl_sent = c; g_tl_sentAt = GetTickCount(); ReleaseSRWLockExclusive(&g_tl_lock);
    Log("TRIP label from Boss Rematch: mode %d, %d/%d, run '%s', boss 0x%X '%s', arena 0x%X '%s'", c.mode, c.index, c.total, c.run, c.bossMission, c.boss, c.arenaMission, c.arena);
    return 1;
}
static void TripLabelForget(int mode) {
    AcquireSRWLockExclusive(&g_tl_lock); if (!mode || g_tl_sent.mode == mode) memset(&g_tl_sent, 0, sizeof g_tl_sent); ReleaseSRWLockExclusive(&g_tl_lock);
}
// the screen's two lines for row r (the row EntryLsBegin was given)
static void TripLines(const ArenaRow* r, char* title, size_t tn, char* stage, size_t sn) {
    const DWORD now = GetTickCount();
    const uint32_t rm = r ? r->mission : 0;
    N3TripLabel L; memset(&L, 0, sizeof L);
    if (g_tl_own.mode && now - g_tl_ownAt <= N3TRIPLABEL_LEASE_MS && (!rm || N3TlMissionOf(rm, g_tl_own.bossMission, g_tl_own.arenaMission, 0))) L = g_tl_own;
    else {  // no trip of Training's own for this row (an older caller): the native entry is a Boss Match, else unknown
        L.mode = NativeEntryRow(r) ? N3TRIP_BOSS_MATCH : N3TRIP_UNKNOWN;  // host edit: g_en.confirmed && g_en.row == r
        L.bossMission = L.arenaMission = rm;
        if (r) { N3TlCopyName(L.boss, sizeof L.boss, r->name); N3TlCopyName(L.arena, sizeof L.arena, r->name); }
    }
    N3TripLabel sent; DWORD at;
    AcquireSRWLockShared(&g_tl_lock); sent = g_tl_sent; at = g_tl_sentAt; ReleaseSRWLockShared(&g_tl_lock);
    const int use = N3TlUsable(&sent, now - at, L.bossMission, L.arenaMission, rm);
    if (use) N3TlMerge(&L, &sent);
    N3TlLines(&L, title, tn, stage, sn);
    Log("TRIP screen: '%s' / '%s' (mode %d, %s)", title, stage, L.mode, use ? "Boss Rematch's label" : sent.mode ? "Boss Rematch's label is for another trip" : "Training's own view");
}
// ---- training_entry_cover.h:87-110 (EntryLs, EntryLsBegin)
static void EntryLs(int on, const char* why) {
    if (!on && (!g_el.on || g_sc_up)) return;
    if (on) g_sc_up = 0;  // whoever asks for it now also takes it down
    if (on && ReturnActive()) return;  // host edit: g_rh.active || g_rh_ls_on
    if (!on && (ReturnActive() & 2)) { g_el.on = 0; g_el.left = 0; return; }  // Return owns the overlay now (host edit: g_rh_ls_on)
    if (!on && EntryCoverHeld()) return; // generic fade settling cannot end this lease (host edit: g_entryCover.active && .covered)
    if (!g_cfg_entry_ls || !p_osdLoad) { if (on && !g_el_miss) { g_el_miss = 1; Log("ENTRY loading screen skipped (%s)", !g_cfg_entry_ls ? "[ArenaSwap] EntryLoadScreen 0" : "no overlay service"); } g_el.on = 0; return; }
    if (on == g_el.on) return;
    g_el.on = on; if (!on) g_el.left = 0;
    const char* stage = g_el.stage[0] ? g_el.stage : "Entering the arena...";
    const char* title = g_el.title[0] ? g_el.title : ScrollTitle(0, 0, 0, 0) ? "Loading Picture Scroll" : "Loading the arena";  // host edit: g_entry_scroll
    int r = p_osdLoad(on, title, stage);
    Log("ENTRY loading screen %s (%s) title '%s' stage '%s' (overlay %s)", on ? "on" : "off", why ? why : "", title, stage, r ? "drawing" : "menu off: black only");
    if (TraceOn()) { const int covers = CoverStep(on); RushTrace(on ? RT_COVER_ON : RT_COVER_OFF, "loading screen %s (%s), stage '%s', covers so far %d", on ? "on" : "off", why ? why : "", stage, covers); }  // host edit: g_rf.traceOn / RushCoverStep(&g_rf.traceCovers)
}
static int ScreenCan(void) { return g_cfg_entry_ls && p_osdLoad; }
static void EntryLsShow(const char* why) { g_el.t0 = GetTickCount(); g_el.tSwap = 0; g_el.tStable = 0; g_el.left = 0; g_el.on = 0; EntryLs(1, why); }  // title and stage are set
static void EntryLsOpen(ArenaRow* r, const char* why) {
    if (!g_cfg_entry_ls || (ReturnActive() & 1)) return;  // host edit: g_rh.active
    g_el.title[0] = g_el.stage[0] = 0;
    if (ScrollTitle(g_el.title, (int)sizeof g_el.title, g_el.stage, (int)sizeof g_el.stage)) {  // #78735: Boss Rematch's Picture Scroll trip keeps its own title
        if (!g_el.stage[0]) snprintf(g_el.stage, sizeof g_el.stage, "%s", r && r->name[0] ? r->name : "Entering the arena...");  // host edit: g_entry_scroll / g_entry_scroll_name (the host fills both lines)
    } else TripLines(r, g_el.title, sizeof g_el.title, g_el.stage, sizeof g_el.stage);
    EntryLsShow(why);
}
static void EntryLsBegin(ArenaRow* r) { EntryLsOpen(r, "fight start"); }
// ---- training_entry_cover.h:238-286 (FdAlpha, the GDI fallback window, FadeWant, FadeBaseReady, FadeSettled)
static long FdAlpha(void) { if (p_osdAlpha) { int a = p_osdAlpha(); return a < 0 ? 0 : a; } return g_fd_alpha; }
static BOOL CALLBACK FdFind(HWND h, LPARAM lp) { (void)lp;
    DWORD pid; GetWindowThreadProcessId(h, &pid); if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TRANSPARENT) || h == g_fd_wnd || h == (HWND)SmWnd()) return TRUE;  // host edit: g_sm_wnd; the meters' own DLL overlays are click-through
    RECT r; GetClientRect(h, &r); if (r.right < 400 || r.bottom < 300) return TRUE;
    g_fd_game = h; return FALSE;
}
static LRESULT CALLBACK FdProc(HWND h, UINT m, WPARAM w, LPARAM l) { if (m == WM_NCHITTEST) return HTTRANSPARENT; return DefWindowProcW(h, m, w, l); }
static DWORD WINAPI FadeThread(LPVOID x) {
    WNDCLASSEXW wc = {sizeof wc}; wc.lpfnWndProc = FdProc; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"Nioh3TrainingFade"; wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassExW(&wc);
    g_fd_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 100, 100, 0, 0, wc.hInstance, 0);
    if (!g_fd_wnd) { Log("FADE: overlay window failed (%lu), transitions off", GetLastError()); g_cfg_fade = 0; return 0; }
    g_fd_ok = 1;
    if (g_th_on && g_th.fd_wnd) *g_th.fd_wnd = g_fd_wnd;  // host edit: Training's meters skip this window (its g_fd_wnd)
    SetLayeredWindowAttributes(g_fd_wnd, 0, 0, LWA_ALPHA);
    float a = 0; DWORD last = GetTickCount(); int shown = 0, lastA = -1;
    for (;;) {
        Sleep(10); DWORD now = GetTickCount(), dt = now - last; last = now;
        float step = 255.0f * dt / (float)((g_fd_want ? g_cfg_fade_out : g_cfg_fade_in) > 0 ? (g_fd_want ? g_cfg_fade_out : g_cfg_fade_in) : 1);
        if (g_fd_want) a = a + step > 255 ? 255 : a + step; else a = a - step < 0 ? 0 : a - step;
        MSG msg; while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        int ia = (int)(a + 0.5f); g_fd_alpha = ia;
        if (ia > 0) {
            if (!g_fd_game || !IsWindow(g_fd_game)) { g_fd_game = 0; EnumWindows(FdFind, 0); }
            if (g_fd_game && !IsIconic(g_fd_game)) {
                RECT r; GetClientRect(g_fd_game, &r); POINT o = {0, 0}; ClientToScreen(g_fd_game, &o);
                if (ia != lastA) SetLayeredWindowAttributes(g_fd_wnd, 0, (BYTE)ia, LWA_ALPHA);
                SetWindowPos(g_fd_wnd, HWND_TOPMOST, o.x, o.y, r.right, r.bottom, SWP_NOACTIVATE | SWP_SHOWWINDOW); shown = 1; lastA = ia;
            }
        } else if (shown) { ShowWindow(g_fd_wnd, SW_HIDE); shown = 0; lastA = -1; }
    }
}
static void FadeWant(int on, const char* why) {
    if (!g_cfg_fade || !g_fd_ok) return;
    if (g_fd_want != on) { g_fd_want = on; if (on) g_fd_tPl = 0; g_fd.tWant = GetTickCount(); Log("FADE %s (%s), alpha %ld", on ? "to black" : "back in", why, FdAlpha()); if (p_osdFade) p_osdFade(on, on ? g_cfg_fade_out : g_cfg_fade_in);
        if (TraceOn()) { const uint8_t* gs = GameState(); RushTrace(on ? RT_COVER_ON : RT_COVER_OFF, "fade %s (%s), GAMESTATE[2] %u", on ? "to black" : "back in", why, gs ? gs[2] : 0xFF); } }  // host edit: g_rf.traceOn
}
static int g_cfg_fade_pwait = -1;  // [Fade] PlaceableWaitMs: -1 = hold the cover until every placeable load finished (old); N >= 0 = give up waiting for them N ms after everything else is ready
static int FadeBaseReady(void) { return !(SpawnBusy() || (g_ar.active && !g_ar.released) || StageState() != 5 || !PlayerChar() || PcBusy()); }  // host edit: g_sp.active || g_vf.respawnAt
static int FadeSettled(void) {
    if (!FadeBaseReady()) return 0;
    int b = 0, p = 0;
    if (AreaObjPending(&b, &p) && (b || p)) {
        const uint8_t* st = GameState();
        if (g_cfg_fade_pwait < 0 || !st || st[2]) { g_fd_tPl = 0; return 0; }
        DWORD now = GetTickCount(); if (!g_fd_tPl) g_fd_tPl = now;
        if (now - g_fd_tPl < (DWORD)g_cfg_fade_pwait) return 0;
    }
    return 1;
}
// ---- training_pump.h WkFadeExports (the fade's overlay binding): once, from Training's worker (through the view) or the tool's own
static volatile LONG g_tp_cover_once;
static void TpCoverInit(void) {
    if (!g_cfg_fade || InterlockedExchange(&g_tp_cover_once, 1)) return;  // host edit: Training's if (g_cfg_fade), once per process
    const N3OverlayApi* ov = (const N3OverlayApi*)N3ToolGet(N3_OVERLAY_SVC, 1, NULL);  // read now, not N3Ef()'s once-a-second copy: this binds once
    p_osdFade = ov ? ov->fade : 0; p_osdAlpha = ov ? ov->fade_alpha : 0; p_osdLoad = ov ? ov->load_screen : 0;
    if (p_osdFade && p_osdAlpha) { g_fd_ok = 1; Log("FADE: using the overlay service (D3D)"); }
    else { p_osdFade = 0; p_osdAlpha = 0; Log("FADE: no overlay service, using the GDI overlay window"); CreateThread(0, 0, FadeThread, 0, 0, 0); }
}
// audit #27 (rule 3): the overlay service (Menu & Overlay) is optional and nothing waits for it. Without Training the tool binds the cover
// from its tick once the service is published or TP_COVER_GRACE_MS after the worker started, whichever is first, and at once when a trip needs it
// earlier (no service by then = the GDI window). Returns 1 when it bound the cover just now.
#define TP_COVER_GRACE_MS 10000u
static DWORD g_tp_cover_t0;  // the worker's start (TpWorker); 0 = not started yet
static int TpCoverEnsure(int needNow) {
    if (g_tp_cover_once || g_th_on || !g_cfg_fade || !g_tp_cover_t0) return 0;
    if (!needNow && !N3ToolGet(N3_OVERLAY_SVC, 1, NULL) && (int32_t)(GetTickCount() - g_tp_cover_t0) < (int32_t)TP_COVER_GRACE_MS) return 0;  // signed: t0 is (tick | 1), one ahead of an even tick
    TpCoverInit();
    return 1;
}
// ---- training_entry_cover.h:443-493 (FadeTick, EntryLsTick)
static void FadeTick(void) {
    if (!g_cfg_fade || !g_fd_ok) return;
    DWORD now = GetTickCount();
    if (g_fd.pend) {  // same-world swap waits for black (or 400 ms over the ramp if the overlay cannot draw)
        if (FdAlpha() < 255 && now - g_fd.tPend < (DWORD)g_cfg_fade_out + 400) return;
        uint32_t m = g_fd.mission, ra = g_fd.rushArena; g_fd.pend = 0; g_fd.inside = 1; g_fd.rushArena = 0;
        Log("FADE black (alpha %ld, %lu ms): swapping mission 0x%X%s", FdAlpha(), now - g_fd.tPend, m, ra ? " (Boss Rush, the run's arena)" : "");
        int ok = ra ? RushSwapImpl(m, ra) : FightNowImpl(m); g_fd.inside = 0;
        if (!ok) { EntryAbort(); if (!ra) KeepGearRefused(); Log("FADE: swap refused; no unguarded native request");  /* host edit: g_en.active = 0 */ FadeWant(0, "swap refused"); EntryLs(0, "swap refused"); return; }
        g_fd.tBase = 0; g_fd.areaSkip = 0; g_fd.phase = 2; g_fd.tSwap = now; g_fd.tStable = 0; return;
    }
    if (g_fd.phase != 2) return;
    if (now - g_fd.tSwap > (DWORD)g_cfg_fade_max) { Log("FADE: not settled after %lu ms, releasing", now - g_fd.tSwap); g_fd.phase = 0; FadeWant(0, "max hold"); EntryLs(0, "max hold"); return; }
    if (XwActive()) { g_fd.tStable = 0; if (!XwClaimed()) { g_fd.phase = 0; FadeWant(0, "prewarm only"); EntryLs(0, "prewarm only"); } return; }  // cross-world still switching / waiting for the stage (host edit: g_xw.active / .claimed)
    if (!FadeBaseReady()) { g_fd.tStable = 0; g_fd.tBase = 0; return; }  // boss spawned, player released, stage ready
    if (!g_fd.tBase) g_fd.tBase = now;
    int xw = g_fd.cross && g_cfg_fade_areawait_x > 0 && !g_ar.cross, xb = 0, xp = 0;  // pc 06:12: when the arena already held the spawn until clear, the boss spawn re-opens cells for ~2 s: use the AreaWaitMs rule then (boss was live 2.6 s under black)
    if (xw && !XArenaClear(&xb, &xp)) {  // cross-world: cells + game load cover, within AreaWaitCrossMs of the arena 'ready' (shared with the spawn hold)
        DWORD t = g_ar.tReady ? g_ar.tReady : g_fd.tBase;
        if (now - t < (DWORD)g_cfg_fade_areawait_x) { g_fd.tStable = 0; return; }
        if (!g_fd.areaSkip) { const uint8_t* gs = GameState(); Log("FADE: cross-world arena still not clear %lu ms after ready (%d cells blocking, %d placeable loads, GAMESTATE[2] %u): fading in anyway (AreaWaitCrossMs %d)", now - t, xb, xp, gs ? gs[2] : 0xFF, g_cfg_fade_areawait_x); g_fd.areaSkip = 1; g_fd.tStable = g_fd.tBase; }
    } else if (!xw && !FadeSettled()) {  // only the area objects (placeable streaming) still pending
        if (g_cfg_fade_areawait <= 0 || now - g_fd.tBase < (DWORD)g_cfg_fade_areawait) { g_fd.tStable = 0; return; }
        if (!g_fd.areaSkip) { int b = 0, p = 0; AreaObjPending(&b, &p); Log("FADE: boss live, area objects still streaming %lu ms after ready (%d cells blocking, %d placeable loads): not waiting for them (AreaWaitMs %d)", now - g_fd.tBase, b, p, g_cfg_fade_areawait); g_fd.areaSkip = 1; g_fd.tStable = g_fd.tBase; }  // the base state has been steady since tBase: count StableMs from there, not again after the wait
    }
    if (!g_fd.tStable) g_fd.tStable = now;
    if (now - g_fd.tStable < (DWORD)g_cfg_fade_stable || now - g_fd.tSwap < (DWORD)g_cfg_fade_min) return;
    Log("FADE: arena settled %lu ms after the swap (stable %lu ms, ready +%lu ms%s)", now - g_fd.tSwap, now - g_fd.tStable, g_fd.tBase - g_fd.tSwap, g_fd.areaSkip ? ", area streaming skipped" : "");
    g_fd.phase = 0; g_fd.areaSkip = 0; g_fd.tBase = 0; FadeWant(0, "settled"); EntryLs(0, "settled");
}
// Same end as Return phase 4 (FadeSettled held for StableMs), but only after the swap has left the old spot.
// Ending in the arena the player is still standing in would flash the screen off before Fight now runs.
static void EntryLsTick(void) {
    if (EntryCoverTick()) return;  // host edit: if (g_entryCover.active) { EntryCoverTick(); return; }
    if (!g_el.on || g_el_held || g_sc_up) return;
    DWORD now = GetTickCount();
    if (ReturnActive()) { EntryLs(0, "return"); return; }  // host edit: g_rh.active || g_rh_ls_on
    if (now - g_el.t0 > (DWORD)(g_cfg_fade_max > 0 ? g_cfg_fade_max : 60000)) { EntryLs(0, "max hold"); return; }
    if (g_fd.pend || g_fd.phase == 2) { g_el.left = 1; g_el.tStable = 0; return; }  // fade still covering the swap; it drops this screen when it settles
    if (!g_el.tSwap) g_el.tSwap = now;
    if (XwActive() || (g_ar.active && !g_ar.released)) g_el.left = 1;  // host edit: g_xw.active
    if (!g_el.left) {
        if (!FadeSettled()) g_el.left = 1;
        else if (now - g_el.tSwap > 1500) { EntryLs(0, "no transition"); return; }
        else return;
    }
    if (XwActive() || (g_ar.active && !g_ar.released)) { g_el.tStable = 0; return; }  // host edit: g_xw.active
    if (!FadeSettled()) { g_el.tStable = 0; return; }
    if (!g_el.tStable) g_el.tStable = now;
    if (now - g_el.tStable >= (DWORD)g_cfg_fade_stable) EntryLs(0, "player can move");
}

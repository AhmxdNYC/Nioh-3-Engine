// ---- bridge 6519: arena switch transition. Own topmost click-through layered window (like Boss Rematch's menu, no graphics hook): fades to black around the swap and holds
// until the new arena has settled (boss spawned, stage state 5, no placeable loads in flight, quiet for FadeStableMs) instead of showing the 20-35 s streaming pop-in.
// Same-world Fight now: black first (FadeOutMs), then the in-place swap, then hold, then FadeInMs. Cross-world: black from the call, hold through the world switch + swap + settle.
static int g_cfg_fade = 1, g_cfg_fade_out = 250, g_cfg_fade_in = 400, g_cfg_fade_min = 800, g_cfg_fade_stable = 500, g_cfg_fade_max = 60000;
// ally #8076/#8093: the settle check also waited for EVERY loaded cell's placeable loads (open-world streaming, 26-44 s on the Ally) while the boss was
// already live (7-30 s fighting in the dark). [Fade] AreaWaitMs (default 1500): once the boss is spawned, the player released and the stage ready, wait at
// most this long for the area objects, then fade in anyway (streaming pop-in at the edges is visible, the fight is not hidden). 0 = old behaviour (wait for all).
static int g_cfg_fade_areawait = 500;  // pc 05:29: 1500 left the boss live 2.2 s under black; 500 + the stable window counted from ready -> ~0.5 s
static volatile LONG g_fd_want, g_fd_alpha;   // want: overlay target (1 = black); alpha 0..255 as drawn
static struct { int pend, phase, inside, areaSkip, cross; uint32_t mission, rushArena; DWORD tPend, tSwap, tStable, tWant, tBase; } g_fd;  // phase 2 = waiting for the world/swap then the settle check; rushArena: Boss Rush swap into this arena (RushSwapImpl)
static int RushSwapImpl(uint32_t bossMission, uint32_t arenaMission);  // training_fightnow.h
static HWND g_fd_wnd, g_fd_game;
static HWND g_sm_wnd; static int g_cfg_sm; static volatile LONG g_cc_on, g_bif_on, g_kpt_on;  /* human 2026-12-15 g_bif_on: Beyond Infinity timing overlay (beyond_inf_game.h); human 2026-12-10 crouch cancel trainer (crouch_cancel_game.h): runs the probe pump + player entry */  // #126502 style meter overlay window / [StyleMeter] StyleMeter (style_meter_game.h)
static DWORD g_fd_tPl;
static int g_fd_ok;  // overlay available: Nioh3EngineFix.asi export (D3D, drawn in the game's own frame) or the fallback GDI window
static int (*p_osdFade)(int, int), (*p_osdAlpha)(void);
// #8902/#9133 Return to where I was shows the Boss Rematch loading screen look (EngineFix export Nioh3EngineFix_LoadScreen) with the title 'Return'
// instead of a plain black screen. [Return] LoadScreen = 1 (default), 0 = black only. Missing export (older EngineFix) = black only.
static int (*p_osdMask)(int, int); static int (*p_entryTip)(int); static int g_cfg_gate_mask_r = 400, g_cfg_gate_mask_btn = 0xF000;  // #9324 [Return] ReturnGateMaskRadius / ReturnGateMaskButtons
static int (*p_lessonNote)(void); static int g_lessonNoteTried;
static int (*p_osdLoad)(int, const char*, const char*); static int (*p_osdNote)(const char*); static int g_cfg_rh_ls = 1, g_rh_ls_on;
static int g_rh_quiet;  // 2.0.16-test6: this return shows no 'Return' loading screen (Boss Rush defeat: its 'Defeated' card shows on black); RhDone clears it
static void RhLoadScreen(int on) { if (on && g_rh_quiet) { Log("RETURN loading screen skipped (Boss Rush defeat: the 'Defeated' card shows on black)"); return; }
    if (!p_osdLoad || !g_cfg_rh_ls || on == g_rh_ls_on) return; g_rh_ls_on = on; int r = p_osdLoad(on, "Return", "Returning to where you were..."); Log("RETURN loading screen %s (EngineFix overlay %s)", on ? "on" : "off", r ? "drawing" : "menu off: black only"); }
// #64994: Fight now / Boss Match used to show the hosted transition cover. ac0f933f (2026-10-15) stopped that whenever
// Nioh3Training_FightNow is present, because the cover waits for a native mission load the in-place swap never does.
// [ArenaSwap] EntryLoadScreen = 1 (default) shows the same EngineFix screen as Return (title + moving bar + stage) until
// the player can move: Return's end (FadeSettled for StableMs) after the swap has actually started. 0 = black fade only.
static int g_cfg_entry_ls = 1, g_el_miss;
static struct { int on, left; DWORD t0, tSwap, tStable; char title[64], stage[96]; } g_el;  // title / stage: Nioh3EngineFix_LoadScreen's two lines
#include "entry_cover.h"
// user 2026-12-19: the screen names the mode being loaded (trip_label_calc.h): "Loading Boss Rush: <run>" / "Boss Match: <boss>" /
// "Training: <name>", then "Arena: <arena>". Training's own view of the trip (the export that started it, names from the arena table)
// plus, when it names this trip, the label Boss Rematch sent just before (Nioh3Training_TripLabel, ../shared/trip_label_abi.h: the
// run's name, k/N, its display names). An older Boss Rematch sends none: Training's own view; neither: a generic line.
#include "trip_label_calc.h"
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
N3T_API int Nioh3Training_TripLabel(const N3TripLabel* l) {
    if (!l) { AcquireSRWLockExclusive(&g_tl_lock); memset(&g_tl_sent, 0, sizeof g_tl_sent); ReleaseSRWLockExclusive(&g_tl_lock); return 1; }
    if (!N3TlValid(l)) { Log("TRIP label refused (size %u, version %u, mode %d)", l->size, l->size >= 12 ? l->version : 0, l->size >= 12 ? l->mode : -1); return 0; }
    N3TripLabel c; memcpy(&c, l, sizeof c);  // a newer sender's extra fields are not read
    c.size = sizeof c; c.run[sizeof c.run - 1] = 0; c.boss[sizeof c.boss - 1] = 0; c.arena[sizeof c.arena - 1] = 0;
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
        L.mode = g_en.confirmed && g_en.row == r ? N3TRIP_BOSS_MATCH : N3TRIP_UNKNOWN;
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
#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)
static EntryCover g_entryCover;
static int g_entryPlayerHit; // a real hit on the player while this cover is up
static int g_entry_scroll; static char g_entry_scroll_name[120]; // #78735: Boss Rematch's Picture Scroll trip, no g_en session behind it
static DWORD g_entryProtectUntil;
static void EntryLs(int on, const char* why) {
    if (!on && !g_el.on) return;
    if (on && (g_rh.active || g_rh_ls_on)) return;
    if (!on && g_rh_ls_on) { g_el.on = 0; g_el.left = 0; return; }  // Return owns the overlay now
    if (!on && g_entryCover.active && g_entryCover.covered) return; // generic fade settling cannot end this lease
    if (!g_cfg_entry_ls || !p_osdLoad) { if (on && !g_el_miss) { g_el_miss = 1; Log("ENTRY loading screen skipped (%s)", !g_cfg_entry_ls ? "[ArenaSwap] EntryLoadScreen 0" : "EngineFix export missing"); } g_el.on = 0; return; }
    if (on == g_el.on) return;
    g_el.on = on; if (!on) g_el.left = 0;
    const char* stage = g_el.stage[0] ? g_el.stage : "Entering the arena...";
    const char* title = g_el.title[0] ? g_el.title : g_entry_scroll ? "Loading Picture Scroll" : "Loading the arena";
    int r = p_osdLoad(on, title, stage);
    Log("ENTRY loading screen %s (%s) title '%s' stage '%s' (EngineFix overlay %s)", on ? "on" : "off", why ? why : "", title, stage, r ? "drawing" : "menu off: black only");
    if (g_rf.traceOn) { RushCoverStep(&g_rf.traceCovers, on); RushTrace(on ? RT_COVER_ON : RT_COVER_OFF, "loading screen %s (%s), stage '%s', covers so far %d", on ? "on" : "off", why ? why : "", stage, g_rf.traceCovers.covers); }
}
static void EntryLsBegin(ArenaRow* r) {
    if (!g_cfg_entry_ls || g_rh.active) return;
    g_el.title[0] = g_el.stage[0] = 0;
    if (g_entry_scroll) {  // #78735: Boss Rematch's Picture Scroll trip keeps its own title
        snprintf(g_el.title, sizeof g_el.title, "Loading Picture Scroll");
        snprintf(g_el.stage, sizeof g_el.stage, "%s", g_entry_scroll_name[0] ? g_entry_scroll_name : r && r->name[0] ? r->name : "Entering the arena...");
    } else TripLines(r, g_el.title, sizeof g_el.title, g_el.stage, sizeof g_el.stage);
    g_el.t0 = GetTickCount(); g_el.tSwap = 0; g_el.tStable = 0; g_el.left = 0; g_el.on = 0;
    EntryLs(1, "fight start");
}
static int EntryCoverProtect(void) {
    return g_entryProtectUntil && (int32_t)(g_entryProtectUntil-GetTickCount()) > 0;
}
static int LessonNote(void) {
    if (!p_lessonNote && !g_lessonNoteTried) {
        HMODULE rm = N3ModA("Nioh3BossRematch");
        if (!rm) rm = GetModuleHandleA("Nioh3BossRematch.dll");
        if (rm) {
            p_lessonNote = (int (*)(void))GetProcAddress(rm, "Nioh3BossRematch_LessonNote");
            g_lessonNoteTried = 1;
        }
    }
    return p_lessonNote ? p_lessonNote() : 0;
}
// One on-screen line through EngineFix. The Boss Rematch toast only fills the menu text, so a lesson
// line has to use this same path as the floorless-stand note. No boss-row list: the caller already decided.
static void EntryScreenNote(const char* msg) {
    if (!msg || !msg[0]) return;
    if (!p_osdNote) {
        HMODULE ef = N3ModA("Nioh3EngineFix");
        if (!ef) ef = GetModuleHandleA("Nioh3EngineFix.dll");
        p_osdNote = ef ? (int (*)(const char*))GetProcAddress(ef, "Nioh3EngineFix_Note") : 0;
    }
    int r = p_osdNote ? p_osdNote(msg) : 0;
    Log("ENTRY COVER note: %s (%s)", msg, r ? "on screen" : "EngineFix note missing");
}
static void EntryCoverEnd(const char* why) {
    g_entryPlayerHit = 0;
    if (p_entryTip) p_entryTip(0); // the post-load tip confirm is only for this cover
    if (!g_entryCover.active) return;
    g_entryCover.active = g_entryCover.covered = 0;
    EntryLs(0, why);
    g_entry_scroll = 0;
    if (p_osdMask) p_osdMask(0, 0);
    // Brief finite grace lets the next Present reveal gameplay before damage resumes.
    g_entryProtectUntil = GetTickCount()+500;
    Log("ENTRY COVER end: %s (+%lu ms); damage grace 500 ms", why, GetTickCount()-g_entryCover.started);
    // A replaced cover and a screen that never came up are not "the cover ended on this row".
    // Same sentence as Boss Rematch kLessonLine. ToastF does not reach the play screen.
    if (why && strcmp(why, "replaced entry") != 0 && strcmp(why, "screen not acquired") != 0 && LessonNote()) {
        EntryScreenNote("Lesson: defeat the waves, then follow the white dot and hold RB");
        Log("ENTRY lesson note shown");
    }
}
static void EntryCoverFight(void) {
    // Fallback TrainAttachArena opens a history row before CreateDynamic runs.
    // That bookkeeping event is not a live fight; wait for its live actor instead.
    if (g_en.fellBack && g_en.route != 4) return;
    EntryCoverEnd("FIGHT start");
}
static void EntryCoverBegin(ArenaRow* r) {
    EntryCoverEnd("replaced entry");
    if (!g_cfg_entry_ls || !p_osdLoad || !PhDamageEntryInstall()) {
        Log("ENTRY COVER unavailable: screen disabled/export missing or damage guard unavailable; no hidden gameplay");
        return;
    }
    EcBegin(&g_entryCover, GetTickCount());
    g_entryCover.covered=1;
    g_entryProtectUntil=GetTickCount()+500;
    EntryLsBegin(r);
    if (!g_el.on) { EntryCoverEnd("screen not acquired"); return; }
    if (p_osdMask) p_osdMask(0xFFFF, 300);
    const int tip = p_entryTip ? p_entryTip(1) : 0; // answer the press-to-continue tip; 0 if the menu overlay is off
    Log("ENTRY COVER begin: mission 0x%X, native/fallback wait, hard limit 90000 ms, tip confirm %s", r ? r->mission : 0, tip ? "armed" : "NOT armed");
}
// #78735: Boss Rematch calls this on the game thread, like Nioh3Training_NativeEntryResult.
N3T_API int Nioh3Training_ScrollCover(const char* name, int on) {
    if (!on) { if (g_entry_scroll) EntryCoverEnd("scroll trip ready"); return 1; }
    EntryCoverEnd("replaced entry");
    // #107683: a scroll trip is a new trip: a finished native entry of the previous trip closes now, not later as a stale 'mission changed' line
    if (g_en.confirmed && !g_en.active) { Log("ENTER %s: closed by a new Picture Scroll trip (entry ended, route %d)", g_en.row ? g_en.row->id : "-", g_en.route); g_en.route = 0; g_en.confirmed = 0; }
    snprintf(g_entry_scroll_name, sizeof g_entry_scroll_name, "%s", name ? name : "");
    g_entry_scroll = 1;
    EntryCoverBegin(0);
    if (!g_entryCover.active) { g_entry_scroll = 0; return 0; }
    return 1;
}
static void EntryFloorNote(void) {
    EntryScreenNote("Fight from where the mission put you, or leave.");
}
static inline __attribute__((always_inline)) int EntryCoverGiveup(void) {
    if (g_ph_giveup) {
        g_ph_giveup = 0;
        if (g_entryCover.active) {
            EntryFloorNote();
            EntryCoverEnd("recovery exhausted"); // never leave the black loading cover up for the 90 s cap
            return 1;
        }
    }
    return 0;
}
static inline __attribute__((always_inline)) void EntryCoverShow(int action) {
    if(action==EC_HIDE) { EntryLs(0,"native intro visible"); if(p_osdMask) p_osdMask(0,0); }
    if(action==EC_SHOW) EntryLs(1,"waiting for FIGHT start");
    if(g_entryCover.covered) { g_entryProtectUntil=GetTickCount()+500; if(p_osdMask) p_osdMask(0xFFFF,300); }
}
static void EntryCoverTick(void) {
    if (EntryCoverGiveup()) return;
    if (!g_entryCover.active) return;
    // Event-scene IDs include mission/door scripts, not only visible cinematics.
    // #72442: the old heuristic exposed the door walk-up for 3782 ms.
    // Normal rows stay covered until FIGHT, a live fallback actor, or the 90 s deadline.
    // A lesson teacher is script-dormant and never starts FIGHT: drop once the player is in the mission.
    // A wave row's named-boss FIGHT start can be a later wave. Once any script-requested wave body is
    // live, the player is already in that fight, so the cover does not keep the 90 s black screen.
    // A real hit on the player drops it too, if that happens first. The tip confirm stays armed until then.
    const int cancel=g_entry_scroll ? (g_rh.active || g_rh_ls_on) : (!g_en.confirmed || g_en.route==0 || g_en.route==5 || g_rh.active || g_rh_ls_on);
    const int ready=g_en.fellBack && g_en.route==4;
    const uint8_t* st = GameState();
    const int inMission = g_en.confirmed && g_en.warped && PlayerChar() && st && !st[2];
    const int lesson = g_en.dormant && g_en.route==2 && inMission;
    const int wave = g_en.waveOwned && inMission;
    const int hit = g_entryPlayerHit;
    // The placement is already live and its script path does not reach boss mode. A door (gate still
    // open, or a row that does reach WaitWarpStart / BossBattleMode) stays covered until FIGHT start.
    const int openPlacement = g_en.noBossMode && !g_en.gated && g_en.route==2 && inMission;
    // #107683: 'Train in this arena' (route 6) has no boss to wait for: arrival in the arena is the end of the entry
    const int arenaOnly = g_en.arenaOnly && g_en.route==6 && inMission;
    EntryCover prior=g_entryCover;
    int action=EcStep(&g_entryCover,GetTickCount(),cancel,g_entry_scroll ? hit : (ready || lesson || wave || hit || openPlacement || arenaOnly),0);
    if(action==EC_END || action==EC_TIMEOUT) {
        g_entryCover=prior;
        EntryCoverEnd(action==EC_TIMEOUT ? "hard timeout (fight unproven)" : ready ? "fallback actor live" : wave ? "wave member live" : lesson ? "script-dormant teacher, player in the mission" : openPlacement ? "native placement live, no boss mode" : arenaOnly ? "Train in this arena: in the arena" : hit ? "player hit" : "cancel/return/failed");
        return;
    }
    EntryCoverShow(action);
}
static long FdAlpha(void) { if (p_osdAlpha) { int a = p_osdAlpha(); return a < 0 ? 0 : a; } return g_fd_alpha; }
static BOOL CALLBACK FdFind(HWND h, LPARAM lp) { (void)lp;
    DWORD pid; GetWindowThreadProcessId(h, &pid); if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || h == g_fd_wnd || h == g_sm_wnd) return TRUE;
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
        if (g_rf.traceOn) { const uint8_t* gs = GameState(); RushTrace(on ? RT_COVER_ON : RT_COVER_OFF, "fade %s (%s), GAMESTATE[2] %u", on ? "to black" : "back in", why, gs ? gs[2] : 0xFF); } }
}
static int g_cfg_fade_pwait = -1;  // [Fade] PlaceableWaitMs (pc2 #6801): -1 = hold the cover until every placeable load finished (old); N >= 0 = give up waiting for them N ms after everything else is ready
static int FadeBaseReady(void) { return !(g_sp.active || g_vf.respawnAt || (g_ar.active && !g_ar.released) || StageState() != 5 || !PlayerChar()); }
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
static int FadeInPlaceOk(uint32_t mission, ArenaRow* r) {  // same logic as FightNowImpl: will it swap here without a native load?
    if (!r) return 0;
    if (NativeFirst(r)) return 0;
    if (g_cfg_fn_summon) return 1;
    return !SwapGate(r);
}
// NearArenaOnly window end: the swap has fired, the player is released and the fade-in is not pending any more (then the held placeables stream normally)
static void PsFarTick(void) {
    static DWORD tOk;
    if (!g_ps.on || !g_ps_far) { tOk = 0; return; }
    if (g_xw.active || (g_ar.active && !g_ar.released) || g_fd.phase == 2 || g_fd.pend) { tOk = 0; return; }
    DWORD now = GetTickCount(); if (!tOk) tOk = now;
    if (now - tOk >= 250) { tOk = 0; DrStreamClose("player has control and the fade-in is done"); }
}
// #9133 boss hold (see g_cfg_bossgrace)
static struct { uint32_t h; uint64_t a; DWORD t0, tVis, tReapply; int phase, nOff, logged; } g_bh;  // phase 1 = waiting for the actor, 2 = AI held, 0 = idle
static void BhStart(uint32_t handle) {
    if (g_cfg_bossgrace < 0) return;
    memset(&g_bh, 0, sizeof g_bh); g_bh.h = handle; g_bh.t0 = GetTickCount(); g_bh.phase = 1;
    Log("BOSSHOLD boss 0x%X: AI held until the screen is visible + %d ms (BossGraceAfterCoverMs, max %d ms)", handle, g_cfg_bossgrace, g_cfg_bosshold_max);
}
static __attribute__((noinline)) int BhAiOn(uint64_t a) { uint64_t c = 0, ai = 0; uint32_t f = 0; if (!Rd64(a + 0x3B0, &c) || !c || !Rd64(c + 0x50, &ai) || !ai) return -1; __try { f = *(volatile uint32_t*)(ai + (TrIsDlc2() ? 0x15A4u : 0x1574u)); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } return f != 0; }
// Number of boss bar rows on screen (-1 unknown).
static long long RosterBarRows(void) {
    uint64_t root = 0, hud = 0, r0 = 0, r1 = 0;
    if (!GrRd64(Grva(0x45C84A8), &root) || !root || !Rd64(root + TrBossHudOff(), &hud) || !hud || !Rd64(hud + 0x3C0, &r0) || !Rd64(hud + 0x3C8, &r1)) return -1;
    return r0 && r1 > r0 ? (long long)((r1 - r0) / 0x60) : 0;
}
// Boss gauge rows, same walk NfTick uses. A shown bar is proof this body is the current fight.
static int RosterBarOn(uint64_t actor) {
    if (!actor) return 0;
    uint64_t root = 0, hud = 0, r0 = 0, r1 = 0;
    if (!GrRd64(Grva(0x45C84A8), &root) || !root || !Rd64(root + TrBossHudOff(), &hud) || !hud ||
        !Rd64(hud + 0x3C0, &r0) || !Rd64(hud + 0x3C8, &r1) || !r0 || r1 <= r0 || (r1 - r0) / 0x60 > 8) return 0;
    for (uint64_t r = r0; r < r1; r += 0x60) {
        uint32_t slot = 0, id = 0;
        __try { slot = *(uint32_t*)r; id = *(uint32_t*)(r + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        if (slot >= 3 || !id) continue;
        uint64_t w = FindWrapper(id), a = 0;
        if (w && Rd64(w, &a) && a == actor) return 1;
    }
    return 0;
}
// UI::ShowBossGauge for this roster placement. The actor was already matched to that placement.
// The native show (1D05824) is refused while the gauge HUD is still in its opening/open state (hud+0x2C or hud+0x1F nonzero, bridge 5479) and when it
// is asked while another boss's bar is up. With no bar row on screen that state is stale: clear it first, the same as the summoned-boss path. The diag line
// names every refusal input so a live run settles the cause: hud state, rows before/after, wrapper hit, blocked flag.
static void RosterRequestBar(unsigned i) {
    if (!g_fb.row || i >= g_fb.row->count) return;
    uint32_t id = g_fb.row->placement[i];
    uint64_t root = 0, hud = 0, r0 = 0, r1 = 0; uint32_t s2c = 0; uint8_t s1f = 0; long long rows = -1;
    GrRd64(Grva(0x45C84A8), &root); if (root) Rd64(root + TrBossHudOff(), &hud);
    __try { if (hud) { s2c = *(uint32_t*)(hud + 0x2C); s1f = *(uint8_t*)(hud + 0x1F); r0 = *(uint64_t*)(hud + 0x3C0); r1 = *(uint64_t*)(hud + 0x3C8); rows = r0 ? (long long)((r1 - r0) / 0x60) : 0; } } __except (EXCEPTION_EXECUTE_HANDLER) { }
    int reset = rows == 0 && (s2c || s1f);
    if (reset) { __try { *(uint32_t*)(hud + 0x2C) = 0; *(uint8_t*)(hud + 0x1F) = 0; } __except (EXCEPTION_EXECUTE_HANDLER) { reset = 0; } }
    __try { ((void (*)(uint32_t, uint32_t, uint32_t))(B + Grva(0x1D115D4)))(id, 0, 0); }
    __except (EXCEPTION_EXECUTE_HANDLER) { Log("ROSTER %s: boss bar faulted for chr %u", g_fb.row->id, g_fb.row->chr[i]); return; }
    long long rows2 = -1; uint64_t w = FindWrapper(id);
    __try { if (hud) { r0 = *(uint64_t*)(hud + 0x3C0); r1 = *(uint64_t*)(hud + 0x3C8); rows2 = r0 ? (long long)((r1 - r0) / 0x60) : 0; } } __except (EXCEPTION_EXECUTE_HANDLER) { }
    Log("ROSTER %s: chr %u is in the fight with no bar; boss bar requested (try %u, hud+2C=%u hud+1F=%u%s, rows %lld -> %lld, wrapper %p)", g_fb.row->id, g_fb.row->chr[i], (unsigned)g_fb.barTries[i], s2c, s1f, reset ? " reset" : "", rows, rows2, (void*)w);
}
// There is no boss-move call (Warp is the player only). Turn AI and the bar on where the script already put the body.
static void RosterWakeMember(unsigned i, uint64_t a) {
    if (!g_fb.row || i >= g_fb.row->count || !a) return;
    if (BhAiOn(a) == 0) { __try { ((void (*)(uint64_t))(B + Grva(0x66982C)))(a); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("ROSTER %s: AI on faulted for chr %u", g_fb.row->id, g_fb.row->chr[i]); } }
    __try { ((void (*)(uint32_t, uint32_t, uint32_t))(B + Grva(0x1D115D4)))(g_fb.row->placement[i], 0, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("ROSTER %s: boss bar faulted for chr %u", g_fb.row->id, g_fb.row->chr[i]); }
    Log("ROSTER %s: chr %u had no bar, no HP change and no hit; AI and bar requested, body left in place, no second spawn", g_fb.row->id, g_fb.row->chr[i]);
}
static int BhScreenVisible(int* why) {  // 1 = no load cover (GAMESTATE[2]), no native mission-load sequencer state, our fade overlay clear
    if (g_entryCover.active && g_entryCover.covered) { *why=4; return 0; }
    const uint8_t* gs = GameState(); uint32_t q = SeqState();
    if (!gs || gs[2]) { *why = 1; return 0; }
    if (q >= 1 && q <= 15) { *why = 2; return 0; }
    if (g_fd_ok && (g_fd_want || g_fd.pend || g_fd.phase == 2 || FdAlpha() > 24)) { *why = 3; return 0; }
    *why = 0; return 1;
}
// human #122020 (live 23:47 Dojo RE18C, Practice arena session by the legacy arena route): the arena world's own characters (11 in the actor
// table, two within 10 m of the boss spot) attacked the Training dummy and killed it while it stood idle. A Practice arena session is only the
// player and the Training boss: every other actor within ByRadius of the boss's round-1 spot has its AI held off (the BOSSHOLD switch,
// 668D74, re-applied each second) and back on (66982C) when the session ends. Any arena, no row ids. Load = the table is rebuilt: list dropped.
enum { BY_MAX = 64 };
static struct { uint64_t a[BY_MAX]; int n, on; DWORD tNext; } g_by;
static int g_cfg_by_radius = 4000;  // [ArenaSwap] PracticeBystanderRadius (units, 0 = off)
static int ByWanted(int active, int arena, int practice, int radius) { return active && arena && practice && radius > 0; }
static int ByNear(const float* pos, const float* bp, int radius) { float dx = pos[0] - bp[0], dz = pos[2] - bp[2]; return dx * dx + dz * dz <= (float)radius * (float)radius; }
// human #122041: the Dojo's weapon-choice character stayed in view during the session. Held bystanders are also faded to alpha 0 (the native
// Character::FadeOut lerp 2BC5DC on [actor+0x20]+0x240, see FadeOutActor) and faded back to 1 on release. [ArenaSwap] PracticeBystanderHide (default 1).
static int g_cfg_by_hide = 1;
// human #122065 (live 00:04:51, 5 held + faded): the weapon-choice character still offered his talk prompt. [ArenaSwap] PracticeBystanderRemove (default 1):
// each bystander is deleted with the native Character::Delete path 2BF7E8 (the same call Despawn uses) instead of held; the world brings them back on the next load.
static int g_cfg_by_remove = 1; static int g_by_removed; static uint64_t g_by_del[BY_MAX]; static int g_by_ndel;  // removed pointers: never deleted twice (the table may keep a deleted actor a few frames)
static int ByFade(uint64_t a, float target) {
    uint64_t c = 0; if (!Rd64(a + 0x20, &c) || !c) return 0;
    __try { ((void (*)(uint64_t, float, float))(B + Grva(0x2BC5DC)))(c + 0x240, target, 15.0f); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
static void ByRelease(const char* why, int callAi) {
    int back = 0;
    if (callAi && g_by.n) {
        uint64_t cur[1024]; const int n = Actors(cur, 1024);
        for (int i = 0; i < g_by.n; ++i) for (int j = 0; j < n; ++j) if (cur[j] == g_by.a[i]) { ((void (*)(uint64_t))(B + Grva(0x66982C)))(g_by.a[i]); if (g_cfg_by_hide) ByFade(g_by.a[i], 1.0f); back++; break; }
    }
    if (g_by.on) Log("BYSTANDER release (%s): %d held, %d AI back on", why, g_by.n, back);
    g_by.n = 0; g_by.on = 0; g_by.tNext = 0; g_by_ndel = 0;
}
static void ByTick(void) {
    const uint8_t* gs = GameState();
    if (gs && gs[2]) { if (g_by.on) ByRelease("load", 0); return; }
    if (!ByWanted(g_tr.active, g_tr.arena, g_tr.practice, g_cfg_by_radius)) { if (g_by.on) ByRelease("Practice arena session ended", 1); return; }
    const DWORD now = GetTickCount();
    if (g_by.on && (int)(now - g_by.tNext) < 0) return;
    g_by.tNext = now + 1000; g_by.on = 1;
    uint64_t cur[1024]; const int n = Actors(cur, 1024); const uint64_t me = PlayerChar();
    for (int j = 0; j < n; ++j) {
        const uint64_t a = cur[j];
        if (!a || a == me || InSp(a)) continue;
        float pos[4]; memcpy(pos, (void*)(a + 0x110), sizeof pos);
        if (!ByNear(pos, g_tr.bp, g_cfg_by_radius)) continue;
        { int d = 0; while (d < g_by_ndel && g_by_del[d] != a) ++d; if (d < g_by_ndel) continue; }
        if (g_cfg_by_remove && g_by_ndel < BY_MAX) {
            int ok = 1; __try { ((void (*)(uint64_t))(B + Grva(0x2BF7E8)))(a); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; g_cfg_by_remove = 0; }
            if (ok) { g_by_removed++; g_by_del[g_by_ndel++] = a; Log("BYSTANDER removed actor %p handle %08X pos %.0f %.0f %.0f: native delete 2BF7E8 for the Practice arena session", (void*)a, *(uint32_t*)a, pos[0], pos[1], pos[2]); continue; }
            Log("BYSTANDER delete faulted, PracticeBystanderRemove off: holding instead");
        }
        int k = 0; while (k < g_by.n && g_by.a[k] != a) ++k;
        if (k == g_by.n) { if (g_by.n >= BY_MAX) continue; g_by.a[g_by.n++] = a; const int hid = g_cfg_by_hide ? ByFade(a, 0.0f) : 0; Log("BYSTANDER hold actor %p handle %08X pos %.0f %.0f %.0f: AI off%s for the Practice arena session", (void*)a, *(uint32_t*)a, pos[0], pos[1], pos[2], hid ? ", hidden" : ""); }
        ((void (*)(uint64_t))(B + Grva(0x668D74)))(a);
    }
}
static void BhTick(void) {
    if (!g_bh.phase) return;
    DWORD now = GetTickCount();
    if (g_cfg_bossgrace < 0) { if (g_bh.phase == 2 && g_bh.a) ((void (*)(uint64_t))(B + Grva(0x66982C)))(g_bh.a); Log("BOSSHOLD off (BossGraceAfterCoverMs < 0): boss AI back on"); g_bh.phase = 0; return; }
    if (g_bh.phase == 1) {
        uint64_t a = ActorByHandle(g_bh.h);
        if (!a) { if (now - g_bh.t0 > 5000) { Log("BOSSHOLD boss 0x%X: no actor after 5 s, nothing held", g_bh.h); g_bh.phase = 0; } return; }
        g_bh.a = a; g_bh.phase = 2; ((void (*)(uint64_t))(B + Grva(0x668D74)))(a); g_bh.nOff = 1; g_bh.tReapply = now;
        Log("BOSSHOLD boss 0x%X actor %p: AI off (+%lu ms after spawn)", g_bh.h, (void*)a, now - g_bh.t0);
        return;
    }
    uint64_t a = ActorByHandle(g_bh.h);
    if (!a || a != g_bh.a) { Log("BOSSHOLD boss 0x%X: actor gone / replaced, hold ends", g_bh.h); g_bh.phase = 0; return; }
    { int dead = 0; uint64_t hc = 0, hm = 0; if (ActorDeadNow(a, &dead, &hc, &hm) && dead) { g_bh.phase = 0; return; } }
    int why = 0, vis = BhScreenVisible(&why);
    if (!vis) g_bh.tVis = 0; else if (!g_bh.tVis) { g_bh.tVis = now; Log("BOSSHOLD boss 0x%X: screen visible +%lu ms after spawn (GAMESTATE[2] 0, seq %d, fade clear): AI on in %d ms", g_bh.h, now - g_bh.t0, (int)SeqState(), g_cfg_bossgrace); }
    int timeout = now - g_bh.t0 >= (DWORD)g_cfg_bosshold_max;
    if ((g_bh.tVis && now - g_bh.tVis >= (DWORD)g_cfg_bossgrace) || timeout) {
        g_bh.phase = 0;  // IhAdoptBossHold sees no foreign hold
        if (IhAdoptBossHold(g_bh.h, a)) { Log("BOSSHOLD boss 0x%X: +%lu ms grace over, AI stays off: Training Idle stance took the hold (#13167)", g_bh.h, now - g_bh.t0); return; }
        ((void (*)(uint64_t))(B + Grva(0x66982C)))(a);
        Log("BOSSHOLD boss 0x%X: AI on +%lu ms after spawn (%s; AI re-held %d times)", g_bh.h, now - g_bh.t0, timeout ? "BossHoldMaxMs TIMEOUT" : "grace over", g_bh.nOff - 1);
        return;
    }
    { static DWORD tl; if (now - tl >= 2000) { tl = now; Log("BOSSHOLD boss 0x%X: +%lu ms, waiting (%s), seq %d", g_bh.h, now - g_bh.t0, why == 1 ? "GAMESTATE[2] load cover" : why == 2 ? "mission load sequencer" : why == 3 ? "fade overlay" : "grace", (int)SeqState()); } }
    if (now - g_bh.tReapply >= 100 && BhAiOn(a) == 1) { g_bh.tReapply = now; ((void (*)(uint64_t))(B + Grva(0x668D74)))(a); if (++g_bh.nOff <= 10) Log("BOSSHOLD boss 0x%X: AI was switched back on by the game, off again (#%d)", g_bh.h, g_bh.nOff - 1); }
}
static void FadeTick(void) {
    if (!g_cfg_fade || !g_fd_ok) return;
    DWORD now = GetTickCount();
    if (g_fd.pend) {  // same-world swap waits for black (or 400 ms over the ramp if the overlay cannot draw)
        if (FdAlpha() < 255 && now - g_fd.tPend < (DWORD)g_cfg_fade_out + 400) return;
        uint32_t m = g_fd.mission, ra = g_fd.rushArena; g_fd.pend = 0; g_fd.inside = 1; g_fd.rushArena = 0;
        Log("FADE black (alpha %ld, %lu ms): swapping mission 0x%X%s", FdAlpha(), now - g_fd.tPend, m, ra ? " (Boss Rush, the run's arena)" : "");
        int ok = ra ? RushSwapImpl(m, ra) : FightNowImpl(m); g_fd.inside = 0;
        if (!ok) { g_en.active = 0; Log("FADE: swap refused; no unguarded native request"); FadeWant(0, "swap refused"); EntryLs(0, "swap refused"); return; }
        g_fd.tBase = 0; g_fd.areaSkip = 0; g_fd.phase = 2; g_fd.tSwap = now; g_fd.tStable = 0; return;
    }
    if (g_fd.phase != 2) return;
    if (now - g_fd.tSwap > (DWORD)g_cfg_fade_max) { Log("FADE: not settled after %lu ms, releasing", now - g_fd.tSwap); g_fd.phase = 0; FadeWant(0, "max hold"); EntryLs(0, "max hold"); return; }
    if (g_xw.active) { g_fd.tStable = 0; if (!g_xw.claimed) { g_fd.phase = 0; FadeWant(0, "prewarm only"); EntryLs(0, "prewarm only"); } return; }  // cross-world still switching / waiting for the stage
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
    if (g_entryCover.active) { EntryCoverTick(); return; }
    if (!g_el.on) return;
    DWORD now = GetTickCount();
    if (g_rh.active || g_rh_ls_on) { EntryLs(0, "return"); return; }
    if (now - g_el.t0 > (DWORD)(g_cfg_fade_max > 0 ? g_cfg_fade_max : 60000)) { EntryLs(0, "max hold"); return; }
    if (g_fd.pend || g_fd.phase == 2) { g_el.left = 1; g_el.tStable = 0; return; }  // fade still covering the swap; it drops this screen when it settles
    if (!g_el.tSwap) g_el.tSwap = now;
    if (g_xw.active || (g_ar.active && !g_ar.released)) g_el.left = 1;
    if (!g_el.left) {
        if (!FadeSettled()) g_el.left = 1;
        else if (now - g_el.tSwap > 1500) { EntryLs(0, "no transition"); return; }
        else return;
    }
    if (g_xw.active || (g_ar.active && !g_ar.released)) { g_el.tStable = 0; return; }
    if (!FadeSettled()) { g_el.tStable = 0; return; }
    if (!g_el.tStable) g_el.tStable = now;
    if (now - g_el.tStable >= (DWORD)g_cfg_fade_stable) EntryLs(0, "player can move");
}
// human #121835: the menu names the page and the row that started this Fight now.
// EngineFix calls Nioh3Training_SetMenuAction on Accept (menu thread). Fight now reads it
// on the game thread. training.c is C, so this is C11 atomic (the same acquire/release as
// std::atomic): state 0 empty, 1 one side owns the text, 2 a note is published. Only the
// owner touches the bytes, so the log line is never a torn read.
static char g_menuActPage[96];
static char g_menuActRow[112];
static DWORD g_menuActAt;
static atomic_int g_menuActSt;

static void MenuActCopy(char* dst, int n, const char* s) {
    int i = 0;
    if (!s) s = "";
    if (n < 2) return;
    for (; *s && i + 1 < n; ++s) {
        unsigned char c = (unsigned char)*s;
        if (c < 32 || c == '"' || c == '%') c = ' ';
        dst[i++] = (char)c;
    }
    dst[i] = 0;
}

static int MenuActOwn(void) {
    for (int n = 0; n < 64; ++n) {
        int e = 0;
        if (atomic_compare_exchange_weak_explicit(&g_menuActSt, &e, 1, memory_order_acq_rel, memory_order_relaxed))
            return 1;
        e = 2;
        if (atomic_compare_exchange_weak_explicit(&g_menuActSt, &e, 1, memory_order_acq_rel, memory_order_relaxed))
            return 1;
    }
    return 0;
}

N3T_API void Nioh3Training_SetMenuAction(const char* page, const char* row) {
    if (!MenuActOwn()) return;
    MenuActCopy(g_menuActPage, (int)sizeof g_menuActPage, page && page[0] ? page : "(none)");
    MenuActCopy(g_menuActRow, (int)sizeof g_menuActRow, row && row[0] ? row : "(no row)");
    g_menuActAt = GetTickCount();
    if (!g_menuActAt) g_menuActAt = 1;
    atomic_store_explicit(&g_menuActSt, 2, memory_order_release);
}

static void FightNowMenuLine(void) {
    int e = 2;
    char page[96], row[112];
    DWORD t;
    if (!atomic_compare_exchange_strong_explicit(&g_menuActSt, &e, 1, memory_order_acq_rel, memory_order_relaxed))
        return;
    t = g_menuActAt;
    memcpy(page, g_menuActPage, sizeof page);
    memcpy(row, g_menuActRow, sizeof row);
    g_menuActAt = 0;
    atomic_store_explicit(&g_menuActSt, 0, memory_order_release);
    if (!t || (DWORD)(GetTickCount() - t) > 3000) return;
    Log("FIGHTNOW menu page \"%s\" row \"%s\"", page, row);
}

N3T_API int Nioh3Training_FightNow(uint32_t mission) {
    FightNowMenuLine();
    if (!FightResolved()) return 0;  // #194914
    if (TrDlcBlockMission(mission)) { g_arena_only_next = 0; g_practice_next = 0; Log("FIGHTNOW mission 0x%X: refused (Buy DLC support Team Ninja!)", mission); return 0; }
    g_pick = 0;
    // the loading screen's mode (trip_label_calc.h): Train in this arena (no boss) and Training page picks are Training, the rest Boss Matches
    TripOwnSet(g_arena_only_next || g_practice_next ? N3TRIP_TRAINING : N3TRIP_BOSS_MATCH, g_arena_only_next ? 0 : mission, mission, "Fight now");
    // #107514: an arena-only pick never takes the in-place swap (it spawns the boss); Boss Rematch then does the native load and its own warp
    if (g_arena_only_next && !NativeFirst(FindRow(mission))) { g_arena_only_next = 0; Log("FIGHTNOW mission 0x%X: Train in this arena: no native row here, in-place swap refused", mission); return 0; }
    // #121854: a Training page pick (Boss Rematch SetPracticeNext(1)) is a Practice session. Native-first would start a real Boss Match
    // (own mission load, real AI) and drop the Practice flag, so a mission row takes the Training here route instead: boss summoned
    // where the player stands, Idle stance, retry in place. Boss Matches picks send SetPracticeNext(0) and keep native-first.
    // human #121995: the pick still goes to the boss's arena: the legacy arena route (in-place swap / cross-world switch, TrainAttachArena keeps
    // Practice). Only when that route refuses does the boss come to the player (Training here). Never a native Boss Match.
    g_practice_arena_mission = 0;
    if (g_practice_next && !g_arena_only_next && NativeFirst(FindRow(mission))) {
        g_practice_arena_mission = mission;
        int ok = FightNowEntry(mission);
        Log("FIGHTNOW mission 0x%X: Training pick: practice in the boss arena (arena swap / world switch, no native Boss Match) -> %d", mission, ok);
        if (ok) return ok;
        g_practice_arena_mission = 0;
        ok = Nioh3Training_Summon(mission); if (!ok) g_practice_next = 0;
        Log("FIGHTNOW mission 0x%X: Training pick: arena route refused, training here (in-place summon, Practice) -> %d", mission, ok);
        return ok;
    }
    return FightNowEntry(mission);
}
N3T_API void Nioh3Training_SetArenaOnlyNext(int on) { g_arena_only_next = on != 0; }
// #23451: Fight now for a boss character (roster / Boss A-B menus): its mission row, else its S<chr> arena / field row. 1 = handled (in-place swap,
// cross-world switch or summon); 0 = no row / not handled: the caller must NOT issue a native mission request for it (a field row's mission id is
// an open-field region), summon it here instead (Nioh3Training_SummonSlotChr).
N3T_API int Nioh3Training_FightNowChr(uint32_t chr) {
    FightNowMenuLine();
    if (!FightResolved()) return 0;  // #194914
    if (TrDlcBlockChr(chr)) { Log("FIGHTNOW chr %u: refused (Buy DLC support Team Ninja!)", chr); return 0; }
    ArenaRow* r = FindRowChr(chr);
    if (!r) { Log("FIGHTNOW chr %u: no arena row", chr); return 0; }
    if (TrDlcBlockMission(r->mission)) { Log("FIGHTNOW chr %u mission 0x%X: refused (Buy DLC support Team Ninja!)", chr, r->mission); return 0; }
    g_pick = r; Log("FIGHTNOW chr %u -> %s (%s) kind %s, mission 0x%X world 0x%02X", chr, r->id, r->name, r->kind, r->mission, r->world);
    TripOwnSet(N3TRIP_TRAINING, r->mission, r->mission, "Fight now chr");  // roster / Boss A-B pages
    int inside = g_fd.inside; g_fd.inside = 1; // explicit roster API has no native caller; keep its legacy swap synchronous
    g_native_roster = 1; int ok = FightNowEntry(r->mission); g_native_roster = 0; g_fd.inside = inside; return ok;
}
// Site report #7 (human #65467): sandbox missions (tutorial / dojo) run Item::ReserveAllItem* / ClearEquipment / AddEquipment* on load, so a
// Fight now trip there took the player's own items and gear. The trip stays a real arena trip; Nioh3BossRematch skips those script natives
// while Nioh3Training_KeepGear() is non-zero. Set by every Fight now and kept for the whole trip (pc2 #65720: a 60 s timer + mission id check
// dropped it before the arena script ran). It ends on Return (RhDone), or once the player was in the trip's world and is then in another world
// (left by the map / a shrine / death to a hub); never by a timer while in the arena. 2 = the trip's world has item/gear scripts (game data scan).
static struct { uint32_t mission; int world, arrived; DWORD t; } g_kg;
N3T_API int Nioh3Training_KeepGear(void) {
    if (!g_kg.mission) return 0;
    const int lvl = g_kg.world >= 0 && g_kg.world < 256 && as_kg_worlds[g_kg.world] ? 2 : 1;
    if (g_kg.world < 0 || g_xw.active || g_fd.pend || g_rh.active) return lvl;  // no known world / switch or return still running
    const int w = CurWorld();
    if (w == g_kg.world) { if (!g_kg.arrived) { g_kg.arrived = 1; Log("KEEPGEAR trip 0x%X: arrived in world 0x%02X (level %d)", g_kg.mission, w, lvl); } return lvl; }
    if (w < 0) return lvl;  // loading
    if (g_kg.arrived || GetTickCount() - g_kg.t > 180000) {
        Log("KEEPGEAR trip 0x%X ended: player in world 0x%02X, trip world 0x%02X (%s)", g_kg.mission, w, g_kg.world, g_kg.arrived ? "left the arena" : "never arrived");
        g_kg.mission = 0; return 0;
    }
    return lvl;
}
// Human #95193: in a sandbox (dojo) trip the player lost the Samurai/Ninja style switch. The style seal is the byte the script
// native Player::SetSealStyleChange (23AB934) writes: GetPlayer(0) [+0x3B0] [+8] +0xA6C (1 = sealed). Generic: any trip into a
// world whose scripts change the player's kit (KeepGear level 2) keeps the switch open; normal boss missions are not touched.
static void SandboxStyleTick(void) {
    static DWORD last; static uint32_t loggedTrip; static int forced;
    const DWORD now = GetTickCount();
    if (now - last < 500) return;
    last = now;
    if (!g_kg.mission || !g_kg.arrived || Nioh3Training_KeepGear() != 2) { forced = 0; return; }
    uint64_t ch = PlayerChar(), comp = 0, st = 0;
    if (!ch || !Rd64(ch + 0x3B0, &comp) || !comp || !Rd64(comp + 8, &st) || !st) return;
    uint8_t seal = 0;
    __try { seal = *(volatile uint8_t*)(st + 0xA6C); } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    if (loggedTrip != g_kg.mission) { loggedTrip = g_kg.mission; Log("SANDBOX trip 0x%X: style seal byte %u on arrival", g_kg.mission, seal); }
    if (!seal) return;
    __try { *(volatile uint8_t*)(st + 0xA6C) = 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    if (forced++ < 3) Log("SANDBOX trip 0x%X: style switch was sealed by the mission script; unsealed (your normal controls)", g_kg.mission);
}
// #65732 bug 3: the Fight-now start point of a mission from this game-data table, for Boss Rematch rows whose catalogue has none.
// p4 = player x y z yaw, b3 = boss x y z; 0 = no usable row.
N3T_API uint32_t Nioh3Training_ArenaStart(uint32_t mission, float* p4, float* b3) {
    for (int i = 0; i < g_nrows; ++i) {
        const ArenaRow* r = &g_rows[i];
        if (r->mission != mission || r->id[0] == 'S' || !r->start || !strcmp(r->kind, "summon")) continue;
        if (p4) memcpy(p4, r->p, sizeof r->p);
        if (b3) memcpy(b3, r->b, sizeof r->b);
        return r->start;
    }
    return 0;
}

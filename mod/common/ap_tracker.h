// ap_tracker.h - human 2026-12-07: Arts Proficiency (AP) tracking, game side (pure logic: ap_track_calc.h). Static tool header, C.
// Reads only (nothing is written to the game): on the game thread, the player's AP status object via the game's own
// lookup 357818(char, 0x36D8) (status list [char+0x3A0]+0x3300), its +0x10 chain clock and +0xA0 martial art count.
// Run reset (longest / total): a death, a load (no player / loading screen) here; a boss fight start from the caller (ApNewRun).
// Batch F (was training/ap_info_game.h): one tracker per DLL that needs it. Nioh3StyleMeter.dll runs it for its AP points
// multiplier and the result card's AP rows (tools batch B: Training and meterhost no longer host the meter); Nioh3ArtsProficiency.dll runs its own for its Info panel (artsproficiency/
// ap_panel_game.h), so the panel needs neither Training nor the style meter. Needs B, Log, Grva / GrFn, PlayerChar, GameState,
// ActorDeadNow (common/boss_spawn.h).
#ifndef N3_AP_TRACKER_H
#define N3_AP_TRACKER_H
#include "ap_track_calc.h"
static ApTrack g_ap; static SRWLOCK g_ap_lock = SRWLOCK_INIT;   // g_ap: game thread writes; the draw thread copies it under the lock
static volatile LONG g_ap_ver;
static int g_ap_ok = -1;                                          // -1 not checked, 1 game code as expected, 0 differs (tracking off)
static int g_cfg_ap_step_ms = AP_STEP_MS, g_cfg_ap_step_pct10 = AP_STEP_PCT10;
#ifndef N3_ARTSPROFICIENCY_DLL  // the panel DLL owns g_ap_wnd itself (ap_panel_game.h)
// The Arts Proficiency panel's window (Nioh3ArtsProficiency.dll, class below), so this DLL's overlay window finders skip it. Refreshed
// once a second from ApTick (FindWindowW, no game access). 0 = no panel window.
static HWND g_ap_wnd;
static void ApPanelWndPoll(void) {
    static DWORD t; const DWORD now = GetTickCount();
    if (now - t < 1000) return;
    t = now; g_ap_wnd = FindWindowW(L"Nioh3TrainingArtsProficiency", 0);
}
#else
static void ApPanelWndPoll(void) {}
#endif
static void ApLoadIni(const char* ini) {
    char b[32]; GetPrivateProfileStringA("ArtsProficiency", "StepPct", "1.5", b, sizeof b, ini);
    const double pct = atof(b); g_cfg_ap_step_pct10 = pct >= 0.0 && pct <= 100.0 ? (int)(pct * 10.0 + 0.5) : AP_STEP_PCT10;
    const int sec = (int)GetPrivateProfileIntA("ArtsProficiency", "StepSec", 10, ini); g_cfg_ap_step_ms = sec >= 1 && sec <= 600 ? sec * 1000 : AP_STEP_MS;
    Log("ARTS PROFICIENCY: points x+%.1f %% per %d s of a chain (read-only)", g_cfg_ap_step_pct10 / 10.0, g_cfg_ap_step_ms / 1000);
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
            obj = ((uint64_t (*)(uint64_t, uint32_t))GrFn(0x357818))(me, 0x36D8);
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
    ApPanelWndPoll();
}
#endif

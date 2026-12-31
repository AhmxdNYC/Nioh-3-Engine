// trips_clear.h - Boss Rush and Training: a mission the tool loads for its boss does not count as cleared if the player has not beaten it. The rules, and
// what they never touch, are common/clear_guard.h (shared with Boss Matches, which guards its own trips). The hook on the game's script call is the one
// the empty scroll arena uses (trips_scroll_game.h). In-place trips load no mission and start none: nothing is guarded there.
#pragma once
#include "../../common/clear_guard.h"
#include "../../common/trip_save.h"  // StStep

static CgState g_tc; static StState g_tc_title;
static SRWLOCK g_tc_mx = SRWLOCK_INIT;  // the starts (any thread), the tick, the title watch
static int SgClearHook(char* why, int n);  // trips_scroll_game.h
static void SgWatchStart(void);
// the player's clear of a mission on the Journey they are on: 1 = beaten, 0 = not, -1 = not readable
static __attribute__((noinline)) int TcBeaten(uint32_t mission) {
    uint64_t db = 0;
    if (!mission || !Grva(0x4751848) || !Grva(0x702B64) || !GrRd64(Grva(0x4751848), &db) || !db) return -1;
    __try { return CgBeaten(1, (uint8_t)((uint64_t (*)(uint64_t, uint32_t))GrFn(0x702B64))(db, mission)); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// Asked before the mission is requested: 0 = it may start and `*guard` says if TcArm has to follow, else why not
static const char* TcRefusal(uint32_t mission, int* guard) {
    static char why[160]; char w[96] = "";
    const int beaten = TcBeaten(mission);
    *guard = beaten != 1;
    if (!*guard || SgClearHook(w, sizeof w)) return 0;
    snprintf(why, sizeof why, "you have not beaten this mission, and your story progress cannot be protected (%s)", w);
    return why;
}
static void TcArm(uint32_t mission) {
    AcquireSRWLockExclusive(&g_tc_mx); CgArm(&g_tc, mission, 0, GetTickCount()); memset(&g_tc_title, 0, sizeof g_tc_title); ReleaseSRWLockExclusive(&g_tc_mx);
    SgWatchStart();
    Log("CLEAR guard: mission 0x%X is not beaten in this save: a win here does not mark it as cleared, and the story and quests stay where they are", mission);
}
static void TcEnd(const char* why) {
    AcquireSRWLockExclusive(&g_tc_mx);
    const uint32_t m = g_tc.mission; if (m) CgEnd(&g_tc);
    ReleaseSRWLockExclusive(&g_tc_mx);
    if (m) Log("CLEAR guard: mission 0x%X: over (%s), %ld script call(s) skipped", m, why, g_tc.skipped);
}
static int TcSkips(const char* call) {  // the game's script thread; call: one of CG_CALLS
    uint32_t run = 0, mode = 0; uint8_t jr = 0;
    if (!g_tc.mission || !MsRead(&run, &jr, &mode) || !CgSkips(&g_tc, run)) return 0;
    if (InterlockedIncrement(&g_tc.skipped) <= 8) Log("CLEAR guard: mission 0x%X: %s skipped", run, call);
    return 1;
}
// The title screen ends it: the save that is loaded next is the player's. The mission id keeps its last value there, so the player tells (StStep). The
// game may not tick at the title, so the title watch thread looks too.
static void TcTitle(void) {
    if (!g_tc.mission || !TryAcquireSRWLockExclusive(&g_tc_mx)) return;
    uint8_t st[5] = {0}; const uint8_t* gs = GameState(); const int gm = gs && GdCopy(st, (uintptr_t)gs, sizeof st);
    const int over = g_tc.mission && StStep(&g_tc_title, GetTickCount(), PlayerChar() != 0, gm && st[2], gm, g_tc.seen);
    ReleaseSRWLockExclusive(&g_tc_mx);
    if (over) TcEnd("the title screen");
}
static void TcTick(void) {
    if (!g_tc.mission) return;
    TcTitle();
    uint32_t run = 0, mode = 0; uint8_t jr = 0; const int ok = MsRead(&run, &jr, &mode), quiet = !KgLoading() && !KgBusy();
    if (!TryAcquireSRWLockExclusive(&g_tc_mx)) return;
    const uint32_t m = g_tc.mission; const int ev = CgStep(&g_tc, GetTickCount(), ok, run, quiet);
    ReleaseSRWLockExclusive(&g_tc_mx);
    if (ev == CG_RUNS) Log("CLEAR guard: mission 0x%X runs", m);
    else if (ev != CG_NONE) Log("CLEAR guard: mission 0x%X: over (%s), %ld script call(s) skipped", m, ev == CG_LEFT ? "the player left it" : "it never began", g_tc.skipped);
}

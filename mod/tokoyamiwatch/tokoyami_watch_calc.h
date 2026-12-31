// tokoyami_watch_calc.h (pure, tests/tokoyami_watch_test.c) - TASK #154562 (human #154549): log when the game enters / leaves the Dark Realm (Tokoyami), e.g. a boss's
// Dark Realm phase after its first Ki break. LOG ONLY: reads two bytes, never writes game memory.
// Game side (re/Nioh3.dump.exe, v2.02): the script binding Mission::IsEnterTokoyami (0x9B81F8) calls 0x3064F0 =
//   mgr = [base+0x45BC1A8]; return mgr ? byte [mgr+0] : 0
// 0x9CCD08 (via 0x9CCCF0, called from the mission load path 0x7240B1) is the reset: byte [mgr+0] = 0 and word [mgr+2] = 0.
// word [mgr+2] = the active Dark Realm id (looked up in [[base+0x45B9E30]+0x640] by 0x39CFD0, as SetEventValidTokoyami does); logged as 'realm'.
// byte [mgr+0x0D] is a second flag of the same manager (read by 0x333288 / 0xE64065), logged next to it for RE.
// One global state for every boss (#87625: nothing per boss); the bosses named are the ones on the boss HP bar (common/boss_hud_read.h KbCollectHud).
#pragma once
#include <stdint.h>

enum { TK_NONE = 0, TK_FIRST = 1, TK_ENTER = 2, TK_EXIT = 3, TK_FLAG = 4, TK_LOST = 5 };
typedef struct {
    int have;           // a state was read at least once since the manager appeared
    uint8_t in, x0d;    // last values
    uint32_t tEnter;    // GetTickCount at the last enter
    int nEnter;         // enters seen this manager lifetime
    uint64_t mgr;       // manager pointer (a new pointer = a new session / map load)
} TkWatch;

// One poll. ok = the manager pointer and both bytes were read. Returns the event to log (at most one per call).
static int TkStep(TkWatch* w, int ok, uint64_t mgr, uint8_t in, uint8_t x0d, uint32_t now) {
    if (!ok || !mgr) {
        if (w->have) { w->have = 0; w->mgr = 0; return TK_LOST; }
        return TK_NONE;
    }
    in = in ? 1 : 0;
    if (!w->have || mgr != w->mgr) {
        w->have = 1; w->mgr = mgr; w->in = in; w->x0d = x0d; w->nEnter = 0; w->tEnter = in ? now : 0;
        if (in) w->nEnter = 1;
        return TK_FIRST;
    }
    if (in != w->in) {
        w->in = in; w->x0d = x0d;
        if (in) { w->tEnter = now; w->nEnter++; return TK_ENTER; }
        return TK_EXIT;
    }
    if (x0d != w->x0d) { w->x0d = x0d; return TK_FLAG; }
    return TK_NONE;
}

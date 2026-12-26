// practice_state.h - Training's own state for practice_calc.h. Included by menu/tr_pages_bridge.h; tests/practice_rows_test.cpp runs it on a copy of it.
#pragma once
#include "practice_calc.h"
int TrPagesPracticeBlock(void) {
    const int ending = g_rf.sessionNext || g_rf.defeat.phase != RD_NONE || g_rf.clearAt || g_rf.endAt;
    const int boss = AnySlotAlive() || g_sp.active || g_tr.tRespawn || (g_ar.active && !g_ar.spawned);
    return PracticeBlock(g_tr.active, g_tr.practice, g_rf.session, ending, g_tr.lost || g_tr.tWin, boss, NativeSlotsActive());
}

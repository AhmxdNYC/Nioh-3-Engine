// practice_calc.h - may a Training pick (Train in a boss arena / Train here) start now? Pure; tests/practice_rows_test.cpp. Only a Boss Rush or a
// boss match whose fight is still going says no. A finished one (won, lost, the player still in its arena) is replaced by the pick.
#pragma once
enum { PB_FREE = 0, PB_RUSH = 1, PB_MATCH = 2 };
// active: Training holds a session (it also holds a finished one). rush: it is a Boss Rush fight. rushEnding: the run's next fight, defeat or clear
// is on its way. over: won or lost. boss: one is there or coming. nativeFight: a boss match in its own mission that Training watches.
static inline int PracticeBlock(int active, int practice, int rush, int rushEnding, int over, int boss, int nativeFight) {
    if ((active && rush) || rushEnding) return PB_RUSH;
    if (nativeFight || (active && !practice && !over && boss)) return PB_MATCH;
    return PB_FREE;
}

// pause_reason_calc.h - menu::GamePauseReason from the three present-thread signals (menu/present.h). Pure (tests/pause_reason_test.cpp).
// 0 none, 1 a game menu is open, 2 game time stopped (stop flags 58B / 58C), 3 a level load runs (the 58A byte, DLC2 592h).
//
// GH #297: the loading byte used to come last. A loading screen also raises the stop flags (and can raise the game's menu
// signal), so every freeze inside a load read 2 and was filed "menu_or_pause" (report #297: 20 of 21 freezes, all inside the
// LOADTIME windows). The level-load byte now wins: nothing in gameplay or a game menu sets it.
#pragma once

inline int PauseReasonOf(bool menuShown, bool stopPaused, bool loadByte) {
    if (loadByte) return 3;
    if (menuShown) return 1;
    if (stopPaused) return 2;
    return 0;
}

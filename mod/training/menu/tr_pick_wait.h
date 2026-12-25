// tr_pick_wait.h - a boss or enemy picked while Training is still loading (the first ~45 s): it is summoned by itself as soon as the game thread takes it (the same idea as
// Boss Rush's Start, brush::StartWait), or the player reads why not. A second pick replaces the first; closing the page or a loading screen cancels nothing.
// Part of training_pages.cpp (needs TrPagesSummonState / TrPagesSummonGate, g_msg, ToastF, Log); tests/tr_no_bosses_test.cpp drives it.
#pragma once
constexpr uint64_t kPickWaitMs = 90000;
struct PickWait { uint64_t until = 0; bool (*go)(int) = nullptr; int arg = 0; char name[64] = ""; } g_pick;  // until 0 = nothing waits
// The pick itself, after every check that does not change with time. true = it waits now (the menu closes); false = go on. go(arg) is the same pick again.
bool PickWaits(bool (*go)(int), int arg, const char* name) {
    const int state = TrPagesSummonState();
    if (state < 0 || (state > 0 && !g_pick.until)) return false;
    Log("Training menu: %s picked while loading%s%s", name, g_pick.until ? ", instead of " : "", g_pick.until ? g_pick.name : "");
    g_pick.until = GetTickCount64() + kPickWaitMs; g_pick.go = go; g_pick.arg = arg;
    snprintf(g_pick.name, sizeof g_pick.name, "%s", name);
    snprintf(g_msg, sizeof g_msg, "%s starts as soon as it's loaded (at most %d s).", g_pick.name, (int)(kPickWaitMs / 1000));
    ToastF(cGreen, 8000, "%s", g_msg);
    return true;
}
void PickWaitTick(uint64_t now) {  // every worker pass, also while the menu is closed
    if (!g_pick.until) return;
    const int state = TrPagesSummonState();
    const char* why = state > 0 ? TrPagesSummonGate() : state < 0 ? N3_WHY_VERSION : N3_WHY_LOADING;
    if (why && state >= 0 && now < g_pick.until) return;
    g_pick.until = 0;
    char said[pk::kMsgSize];
    if (!why) {
        g_msg[0] = 0;
        if (g_pick.go(g_pick.arg)) { Log("Training menu: %s: loaded, the waiting pick went off", g_pick.name); return; }
        snprintf(said, sizeof said, "%s", g_msg[0] ? g_msg : "it was refused");
    } else if (!state) snprintf(said, sizeof said, "%s after %d s. Pick it again, or restart the game if it stays like this.", why, (int)(kPickWaitMs / 1000));
    else snprintf(said, sizeof said, "%s.", why);
    snprintf(g_msg, sizeof g_msg, "%s was not summoned: %s", g_pick.name, said);
    Log("Training menu: %s", g_msg);
    ToastF(cOrange, 8000, "%s", g_msg);
}

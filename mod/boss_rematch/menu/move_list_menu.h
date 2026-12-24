// user 2026-12-23 v2: the Shift + M 'Move list' page ("menu opens but it doesn't pause the fight while it happens nor does it let me
// move to the options using the keyboard"). Nioh3Training (move_list_panel_game.h) asks for it with Nioh3BossRematch_OpenMoveList(page) and
// feeds it (Nioh3Training_MoveListSnap: shared/move_list_menu.h). It is an ordinary mod menu page, so it has the menu's own keys and pad
// (Up / Down, Left / Right, A / Enter, B / Esc: EngineFix swallows them from the game as on every page) and the menu pause (Nioh3Training's
// MenuPauseThread). Rows:
//   'State page   < Regular 31 >   Dark Realm 2   Low HP 14   boss now: Dark Realm'  (Left / Right or A: next page; on any row Left / Right do it)
//   one row per move of that page: name, then hits / RED / AI weight / recast / distance / seen, [REPEAT] or 'now' (the move he is doing)
// A / Enter on a move = the Boss moves page's repeat (MoveToggle: Dark Realm / low-HP moves put the boss in that state first); when it is
// armed the menu closes so the fight goes on. Moves missing from the move catalogue cannot be repeated and are not listed (the state row
// counts them). Included by rematch.cpp right after move_states_menu.h.
#pragma once
#include "../../shared/move_list_menu.h"
constexpr int uMoveList = 925, kItMlState = -38;
static MlmSnap g_mls;                    // UI worker only
static int g_mlIdx[MLM_PAGES][MLM_ROWS];  // kN3Moves index of each row, -1 = not in the catalogue
static ULONGLONG g_mlsAt;
static int g_mlPage = MS_REG;
std::atomic<int> g_mlReq{0};             // Nioh3BossRematch_OpenMoveList: page + 1 (UI worker opens it)
std::atomic<ULONGLONG> g_mlShownAt{0};   // last UiFill of the page (Nioh3BossRematch_MoveListShown)
static const MlmSnap& MlSnap(bool now = false) {
    const ULONGLONG t = GetTickCount64();
    if (!now && g_mlsAt && t - g_mlsAt < 150) return g_mls;
    g_mlsAt = t;
    using Fn = int (*)(void*, int);
    const auto f = (Fn)TrainingExport("Nioh3Training_MoveListSnap");
    if (!f || f(&g_mls, (int)sizeof g_mls) != 1 || g_mls.version != MLM_VERSION) { g_mls.chr = 0; for (int k = 0; k < MLM_PAGES; ++k) g_mls.n[k] = 0; }
    for (int k = 0; k < MLM_PAGES; ++k) for (int r = 0; r < MLM_ROWS; ++r) g_mlIdx[k][r] = -1;
    if (g_mls.chr) AutoMovesSync(g_mls.chr);  // user 2026-12-23: the boss's game-data moves into the catalogue first (the first open showed them as not repeatable)
    if (g_mls.chr)
        for (int i = 0; i < N3_MOVE_COUNT; ++i) {
            if (kN3Moves[i].chr != g_mls.chr || N3MoveProtected(kN3Moves[i].id)) continue;
            for (int k = 0; k < MLM_PAGES; ++k)
                for (int r = 0; r < g_mls.n[k] && r < MLM_ROWS; ++r) if (g_mls.r[k][r].id == kN3Moves[i].id && g_mlIdx[k][r] < 0) g_mlIdx[k][r] = i;
        }
    return g_mls;
}
// the snapshot row of move item `item` on the shown page, nullptr = none
static const MlmRow* MlRowOf(int item) {
    if (g_mlPage < 0 || g_mlPage >= MLM_PAGES) return nullptr;
    for (int r = 0; r < g_mls.n[g_mlPage] && r < MLM_ROWS; ++r) if (g_mlIdx[g_mlPage][r] == item - kItMoveBase) return &g_mls.r[g_mlPage][r];
    return nullptr;
}
static int MlHidden(int page) { int h = 0; for (int r = 0; r < g_mls.n[page] && r < MLM_ROWS; ++r) h += g_mlIdx[page][r] < 0; return h; }
static void MlStep(int dir) {
    MlSnap();
    g_mlPage = MlmStep(&g_mls, g_mlPage, dir < 0 ? -1 : 1);
    g_sel = 0; g_msg[0] = 0;
    Log("Rematch: MOVE LIST page -> %s", MsStateName(g_mlPage));
}
// UI worker (ui.cpp GateReqTick -> UiMoveListPage): open the page (menu already open)
static void MlOpenPage(int page) {
    UiOpen();
    const MlmSnap& s = MlSnap(true);
    g_mlPage = page >= 0 && page < MLM_PAGES ? page : s.page >= 0 && s.page < MLM_PAGES ? s.page : MS_REG;
    if (!s.n[g_mlPage]) g_mlPage = MlmStep(&s, g_mlPage, 1);
    g_uiPages.page = uMoveList;  // a base page: B / Esc closes the menu
    g_sel = 0;  // the state row; the move he is doing now, when listed
    for (int r = 0, row = 1; r < s.n[g_mlPage] && r < MLM_ROWS; ++r) { if (g_mlIdx[g_mlPage][r] < 0) continue; if (s.r[g_mlPage][r].cur) { g_sel = row; break; } ++row; }
    if (!g_sel && s.n[g_mlPage]) g_sel = 1;
    SetMoveSlot(-1);  // the repeat path's MoveBoss() = Training's move boss (the Shift + M boss while this page is open)
    g_uiMoveChr = s.chr;
    Log("Rematch: MOVE LIST page opened: %s (chr %u), page %s (%d / %d / %d moves; not repeatable %d / %d / %d)", s.boss, s.chr, MsStateName(g_mlPage), s.n[0], s.n[1], s.n[2],
        MlHidden(0), MlHidden(1), MlHidden(2));
}

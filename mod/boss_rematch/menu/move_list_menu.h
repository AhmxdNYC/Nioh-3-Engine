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
// user 2026-12-25 ("add the option to instantly put him in that state"): 'Start his <phase> now' row (only for a boss with a known
// later phase: Nioh3Training_MovePhaseInfo). A / Enter plays his own phase-change action (Rodrigo 0x4E35: fire phase, no HP change;
// Demon of Pride: HP 1/3 + 0x4E42) through Nioh3Training_MovePhaseStart, then the menu closes so the fight goes on.
constexpr int kItMlPhase = -39;
struct MlPhaseT { uint32_t chr = 0, act = 0; int noHp = 0; char name[64] = ""; char tab[32] = ""; ULONGLONG at = 0; };
static MlPhaseT g_mlPh;
static const MlPhaseT& MlPhase(uint32_t chr) {
    const ULONGLONG t = GetTickCount64();
    if (g_mlPh.chr == chr && t - g_mlPh.at < 1000) return g_mlPh;
    g_mlPh = MlPhaseT{}; g_mlPh.chr = chr; g_mlPh.at = t;
    using Fn = int (*)(uint32_t, int*, char*, int, char*, int);
    const auto f = (Fn)TrainingExport("Nioh3Training_MovePhaseInfo");
    if (f && chr) { const int a = f(chr, &g_mlPh.noHp, g_mlPh.name, (int)sizeof g_mlPh.name, g_mlPh.tab, (int)sizeof g_mlPh.tab); g_mlPh.act = a > 0 ? (uint32_t)a : 0; }
    return g_mlPh;
}
// the tab name of a state page (a boss with a named later phase shows it for the Low HP page)
static const char* MlPageName(int page, uint32_t chr) {
    if (page == MS_LOW && chr) { const MlPhaseT& p = MlPhase(chr); if (p.act && p.tab[0]) return p.tab; }
    return MsStateName(page);
}
// A / Enter on the row: true = close the menu
static bool MlPhaseStart() {
    const MlPhaseT& p = MlPhase(g_mls.chr);
    if (!g_mls.chr || !p.act) { snprintf(g_msg, sizeof g_msg, "This boss has no known later phase."); return false; }
    using Fn = int (*)(uint32_t);
    const auto f = (Fn)TrainingExport("Nioh3Training_MovePhaseStart");
    const int r = f ? f(g_mls.chr) : -9;
    Log("Rematch: MOVE LIST start %s now for chr %u (his 0x%X): -> %d", p.name, g_mls.chr, p.act, r);
    if (r == 0) { snprintf(g_msg, sizeof g_msg, "He is already in his %s.", p.name); return false; }
    if (r < 0 || !(r & 4)) { snprintf(g_msg, sizeof g_msg, "Could not start his %s (%d): he must be alive and in sight.", p.name, r); return false; }
    g_mlPage = MS_LOW;
    return true;
}
// user 2026-12-25 14:3x v2 ("log it as a 6 hit combo so we know what it is and can get him to repeat it easily"): one row per combo of
// shared/boss_phase_rules.h kBprCombos on its page (the boss's own multi-piece combos, mined from his own fights and checked against his
// AI script). A / Enter: Repeat move on the head + Nioh3Training_SetRepeatCombo (combo mode: his own AI starts it and picks every piece,
// nothing forced mid-move); a 'Combo 3/3' line after each round says whether all pieces played. Fight normally only.
constexpr int kItMlComboBase = 0xF8000;  // user 2026-12-25 fix: was 0xF5000 = kItRushStart (Boss Rush rows claimed the combo rows: never drawn)
static bool IsMlCombo(int item) { return item >= kItMlComboBase && item < kItMlComboBase + BPR_COMBO_N; }
static const BprCombo* MlCombo(int item) { return IsMlCombo(item) && g_mls.chr ? BprComboAt(g_mls.chr, item - kItMlComboBase) : nullptr; }
static int MlComboHits(const BprCombo* c, bool* unk) { int u = 0; const int h = BprComboHits(c, c ? c->n : 0, &u); if (unk) *unk = u != 0; return h; }
static bool MlComboRepeating(const BprCombo* c) {
    using Fn = int (*)(uint32_t, char*, int);
    const auto f = (Fn)TrainingExport("Nioh3Training_GetRepeatCombo");
    char nm[64] = ""; return c && f && f(c->chr, nm, (int)sizeof nm) > 1 && !strcmp(nm, c->name);
}
static bool MlComboStart(int item);  // rematch.cpp (needs RepeatArm)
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
// user 2026-12-25: log the page's COMBO rows (the menu check for 'I don't see the 6-hit combo')
static void MlLogCombos() {
    char buf[512] = ""; size_t o = 0; int n = 0;
    if (g_mls.chr) for (int k = 0; const BprCombo* c = BprComboAt(g_mls.chr, k); ++k)
        if (c->page == g_mlPage && o < sizeof buf) { o += (size_t)snprintf(buf + o, sizeof buf - o, "%s%s", n ? " | " : "", c->name); ++n; }
    Log("Rematch: MOVE LIST combos on %s (chr %u): %d%s%s", MlPageName(g_mlPage, g_mls.chr), g_mls.chr, n, n ? ": " : "", buf);
}
static int MlHidden(int page) { int h = 0; for (int r = 0; r < g_mls.n[page] && r < MLM_ROWS; ++r) h += g_mlIdx[page][r] < 0; return h; }
static void MlStep(int dir) {
    MlSnap();
    g_mlPage = MlmStep(&g_mls, g_mlPage, dir < 0 ? -1 : 1);
    g_sel = 0; g_msg[0] = 0;
    Log("Rematch: MOVE LIST page -> %s", MlPageName(g_mlPage, g_mls.chr));
    MlLogCombos();
}
// UI worker (ui.cpp GateReqTick -> UiMoveListPage): open the page (menu already open)
static void MlOpenPage(int page) {
    UiOpen();
    const MlmSnap& s = MlSnap(true);
    g_mlPage = page >= 0 && page < MLM_PAGES ? page : s.page >= 0 && s.page < MLM_PAGES ? s.page : MS_REG;
    if (!s.n[g_mlPage]) g_mlPage = MlmStep(&s, g_mlPage, 1);
    g_uiPages.page = uMoveList;  // a base page: B / Esc closes the menu
    g_sel = 0;  // the state row; the move he is doing now, when listed
    int first = 1 + (s.chr && MlPhase(s.chr).act ? 1 : 0);  // user 2026-12-25 v2: the phase row and the page's combo rows come before the moves
    if (s.chr) for (int k = 0; const BprCombo* c = BprComboAt(s.chr, k); ++k) first += c->page == g_mlPage;
    for (int r = 0, row = first; r < s.n[g_mlPage] && r < MLM_ROWS; ++r) { if (g_mlIdx[g_mlPage][r] < 0) continue; if (s.r[g_mlPage][r].cur) { g_sel = row; break; } ++row; }
    if (!g_sel && s.n[g_mlPage]) g_sel = first;
    MlLogCombos();
    SetMoveSlot(-1);  // the repeat path's MoveBoss() = Training's move boss (the Shift + M boss while this page is open)
    g_uiMoveChr = s.chr;
    Log("Rematch: MOVE LIST page opened: %s (chr %u), page %s (%d / %d / %d moves; not repeatable %d / %d / %d)", s.boss, s.chr, MsStateName(g_mlPage), s.n[0], s.n[1], s.n[2],
        MlHidden(0), MlHidden(1), MlHidden(2));
}

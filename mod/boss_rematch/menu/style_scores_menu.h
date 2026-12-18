// style_scores_menu.h - Style meter > Best scores (human 2026-11-26). Included inside the rematch UI namespace.
// The rows read Nioh3StyleMeter.dll (Nioh3StyleMeter_GetApi). A missing DLL hides the page. No Training link (TASK #196044).
#pragma once
#include "../../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)

constexpr int uScores = 964, uScoreBoss = 965;
constexpr int kItScoresOpen = 0xF2000, kItScoreBossBase = 0xF2100, kItScoreBossEnd = kItScoreBossBase + 256;
constexpr int kItScoreRowBase = 0xF2400, kItScoreDelAll = 0xF2410;
int g_scoreBoss = -1;

static ::StyleMeterApi* SmScoresApi() {
    static ::StyleMeterApi* api = nullptr;
    static int tried = 0;
    if (tried) return api;
    tried = 1;
    HMODULE m = GetModuleHandleA("Nioh3StyleMeter.dll");
    if (!m) m = N3ModA("Nioh3StyleMeter");
    if (!m) return nullptr;
    using GetFn = ::StyleMeterApi* (*)();
    GetFn get = (GetFn)GetProcAddress(m, "Nioh3StyleMeter_GetApi");
    if (!get) return nullptr;
    ::StyleMeterApi* a = get();
    if (!a || a->version != N3_STYLEMETER_VERSION || !a->ScoreBosses) return nullptr;
    api = a;
    return api;
}
bool IsScoresItem(int item) {
    return item == kItScoresOpen || (item >= kItScoreBossBase && item < kItScoreBossEnd) || (item >= kItScoreRowBase && item < kItScoreRowBase + 3) || item == kItScoreDelAll;
}
bool ScoresAvailable() { return SmScoresApi() != nullptr; }
int ScoresBosses() { ::StyleMeterApi* a = SmScoresApi(); return a && a->ScoreBosses ? a->ScoreBosses() : 0; }
int ScoresBoss(int i, char* name, int cap) {
    ::StyleMeterApi* a = SmScoresApi();
    if (cap > 0) name[0] = 0;
    return a && a->ScoreBoss ? a->ScoreBoss(i, name, cap) : 0;
}
bool ScoresText(int i, int j, char* out, int cap) {
    ::StyleMeterApi* a = SmScoresApi();
    if (cap > 0) out[0] = 0;
    return a && a->ScoreText && a->ScoreText(i, j, out, cap) > 0;
}
bool ScoresDelete(int i, int j) {
    ::StyleMeterApi* a = SmScoresApi();
    return a && a->ScoreDelete && a->ScoreDelete(i, j) > 0;
}

template <class Add> void ScoresAddOpenRow(Add&& add) { if (ScoresAvailable()) add(kItScoresOpen); }
template <class Add> bool ScoresAddPage(Add&& add) {
    const int p = g_uiPages.page;
    if (p == uScores) { const int n = ScoresBosses(); for (int i = 0; i < n && i < 256; ++i) add(kItScoreBossBase + i); return true; }
    if (p == uScoreBoss) {
        char nm[96]; const int n = ScoresBoss(g_scoreBoss, nm, sizeof nm);
        for (int j = 0; j < n && j < 3; ++j) add(kItScoreRowBase + j);
        if (n > 0) add(kItScoreDelAll);
        return true;
    }
    return false;
}
int ScoresAct(int item, int dir) {
    if (!IsScoresItem(item)) return 0;
    if (item == kItScoresOpen || (item >= kItScoreBossBase && item < kItScoreBossEnd)) {
        if (dir) return 1;
        if (item == kItScoresOpen) {
            EnterPage(uScores);
            if (!ScoresBosses()) snprintf(g_msg, sizeof g_msg, "No best scores yet: finish a boss fight with the style meter and the result card on.");
            Log("Rematch: Best scores page opened");
            return 1;
        }
        g_scoreBoss = item - kItScoreBossBase;
        EnterPage(uScoreBoss);
        return 1;
    }
    char nm[96]; ScoresBoss(g_scoreBoss, nm, sizeof nm);
    const bool row = item != kItScoreDelAll;
    if (row && dir > 0) { g_confirm = -9; g_msg[0] = 0; return 1; }
    if (row && dir == 0) {
        ::StyleMeterApi* a = SmScoresApi();
        const int rc = a && a->ScoreShowCard ? a->ScoreShowCard(g_scoreBoss, item - kItScoreRowBase) : -2;
        Log("Rematch: menu Best scores view card %d of %s -> %d", item - kItScoreRowBase + 1, nm, rc);
        if (rc == 1) { g_confirm = -9; return 2; }
        snprintf(g_msg, sizeof g_msg, rc == 0 ? "This score was saved before cards were kept (before 1.8.48): only the summary is here." : "Could not show that card.");
        return 1;
    }
    if (dir && !row) return 1;
    if (g_confirm != item) {
        g_confirm = item;
        if (!row) snprintf(g_msg, sizeof g_msg, "Press A again to delete every score of %s.", nm);
        else snprintf(g_msg, sizeof g_msg, "Press Left again to delete score %d of %s (Right cancels).", item - kItScoreRowBase + 1, nm);
        return 1;
    }
    g_confirm = -9;
    const int j = row ? item - kItScoreRowBase : -1;
    const bool ok = ScoresDelete(g_scoreBoss, j);
    Log("Rematch: menu Best scores delete %s of %s -> %s", j < 0 ? "all" : "one", nm, ok ? "ok" : "failed");
    snprintf(g_msg, sizeof g_msg, !ok ? "Could not delete that score." : j < 0 ? "Every score of %s deleted." : "Score deleted (%s).", nm);
    if (ok && ScoresBoss(g_scoreBoss, nm, sizeof nm) <= 0) { g_uiPages.Back(g_sel); g_sel = 0; }
    else if (ok) g_sel = 0;
    return 1;
}
bool ScoresRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    if (!IsScoresItem(item)) return false;
    *color = sel ? cWhite : cGray;
    if (item == kItScoresOpen) { snprintf(buf, n, "%s Best scores   A: open", mk); return true; }
    if (item >= kItScoreBossBase && item < kItScoreBossEnd) {
        const int i = item - kItScoreBossBase; char nm[96], best[160];
        const int k = ScoresBoss(i, nm, sizeof nm);
        ScoresText(i, 0, best, sizeof best); best[8] = 0;
        snprintf(buf, n, "%s %-40.40s best %s   %d score%s   A: open", mk, nm, best, k, k == 1 ? "" : "s");
        return true;
    }
    if (item == kItScoreDelAll) { snprintf(buf, n, "%s Delete all scores of this boss   A (twice)", mk); *color = sel ? cWhite : g_confirm == item ? cOrange : cGray; return true; }
    const int j = item - kItScoreRowBase; char t[160];
    ScoresText(g_scoreBoss, j, t, sizeof t);
    snprintf(buf, n, "%s %d. %s", mk, j + 1, t);
    if (!sel) *color = g_confirm == item ? cOrange : j == 0 ? cYellow : cGray;
    return true;
}
const char* ScoresFooter(int item) {
    if (item == kItScoresOpen) return "Your 3 best boss result card scores for each boss, with the mod build and date they were scored. Kept on this PC only. Open a boss to delete scores.";
    if (item >= kItScoreBossBase && item < kItScoreBossEnd) return "A: this boss's best scores (grade, score out of 7, fight time, hits taken, mod build, date).";
    if (item >= kItScoreRowBase && item < kItScoreRowBase + 3) return "A: show this fight's result card again (both pages: D-pad / arrows; A / Enter closes it). Left twice: delete this score (Right cancels). Grade, score out of 7, fight time, hits taken, mod build, date.";
    if (item == kItScoreDelAll) return "Deletes all of this boss's best scores (press A twice). Other bosses keep theirs.";
    return nullptr;
}
const char* ScoresTitle(int page) {
    if (page == uScores) return "Best scores (style meter result cards)";
    if (page == uScoreBoss) { static char t[128]; char nm[96]; ScoresBoss(g_scoreBoss, nm, sizeof nm); snprintf(t, sizeof t, "Best scores - %s", nm[0] ? nm : "boss"); return t; }
    return nullptr;
}
const char* ScoresGroup(int page, int item) {
    if (page == uScores) return "Bosses (A: open)";
    if (page == uScoreBoss) return item == kItScoreDelAll ? "Delete" : "Best first   A: view card   Left twice: delete";
    return nullptr;
}

// enemy_page_menu.h - the 'Add an enemy' page of the Training tab: every named character of the game, filters, favorites, add. Included by
// training_pages.cpp after training_bosses_menu.h. Rules: enemy_page_calc.h; Training's side: TrPagesEnemy* (training/enemies/enemy_game.h).
#pragma once
#include "enemy_page_calc.h"
constexpr int uEnemies = 965;
constexpr int kItEnemyOpen = 0xF2010, kItEnemyShow = 0xF2011, kItEnemyLetter = 0xF2012, kItEnemyPage = 0xF2013;
constexpr int kItEnemy = 0xE0000;  // + the row of TrPagesEnemyRow
const N3BossesApi* FavTool();  // training_pages.cpp
struct EnemyUi { int show = 0, page = 0, found = 0, version = -1, favs = 0, favsSeen = -1; char letter = 0; bool read = false; std::vector<trp::Enemy> all; std::vector<int> order; } g_enUi;
bool IsEnemyRow(int item) { return item >= kItEnemy && item < kItEnemy + EN_MAX; }
bool IsEnemyItem(int item) { return IsEnemyRow(item) || (item >= kItEnemyOpen && item <= kItEnemyPage); }
void EnemyRead() { g_enUi.read = true; g_enUi.found = TrPagesEnemyOpen(); }
void EnemyFilter() {
    EnemyUi& u = g_enUi;
    if (u.letter && trp::EnemyLetters(u.all, u.show).find(u.letter) == std::string::npos) u.letter = 0;
    u.order = trp::EnemyOrder(u.all, u.show, u.letter);
    if (u.page >= trp::EnemyPages((int)u.order.size())) u.page = 0;
}
void EnemySync() {  // the page's own copy, built again only after a read, a new mark or a changed favorite
    EnemyUi& u = g_enUi;
    if (!u.read) EnemyRead();  // the menu came back on this page
    const int ver = TrPagesEnemyVersion();
    if (ver == u.version && u.favs == u.favsSeen) return;
    u.version = ver; u.favsSeen = u.favs; u.all.clear();
    for (int i = 0; i < EN_MAX; ++i) {
        char nm[EN_NAME]; trp::Enemy e;
        e.chr = TrPagesEnemyRow(i, nm, sizeof nm, &e.flags, &e.hp);
        if (!e.chr) break;
        e.name = nm; e.fav = n3cat::BossFavHas(FavTool(), n3cat::BossFavEnemyId(e.chr).c_str());
        u.all.push_back(e);
    }
    trp::EnemyTwins(u.all);
    EnemyFilter();
}
const trp::Enemy* EnemyOf(int item) { const size_t i = (size_t)(item - kItEnemy); return IsEnemyRow(item) && i < g_enUi.all.size() ? &g_enUi.all[i] : nullptr; }
template <class Add> void EnemyAddPage(Add&& add) {
    EnemySync();
    const EnemyUi& u = g_enUi;
    add(kItEnemyShow); add(kItEnemyLetter);
    if (trp::EnemyPages((int)u.order.size()) > 1) add(kItEnemyPage);
    for (int k = u.page * trp::kEnemyPageRows; k < (int)u.order.size() && k < (u.page + 1) * trp::kEnemyPageRows; ++k) add(kItEnemy + u.order[(size_t)k]);
}
bool EnemyFav(int item, int dir) {  // Right marks, Left unmarks; the list then shows the page this enemy moved to. true = an enemy row
    const trp::Enemy* e = EnemyOf(item);
    if (!e || !dir) return false;
    const bool on = dir > 0; char nm[128]; trp::EnemyLabel(*e, nm, sizeof nm);
    g_msg[0] = 0;
    if (e->fav == on) return true;
    snprintf(g_msg, sizeof g_msg, "%s", n3cat::BossFavSet(FavTool(), n3cat::BossFavEnemyId(e->chr).c_str(), nm, dir).c_str());
    ++g_enUi.favs;
    EnemySync();
    for (size_t k = 0; k < g_enUi.order.size(); ++k) if (g_enUi.order[k] == item - kItEnemy) g_enUi.page = (int)k / trp::kEnemyPageRows;
    return true;
}
bool EnemyAdd(int item) {  // A on an enemy. true = asked for (the menu closes, the result comes as a toast)
    const trp::Enemy* e = EnemyOf(item);
    if (!e) return false;
    char nm[128]; trp::EnemyLabel(*e, nm, sizeof nm);
    if (PickWaits(EnemyAdd, item, nm)) return true;
    const int s = SummonSlotOrMsg();
    if (s < 0) return false;
    const int rc = TrPagesEnemySummon(item - kItEnemy, s);
    Log("Training menu: add enemy %s (char %u) as Boss %c -> %d", nm, (unsigned)e->chr, 'A' + s, rc);
    if (rc > 0) { g_msg[0] = 0; ToastF(cGreen, 4000, "Loading %s...", nm); return true; }
    snprintf(g_msg, sizeof g_msg, "%s", rc == -1 ? "Adding regular enemies is OFF. Set AddRegularEnemies = 1 under [Dojo] in Nioh3Training.ini, then restart the game."
        : rc == -2 ? "The game cannot load this one, so it cannot be added." : rc == -3 ? n3cat::DlcLockRowName()
        : rc == -4 ? "Not in online play or co-op: nothing is added there." : rc == -5 ? "Cannot tell if this is online play, so nothing is added." : "Busy (a summon or load is running) or too many bosses: try again in a moment.");
    ToastF(cYellow, 5000, "%s not added. %s", nm, g_msg);  // on screen too, not only in the hint line
    return false;
}
// A (dir 0) / Left (-1) / Right (+1) on one of the page's rows. true = close the menu.
bool EnemyChange(int item, int dir) {
    EnemyUi& u = g_enUi;
    if (IsEnemyRow(item)) return !dir && EnemyAdd(item);
    if (item == kItEnemyOpen) { if (!dir) { EnterPage(uEnemies); u.page = 0; EnemyRead(); } return false; }
    g_msg[0] = 0;
    if (item == kItEnemyShow) { u.show = (u.show + (dir < 0 ? trp::EN_SHOW_N - 1 : 1)) % trp::EN_SHOW_N; u.page = 0; }
    else if (item == kItEnemyLetter) { u.letter = trp::EnemyLetterStep(trp::EnemyLetters(u.all, u.show), u.letter, dir); u.page = 0; }
    else u.page = trp::EnemyPageStep(u.page, trp::EnemyPages((int)u.order.size()), dir);
    EnemyFilter();
    return false;
}
bool EnemyRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    if (!IsEnemyItem(item)) return false;
    const EnemyUi& u = g_enUi;
    *color = sel ? cWhite : cGray;
    if (item == kItEnemyOpen) { const char* why = SummonWhy(); snprintf(buf, n, why ? "%s Add an enemy   (%s)   A: open" : "%s Add an enemy   A: open", mk, why); if (why && !sel) *color = cDim; }
    else if (item == kItEnemyShow) snprintf(buf, n, "%s List: %s (%d)   A / Left / Right", mk, trp::EnemyShowName(u.show), (int)u.order.size());
    else if (item == kItEnemyLetter && !u.letter) snprintf(buf, n, "%s First letter: all   A / Left / Right", mk);
    else if (item == kItEnemyLetter) snprintf(buf, n, "%s First letter: %c   A / Left / Right", mk, u.letter);
    else if (item == kItEnemyPage) snprintf(buf, n, "%s Page: %d of %d   A / Left / Right", mk, u.page + 1, trp::EnemyPages((int)u.order.size()));
    else {
        const trp::Enemy* e = EnemyOf(item); const bool on = TrPagesEnemyRegular() != 0;
        if (!e) { snprintf(buf, n, "%s -", mk); return true; }
        char nm[128]; trp::EnemyLabel(*e, nm, sizeof nm);
        snprintf(buf, n, "%s %s%s%s", mk, e->fav ? "* " : "", nm, trp::EnemyMark(*e, on));
        if (!sel) *color = e->flags & (EN_F_NOLOAD | EN_F_NODLC) || (!on && !(e->flags & EN_F_BOSS)) ? cDim : e->flags & (EN_F_BOSS | EN_F_WORKS) ? cGreen : e->flags & EN_F_FAILED ? cOrange : cGray;
    }
    return true;
}
const char* EnemyFooter(int item) {
    if (item == kItEnemyOpen) return "Every enemy and boss of the game by name, with filters and favorites. During Training they wait like a boss.";
    if (!IsEnemyItem(item)) return nullptr;
    if (g_enUi.found < 0) return "The game's enemy table was not found. Load a save, then open this page again.";
    if (!g_enUi.found) return "No enemy name can be shown: this menu has Latin letters only.";
    if (item == kItEnemyShow) return "Shows all, your favorites, bosses only, or everything that is not a boss.";
    if (item == kItEnemyLetter) return "Shows only names that start with this letter.";
    if (item == kItEnemyPage) return "Turns the page of this list.";
    const trp::Enemy* e = EnemyOf(item);
    if (e && !(e->flags & EN_F_BOSS) && !TrPagesEnemyRegular()) return "Adding regular enemies is OFF ([Dojo] AddRegularEnemies in Nioh3Training.ini). Right: favorite / Left: unfavorite.";
    return "A: add it beside you; Active bosses then has its behavior, moves and Remove. Health grows with the mission. Right: favorite / Left: unfavorite.";
}
const char* EnemyGroup(int item) { return !IsEnemyItem(item) ? nullptr : IsEnemyRow(item) ? "Enemies" : "Filter"; }
void EnemyNotes() { char t[160]; if (TrPagesEnemyNote(t, sizeof t)) ToastF(cYellow, 5000, "%s", t); }  // a result from the game thread

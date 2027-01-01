// enemy_page_menu.h - every named character of the game on two pages that share nothing but the table: 'Regular enemies', a page of its own in the menu,
// and 'Every boss by name' under Training > Pick a boss. Who is on which: enemy_list.h EnSides. Filters, favorites, add. Included by
// training_pages.cpp after training_bosses_menu.h. Rules: enemy_page_calc.h; Training's side: TrPagesEnemy* (training/enemies/enemy_game.h).
#pragma once
#include "enemy_page_calc.h"
constexpr int uEnemies = 965, uBossNames = 966;
constexpr int kItEnemyOpen = 0xF2010, kItEnemyShow = 0xF2011, kItEnemyLetter = 0xF2012, kItEnemyPage = 0xF2013;
constexpr int kItEnemyAs = 0xF2014, kItEnemyCount = 0xF2015, kItEnemyClear = 0xF2016;  // how a regular enemy comes
constexpr int kItEnemy = 0xE0000;  // + the row of TrPagesEnemyRow
const N3BossesApi* FavTool();  // training_pages.cpp
struct EnemyView { int show = 0, page = 0; char letter = 0; std::vector<int> order; };  // what one of the two pages shows
struct EnemyUi { int found = 0, version = -1, favs = 0, favsSeen = -1; bool read = false, partner = false, boss = false; int count = 1; std::vector<trp::Enemy> all; EnemyView view[2]; } g_enUi;  // boss = the page listed last
EnemyView& EnemyNow() { return g_enUi.view[g_enUi.boss]; }
bool IsEnemyRow(int item) { return item >= kItEnemy && item < kItEnemy + EN_MAX; }
bool IsEnemyItem(int item) { return IsEnemyRow(item) || (item >= kItEnemyOpen && item <= kItEnemyClear); }
void EnemyRead() { g_enUi.read = true; g_enUi.found = TrPagesEnemyOpen(); }
void EnemyOpened(bool boss) { g_enUi.boss = boss; EnemyNow().page = 0; EnemyRead(); }  // one of the two pages was opened
void EnemyFilter() {
    for (int b = 0; b < 2; ++b) {
        EnemyView& w = g_enUi.view[b];
        if (w.letter && trp::EnemyLetters(g_enUi.all, w.show, b != 0).find(w.letter) == std::string::npos) w.letter = 0;
        w.order = trp::EnemyOrder(g_enUi.all, w.show, w.letter, b != 0);
        if (w.page >= trp::EnemyPages((int)w.order.size())) w.page = 0;
    }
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
template <class Add> void EnemyAddPage(Add&& add, bool boss) {
    EnemySync();
    g_enUi.boss = boss;
    const EnemyUi& u = g_enUi; const EnemyView& w = EnemyNow();
    add(kItEnemyShow); add(kItEnemyLetter);
    if (trp::EnemyPages((int)w.order.size()) > 1) add(kItEnemyPage);
    if (!boss && !u.all.empty() && TrPagesEnemyRegular()) { add(kItEnemyAs); if (!u.partner) add(kItEnemyCount); }
    if (!boss && TrPagesEnemyAdded() > 0) add(kItEnemyClear);
    for (int k = w.page * trp::kEnemyPageRows; k < (int)w.order.size() && k < (w.page + 1) * trp::kEnemyPageRows; ++k) add(kItEnemy + w.order[(size_t)k]);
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
    EnemyView& w = g_enUi.view[(e->flags & EN_F_BOSS) != 0];
    for (size_t k = 0; k < w.order.size(); ++k) if (w.order[k] == item - kItEnemy) w.page = (int)k / trp::kEnemyPageRows;
    return true;
}
bool EnemyAdd(int item) {  // A on an enemy. true = asked for (the menu closes, the result comes as a toast)
    const trp::Enemy* e = EnemyOf(item);
    if (!e) return false;
    char nm[128]; trp::EnemyLabel(*e, nm, sizeof nm);
    if (PickWaits(EnemyAdd, item, nm)) return true;
    int rc;
    if (!(e->flags & EN_F_BOSS) && !g_enUi.partner) {
        rc = TrPagesEnemySpawn(item - kItEnemy, g_enUi.count);
        Log("Training menu: spawn %d of enemy %s (char %u) -> %d", g_enUi.count, nm, (unsigned)e->chr, rc);
    } else {
        const int s = SummonSlotOrMsg();
        if (s < 0) return false;
        rc = TrPagesEnemySummon(item - kItEnemy, s);
        Log("Training menu: add enemy %s (char %u) as Boss %c -> %d", nm, (unsigned)e->chr, 'A' + s, rc);
    }
    if (rc > 0) { g_msg[0] = 0; ToastF(cGreen, 4000, "Loading %s...", nm); return true; }
    snprintf(g_msg, sizeof g_msg, "%s", rc == -1 ? "Adding regular enemies is OFF. Set AddRegularEnemies = 1 in Training settings, then restart the game."
        : rc == -2 ? "The game cannot load this one, so it cannot be added." : rc == -3 ? n3cat::DlcLockRowName()
        : rc == -4 ? "Not in online play or co-op: nothing is added there." : rc == -5 ? "Cannot tell if this is online play, so nothing is added." : "Busy (a summon or load is running) or too many bosses: try again in a moment.");
    ToastF(cYellow, 5000, "%s not added. %s", nm, g_msg);  // on screen too, not only in the hint line
    return false;
}
// A (dir 0) / Left (-1) / Right (+1) on one of the page's rows. true = close the menu.
bool EnemyChange(int item, int dir) {
    EnemyUi& u = g_enUi; EnemyView& w = EnemyNow(); const int shows = trp::EnemyShows(u.boss);
    if (IsEnemyRow(item)) return !dir && EnemyAdd(item);
    if (item == kItEnemyOpen) { if (!dir) { EnterPage(uBossNames); EnemyOpened(true); } return false; }
    g_msg[0] = 0;
    if (item == kItEnemyAs) { u.partner = !u.partner; return false; }
    if (item == kItEnemyCount) { u.count = (u.count - 1 + (dir < 0 ? 4 : 1)) % 5 + 1; return false; }
    if (item == kItEnemyClear) { if (!dir && TrPagesEnemyClear()) ToastF(cGreen, 3000, "Spawned enemies removed."); return false; }
    if (item == kItEnemyShow) { w.show = (w.show + (dir < 0 ? shows - 1 : 1)) % shows; w.page = 0; }
    else if (item == kItEnemyLetter) { w.letter = trp::EnemyLetterStep(trp::EnemyLetters(u.all, w.show, u.boss), w.letter, dir); w.page = 0; }
    else w.page = trp::EnemyPageStep(w.page, trp::EnemyPages((int)w.order.size()), dir);
    EnemyFilter();
    return false;
}
bool EnemyRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    if (!IsEnemyItem(item)) return false;
    const EnemyUi& u = g_enUi; const EnemyView& w = EnemyNow();
    *color = sel ? cWhite : cGray;
    if (item == kItEnemyOpen) { const char* why = SummonWhy(); snprintf(buf, n, why ? "%s Every boss by name   (%s)   >" : "%s Every boss by name   >", mk, why); if (why && !sel) *color = cDim; }
    else if (item == kItEnemyShow) snprintf(buf, n, "%s List: < %s (%d) >", mk, trp::EnemyShowName(w.show), (int)w.order.size());
    else if (item == kItEnemyLetter && !w.letter) snprintf(buf, n, "%s First letter: < All >", mk);
    else if (item == kItEnemyLetter) snprintf(buf, n, "%s First letter: < %c >", mk, w.letter);
    else if (item == kItEnemyPage) snprintf(buf, n, "%s Page: < %d of %d >", mk, w.page + 1, trp::EnemyPages((int)w.order.size()));
    else if (item == kItEnemyAs) snprintf(buf, n, "%s They come as: < %s >", mk, u.partner ? "training partners" : "normal enemies");
    else if (item == kItEnemyCount) snprintf(buf, n, "%s How many at once: < %d >", mk, u.count);
    else if (item == kItEnemyClear) snprintf(buf, n, "%s Remove spawned enemies (%d)", mk, TrPagesEnemyAdded());
    else {
        const trp::Enemy* e = EnemyOf(item); const bool on = TrPagesEnemyRegular() != 0;
        if (!e) { snprintf(buf, n, "%s -", mk); return true; }
        char nm[128]; trp::EnemyLabel(*e, nm, sizeof nm);
        snprintf(buf, n, "%s %s%s%s", mk, e->fav ? "* " : "", nm, trp::EnemyMark(*e, on));
        if (!sel) *color = e->flags & (EN_F_NOLOAD | EN_F_NODLC) || (!on && !(e->flags & (EN_F_BOSS | EN_F_KNOWN))) ? cDim : e->flags & EN_F_FAILED ? cOrange : e->flags & (EN_F_BOSS | EN_F_WORKS) ? cGreen : cGray;
    }
    return true;
}
const char* EnemyFooter(int item) {
    if (item == kItEnemyOpen) return "Every boss of the game with all its versions, favorites first. Regular enemies have their own page in the menu, below Training.";
    if (!IsEnemyItem(item)) return nullptr;
    if (g_enUi.found < 0) return "The game's enemy table was not found. Load a save, then open this page again.";
    if (!g_enUi.found) return "No enemy name can be shown: this menu has Latin letters only.";
    if (item == kItEnemyAs) return "Normal enemies: no boss bar, Enemy Encounters plays them while it is on. Training partners: a boss letter, with behavior and moves.";
    if (item == kItEnemyCount) return "How many come when you pick a regular enemy. 16 at most are there at once.";
    if (item == kItEnemyClear) return "Takes away every regular enemy you spawned here. Dead ones go by themselves, and all go with a loading screen.";
    if (item == kItEnemyShow) return g_enUi.boss ? "Shows all bosses or your favorites." : "Shows all, your favorites, or one kind of enemy.";
    if (item == kItEnemyLetter) return "Shows only names that start with this letter.";
    if (item == kItEnemyPage) return "Turns the page of this list.";
    const trp::Enemy* e = EnemyOf(item);
    if (e && !(e->flags & (EN_F_BOSS | EN_F_KNOWN)) && !TrPagesEnemyRegular()) return "Regular enemy summoning is disabled in Training settings. Right: favorite / Left: unfavorite.";
    if (e && !(e->flags & EN_F_BOSS) && !g_enUi.partner) return "Spawns it in front of you, ready to fight. Health grows with the mission. Right: favorite / Left: unfavorite.";
    return "Summons this enemy beside you so you can control it under Active bosses. Right: favorite / Left: unfavorite.";
}
const char* EnemyGroup(int item) { return !IsEnemyItem(item) ? nullptr : item == kItEnemyOpen ? "Pick a boss" : IsEnemyRow(item) ? (g_enUi.boss ? "Bosses" : "Regular enemies") : item >= kItEnemyAs ? "Spawning" : "Filter"; }
void EnemyNotes() { char t[160]; if (TrPagesEnemyNote(t, sizeof t)) ToastF(cYellow, 5000, "%s", t); }  // a result from the game thread

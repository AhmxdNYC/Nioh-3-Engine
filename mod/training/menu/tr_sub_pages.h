// tr_sub_pages.h - the feature sub pages of Training's tabs (TASK #137249, human #137196): Player > Player stats and Boss X >
// Health and Ki > Boss damage and Ki. Moved from boss_rematch/menu/sub_pages_menu.h (Boss Rematch keeps its Soul cores page there).
// MENU RULE (human #137196): a feature with 3 or more settings gets its own page, opened by one 'Feature   A: open' row with Back.
// Included by menu/training_pages.cpp after practice_stats_menu.h. Same page ids, row ids, labels, titles and footers as before.
#pragma once

constexpr int uPlayerStats = 961, uBossKi = 962;
constexpr int kItSubOpenBase = 0xF1000;  // + SubPageId (Boss Rematch's Soul cores page keeps id 0 of the same range)
enum SubPageId { kSubSoulCores, kSubPlayerStats, kSubBossKi, kSubN };
struct SubPageDef { int page; const char* label; const char* title; const char* foot; };
const SubPageDef kSubPages[kSubN] = {
    {0, "", "", ""},  // Soul cores: Boss Rematch's / Soul Cores' page, never listed here
    {uPlayerStats, "Player stats", "Player stats - Training / spawned Boss Matches",
     "Infinite Ki / ninjutsu / soul core, damage you deal, soul core damage, Ki damage you deal and your speed."},
    {uBossKi, "Boss damage and Ki", "Boss damage and Ki - Training / spawned Boss Matches",
     "Damage the boss deals, boss Ki drain, one hit Ki break, hold Ki break, Ki floor, Ki log, negative Ki meter and boss speed."},
};
bool IsSubOpenItem(int item) { return item >= kItSubOpenBase + kSubPlayerStats && item < kItSubOpenBase + kSubN; }
bool IsSubPage(int page) { return page == uPlayerStats || page == uBossKi; }
// Open rows. A row is listed only when its page has rows (an older Training without the stat exports).
bool SubPageHasRows(int which) { return (which == kSubPlayerStats || which == kSubBossKi) && PstAvailable(); }
template <class Add> void SubAddOpenRow(Add&& add, int which) { if (SubPageHasRows(which)) add(kItSubOpenBase + which); }
// The rows of the open sub page. false = the current page is not a sub page.
template <class Add> bool SubAddPage(Add&& add) {
    const int p = g_uiPages.page;
    if (p == uPlayerStats) { PstAddPlayerStatRows(add); return true; }
    if (p == uBossKi) { PstAddBossRows(add); return true; }
    return false;
}
bool SubOpenChange(int item, int dir) {
    if (!IsSubOpenItem(item)) return false;
    if (dir) return true;  // the open row has no value
    const SubPageDef& s = kSubPages[item - kItSubOpenBase];
    EnterPage(s.page);
    Log("Training menu: %s page opened (TASK #137249)", s.label);
    return true;
}
bool SubOpenRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    if (!IsSubOpenItem(item)) return false;
    snprintf(buf, n, "%s %s   A: open", mk, kSubPages[item - kItSubOpenBase].label);
    *color = sel ? cWhite : cGray;
    return true;
}
const char* SubOpenFooter(int item) { return IsSubOpenItem(item) ? kSubPages[item - kItSubOpenBase].foot : nullptr; }
const char* SubPageTitle(int page) { return page == uPlayerStats ? kSubPages[kSubPlayerStats].title : page == uBossKi ? kSubPages[kSubBossKi].title : nullptr; }
// Section header on a sub page: its feature name.
const char* SubPageGroup(int page, int item) {
    (void)item;
    if (page == uPlayerStats) return "Player stats (Training / spawned Boss Matches)";
    if (page == uBossKi) return "Boss settings (see each setting for mode)";
    return nullptr;
}

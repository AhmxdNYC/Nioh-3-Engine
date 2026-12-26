// tr_sub_pages.h - the feature sub pages of Training's tabs (TASK #137249, human #137196): Player > Player stats and Boss X >
// Health and Ki > Boss Ki. Moved from bossrush/one/menu/sub_pages_menu.h.
// MENU RULE (human #137196): a feature with 3 or more settings gets its own page, opened by one 'Feature   A: open' row with Back.
// Included by menu/training_pages.cpp after practice_stats_menu.h. Same page ids, row ids, labels, titles and footers as before.
#pragma once

constexpr int uPlayerStats = 961, uBossKi = 962;
constexpr int kItSubOpenBase = 0xF1000;  // + SubPageId
enum SubPageId { kSubPlayerStats, kSubBossKi, kSubN };
struct SubPageDef { int page; const char* label; const char* title; const char* foot; };
const SubPageDef kSubPages[kSubN] = {
    {uPlayerStats, "Player stats", "Player stats",
     "Infinite Ki, ninjutsu and soul cores, Arts Proficiency, your damage, Ki damage and speed. Most rows count against every boss the mods bring (Boss Practice, Boss Rush, Roguelike); each row says where."},
    {uBossKi, "Boss Ki", "Boss Ki",
     "Boss Ki drain, one-hit Ki break, hold Ki break, Ki floor and the Ki log, for all bosses in Boss Practice. Damage, speed and the Dark Realm for the whole fight: Boss Practice > Fight options."},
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
    if (page == uPlayerStats) return item == kItPstBase + PS_PLAYER_INF_SOUL ? "Everywhere" : item == kItPstBase + PS_AP_FULL || item == kItPstBase + PS_AP_HOLD ? "Boss Practice only" : "Against bosses the mods bring";
    if (page == uBossKi) return item == kItPstDarkNow ? "This fight" : "Boss Practice only";
    return nullptr;
}

// sub_pages_menu.h - feature sub pages of the mod menu (TASK #137249, human #137196).
// MENU RULE (human #137196): a feature with 3 or more settings gets its own 'Feature' page, opened by one 'Feature   A: open' row
// with Back. A page never lists 3+ rows of one feature flat under a header. tests/sub_pages_offline.py enforces it.
// Included inside the rematch UI namespace after practice_stats_menu.h.
#pragma once

// 2.0.28 (user): no Style meter (960) or Extra weapon slots (970) page here: those settings live only in the Style Meter and Extra
// Weapons tabs (their manifests + their page.StyleMeter / page.ExtraWeapons providers). Boss Rematch hosts no other mod's settings.
// F-tr: Player stats (961) and Boss damage and Ki (962) moved to Training's own tabs (training/menu/tr_sub_pages.h).
// S25: no Soul cores page (963) either: Soul Cores draws its own tab (Nioh3SoulCores.dll, page.SoulCores).
// Boss Rematch has no sub pages today; the hooks below stay so a Boss Rematch feature that grows 3+ rows gets one the same way.
constexpr int kItSubOpenBase = 0xF1000;  // + sub page index (0xF1000: no other range uses it)
constexpr int kSubN = 0;
bool IsSubOpenItem(int item) { (void)item; return false; }
bool IsSubPage(int page) { (void)page; return false; }
template <class Add> void SubAddOpenRow(Add&& add, int which) { (void)add; (void)which; }
// The rows of the open sub page. false = the current page is not a sub page.
template <class Add> bool SubAddPage(Add&& add) { (void)add; return false; }
bool SubOpenChange(int item, int dir) { (void)item; (void)dir; return false; }
bool SubOpenRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    (void)item; (void)sel; (void)mk; (void)buf; (void)n; (void)color;
    return false;
}
const char* SubOpenFooter(int item) { (void)item; return nullptr; }
const char* SubPageTitle(int page) { (void)page; return nullptr; }
const char* SubPageGroup(int page, int item) { (void)page; (void)item; return nullptr; }

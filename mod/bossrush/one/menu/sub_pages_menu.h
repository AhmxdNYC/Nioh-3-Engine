// sub_pages_menu.h - feature sub pages of the mod menu (TASK #137249, human #137196).
// MENU RULE (human #137196): a feature with 3 or more settings gets its own 'Feature' page, opened by one 'Feature   A: open' row
// with Back. A page never lists 3+ rows of one feature flat under a header. tests/sub_pages_offline.py enforces it.
// Included by rm_menu_rows.cpp inside the rematch namespace, after Bosses().
#pragma once

// 2.0.28 (user): no Style meter (960) or Extra weapon slots (970) page here: those settings live only in the Style Meter and Extra
// Weapons tabs (their manifests + their page.StyleMeter / page.ExtraWeapons providers). Boss Rematch hosts no other mod's settings.
// Page ids 961 and 962 are retired.
// S25: no Soul cores page (963) either: Soul Cores draws its own tab (Nioh3SoulCores.dll, page.SoulCores).
// One sub page: the shared "Fight options" (common/fight_options.h), the same values as in Boss Practice, Boss Rush and Roguelike's Boss run.
fightopt::Set FightSet() { return {Bosses(), BrTripsKeepGear(), &BrTripsKeepGearSet, false, false}; }
bool IsSubOpenItem(int item) { return item == fightopt::kItOpen; }
bool IsSubPage(int page) { return page == fightopt::kPage; }
// The rows of the open sub page. false = the current page is not a sub page.
template <class Add> bool SubAddPage(Add&& add) {
    if (!IsSubPage(Pages().page)) return false;
    fightopt::Rows(FightSet(), add);
    return true;
}
bool SubRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    bool dim;
    if (!fightopt::Text(FightSet(), item, mk, buf, n, &dim)) return false;
    *color = sel ? cWhite : dim ? cDim : cGray;
    return true;
}
const char* SubFooter(int item) { return fightopt::Help(item); }
const char* SubPageTitle(int page) { return IsSubPage(page) ? fightopt::kTitle : nullptr; }
const char* SubPageGroup(int page, int item) { (void)page; return fightopt::Group(FightSet(), item); }

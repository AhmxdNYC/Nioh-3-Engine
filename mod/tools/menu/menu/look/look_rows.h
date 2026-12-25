// look_rows.h - what the new menu look adds to the row model: is it on, the Menu page row that picks the look, and the Mods page
// groups (closed at first). Included by items.h; the picture itself is look_draw.h. Classic look = none of this is used.
#pragma once
#include "view_calc.h"

// clicks on rows of other mods' pages: host_click.h
namespace hostclick {
rowmark::List g_hitRows;       // the rows the hit boxes on screen belong to (kHitHostRow ids are their Mark::id)
uint32_t g_hitPage = 0;        // and their page (look::PageKey)
int Rows(rowmark::List& out);
bool Click(int id, int act);
bool Step();
void Stop();
}  // namespace hostclick

namespace look {
// Present thread only.
bool g_active = false;                      // this session draws the new look (the MenuUi tool is there, works, and the player wants it)
std::vector<std::string> g_openGroups;      // Mods page groups the player opened (this game session)
constexpr const char* kSettingsGroup = "Mod settings";

inline bool Active() { return g_active; }

// The panel's height and up / down place: the new look has its own values and defaults, so the text menu keeps what the player set.
struct Place { int* v; int def, lo, hi; };
inline Place HeightPlace() { return g_active ? Place{&g_cfg.lookHeightPct, 88, 50, 96} : Place{&g_cfg.panelHeightPct, 66, 50, 90}; }
inline Place PosYPlace() { return g_active ? Place{&g_cfg.lookPosY, 50, 0, 100} : Place{&g_cfg.panelPosY, 0, 0, 100}; }

struct Group {
    std::string name;
    std::vector<int> rows;  // the menu row ids inside
    int on = 0, warn = 0, mods = 0;
    bool open = false;
    bool settings = false;  // links to the mods' own tabs, no switches
};
inline bool ModWarns(int i, std::string* why) {
    if (i >= (int)modtabs::g_on.size() || !modtabs::g_on[i]) return false;
    if (LiveNotLoaded(i)) { if (why) *why = "Not loaded"; return true; }
    const std::string need = modtabs::NeedOff(i);
    if (need.empty()) return false;
    if (why) *why = "Needs " + need;
    return true;
}
// The Mods page in the order it always had, one group per section title; the links to the mods' own pages come last.
inline std::vector<Group> Groups() {
    std::vector<Group> g;
    auto at = [&](const std::string& name) -> Group& {
        for (Group& x : g) if (x.name == name) return x;
        g.push_back(Group{});
        g.back().name = name;
        return g.back();
    };
    for (int i = 0; i < (int)modtabs::g_names.size() && i < kModsOnMax; ++i) {
        const char* n = modtabs::GroupOf(i);
        Group& x = at(!n[0] || !_stricmp(n, "Installed Mods") ? "Other mods" : n);
        AddModRows(i, [&](int id) { x.rows.push_back(id); });
        ++x.mods;
        x.on += i >= (int)modtabs::g_on.size() || modtabs::g_on[i];
        x.warn += ModWarns(i, nullptr);
    }
    for (int i = 0; i < modtabs::TabCount() && i < kModTabMax; ++i)
        if (ModTabOn(i)) { Group& x = at(kSettingsGroup); x.settings = true; x.rows.push_back(kModTabFirst + i); }
    if ((int)g.size() > kModsGroupMax) g.resize(kModsGroupMax);
    for (Group& x : g)
        for (const std::string& o : g_openGroups) x.open |= o == x.name;
    return g;
}
template <class Add>
void AddModsRows(Add&& add) {
    const std::vector<Group> g = Groups();
    for (int i = 0; i < (int)g.size(); ++i) {
        add(kModsGroupFirst + i);
        if (g[i].open) for (int id : g[i].rows) add(id);
    }
}
inline bool IsGroupRow(int id) { return id >= kModsGroupFirst && id < kModsGroupFirst + kModsGroupMax; }

// A: open / close, Right: open, Left: close. The Menu page row: next look.
void Refresh(const char* why);  // look_draw.h
bool Showing();                 // look_draw.h: the picture is on screen
bool RowSeen();                 // look_draw.h: the selected row is on screen, so a press may act on it
inline uint32_t PageKey();      // look_model.h
bool DragMouse(float mx, float my, bool click, bool down, ULONGLONG t);  // look_drag.h
void DragEnd();                                                          // look_drag.h
inline bool Change(int id, int dir) {
    if (id == kMenuLookRow) {
        g_cfg.look = g_cfg.look ? 0 : 1;
        g_dirty = true;
        MLOG("Menu look -> %s", g_cfg.look ? "Classic" : "New");
        Refresh("look setting");
        return true;
    }
    if (!IsGroupRow(id)) return false;
    const std::vector<Group> g = Groups();
    const int i = id - kModsGroupFirst;
    if (i >= (int)g.size()) return true;
    const bool want = dir == 0 ? !g[i].open : dir > 0;
    for (size_t k = 0; k < g_openGroups.size(); ++k)
        if (g_openGroups[k] == g[i].name) { g_openGroups.erase(g_openGroups.begin() + (ptrdiff_t)k); break; }
    if (want) g_openGroups.push_back(g[i].name);
    return true;
}

inline bool Explain(int id, char (&what)[320], char (&effect)[320]) {
    if (id == kMenuLookRow) {
        snprintf(what, sizeof what, "How this menu is drawn: the new look, or the plain text menu from before. Every page and setting is the same in both.");
        snprintf(effect, sizeof effect, "%s", g_cfg.look || g_active ? "Applies now. Saved when the menu closes."
                                              : "The new look is not available this session, so the text menu is shown.");
        return true;
    }
    if (!IsGroupRow(id)) return false;
    const std::vector<Group> g = Groups();
    const int i = id - kModsGroupFirst;
    const bool settings = i < (int)g.size() && g[i].settings;
    snprintf(what, sizeof what, "%s", settings ? "Links to each mod's own settings. The same pages are on the left." : "A opens or closes this group. Each mod inside has its own switch.");
    snprintf(effect, sizeof effect, "%s", settings ? "" : modtabs::g_note[0] ? modtabs::g_note : "The same switches as in Mod Forge. A mod that is not loaded starts with the next launch.");
    return true;
}
}  // namespace look

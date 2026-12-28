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

void SetGroupFeatures(const char* group, bool on);  // actions.h: sync Menu's own [Feature] switches with All mods / section toggles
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
    std::vector<int> rows;        // the menu row ids inside
    std::vector<int> modIndices;  // indices into modtabs::g_names belonging to this section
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
        x.modIndices.push_back(i);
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
    bool anyMods = false;
    for (const Group& x : g) if (!x.settings && x.mods > 0) { anyMods = true; break; }
    if (anyMods) add(kModsAllRow);
    for (int i = 0; i < (int)g.size(); ++i) {
        if (g[i].settings) {
            add(kModsGroupFirst + i);
            if (g[i].open) for (int id : g[i].rows) add(id);
            continue;
        }
        // Straight always-open list: multi-mod sections have a section toggle header, then every mod switch directly underneath
        if (g[i].mods >= 2) add(kModsGroupFirst + i);
        for (int k : g[i].modIndices) if (k < kModsOnMax) add(kModsOnFirst + k);
    }
}
inline bool IsGroupRow(int id) { return id >= kModsGroupFirst && id < kModsGroupFirst + kModsGroupMax; }
inline bool IsGroupToggleRow(int id) { return id >= kModsGroupToggleFirst && id < kModsGroupToggleFirst + kModsGroupMax; }

// Turn every mod across all sections off (when any mod is on) or all back on (when all are off). dir: -1 off, +1 on, 0 toggle.
inline void ToggleAllMods(int dir) {
    if (modtabs::g_on.size() != modtabs::g_names.size()) modtabs::ReadOn();
    const int total = (int)modtabs::g_names.size();
    if (!total) return;
    int on = 0;
    for (int i = 0; i < total; ++i) on += i >= (int)modtabs::g_on.size() || modtabs::g_on[i];
    const bool wantOn = dir > 0 || (dir == 0 && on == 0);
    int changed = 0, needRestart = 0;
    for (int i = 0; i < total; ++i) {
        const modtabs::Toggled t = modtabs::ToggleOn(i, wantOn ? 1 : -1);
        if (!t.names.empty()) ++changed;
        if (!modstate::Applies(modtabs::FactsOf(i), wantOn)) ++needRestart;
    }
    SetGroupFeatures(nullptr, wantOn);
    CoreModsChanged();
    if (!changed)
        snprintf(modtabs::g_note, sizeof modtabs::g_note, "All mods are already %s.", wantOn ? "on" : "off");
    else if (!needRestart)
        snprintf(modtabs::g_note, sizeof modtabs::g_note, "All %d mods are %s now. Saved (same switch as Mod Forge).", total, wantOn ? "on" : "off");
    else
        snprintf(modtabs::g_note, sizeof modtabs::g_note, "All %d mods switched %s. Restart the game to apply non-live mods.", total, wantOn ? "on" : "off");
}

// Turn every mod in Mods section i off (when any mod in it is on) or all on (when all are off). dir: -1 off, +1 on, 0 toggle.
inline void ToggleGroup(int i, int dir) {
    const std::vector<Group> g = Groups();
    if (i < 0 || i >= (int)g.size() || g[i].settings || g[i].modIndices.empty()) return;
    if (modtabs::g_on.size() != modtabs::g_names.size()) modtabs::ReadOn();
    const bool wantOn = dir > 0 || (dir == 0 && g[i].on == 0);
    std::string wait;
    int changed = 0;
    for (int k : g[i].modIndices) {
        const modtabs::Toggled t = modtabs::ToggleOn(k, wantOn ? 1 : -1);
        if (!t.names.empty()) ++changed;
        if (!modstate::Applies(modtabs::FactsOf(k), wantOn))
            wait += (wait.empty() ? "" : ", ") + std::string(modtabs::Disp(k));
    }
    SetGroupFeatures(g[i].name.c_str(), wantOn);
    CoreModsChanged();
    const char* sec = g[i].name.c_str();
    if (!changed)
        snprintf(modtabs::g_note, sizeof modtabs::g_note, "%s is already %s.", sec, wantOn ? "on" : "off");
    else if (wait.empty())
        snprintf(modtabs::g_note, sizeof modtabs::g_note, "%s: all %d mods are %s now. Saved (same switch as Mod Forge).", sec, g[i].mods, wantOn ? "on" : "off");
    else
        snprintf(modtabs::g_note, sizeof modtabs::g_note, "%s: all %d mods switched %s. Restart the game to apply to: %s.", sec, g[i].mods, wantOn ? "on" : "off", wait.c_str());
}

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
    if (id == kModsAllRow) {
        ToggleAllMods(dir);
        return true;
    }
    if (IsGroupToggleRow(id)) {
        ToggleGroup(id - kModsGroupToggleFirst, dir);
        return true;
    }
    if (!IsGroupRow(id)) return false;
    const std::vector<Group> g = Groups();
    const int i = id - kModsGroupFirst;
    if (i >= (int)g.size()) return true;
    if (!g[i].settings) {
        ToggleGroup(i, dir);
        return true;
    }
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
    if (id == kModsAllRow) {
        snprintf(what, sizeof what, "Turns every mod across all sections off or back on in one click.");
        snprintf(effect, sizeof effect, "%s", modtabs::g_note[0] ? modtabs::g_note : "The same switches as in Mod Forge. Non-live mods apply on next launch.");
        return true;
    }
    if (IsGroupToggleRow(id)) {
        const std::vector<Group> g = Groups();
        const int i = id - kModsGroupToggleFirst;
        const char* sec = i < (int)g.size() ? g[i].name.c_str() : "this section";
        snprintf(what, sizeof what, "Turns every mod in %s on or off at once.", sec);
        snprintf(effect, sizeof effect, "%s", modtabs::g_note[0] ? modtabs::g_note : "The same switches as in Mod Forge. Mods that are not live-toggle apply on next launch.");
        return true;
    }
    if (!IsGroupRow(id)) return false;
    const std::vector<Group> g = Groups();
    const int i = id - kModsGroupFirst;
    const bool settings = i < (int)g.size() && g[i].settings;
    snprintf(what, sizeof what, "%s", settings ? "Links to each mod's own settings. The same pages are on the left." : "Turns every mod in this section on or off at once.");
    snprintf(effect, sizeof effect, "%s", settings ? "" : modtabs::g_note[0] ? modtabs::g_note : "The same switches as in Mod Forge. A mod that is not loaded starts with the next launch.");
    return true;
}
}  // namespace look

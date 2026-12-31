// look_rows.h - what the new menu look adds to the row model: is it on, the Menu page row that picks the look, the Mods page
// accordion card deck (search, filter, sort, inline expand/collapse), and Help dialog state. Included by items.h.
// Classic look ([Menu] Look = Classic) = none of this is used.
#pragma once
#include "view_calc.h"
#include "card_filter_calc.h"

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
// Present thread only (except g_searchLock / g_searchBuf / g_onModsPage shared with message thread).
bool g_active = false;                      // this session draws the new look (the MenuUi tool is there, works, and the player wants it)
std::vector<std::string> g_openGroups;      // Mods page groups (legacy helper)
constexpr const char* kSettingsGroup = "Mod settings";
constexpr int kInlineRowMax = 12;           // inline rows shown directly under an expanded mod card before "Open full settings"
int g_expandedMod = -1;                     // single expanded mod index on pModsList (-1 = all cards collapsed)
int g_expandedTab = -1;                     // modtabs::g_tabs index loaded into g_modTab for g_expandedMod
int g_filterMode = cardfilter::kFilterAll;  // 0 = All, 1 = Active, 2 = Inactive
int g_sortMode = cardfilter::kSortDefault;  // 0 = Default, 1 = A-Z, 2 = Active first
std::string g_catFilter;                    // "" = all categories, else active category filter name
bool g_helpDialog = false;                  // Start / F1 controls & help modal dialog
char g_toastBuf[160] = "";
ULONGLONG g_toastUntil = 0;

// Thread-safe inline search state (message thread writes via OnKeyMessage; Present thread reads)
SRWLOCK g_searchLock = SRWLOCK_INIT;
char g_searchBuf[65] = "";
int g_searchLen = 0;
volatile LONG g_onModsPage = 0;             // mirrored by OnPresentImpl for safe cross-thread read in OnKeyMessage

inline bool Active() { return g_active; }

inline std::string SearchText() {
    char copy[sizeof g_searchBuf];
    AcquireSRWLockShared(&g_searchLock);
    memcpy(copy, g_searchBuf, sizeof copy);
    ReleaseSRWLockShared(&g_searchLock);
    return copy;
}
inline void SetSearch(const char* s) {
    AcquireSRWLockExclusive(&g_searchLock);
    g_searchLen = 0;
    if (s) {
        for (const char* p = s; *p && g_searchLen < 64; ++p)
            if ((unsigned char)*p >= 32 && (unsigned char)*p < 127) g_searchBuf[g_searchLen++] = *p;
    }
    g_searchBuf[g_searchLen] = 0;
    ReleaseSRWLockExclusive(&g_searchLock);
}
inline void SearchFocus(bool on) { InterlockedExchange(&g_searchFocus, on ? 1 : 0); }
inline void SetToast(const char* s, ULONGLONG now) {
    snprintf(g_toastBuf, sizeof g_toastBuf, "%s", s ? s : "");
    g_toastUntil = s && s[0] ? now + 2600 : 0;
}
inline const char* ActiveToast(ULONGLONG now) { return g_toastBuf[0] && now < g_toastUntil ? g_toastBuf : ""; }

// Window message thread (SwallowMessage): inline keyboard search capture + Tab / F1 / R / '/' / Ctrl+F shortcuts.
inline bool OnKeyMessage(const tagMSG* m) {
    if (!m) return false;
    const UINT msg = m->message;
    if (g_searchFocus) {
        if (msg == WM_CHAR) {
            const unsigned c = (unsigned)m->wParam;
            if (c >= 32 && c < 127) {
                AcquireSRWLockExclusive(&g_searchLock);
                if (g_searchLen < 64) { g_searchBuf[g_searchLen++] = (char)c; g_searchBuf[g_searchLen] = 0; }
                ReleaseSRWLockExclusive(&g_searchLock);
            }
            return true;
        }
        if (msg == WM_KEYUP || msg == WM_SYSKEYUP) return true;
        if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) {
            const UINT vk = (UINT)m->wParam;
            if (vk == VK_ESCAPE) {
                InterlockedExchange64(&g_searchExitUntil, (LONG64)(GetTickCount64() + 220));
                InterlockedExchange(&g_searchFocus, 0);
                InterlockedOr(&g_keyLatch, (LONG)K_ESC);
                InterlockedOr(&g_extraKeyAct, EK_SEARCH_EXIT);
                return true;
            }
            if (vk == VK_RETURN || vk == VK_DOWN) {
                InterlockedExchange64(&g_searchExitUntil, (LONG64)(GetTickCount64() + 220));
                InterlockedExchange(&g_searchFocus, 0);
                InterlockedOr(&g_keyLatch, (LONG)(vk == VK_RETURN ? (K_ENTER | K_NPENTER) : K_DOWN));
                InterlockedOr(&g_extraKeyAct, EK_SEARCH_EXIT);
                return true;
            }
            if (vk == VK_BACK) {
                AcquireSRWLockExclusive(&g_searchLock);
                if (g_searchLen > 0) g_searchBuf[--g_searchLen] = 0;
                ReleaseSRWLockExclusive(&g_searchLock);
                return true;
            }
            TranslateMessage(reinterpret_cast<const MSG*>(m));
            return true;
        }
        return false;
    }
    if (msg != WM_KEYDOWN && msg != WM_SYSKEYDOWN && msg != WM_KEYUP && msg != WM_SYSKEYUP) return false;
    const UINT vk = (UINT)m->wParam;
    const bool down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
    const bool repeat = (m->lParam & (1LL << 30)) != 0;
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    if (vk == VK_TAB) { if (down && !repeat) InterlockedOr(&g_extraKeyAct, EK_EXPAND); return true; }
    if (vk == VK_F1 && g_cfg.vk != VK_F1) { if (down && !repeat) InterlockedOr(&g_extraKeyAct, EK_HELP); return true; }
    if (vk == 'R' && !ctrl) { if (down && !repeat) InterlockedOr(&g_extraKeyAct, EK_RESET); return true; }
    if (g_onModsPage && ((vk == VK_OEM_2 && !shift) || (vk == 'F' && ctrl))) {
        if (down && !repeat) { InterlockedExchange(&g_searchFocus, 1); InterlockedOr(&g_extraKeyAct, EK_SEARCH); }
        return true;
    }
    return false;
}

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
    bool settings = false;  // kept for structural compatibility (no duplicate settings group in v4)
};
inline bool ModWarns(int i, std::string* why) {
    if (i >= (int)modtabs::g_on.size() || !modtabs::g_on[i]) return false;
    if (LiveNotLoaded(i)) { if (why) *why = "Not loaded"; return true; }
    const std::string need = modtabs::NeedOff(i);
    if (need.empty()) return false;
    if (why) *why = "Needs " + need;
    return true;
}
inline std::string ModSectionName(int i) {
    const char* n = modtabs::GroupOf(i);
    return !n[0] || !_stricmp(n, pagedata::kLoose) ? "Other mods" : n;
}
// The Mods page categories in manifest order (no duplicate "Mod settings" folder: every mod expands inline or opens from its card/tab).
inline std::vector<Group> Groups() {
    std::vector<Group> g;
    auto at = [&](const std::string& name) -> Group& {
        for (Group& x : g) if (x.name == name) return x;
        g.push_back(Group{});
        g.back().name = name;
        return g.back();
    };
    for (int i = 0; i < (int)modtabs::g_names.size() && i < kModsOnMax; ++i) {
        Group& x = at(ModSectionName(i));
        AddModRows(i, [&](int id) { x.rows.push_back(id); });
        x.modIndices.push_back(i);
        ++x.mods;
        x.on += i >= (int)modtabs::g_on.size() || modtabs::g_on[i];
        x.warn += ModWarns(i, nullptr);
    }
    if ((int)g.size() > kModsGroupMax) g.resize(kModsGroupMax);
    for (Group& x : g)
        for (const std::string& o : g_openGroups) x.open |= o == x.name;
    return g;
}

// Inline accordion helpers: find a mod's hosted pages and section rows (for mods without manifest [Row]s).
inline std::vector<int> ModHostedPages(int modIdx) {
    std::vector<int> out;
    if (modIdx < 0 || modIdx >= (int)modtabs::g_names.size()) return out;
    const std::string& name = modtabs::g_names[(size_t)modIdx];
    for (const auto& p : modtabs::g_data.pages)
        if (HostedSlot(p.row) >= 0 && HostedModLoaded(p.row) && p.p.in.empty() && !_stricmp(p.mod.c_str(), name.c_str()))
            out.push_back(p.row);
    return out;
}
inline std::vector<int> ModSectionRows(int modIdx, bool selectable, int cap) {
    std::vector<int> out;
    if (modIdx < 0 || modIdx >= (int)modtabs::g_names.size()) return out;
    const std::string& name = modtabs::g_names[(size_t)modIdx];
    for (int s = 0; s < secs::g_slots && (int)out.size() < cap; ++s) {
        const char* m = secs::ModOf(s);
        if (!m || _stricmp(m, name.c_str()) != 0 || !secs::On(s)) continue;
        for (const seccalc::Item& it : secs::g_cache[s].rows) {
            if (selectable && !seccalc::Selectable(it.r.v2)) continue;
            const int rid = seccalc::RowId(kSectionRowFirst, s, it.seat);
            if (rid >= 0) out.push_back(rid);
            if ((int)out.size() >= cap) break;
        }
    }
    return out;
}
inline bool CanExpandMod(int modIdx) {
    if (modIdx < 0 || modIdx >= (int)modtabs::g_names.size()) return false;
    if (!modtabs::TabsOfMod(modtabs::g_names[(size_t)modIdx]).empty()) return true;
    if (!ModHostedPages(modIdx).empty()) return true;
    return !ModSectionRows(modIdx, true, 1).empty();
}
inline void CollapseMod() { g_expandedMod = -1; g_expandedTab = -1; }
inline void ToggleExpandMod(int modIdx) {
    if (modIdx < 0 || modIdx >= (int)modtabs::g_names.size() || !CanExpandMod(modIdx)) return;
    if (g_expandedMod == modIdx) { CollapseMod(); return; }
    g_expandedMod = modIdx;
    g_expandedTab = -1;
    const std::vector<int> tabs = modtabs::TabsOfMod(modtabs::g_names[(size_t)modIdx]);
    if (!tabs.empty()) {
        g_expandedTab = tabs[0];
        g_modTab = tabs[0];
        modtabs::ReadVals(g_modTab);
    }
}
inline bool IsModsUnfiltered() {
    return SearchText().empty() && g_filterMode == cardfilter::kFilterAll && g_sortMode == cardfilter::kSortDefault && g_catFilter.empty();
}
inline std::string ModSettingLabels(int modIdx) {
    if (modIdx < 0 || modIdx >= (int)modtabs::g_names.size()) return "";
    const std::string& name = modtabs::g_names[(size_t)modIdx];
    std::string out;
    auto push = [&](const std::string& s) {
        if (s.empty() || out.size() > 2048) return;
        if (!out.empty()) out.push_back('|');
        out += s;
    };
    for (int ti : modtabs::TabsOfMod(name))
        for (const auto& r : modtabs::g_tabs[ti].m.rows) push(r.label);
    for (const auto& p : modtabs::g_data.pages)
        if (!_stricmp(p.mod.c_str(), name.c_str())) { push(p.p.label); push(p.p.note); }
    for (int s = 0; s < secs::g_slots; ++s) {
        const char* m = secs::ModOf(s);
        if (!m || _stricmp(m, name.c_str()) != 0 || !secs::On(s)) continue;
        for (const seccalc::Item& it : secs::g_cache[s].rows) push(it.r.v2.label);
    }
    for (const auto& hm : modtabs::g_hotkeyMods)
        if (!_stricmp(hm.name.c_str(), name.c_str()))
            for (const auto& hk : hm.keys) push(hk.label);
    return out;
}
inline std::vector<int> FilteredModIndices() {
    std::vector<cardfilter::CardItem> items;
    const int total = std::min((int)modtabs::g_names.size(), kModsOnMax);
    items.reserve((size_t)total);
    const std::string q = SearchText();
    for (int i = 0; i < total; ++i) {
        cardfilter::CardItem c;
        c.index = i;
        c.active = i >= (int)modtabs::g_on.size() || modtabs::g_on[(size_t)i] != 0;
        c.groupRank = i < (int)modtabs::g_mods.size() ? modtabs::g_mods[(size_t)i].groupRank : modtabs::kOwnGroupsLast;
        c.title = modtabs::Disp(i);
        c.subtitle = modtabs::DescOf(i);
        c.category = ModSectionName(i);
        if (!q.empty()) c.settingLabels = ModSettingLabels(i);
        items.push_back(std::move(c));
    }
    return cardfilter::FilterAndSort(items, q, g_filterMode, g_sortMode, g_catFilter);
}
inline void SetFilter(int mode, ULONGLONG now) {
    g_filterMode = std::clamp(mode, 0, 2);
    SetToast((std::string("Filter: ") + cardfilter::FilterLabel(g_filterMode)).c_str(), now);
}
inline void CycleSort(ULONGLONG now) {
    g_sortMode = cardfilter::NextSortMode(g_sortMode);
    SetToast((std::string("Sort: ") + cardfilter::SortLabel(g_sortMode)).c_str(), now);
}
inline void CycleCatFilter(ULONGLONG now) {
    const std::vector<Group> g = Groups();
    if (g.empty()) { g_catFilter.clear(); return; }
    if (g_catFilter.empty()) {
        g_catFilter = g[0].name;
    } else {
        size_t idx = g.size();
        for (size_t i = 0; i < g.size(); ++i) if (cardfilter::EqualsCI(g[i].name, g_catFilter)) { idx = i; break; }
        g_catFilter = (idx + 1 < g.size()) ? g[idx + 1].name : "";
    }
    SetToast((std::string("Category: ") + (g_catFilter.empty() ? "All" : g_catFilter)).c_str(), now);
}

template <class Add>
void AddModsRows(Add&& add, bool selectable = false) {
    const std::vector<int> vis = FilteredModIndices();
    if (g_expandedMod >= 0 && std::find(vis.begin(), vis.end(), g_expandedMod) == vis.end()) CollapseMod();
    if (g_expandedMod >= 0 && g_expandedTab >= 0 && g_expandedTab < modtabs::TabCount()) {
        g_modTab = g_expandedTab;
        if (resetrows::g_stale.exchange(false) || modtabs::g_vals.size() != modtabs::g_tabs[g_expandedTab].m.rows.size())
            modtabs::ReadVals(g_modTab);
    }
    if (IsModsUnfiltered() && !vis.empty()) add(kModsAllRow);
    for (int mi : vis) {
        if (mi < 0 || mi >= kModsOnMax) continue;
        add(kModsOnFirst + mi);
        if (mi != g_expandedMod) continue;
        const std::vector<int> tabs = modtabs::TabsOfMod(modtabs::g_names[(size_t)mi]);
        const std::vector<int> hosted = ModHostedPages(mi);
        if (!tabs.empty()) {
            const int ti = tabs[0];
            g_modTab = ti;
            int emitted = 0;
            bool hasMore = false;
            const auto& rows = modtabs::g_tabs[ti].m.rows;
            for (int r = 0; r < (int)rows.size() && r < kModItemMax; ++r) {
                if ((selectable && modtabs::IsAutoHeader(ti, r)) || !colorrow::Listed(kModItemFirst + r)) continue;
                if (emitted < kInlineRowMax) { add(kModItemFirst + r); ++emitted; }
                else { hasMore = true; break; }
            }
            if (ModTabProvider(ti) != nullptr) add(kModPageRow);
            if (hasMore) add(kModTabFirst + ti);
            for (size_t k = 1; k < tabs.size(); ++k) add(kModTabFirst + tabs[k]);
        }
        for (int hrow : hosted) add(hrow);
        if (tabs.empty() && hosted.empty()) {
            const std::vector<int> srows = ModSectionRows(mi, selectable, kInlineRowMax + 1);
            const int lim = std::min((int)srows.size(), kInlineRowMax);
            for (int k = 0; k < lim; ++k) add(srows[(size_t)k]);
            if ((int)srows.size() > kInlineRowMax) {
                const std::string cat = modtabs::GroupOf(mi);
                for (const auto& p : modtabs::g_data.pages)
                    if (p.row && p.p.in.empty() && modtabs::OwnRow(p.row) && pagedata::Same(p.p.category, cat)) { add(p.row); break; }
            }
        }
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
    snprintf(what, sizeof what, "%s", settings ? "Links to each mod's own settings." : "Turns every mod in this section on or off at once.");
    snprintf(effect, sizeof effect, "%s", settings ? "" : modtabs::g_note[0] ? modtabs::g_note : "The same switches as in Mod Forge. A mod that is not loaded starts with the next launch.");
    return true;
}
}  // namespace look

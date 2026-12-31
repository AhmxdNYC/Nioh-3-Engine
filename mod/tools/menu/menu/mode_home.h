// mode_home.h - what is under each heading: the pages of the mods, the tabs of their rows and the menu's own pages, in the order their
// manifests say (page_data_calc.h); and a heading's front page (menu.Front): one line per page, and a switch per mod. Nothing here knows a mod.
// On a front page the pages with the same Fold= stand in a part that opens and closes. A mod that is off says so there; one that is not
// installed is not listed. A second page of the same mod has no switch of its own. Included by items.h.
#pragma once

inline bool g_modeSwitchHead = true;  // the header above the first switch of this drawing (draw.h)

namespace modehome {
struct Entry {
    std::string mod;    // [Mods] key, "" = a page of the menu itself, or a tab without a mod of ours
    std::string name, note, help, fold;
    std::string with;   // the page whose mod it belongs to (no switch of its own), "" = its own
    int dest = 0;       // the row that opens it, 0 = not now (off, not installed or not loaded)
    int order = 0;
};
enum State { kMissing, kOff, kRestart, kOpen };  // kRestart: switched on, starts with the next launch
inline bool g_foldOpen[kFoldMax] = {true, true, true, true, true, true, true, true};

inline bool OwnPageThere(int row) { return row != kPageRow + pOvHud || HideHudSettingRow() >= 0; }

// Everything under a heading, in its order: pages mods draw themselves, then tabs of rows, then the menu's own pages where the numbers are the
// same. With the pages that are not there now (dest 0).
template <class F>
void EachPage(const std::string& group, F&& f) {
    modtabs::Ensure();
    std::vector<Entry> v;
    const auto put = [&](const pagedata::Page& p, int dest) {
        Entry e;
        if (_stricmp(p.mod.c_str(), kOwnName)) e.mod = p.mod;
        e.name = p.p.label; e.note = p.p.note; e.help = p.p.help; e.fold = p.p.fold; e.order = p.p.order; e.dest = dest;
        v.push_back(e);
    };
    const auto& pages = modtabs::g_data.pages;
    const auto here = [&](const pagedata::Page& p) { return pagedata::Same(p.p.category, group) && p.p.in.empty(); };
    for (const auto& p : pages) if (HostedSlot(p.row) >= 0 && here(p)) put(p, HostedModLoaded(p.row) ? p.row : 0);
    for (int i = 0; i < modtabs::TabCount() && i < kModTabMax; ++i) {
        const modtabs::Tab& t = modtabs::g_tabs[i];
        if (!pagedata::Same(modtabs::TabGroupName(i), group)) continue;
        const pagedata::Page* said = nullptr;
        for (const auto& p : pages) if (p.p.svc.empty() && !_stricmp(p.mod.c_str(), t.m.name.c_str())) said = &p;
        const int dest = ModTabOn(i) ? kModTabFirst + i : 0;
        if (said) { put(*said, dest); continue; }
        Entry e;
        if (!t.autoTab && !t.chartTab) e.mod = t.m.name;
        e.name = ModTabTitle(i); e.note = t.m.desc; e.help = t.m.desc; e.order = t.order; e.dest = dest;
        v.push_back(e);
    }
    for (const auto& p : pages) if (modtabs::OwnRow(p.row) && here(p) && OwnPageThere(p.row)) put(p, p.row);
    std::stable_sort(v.begin(), v.end(), [](const Entry& a, const Entry& b) { return a.order < b.order; });
    for (size_t i = 0; i < v.size(); ++i)
        for (size_t k = 0; k < i; ++k)
            if (!v[i].mod.empty() && v[k].mod == v[i].mod && v[k].with.empty()) { v[i].with = v[k].name; break; }
    for (const Entry& e : v) f(e);
}
// The headings that no list has, in the order of the alphabet of the mods' tabs: as they come.
inline std::vector<std::string> OtherGroups() {
    modtabs::Ensure();
    std::vector<std::string> v;
    const auto add = [&](const std::string& name) {
        if (modtabs::g_data.Listed(name)) return;
        for (const auto& o : v) if (pagedata::Same(o, name)) return;
        v.push_back(name);
    };
    for (const auto& p : modtabs::g_data.pages) if (p.row && p.p.in.empty()) add(p.p.category);
    for (int i = 0; i < modtabs::TabCount() && i < kModTabMax; ++i) add(modtabs::TabGroupName(i));
    return v;
}

// ---- the front page ----
inline const std::string& FrontGroup() {  // the heading that has one
    static const std::string none;
    const pagedata::Page* p = modtabs::PageOfRow(kModeHomeRow);
    return p ? p->p.category : none;
}
inline bool HasFront(const char* group) { return pagedata::Same(FrontGroup(), group); }
// Its entries, as of the last look (a few times per picture): the row ids are places in this list, which changes only with the manifests.
inline const std::vector<Entry>& Modes() {
    static std::vector<Entry> v;
    v.clear();
    modtabs::Ensure();  // before the name of the heading is taken from what it reads
    EachPage(FrontGroup(), [&](const Entry& e) { if (!modtabs::OwnRow(e.dest) && (int)v.size() < kModeIds) v.push_back(e); });
    return v;
}
inline Entry At(int m) { const auto& v = Modes(); return m >= 0 && m < (int)v.size() ? v[(size_t)m] : Entry{}; }
inline std::vector<std::string> Folds(const std::vector<Entry>& v) {  // in the order they come
    std::vector<std::string> f;
    for (const Entry& e : v) {
        bool there = e.fold.empty() || (int)f.size() >= kFoldMax;
        for (const auto& o : f) there = there || pagedata::Same(o, e.fold);
        if (!there) f.push_back(e.fold);
    }
    return f;
}
inline int FoldOf(const std::vector<Entry>& v, const std::string& name) {
    if (name.empty()) return -1;
    const auto f = Folds(v);
    for (size_t i = 0; i < f.size(); ++i) if (pagedata::Same(f[i], name)) return (int)i;
    return -1;
}
inline int IndexIn(int id, int first) { return id >= first && id < first + kModeIds ? id - first : -1; }
inline int FoldIndex(int id) { return id >= kModeFoldRow && id < kModeFoldRow + kFoldMax ? id - kModeFoldRow : -1; }
inline std::string FoldName(int f) { const auto v = Folds(Modes()); return f >= 0 && f < (int)v.size() ? v[(size_t)f] : ""; }
inline bool OutsideFold(int id) { const int m = IndexIn(id, kModeFirst); return g_pages.page == pModeHome && (m < 0 || At(m).fold.empty()); }

inline int ModRow(const Entry& e) {  // its place in the Mods page list (modtabs::g_names), -1 = none
    for (int i = 0; i < (int)modtabs::g_names.size(); ++i)
        if (!e.mod.empty() && !_stricmp(modtabs::g_names[i].c_str(), e.mod.c_str())) return i;
    return -1;
}
inline bool SwitchOn(const Entry& e) {
    const int i = ModRow(e);
    return i >= 0 && (i >= (int)modtabs::g_on.size() || modtabs::g_on[i]);
}
inline State Of(const Entry& e) {
    if (e.dest) return kOpen;
    if (!modtabs::InstalledHere(e.mod.c_str()) || ModRow(e) < 0) return kMissing;
    return SwitchOn(e) ? kRestart : kOff;
}
inline bool NeedsRestart(const Entry& e) {  // the switch and what runs now differ, and only a restart brings them together
    const int i = ModRow(e);
    return i >= 0 && Of(e) != kMissing && !modstate::Applies(modtabs::FactsOf(i), SwitchOn(e));
}
// what to do about a page that is not open
inline std::string NotOpenText(const Entry& e, const char* off) {
    if (Of(e) == kRestart) return "It starts with the next launch: restart the game.";
    return !e.with.empty() ? "It comes with " + e.with + ": turn that on with its switch below." : std::string(off);
}
inline const char* ValueText(const Entry& e) {
    const State s = Of(e);
    return s == kOpen ? "A: open" : s == kRestart ? "Restart the game" : "Switched off";
}
inline std::string SwitchHead() { return FrontGroup() + " on or off"; }
template <class Add>
void AddRows(Add&& add) {
    const std::vector<Entry> v = Modes();
    bool head[kFoldMax] = {};
    for (int m = 0; m < (int)v.size(); ++m) {
        if (Of(v[m]) == kMissing) continue;
        const int f = FoldOf(v, v[m].fold);
        if (f >= 0 && !head[f]) { head[f] = true; add(kModeFoldRow + f); }
        if (f < 0 || g_foldOpen[f]) add(kModeFirst + m);
    }
    for (int m = 0; m < (int)v.size(); ++m) if (Of(v[m]) != kMissing && v[m].with.empty() && ModRow(v[m]) >= 0) add(kModeSwitchFirst + m);
}
inline bool Explain(int id, char (&what)[320], char (&effect)[320]) {
    if (const int f = FoldIndex(id); f >= 0) {
        const std::string name = FoldName(f);
        std::vector<std::string> in;
        for (const Entry& e : Modes()) if (pagedata::Same(e.fold, name) && Of(e) != kMissing) in.push_back(e.name);
        std::string list;
        for (size_t i = 0; i < in.size(); ++i) list += (i == 0 ? "" : i + 1 == in.size() ? " and " : ", ") + in[i];
        snprintf(what, sizeof what, "%s: %s.", name.c_str(), list.c_str());
        snprintf(effect, sizeof effect, "A opens or folds this part of the list.");
        return true;
    }
    if (const int m = IndexIn(id, kModeFirst); m >= 0) {
        const Entry e = At(m);
        snprintf(what, sizeof what, "%s", e.help.c_str());
        snprintf(effect, sizeof effect, "%s", Of(e) == kOpen ? "A opens it. B comes back here." : NotOpenText(e, "It is off. Turn it on with its switch below.").c_str());
        return true;
    }
    if (const int m = IndexIn(id, kModeSwitchFirst); m >= 0) {
        const Entry e = At(m);
        snprintf(what, sizeof what, "Turn %s on or off. The others stay as they are.", e.name.c_str());
        snprintf(effect, sizeof effect, "%s", modtabs::g_note[0] ? modtabs::g_note
                 : NeedsRestart(e) ? "Restart the game to apply." : modtabs::LiveToggle(ModRow(e)) ? "Applies now, no restart needed." : "Needs a game restart to apply.");
        return true;
    }
    return false;
}
}  // namespace modehome

// page_data_calc.h - which headings, tabs and pages the menu has, from the manifests alone (n3manifest.h Groups=, TextGroups=, OldGroups=,
// HudParts=, Codes= and [Row] Type=page). No name of a mod or of a heading stands in the menu's code (tests/test_no_mod_names.py): a new mod under
// a new heading appears by its own manifest. Mod Forge reads the same keys (launcher/forge-core/ModCatalog.cs, ModGroups).
// Pure: no Windows calls (tests/page_data_test.cpp). Filled in by modtabs.h.
#pragma once
#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include "../../../shared/n3manifest.h"

namespace pagedata {

constexpr const char* kLoose = "Installed Mods";  // a mod that says no heading
constexpr int kCfgGroupMax = 32;  // max ini section pages under pConfig (from manifest ConfigGroups=)

inline bool Same(const std::string& a, const std::string& b) {  // asked often: nothing is copied
    const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; };
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) if (low(a[i]) != low(b[i])) return false;
    return true;
}

struct Group { std::string name, tab; };  // the heading, and its tab's name ("heading|name")
struct Page {
    n3m::Page p;
    std::string mod, disp, ini;  // of the mod whose manifest it is in
    int row = 0;                 // the menu's row id (modtabs.h)
};
struct Data {
    std::vector<Group> groups, text, cfgGroups;              // Groups=, TextGroups=, ConfigGroups=; "*" = every other heading
    std::vector<std::pair<std::string, std::string>> old, oldTabs, groupIcons;  // OldGroups=, OldTabs=, GroupIcons=
    std::vector<std::pair<std::string, std::string>> keeps;         // [Feature] + ResetKeeps=: Section, Key
    std::vector<Page> pages;
    std::vector<n3m::Code> codes;
    std::vector<std::string> hudParts;

    bool Kept(const std::string& sec, const std::string& key) const {
        for (const auto& k : keeps) if (Same(k.first, sec) && Same(k.second, key)) return true;
        return false;
    }
    int CfgGroupIndex(const std::string& sec) const {
        for (size_t i = 0; i < cfgGroups.size(); ++i) if (Same(cfgGroups[i].name, sec)) return (int)i;
        return -1;
    }

    // The name a heading (or a tab) has now.
    std::string Now(const std::string& name) const {
        for (const auto& o : old) if (Same(o.first, name)) return o.second;
        return name;
    }
    const std::vector<Group>& List(bool plain) const { return plain && !text.empty() ? text : groups; }
    // Its place in the list; every heading that is in nobody's list has the place of "*".
    int Rank(const std::string& name, bool plain = false) const {
        const std::vector<Group>& l = List(plain);
        const std::string now = Now(name);
        int star = (int)l.size();
        for (int i = 0; i < (int)l.size(); ++i) {
            if (Same(l[i].name, now)) return i;
            if (l[i].name == "*") star = i;
        }
        return star;
    }
    bool Listed(const std::string& name) const {
        const int r = Rank(name);
        return r < (int)groups.size() && groups[r].name != "*";
    }
    // After "*": the menu's own tabs at the end.
    bool AtEnd(const std::string& name) const { return Listed(name) && Rank(name) > Rank("*"); }
    std::string TabOf(const std::string& name) const {
        const int r = Rank(name);
        return Listed(name) ? groups[r].tab : Now(name);
    }
    // A tab the menu ends with, after the others (menu/look): Hotkeys, the menu's own settings.
    bool TabAtEnd(const std::string& tab) const {
        for (const Group& g : groups) if (Same(g.tab, tab)) return AtEnd(g.name);
        return false;
    }
    std::string IconOfTab(const std::string& tab) const {
        for (const auto& gi : groupIcons)
            if (Same(gi.first, tab) || Same(TabOf(gi.first), tab)) return gi.second;
        return "";
    }
    std::vector<std::pair<std::string, std::string>> Renamed() const {  // for the player's saved tab order
        auto v = oldTabs;  // these say how the tabs were called where a heading had several of them
        for (const auto& o : old) {
            bool said = false;
            for (const auto& t : oldTabs) said = said || Same(t.second, o.second);
            if (!said) v.push_back(o);
        }
        return v;
    }
};

inline std::vector<Group> Split(const std::vector<std::string>& v) {
    std::vector<Group> out;
    for (const std::string& s : v) {
        const auto f = n3m::Fields(s);
        out.push_back({f[0], f.size() > 1 && !f[1].empty() ? f[1] : f[0]});
    }
    return out;
}
inline bool Whole(const std::vector<std::string>& v) { return std::find(v.begin(), v.end(), "*") != v.end(); }
// Another mod's list: a heading that is not there yet comes after the one before it, else before the one after it, else among the others.
inline void Merge(std::vector<Group>& base, const std::vector<Group>& more) {
    const auto at = [&](const std::string& name) { for (size_t i = 0; i < base.size(); ++i) if (Same(base[i].name, name)) return (int)i; return -1; };
    for (size_t i = 0; i < more.size(); ++i) {
        if (at(more[i].name) >= 0) continue;
        int to = i ? at(more[i - 1].name) + 1 : 0;
        for (size_t k = i + 1; !to && k < more.size(); ++k) if (const int n = at(more[k].name); n >= 0) { to = n; break; }
        if (!to) { to = at("*"); if (to < 0) to = (int)base.size(); }
        base.insert(base.begin() + to, more[i]);
    }
}

template <class Manifests>  // of n3m::Manifest
inline Data From(const Manifests& all) {
    Data d;
    for (const n3m::Manifest& m : all) {  // the whole list first
        if (d.groups.empty() && Whole(m.groups)) d.groups = Split(m.groups);
        if (d.text.empty() && Whole(m.textGroups)) d.text = Split(m.textGroups);
        if (d.hudParts.empty()) d.hudParts = m.hudParts;
        if (d.cfgGroups.empty() && !m.configGroups.empty()) d.cfgGroups = Split(m.configGroups);
    }
    auto addKeep = [&](const std::string& sec, const std::string& key) {
        if (sec.empty() || key.empty() || d.Kept(sec, key)) return;
        d.keeps.push_back({sec, key});
    };
    for (const n3m::Manifest& m : all) {
        if (!m.groups.empty() && !Whole(m.groups)) {
            Merge(d.groups, Split(m.groups));
            if (!d.text.empty()) Merge(d.text, Split(m.groups));
        }
        for (const auto& o : m.oldGroups) d.old.push_back(o);
        for (const auto& o : m.oldTabs) d.oldTabs.push_back(o);
        for (const auto& gi : m.groupIcons) d.groupIcons.push_back(gi);
        for (const auto& f : m.features) addKeep(f.section, f.key);
        for (const auto& k : m.resetKeeps) addKeep(k.first, k.second);
        for (const n3m::Code& c : m.codes) d.codes.push_back(c);
        for (const n3m::Page& p : m.pages) {
            Page g;
            g.p = p; g.mod = m.name; g.disp = m.display.empty() ? m.name : m.display; g.ini = m.ini;
            if (g.p.category.empty()) g.p.category = m.category.empty() ? kLoose : m.category;
            d.pages.push_back(g);
        }
    }
    for (Page& g : d.pages) g.p.category = d.Now(g.p.category);
    return d;
}
// A mod may have its own on/off switch (the one of the Mods page) on the page of another mod as well: Key=switch.X with In=page.<that mod>.
inline bool SwitchOn(const Page& p, const std::string& mod) { return p.p.svc.rfind("switch.", 0) == 0 && !mod.empty() && Same(p.p.in, "page." + mod); }
// The heading of a mod: if its own top-level page ([Row] Type=page, no In=) declares a Category=, use that so its
// Mods-tab section can never disagree with the sidebar tab its page lives under; otherwise [Mod] Category= or kLoose.
inline std::string GroupOfMod(const Data& d, const n3m::Manifest& m) {
    for (const n3m::Page& p : m.pages) if (!p.category.empty() && p.in.empty()) return d.Now(p.category);
    if (!m.category.empty()) return d.Now(m.category);
    for (const n3m::Page& p : m.pages) if (!p.category.empty()) return d.Now(p.category);
    return kLoose;
}

}  // namespace pagedata

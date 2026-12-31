// Mod combos: optional bonuses two mods give when both are on (not a need: that is Requires=, n3requires.h). Pure C++17, no
// Windows calls, so tests/combos_test.cpp checks it offline. Used by the loader (one INFO line per combo that is live this
// launch) and the in-game menu (a small line under the mod's Mods page row and at the top of its own tab).
//
// One source of truth: a mod declares a combo with Combo=Partner|text in its manifest.ini (n3manifest.h). Built-in modules that
// ship no manifest.ini declare theirs in Builtin() below. mod/n3engine/tests/test_mod_combos.py keeps this list, Mod Forge's copies
// (launcher/shrine/ModDeps.cs BuiltInCombos, linux/shrine_lib.py BUILTIN_COMBOS) and the shipped manifests in step.
//
// Shown on both mods' rows (each names the other). The rule, the same in Mod Forge (Windows + Linux) and in game:
//   partner not installed -> hidden;  installed but off -> dim, "turn on <partner>";  installed and on -> lit.
#pragma once
#include <string>
#include <vector>
#include "n3manifest.h"

namespace n3combo {

struct BuiltinCombo { const char* mod; const char* partner; const char* text; };
// Modules without a manifest.ini, as {"Mod", "Partner", "text"}, before the end marker. Boss Rematch + Training: Boss Rematch's 'Train in this arena' / '
// Train here' rows on a Boss Match and its Return gate's 'Active bosses' / 'Summon a boss here' jumps to Training's tab (F-tr) are listed only while both are on. Either one alone works in full; nothing names the other mod.
inline const BuiltinCombo* Builtin(int* n) {
    static const BuiltinCombo k[] = {
        // (2.0.28 audit #8: Boss Rematch ships a manifest.ini now; its Training combo is Combo= there)
        {nullptr, nullptr, nullptr},  // end marker (keeps the array non-empty)
    };
    *n = (int)(sizeof k / sizeof k[0]) - 1;
    return k;
}

struct Combo {
    std::string mod, partner, text;
};

inline bool Same(const std::string& a, const std::string& b) { return n3m::Lower(a) == n3m::Lower(b); }

// Every combo: the manifests' Combo= lines (first manifest of a name wins), then the built-in list for names with no manifest.
inline std::vector<Combo> Table(const std::vector<n3m::Found>& found) {
    std::vector<Combo> t;
    std::vector<std::string> named;
    for (const auto& f : found) {
        bool seen = false;
        for (const auto& n : named) seen = seen || Same(n, f.m.name);
        if (seen) continue;
        named.push_back(f.m.name);
        for (const auto& c : f.m.combos) t.push_back({f.m.name, c.partner, c.text});
    }
    int n = 0;
    const BuiltinCombo* b = Builtin(&n);
    for (int i = 0; i < n; ++i) {
        bool hasManifest = false;
        for (const auto& x : named) hasManifest = hasManifest || Same(x, b[i].mod);
        if (!hasManifest) t.push_back({b[i].mod, b[i].partner, b[i].text});  // a manifest for that name is the truth
    }
    return t;
}

// "SoulCores" -> "Soul Cores": the name of a mod that is not here, so its manifest cannot say how it is written
inline std::string Spaced(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        const bool up = s[i] >= 'A' && s[i] <= 'Z';
        const bool before = i && s[i - 1] >= 'a' && s[i - 1] <= 'z', after = i && i + 1 < s.size() && s[i + 1] >= 'a' && s[i + 1] <= 'z';
        if (up && (before || after)) out += ' ';
        out += s[i];
    }
    return out;
}

// What the player can switch: one entry per two mods (in Core, service "combos"), with the names people see. Two lines between the same two
// mods, whichever of them says so, are one switch; their texts are joined.
struct Pair {
    std::string mod, partner, modShown, partnerShown, text;
};
inline std::vector<Pair> Pairs(const std::vector<n3m::Found>& found) {
    const auto shown = [&](const std::string& name) {
        for (const auto& f : found) if (Same(f.m.name, name) && !f.m.display.empty()) return f.m.display;
        return Spaced(name);
    };
    std::vector<Pair> out;
    for (const auto& c : Table(found)) {
        Pair* at = nullptr;
        for (auto& p : out) if ((Same(p.mod, c.mod) && Same(p.partner, c.partner)) || (Same(p.mod, c.partner) && Same(p.partner, c.mod))) at = &p;
        if (at) at->text += "; " + c.text;
        else out.push_back({c.mod, c.partner, shown(c.mod), shown(c.partner), c.text});
    }
    return out;
}

// What the player can set for a pair, besides on and off: the ForCombo= rows of the manifests. The first toggle of a pair is its own switch;
// any other toggle is a choice of Off and On. `at` = whose ini it is in (index into found).
struct Setting {
    int at;
    n3m::Row row;
    bool isSwitch;
};
inline std::vector<Setting> Settings(const std::vector<n3m::Found>& found, const Pair& p) {
    std::vector<Setting> out;
    bool sw = false;
    for (size_t i = 0; i < found.size(); ++i) {
        const n3m::Manifest& m = found[i].m;
        bool seen = false;
        for (size_t k = 0; k < i; ++k) seen = seen || Same(found[k].m.name, m.name);  // the first manifest of a name wins, as in Table
        if (seen) continue;
        for (const auto& r : m.comboRows) {
            if (!((Same(m.name, p.mod) && Same(r.forCombo, p.partner)) || (Same(m.name, p.partner) && Same(r.forCombo, p.mod)))) continue;
            Setting s{(int)i, r, r.type == n3m::kToggle && !sw};
            sw = sw || s.isSwitch;
            if (r.type == n3m::kToggle && !s.isSwitch) { s.row.type = n3m::kList; s.row.items = {"Off", "On"}; }
            out.push_back(s);
        }
    }
    return out;
}

// The combos one mod's row shows: the ones it declares and the ones that name it, each with the other mod. In table order.
struct Line {
    std::string other;  // the other mod's Name
    std::string text;
};
inline std::vector<Line> LinesFor(const std::vector<Combo>& t, const std::string& name) {
    std::vector<Line> out;
    for (const auto& c : t) {
        if (Same(c.mod, name)) out.push_back({c.partner, c.text});
        else if (Same(c.partner, name)) out.push_back({c.mod, c.text});
    }
    return out;
}

enum State { kHidden = 0, kDim = 1, kLit = 2 };
// partner not installed: hidden; installed + off: dim; installed + on (for the next start, or running): lit.
inline State StateOf(bool otherInstalled, bool otherOn) { return !otherInstalled ? kHidden : otherOn ? kLit : kDim; }

// The line people read. Long (Mod Forge): "With Boss Rematch: style rank ... (turn on Boss Rematch)" when dim.
// Compact (in-game menu, 72 columns): dim says "Turn on Boss Rematch: ..." instead, so the line is no longer than the lit one.
inline std::string Format(const std::string& otherShown, const std::string& text, State s, bool compact) {
    if (s == kHidden) return std::string();
    if (compact) return (s == kLit ? "With " : "Turn on ") + otherShown + ": " + text;
    return "With " + otherShown + ": " + text + (s == kDim ? " (turn on " + otherShown + ")" : "");
}

}  // namespace n3combo

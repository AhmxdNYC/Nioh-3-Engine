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

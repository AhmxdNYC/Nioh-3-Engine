// Mod dependencies (report #304): which mods need another mod loaded to do anything. Pure C++17, no Windows calls, so
// tests/requires_test.cpp checks it offline. Used by the loader (a WARN when a mod loads without what it needs) and by the
// in-game Mods page (turning a mod on turns on what it needs; turning a needed mod off turns off what needs it).
//
// One source of truth: a mod declares what it needs with Requires= in its manifest.ini (n3manifest.h). Built-in modules that
// ship no manifest.ini declare it in Builtin() below instead. mod/n3engine/tests/test_mod_requires.py keeps this list, Mod Forge's copies
// (launcher/shrine/ModDeps.cs BuiltInRequires, linux/shrine_lib.py BUILTIN_REQUIRES) and the shipped manifests in step, and
// checks that every required name is a real module.
#pragma once
#include <string>
#include <utility>
#include <vector>
#include "n3manifest.h"

namespace n3req {

struct BuiltinReq { const char* name; const char* needs; };
// Modules without a manifest.ini that need another mod. Empty since 2.0.28: Enemy AI and Boss Insert work with Training off
// (the Combat, Bosses and Summon tools) and ship their own manifest.ini. Add {"Name", "Needs"} rows here; n stays the row count.
inline const BuiltinReq* Builtin(int* n) {
    static const BuiltinReq k[] = {
        {nullptr, nullptr},
    };
    *n = 0;
    return k;
}

struct Dep {
    std::string name;
    std::vector<std::string> needs;
};

inline bool Same(const std::string& a, const std::string& b) { return n3m::Lower(a) == n3m::Lower(b); }
inline bool Has(const std::vector<std::string>& v, const std::string& s) {
    for (const auto& x : v) if (Same(x, s)) return true;
    return false;
}

// The table: every manifest that declares Requires=, then the built-in list for names that have no manifest.
inline std::vector<Dep> Table(const std::vector<n3m::Found>& found) {
    std::vector<Dep> t;
    std::vector<std::string> named;
    for (const auto& f : found) {
        named.push_back(f.m.name);
        if (f.m.needs.empty()) continue;
        bool dup = false;
        for (const auto& d : t) dup = dup || Same(d.name, f.m.name);
        if (!dup) t.push_back({f.m.name, f.m.needs});
    }
    int n = 0;
    const BuiltinReq* b = Builtin(&n);
    for (int i = 0; i < n; ++i) {
        if (Has(named, b[i].name)) continue;  // a manifest for that name is the truth, even when it lists nothing
        bool found2 = false;
        for (auto& d : t)
            if (Same(d.name, b[i].name)) { found2 = true; if (!Has(d.needs, b[i].needs)) d.needs.push_back(b[i].needs); }
        if (!found2) t.push_back({b[i].name, {b[i].needs}});
    }
    return t;
}

inline const std::vector<std::string>* NeedsOf(const std::vector<Dep>& t, const std::string& name) {
    for (const auto& d : t) if (Same(d.name, name)) return &d.needs;
    return nullptr;
}

// Every mod in `on` that needs a name missing from `on`: (mod, missing name), in `on` order.
inline std::vector<std::pair<std::string, std::string>> Unmet(const std::vector<Dep>& t, const std::vector<std::string>& on) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& m : on)
        if (const auto* nd = NeedsOf(t, m))
            for (const auto& r : *nd)
                if (!Has(on, r)) out.push_back({m, r});
    return out;
}

// Turning `name` on: the mods it needs (and what they need) that are not in `on`, nearest first.
inline std::vector<std::string> ToTurnOn(const std::vector<Dep>& t, const std::string& name, const std::vector<std::string>& on) {
    std::vector<std::string> out, todo{name}, seen{name};
    for (size_t i = 0; i < todo.size() && i < 64; ++i)
        if (const auto* nd = NeedsOf(t, todo[i]))
            for (const auto& r : *nd) {
                if (Has(seen, r)) continue;
                seen.push_back(r);
                todo.push_back(r);
                if (!Has(on, r)) out.push_back(r);
            }
    return out;
}

// Turning `name` off: the mods in `on` that need it (directly or through another mod in `on`).
inline std::vector<std::string> ToTurnOff(const std::vector<Dep>& t, const std::string& name, const std::vector<std::string>& on) {
    std::vector<std::string> out, todo{name};
    for (size_t i = 0; i < todo.size() && i < 64; ++i)
        for (const auto& m : on) {
            if (Same(m, name) || Has(out, m)) continue;
            const auto* nd = NeedsOf(t, m);
            if (nd && Has(*nd, todo[i])) { out.push_back(m); todo.push_back(m); }
        }
    return out;
}

}  // namespace n3req

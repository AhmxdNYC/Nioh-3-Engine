// other_mods.h - reads ../other_mods.inc (built into the DLL): mods by other people whose shortcuts the Hotkeys page lists, and our own old files.
#pragma once
#include <string>
#include <utility>
#include <vector>
#include "../../../shared/n3manifest.h"  // Trim, Lower, Fields

namespace othermods {
struct Key { std::string section, key, def, label, kind; };
struct Mod {
    std::string name, stem, help;
    std::vector<std::string> files, inis;
    std::pair<std::string, std::string> on;
    Key with;
    bool noIni = false;
    std::vector<Key> keys;
};
struct Data { std::vector<Mod> mods; std::vector<std::string> old; };

inline Data Parse(const std::string& text) {
    Data d;
    Mod* m = nullptr;
    const auto dot = [](const std::string& s) {
        const size_t at = s.find('.');
        return at == std::string::npos ? std::make_pair(std::string(), s) : std::make_pair(s.substr(0, at), s.substr(at + 1));
    };
    const auto key = [&](const std::string& v) {
        std::vector<std::string> f = n3m::Fields(v);
        f.resize(4);
        const auto at = dot(f[0]);
        return Key{at.first, at.second, f[1], f[2], f[3]};
    };
    for (size_t i = 0; i < text.size();) {
        const size_t e = (std::min)(text.size(), text.find('\n', i));
        const std::string ln = n3m::Trim(text.substr(i, e - i));
        i = e + 1;
        if (ln.empty() || ln[0] == ';') continue;
        if (ln[0] == '[') {
            m = nullptr;
            if (ln == "[Mod]") { d.mods.emplace_back(); m = &d.mods.back(); }
            continue;
        }
        const size_t eq = ln.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = ln.substr(0, eq), v = ln.substr(eq + 1);
        if (!m) { if (k == "Files") d.old = n3m::Fields(v); continue; }
        if (k == "Name") m->name = v;
        else if (k == "Stem") m->stem = v;
        else if (k == "Help") m->help = v;
        else if (k == "Files") m->files = n3m::Fields(v);
        else if (k == "Ini") m->inis = n3m::Fields(v);
        else if (k == "On") m->on = dot(v);
        else if (k == "NoIni") m->noIni = v == "1";
        else if (k == "With") m->with = key(v);
        else if (k == "Key") m->keys.push_back(key(v));
    }
    return d;
}
inline const Data& All() {
    static const Data d = Parse(
#include "../other_mods.inc"
    );
    return d;
}
}  // namespace othermods

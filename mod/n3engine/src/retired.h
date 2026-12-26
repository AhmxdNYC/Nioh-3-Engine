// retired.h - mods of ours that are part of another mod now. Used by the loader at every start, before it reads the switches:
//   - its folder is not a mod any more: a DLL an old update left there is never loaded (loader.cpp drops the manifest)
//   - once, marked in Nioh3Engine.ini [Moved]: its switch and its line on the Mod Combos page go into the other mod's. On stays on: whoever had the
//     old mod on has it after the update too, inside the new one. Both off stays off.
// Its settings files are the new mod's business (bossrush/match_carry.h). Test: tests/retired_test.cpp (temp files).
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <vector>
#include "../../shared/n3combo_calc.h"

namespace n3retired {

struct Mod { const wchar_t* was; const wchar_t* now; const wchar_t* shown; const wchar_t* dll; };
inline constexpr Mod kList[] = {{L"BossRematch", L"BossRush", L"Boss Match", L"Nioh3BossRematch"}};

inline std::string Ascii(const wchar_t* w) { std::string s; for (; *w; ++w) s += (char)*w; return s; }
inline std::string Low(const wchar_t* w) { return n3m::Lower(Ascii(w)); }
inline const Mod* Find(const std::string& name) {
    for (const Mod& m : kList) if (n3m::Lower(name) == Low(m.was)) return &m;
    return nullptr;
}
inline std::wstring Wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }  // names are ASCII (n3manifest.h)
inline std::wstring Value(const std::wstring& ini, const wchar_t* sec, const std::wstring& key) {
    wchar_t v[32];
    GetPrivateProfileStringW(sec, key.c_str(), L"", v, 32, ini.c_str());
    return v;
}
inline bool Off(const std::wstring& v) { return !v.empty() && _wtoi(v.c_str()) == 0; }
// The key of two mods in Nioh3ModCombos.ini (modcombos/mc_calc.h McKey)
inline std::wstring ComboKey(const std::string& a, const std::string& b) {
    return n3m::Lower(a) <= n3m::Lower(b) ? Wide(a + "+" + b) : Wide(b + "+" + a);
}
// The bonuses of the old mod with others: a pair both had is one switch now. A choice of Off and On in it is what the old pair's own switch became.
template <class IniOf>
void FoldCombos(const Mod& m, const std::vector<n3m::Found>& found, const std::wstring& combosIni, IniOf iniOf) {
    const std::string now = Low(m.now);
    for (const auto& p : n3combo::Pairs(found)) {
        const bool first = n3m::Lower(p.mod) == now;
        if (!first && n3m::Lower(p.partner) != now) continue;
        const std::string other = first ? p.partner : p.mod;
        const std::wstring oldKey = ComboKey(other, Ascii(m.was)), newKey = ComboKey(p.mod, p.partner);
        const bool oldOff = Off(Value(combosIni, L"Combos", oldKey));
        for (const auto& s : n3combo::Settings(found, p)) {
            if (s.isSwitch || s.row.type != n3m::kList || s.row.items != std::vector<std::string>{"Off", "On"}) continue;
            const std::wstring ini = iniOf(found[(size_t)s.at]), sec = Wide(s.row.section), key = Wide(s.row.key);
            const std::wstring v = Value(ini, sec.c_str(), key);
            const bool on = !oldOff && (v.empty() ? s.row.def != 0 : !Off(v));
            if (oldOff && !Off(v)) WritePrivateProfileStringW(sec.c_str(), key.c_str(), L"0", ini.c_str());
            if (on && Off(Value(combosIni, L"Combos", newKey))) WritePrivateProfileStringW(L"Combos", newKey.c_str(), nullptr, combosIni.c_str());
        }
        WritePrivateProfileStringW(L"Combos", oldKey.c_str(), nullptr, combosIni.c_str());
    }
}
// true = the old mod was here and its switch is folded now. left = files of it are still in the game (its folder or its ini in the game folder)
template <class IniOf>
bool Fold(const Mod& m, const std::wstring& ini, bool left, const std::vector<n3m::Found>& found, const std::wstring& combosIni, IniOf iniOf, bool* turnedOn) {
    *turnedOn = false;
    const std::wstring old = Value(ini, L"Mods", m.was);
    if (old.empty() && !left) return false;
    const bool done = !Value(ini, L"Moved", m.was).empty();
    if (!done) {
        if (!Off(old) && Off(Value(ini, L"Mods", m.now))) {
            if (!WritePrivateProfileStringW(L"Mods", m.now, L"1", ini.c_str())) return false;  // tried again at the next start
            *turnedOn = true;
        }
        if (!combosIni.empty()) FoldCombos(m, found, combosIni, iniOf);
        if (!WritePrivateProfileStringW(L"Moved", m.was, L"1", ini.c_str())) return false;
    }
    if (!old.empty()) WritePrivateProfileStringW(L"Mods", m.was, nullptr, ini.c_str());  // an old Mod Forge or profile may write it again: it means nothing
    return !done;
}
}  // namespace n3retired

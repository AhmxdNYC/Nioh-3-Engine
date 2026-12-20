// 2.0.28: every side mod writes its own log (Nioh3<Mod>.log, N3_LOG_NAME in mod/common/mod_base.h) in the game root or in
// Mods\<Mod>\ / Performance\<Mod>\. Before that they all appended to Nioh3Training.log, the only name the in-game report
// read. Pure name rules here (tests/side_logs_test.cpp); reportsend.cpp enumerates the folders.
#pragma once
#include <cwchar>
#include <cwctype>
#include <string>
#include <vector>

namespace side_logs {

// Logs the report already reads by name (EngineFix ring/log, the roster mods, the loader): not side logs.
inline bool IsRosterOrCore(const wchar_t* name) {
    static const wchar_t* const kSkip[] = {L"Nioh3Engine.log", L"Nioh3EngineFix.log", L"Nioh3Training.log", L"Nioh3BossRematch.log",
                                           L"Nioh3CamKiProbe.log"};
    for (const wchar_t* s : kSkip)
        if (_wcsicmp(name, s) == 0) return true;
    return false;
}

// "Nioh3Jumpscare.log" yes; "Nioh3Jumpscare.old.log", "Nioh3EngineFix-prev.log", "nioh3fps.log" (third-party), roster logs no.
inline bool IsSideLogName(const wchar_t* name) {
    const size_t n = name ? wcslen(name) : 0;
    if (n < 10 || _wcsnicmp(name, L"Nioh3", 5) != 0 || !iswupper(name[5])) return false;
    if (_wcsicmp(name + n - 4, L".log") != 0) return false;
    if (n >= 8 && _wcsicmp(name + n - 8, L".old.log") == 0) return false;
    for (size_t i = 5; i + 4 < n; ++i)
        if (name[i] == L'-' || name[i] == L'.') return false;  // -prev, -heartbeat, .old
    return !IsRosterOrCore(name);
}

// "Nioh3Jumpscare.log" -> "Jumpscare" (the events "mod" field / key-line owner)
inline std::string SideLogMod(const wchar_t* name) {
    std::string out;
    for (const wchar_t* p = name + 5; *p && *p != L'.'; ++p) out += (*p < 128) ? (char)*p : '_';
    return out;
}

struct Found {
    std::wstring path, name;
    unsigned long long mtime;  // FILETIME as one number
};

// Newest first, one per file name (a stale root copy loses to the Mods\<Mod>\ one written later), at most maxN.
inline std::vector<Found> PickNewest(std::vector<Found> all, size_t maxN) {
    std::vector<Found> out;
    for (size_t i = 0; i < all.size(); ++i) {
        size_t best = i;
        for (size_t j = i + 1; j < all.size(); ++j)
            if (all[j].mtime > all[best].mtime) best = j;
        std::swap(all[i], all[best]);
        bool dup = false;
        for (const Found& f : out) dup = dup || _wcsicmp(f.name.c_str(), all[i].name.c_str()) == 0;
        if (!dup) out.push_back(all[i]);
        if (out.size() >= maxN) break;
    }
    return out;
}

}  // namespace side_logs

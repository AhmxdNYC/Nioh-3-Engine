// [Patches] keys missing from the user's ini read as the SHIPPED value (#155425, root cause #155410: install_mod.py keeps an
// updated user's old ini byte-for-byte and the code defaults were 0, so shipped-on fixes never reached upgraded installs).
// The one table is shipped_defaults::kEntries (menu_shipped_defaults.h, generated from the packaged Nioh3EngineFix.ini by
// tools/generate_menu_defaults.py; build.bat --check fails when it is stale). No per-key special cases anywhere else.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX  // included from files that use std::min/std::max (bkstats.cpp)
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdlib>
#include <cstring>
#include <string>
#include "menu_shipped_defaults.h"
#include "cpufix_flip_keys.h"  // kCpuFixMigrateKeys, generated from packaged-ini history (tools/generate_flip_keys.py)

namespace patchdef {

// Shipped [Patches] value for key (case-insensitive like GetPrivateProfileInt); fallback when the shipped ini has no such key.
inline int Shipped(const wchar_t* key, int fallback) {
    char k[64];
    size_t i = 0;
    for (; key && key[i] && i < sizeof(k) - 1; ++i) {
        if (key[i] > 127) return fallback;
        k[i] = (char)key[i];
    }
    if (!key || key[i]) return fallback;
    k[i] = 0;
    for (const auto& e : shipped_defaults::kEntries) {
        if (strcmp(e.section, "Patches") || _stricmp(e.key, k)) continue;
        char* end = nullptr;
        const long v = strtol(e.value, &end, 10);
        return end != e.value ? (int)v : fallback;
    }
    return fallback;
}

// Drop-in for GetPrivateProfileIntW(L"Patches", key, def, ini): a present key returns its value unchanged; a missing key
// returns the shipped value (def only when the shipped ini lacks the key too).
inline UINT PatchIniInt(const wchar_t* key, int def, const wchar_t* ini) {
    return GetPrivateProfileIntW(L"Patches", key, Shipped(key, def), ini);
}
// Same for helpers that take the section as a variable; other sections keep their def.
inline UINT SecIniInt(const wchar_t* sec, const wchar_t* key, int def, const wchar_t* ini) {
    return GetPrivateProfileIntW(sec, key, (sec && !_wcsicmp(sec, L"Patches")) ? Shipped(key, def) : def, ini);
}

// One-time versioned default (same pattern as DSDefaultV/LoadFixDefaultV): inis written by older versions carry an explicit 0
// for keys an older packaged ini shipped as 0 and the current one ships on (list = cpufix_flip_keys.h, rule #155562; keys that
// never shipped 0 keep the user's 0). Main PC ini #155410: AABB/J1/LK + 11 more = 0. Flip an explicit 0 to the shipped value once, then stamp
// CpuFixDefaultV = 1 so a later manual 0 sticks. Missing keys need no write (PatchIniInt reads the shipped value). The stamp is
// read raw (never through the table). Returns one "ini migrate: KEY 0->N" line per flipped key.
inline std::string MigrateCpuFixDefaults(const wchar_t* ini) {
    std::string note;
    if (!ini || (int)GetPrivateProfileIntW(L"Patches", L"CpuFixDefaultV", 0, ini) >= 1) return note;
    for (const wchar_t* k : kCpuFixMigrateKeys) {
        const int want = Shipped(k, 0);
        if (!want || (int)GetPrivateProfileIntW(L"Patches", k, -99999, ini) != 0) continue;
        const std::wstring v = std::to_wstring(want);
        WritePrivateProfileStringW(L"Patches", k, v.c_str(), ini);
        char b[96];
        snprintf(b, sizeof(b), "ini migrate: %ls 0->%d\n", k, want);
        note += b;
    }
    WritePrivateProfileStringW(L"Patches", L"CpuFixDefaultV", L"1", ini);
    return note;
}

}  // namespace patchdef

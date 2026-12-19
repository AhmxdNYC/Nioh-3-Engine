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

// #174048: one ini-migrate write + its log line. The line says FAILED (with GetLastError) when the write did not land, e.g. a
// read-only ini, so the log never claims a flip that did not happen.
inline std::string MigrateWrite(const wchar_t* sec, const wchar_t* key, const wchar_t* val, const wchar_t* ini) {
    char b[160];
    if (WritePrivateProfileStringW(sec, key, val, ini)) snprintf(b, sizeof(b), "ini migrate: %ls 0->%ls\n", key, val);
    else snprintf(b, sizeof(b), "ini migrate: %ls 0->%ls FAILED (ini not writable, error %lu)\n", key, val, GetLastError());
    return b;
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
        note += MigrateWrite(L"Patches", k, v.c_str(), ini);
    }
    WritePrivateProfileStringW(L"Patches", L"CpuFixDefaultV", L"1", ini);
    return note;
}

// human #188739 (v1.9.0): TG (experimental logic tick governor) is switched off once for everyone who has it on; it is linked
// to enemies dodging back at the 120 cap (GH #256, still under test). Shipped default stays 0. An explicit nonzero TG is set
// to 0 once and TGDefaultV = 1 is stamped, so a later manual TG = 1 sticks (same rule as FullRate120, human #177828).
// A missing key reads as the shipped 0 and needs no write. Returns one "ini migrate: TG N->0" line when it flips.
inline std::string MigrateTGOff(const wchar_t* ini) {
    std::string note;
    if (!ini || (int)GetPrivateProfileIntW(L"Patches", L"TGDefaultV", 0, ini) >= 1) return note;
    const int tg = (int)GetPrivateProfileIntW(L"Patches", L"TG", 0, ini);
    if (tg != 0) {
        char b[160];
        if (WritePrivateProfileStringW(L"Patches", L"TG", L"0", ini)) snprintf(b, sizeof(b), "ini migrate: TG %d->0 (GH #256, human #188739)\n", tg);
        else snprintf(b, sizeof(b), "ini migrate: TG %d->0 FAILED (ini not writable, error %lu)\n", tg, GetLastError());
        note = b;
    }
    WritePrivateProfileStringW(L"Patches", L"TGDefaultV", L"1", ini);
    return note;
}

// #169145 / #169134: R1, L1OnWine and FGOnWine shipped 0 and now ship -1 = auto by OS: on under Wine/Proton (they cut the
// CPU spins that take power from the GPU on the Ally with frame generation on), the old value 0 on Windows, so native
// Windows behaviour is unchanged. One table for LoadConfig and the offline test.
struct SpinCutKey {
    const wchar_t* key;
    int wineV, winV;
};
inline constexpr SpinCutKey kSpinCutKeys[] = {{L"R1", 1, 0}, {L"L1OnWine", 1, 0}, {L"FGOnWine", 1, 0}};
// What an ini value of -1 resolves to for key (wine = running under Wine/Proton); 0 for keys not in the table.
inline int SpinCutAuto(const wchar_t* key, bool wine) {
    for (const auto& k : kSpinCutKeys)
        if (!_wcsicmp(k.key, key)) return wine ? k.wineV : k.winV;
    return 0;
}
// Value LoadConfig uses: an explicit 0/1 as is, -1 (auto) by OS.
inline int SpinCutResolve(const wchar_t* key, int raw, bool wine) { return raw >= 0 ? raw : SpinCutAuto(key, wine); }

// One-time versioned default (same pattern as DSDefaultV): every older packaged ini shipped these three keys as 0, and
// install_mod.py keeps an upgraded user's ini, so an explicit 0 is the old shipped value. Flip it to -1 once and stamp
// SpinCutDefaultV = 1, so a later manual 0 sticks (generate_flip_keys.py lists the keys under kOlderMigrationKeys).
// Explicit 1s and missing keys (read as the shipped -1) are left alone. Returns one "ini migrate: KEY 0->-1" line per flip.
inline std::string MigrateSpinCutDefaults(const wchar_t* ini) {
    std::string note;
    if (!ini) return note;
    auto I = [&](const wchar_t* sec, const wchar_t* key, int def) { return (int)GetPrivateProfileIntW(sec, key, def, ini); };
    // explicit key literals in each write: generate_flip_keys.py reads them to keep these keys out of the CpuFix list
    if (I(L"Patches", L"SpinCutDefaultV", 0) < 1) {
        if (I(L"Patches", L"R1", -99999) == 0) note += MigrateWrite(L"Patches", L"R1", L"-1", ini);
        if (I(L"Patches", L"L1OnWine", -99999) == 0) note += MigrateWrite(L"Patches", L"L1OnWine", L"-1", ini);
        if (I(L"Patches", L"FGOnWine", -99999) == 0) note += MigrateWrite(L"Patches", L"FGOnWine", L"-1", ini);
        WritePrivateProfileStringW(L"Patches", L"SpinCutDefaultV", L"1", ini);
    }
    return note;
}

// #192866 (GH #237 device lost, no breadcrumbs): [Debug] Dred shipped 0 (off) up to v1.8.x and now ships 1 (DRED page-fault data
// only; 2 = + auto-breadcrumbs). install_mod.py keeps an upgraded user's ini, so its explicit Dred = 0 is the old shipped value:
// flip it to 1 once and stamp [Debug] DredDefaultV = 1, so a later manual 0 sticks. 1 / 2 and a missing key (read as 1) are left
// alone. Returns one "ini migrate: Dred 0->1" line per flip.
inline std::string MigrateDiagDefaults(const wchar_t* ini) {
    std::string note;
    if (!ini || (int)GetPrivateProfileIntW(L"Debug", L"DredDefaultV", 0, ini) >= 1) return note;
    if ((int)GetPrivateProfileIntW(L"Debug", L"Dred", -99999, ini) == 0) note += MigrateWrite(L"Debug", L"Dred", L"1", ini);
    WritePrivateProfileStringW(L"Debug", L"DredDefaultV", L"1", ini);
    return note;
}

// v2.0.16: [Patches] PL (boot pipeline library) shipped 0 and now ships 1. MigrateCpuFixDefaults never re-runs on an ini
// already stamped CpuFixDefaultV = 1, so an upgraded ini kept its explicit stale PL = 0 (the dllmain AS / C419 pitfall). Flip an
// explicit 0 to 1 once and stamp PLDefaultV = 1, so a later manual 0 sticks. On Proton / Wine PL stays off (psojournal refuses
// it there anyway): no flip, the stamp is still written so nothing changes later. A missing key reads as the shipped 1.
inline std::string MigratePLDefault(const wchar_t* ini, bool wine) {
    std::string note;
    if (!ini || (int)GetPrivateProfileIntW(L"Patches", L"PLDefaultV", 0, ini) >= 1) return note;
    if (!wine && (int)GetPrivateProfileIntW(L"Patches", L"PL", -99999, ini) == 0) note += MigrateWrite(L"Patches", L"PL", L"1", ini);
    WritePrivateProfileStringW(L"Patches", L"PLDefaultV", L"1", ini);
    return note;
}

// Rewrite v2 one-time red-flag cleanup: resets risky/experimental settings that users commonly flipped ON while
// troubleshooting older builds (4-core deadlocks, timing bugs, GPU flicker, extra input lag) back to safe defaults ONCE.
// Stamped by [Patches] RedFlagCleanV = 1 so any explicit manual opt-in AFTER upgrading sticks. Missing keys stay missing.
inline std::string MigrateRedFlagOff(const wchar_t* ini) {
    std::string note;
    if (!ini || (int)GetPrivateProfileIntW(L"Patches", L"RedFlagCleanV", 0, ini) >= 1) return note;
    auto flipToZero = [&](const wchar_t* sec, const wchar_t* key, int minTrigger) {
        const int cur = (int)GetPrivateProfileIntW(sec, key, -99999, ini);
        if (cur == -99999) return;
        const bool bad = minTrigger > 0 ? (cur >= minTrigger) : (cur != 0);
        if (!bad) return;
        char b[160];
        if (WritePrivateProfileStringW(sec, key, L"0", ini))
            snprintf(b, sizeof(b), "ini migrate: [%ls] %ls %d->0 (rewrite red-flag reset)\n", sec, key, cur);
        else
            snprintf(b, sizeof(b), "ini migrate: [%ls] %ls %d->0 FAILED (ini not writable, error %lu)\n", sec, key, cur, GetLastError());
        note += b;
    };
    flipToZero(L"Patches", L"PoolConsolidate", 0);  // GH #269: 100%-CPU TrySync deadlock on 4-core CPUs
    flipToZero(L"Patches", L"TG", 0);               // GH #256: experimental logic-tick governor timing bugs
    flipToZero(L"Patches", L"LPVR", 0);             // Experimental LPV lighting rate
    flipToZero(L"Patches", L"SKYR", 0);             // Experimental sky ambient rate
    flipToZero(L"Patches", L"FOGT", 0);             // Experimental fog temporal blend (lags moving lights)
    flipToZero(L"Patches", L"CLDR", 0);             // Experimental cloud reprojection weight
    flipToZero(L"Patches", L"NS", 0);               // Opt-in KIDS Batch 1 experiment
    flipToZero(L"Patches", L"PFG", 0);              // Opt-in KIDS Batch 1 experiment
    flipToZero(L"Patches", L"FWP", 0);              // Dev-only render wait park experiment (#188110)
    flipToZero(L"GpuOpt",  L"R2b", 0);              // Experimental UAV barrier rewrite (flicker / stale data)
    flipToZero(L"GpuOpt",  L"R1", 0);               // Experimental drop read->read barriers (GPU corruption)
    flipToZero(L"Latency", L"FrameWarp", 0);        // Experimental FSR FG warp (off by default)
    flipToZero(L"Latency", L"MaxFrameLatency", 2);  // 2-3 adds +33..50 ms input lag; 0/1/-1 kept untouched
    WritePrivateProfileStringW(L"Patches", L"RedFlagCleanV", L"1", ini);
    return note;
}

}  // namespace patchdef

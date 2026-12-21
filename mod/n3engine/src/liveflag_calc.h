// liveflag_calc.h - pure rules of the v3 live on/off (Core flag table + loader dormant load). No Windows calls: tests/liveflag_test.cpp.
// [Mods] <Name> in Nioh3Engine.ini stays the single on/off key (Mods page and Mod Forge both write it).
#pragma once
#include <stdint.h>
#include <wchar.h>

// Modules the loader loads even when [Mods] <Name>=0 ("dormant"): they read their Core flag and stay idle until it turns 1.
// For now the three meters only; later a manifest LiveToggle=1 replaces this list.
inline bool LiveDormantName(const wchar_t* name) {
    static const wchar_t* const k[] = {L"StyleMeter", L"DpsMeter", L"FrameMeter"};
    if (!name) return false;
    for (const wchar_t* n : k)
        if (!_wcsicmp(n, name)) return true;
    return false;
}

// Core.dll: which table a Nioh3Core_GetApi(want) caller gets. 0 = none, 2 = the v2 table (version 2, v2 size: an older loader /
// module checks version == 2), 3 = the v3 table (version 3, v3 size), 4 = the full v4 table. want 1 keeps getting the v2 table.
inline uint32_t CoreTableFor(uint32_t want, uint32_t have) {
    if (want == 0 || want > have) return 0;
    return want >= 4 ? 4u : want == 3 ? 3u : 2u;
}

// Loader: is this Core table usable, and as which version. 0 = no (ABI mismatch).
inline uint32_t LoaderCoreVersion(uint32_t version, uint32_t size, uint32_t v2size, uint32_t v3size) {
    if (version >= 3 && size >= v3size) return 3;
    if (version == 2 && size >= v2size) return 2;
    return 0;
}

// [Mods] value -> flag (absent key is read as 1 by the caller; anything but 0 is on, like the loader).
inline long LiveFlagFromIni(int v) { return v != 0 ? 1 : 0; }

// Load decision for one built-in module. enabled = [Mods] says on; dormantOk = Core has v3 flags.
// 0 = skip ("off"), 1 = load normally, 2 = load dormant (idle until the flag turns on).
inline int LoaderLoadKind(bool enabled, const wchar_t* name, bool dormantOk) {
    if (enabled) return 1;
    return dormantOk && LiveDormantName(name) ? 2 : 0;
}

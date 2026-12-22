// liveflag_calc.h - pure rules of the v3 live on/off (Core flag table + loader dormant load). No Windows calls: tests/liveflag_test.cpp.
// [Mods] <Name> in Nioh3Engine.ini stays the single on/off key (Mods page and Mod Forge both write it).
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <wchar.h>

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

// Loader: is a mod on, from its [Mods] value as text ("" = the key is missing: the manifest's DefaultOn= decides).
inline bool ModOnFromIni(const wchar_t* text, bool defaultOn) {
    if (!text || !*text) return defaultOn;
    return wcstol(text, nullptr, 10) != 0;
}

// Load decision for one mod. enabled = [Mods] says on; liveToggle = its manifest has LiveToggle=1 (it reads its Core flag and stays
// idle until that turns 1); loadWhenOff = LoadWhenOff=1 (its Init undoes what it changed on disk); dormantOk = Core has v3 flags.
// 0 = skip ("off"), 1 = load normally, 2 = load dormant (idle until the flag turns on), 3 = load to clean up (off until a restart).
inline int LoaderLoadKind(bool enabled, bool liveToggle, bool loadWhenOff, bool dormantOk) {
    if (enabled) return 1;
    if (!dormantOk) return 0;  // without the flag its Init would take itself for on
    return liveToggle ? 2 : loadWhenOff ? 3 : 0;
}

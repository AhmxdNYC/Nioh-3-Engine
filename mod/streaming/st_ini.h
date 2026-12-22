// st_ini.h - [Patches] keys of Nioh3Streaming.ini. A missing key reads as the shipped value: the default of Streaming's row in
// mod/settings/catalog.json (st_catalog_gen.h), so a player without the file runs the same as one with it.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdlib>
#include <cstring>
#include "st_catalog_gen.h"

namespace stini {

inline int Shipped(const wchar_t* key, int fallback) {
    char k[64];
    size_t i = 0;
    for (; key && key[i] && i < sizeof(k) - 1; ++i) k[i] = key[i] > 127 ? '?' : (char)key[i];
    k[i] = 0;
    for (const auto& r : ownercat::kRows)
        if (!strcmp(r.section, "Patches") && !_stricmp(r.key, k)) return atoi(r.initial);
    return fallback;
}

// GetPrivateProfileIntW(L"Patches", key, shipped value, ini); def only for a key without a row
inline UINT PatchIniInt(const wchar_t* key, int def, const wchar_t* ini) {
    return GetPrivateProfileIntW(L"Patches", key, Shipped(key, def), ini);
}

}  // namespace stini

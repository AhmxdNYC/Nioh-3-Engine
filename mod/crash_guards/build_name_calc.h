// build_name_calc.h - the game build a report names on its "exe base:" line (GH #293). The line said "known build (v2.02): yes"
// for every supported exe since the DLC2 port, so #293's triage first had to rule out an old v2.02 game. Now it names the build
// from the exe's TimeDateStamp: the stamp EngineFix's patch table was made for (patches_gen.h kBuildTimestamp == known_build.h
// N3KB_STAMP, checked in tests/build_name_test.cpp), the first DLC2 build, the pre-DLC2 v2.02. Store suffix from SizeOfImage on
// the current build only (the sizes known_build.h knows). Pure, no allocation. Test: tests/build_name_test.cpp.
#pragma once
#include <cstdint>
#include <cstdio>
#include "../shared/known_build.h"

namespace build_name {

struct Known { uint32_t stamp; const char* name; };
inline constexpr Known kKnown[] = {
    {N3KB_STAMP, "3.00.02"},             // current (patches_gen.h kBuildTimestamp)
    {N3KB_DLC2_FIRST_STAMP, "3.00.01"},  // the first DLC2 build
    {0x6AA7C106u, "2.02"},               // pre-DLC2 (known_build.h history)
};

inline const char* NameOf(uint32_t stamp) {
    for (const Known& k : kKnown)
        if (k.stamp == stamp) return k.name;
    return nullptr;
}

// "3.00.02 (Steam)", "3.00.02 (no Steam wrapper)", "3.00.01", or "unknown build, stamp 6B000000". hasHeader = false: no PE header.
inline int Format(bool hasHeader, uint32_t stamp, uint32_t sizeOfImage, char* out, size_t cap) {
    if (!out || !cap) return 0;
    if (!hasHeader) return snprintf(out, cap, "unknown build (no PE header)");
    const char* n = NameOf(stamp);
    if (!n) return snprintf(out, cap, "unknown build, stamp %08X", (unsigned)stamp);
    const char* store = "";
    if (stamp == N3KB_STAMP) store = sizeOfImage == N3KB_SIZE_STEAM ? " (Steam)" : sizeOfImage == N3KB_SIZE_STRIPPED ? " (no Steam wrapper)" : " (other size)";
    return snprintf(out, cap, "%s%s", n, store);
}

}  // namespace build_name

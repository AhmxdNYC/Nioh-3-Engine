// supported_calc.h - the "supported:" word on a report's "exe base:" line (report #300). It printed g_known (known_build.h: the
// exe is the exact build EngineFix's patch table was made for), so every other build read "supported: NO" - report #300 on
// 3.00.01 said NO while every feature had found its code by byte pattern (no "skipped, pattern not found" line). Every mod finds
// its game code by pattern on any build, so a build is never unsupported for not being in a table: the word now follows the
// pattern checks that actually ran. Inputs: the named "skipped, pattern not found" lines and the game-address lines this process
// recorded (shared/pattern_skip.h counts; EngineFix also records the lines of the DLLs it hosts). Pure, no allocation.
// Test: tests/supported_test.cpp.
#pragma once
#include <cstdio>

namespace supported {

// hasHeader = the exe has a PE header; exactBuild = known_build.h matched; features / addresses = pattern_skip.h named / address
// lines recorded so far (a "... more" overflow counts as one more). Returns the length (snprintf rules).
inline int Format(bool hasHeader, bool exactBuild, int features, int addresses, char* out, size_t cap) {
    if (!out || !cap) return 0;
    if (!hasHeader) return snprintf(out, cap, "unknown (no PE header)");
    if (features < 0) features = 0;
    if (addresses < 0) addresses = 0;
    if (!features && !addresses) return snprintf(out, cap, exactBuild ? "yes" : "yes (patterns found)");
    if (!features)
        return snprintf(out, cap, "yes (patterns found; %d game address%s not found - see the 'skipped' lines)", addresses,
                        addresses == 1 ? "" : "es");
    return snprintf(out, cap, "partly (%d feature%s off: pattern not found - see the 'skipped' lines)", features, features == 1 ? "" : "s");
}

}  // namespace supported

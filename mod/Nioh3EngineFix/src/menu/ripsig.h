// ripsig.h - GH #331: check a short game-code signature whose rip-relative disp32 changes with every game build.
// The game menu / control-off signals (engine_stopflags.h) were verified byte for byte, disp32 included, so the 3.00.02 Steam
// update (same code, every global moved) turned them off: hold-to-repeat in time-running game menus (inventory, gear) stopped.
// Match() compares every byte except the disp32 and returns where that disp32 points; the caller then checks the target is the
// global the code is known to load (the same rvas.json global the reads use), so a wrong function never passes.
// Header-only, no Windows types: tests/ripsig_test.cpp checks it offline against the game dumps.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace ripsig {
// code: the live bytes; expect: the reference bytes (any build); [dispOff, dispOff+4) is the disp32 of the instruction that
// ends at insnEnd (bytes from the start of code). target = code + insnEnd + disp32.
inline bool Match(const uint8_t* code, const uint8_t* expect, size_t n, size_t dispOff, size_t insnEnd, uintptr_t& target) {
    target = 0;
    if (!code || !expect || dispOff + 4 > n || insnEnd < dispOff + 4 || insnEnd > n) return false;
    if (memcmp(code, expect, dispOff) != 0) return false;
    if (memcmp(code + dispOff + 4, expect + dispOff + 4, n - dispOff - 4) != 0) return false;
    int32_t d = 0;
    memcpy(&d, code + dispOff, 4);
    target = (uintptr_t)code + insnEnd + (intptr_t)d;
    return true;
}
// target must be the expected address (want != 0), or else lie in [lo, hi) (the image's .data section)
inline bool TargetOk(uintptr_t target, uintptr_t want, uintptr_t lo, uintptr_t hi) {
    if (!target) return false;
    if (want) return target == want;
    return lo < hi && target >= lo && target < hi;
}
}  // namespace ripsig

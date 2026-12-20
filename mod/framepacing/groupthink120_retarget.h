// groupthink120_retarget.h - point the Groupthink value code's `call Is30FpsMode` (E8 rel32) at the thunk.
//
// v2.02 +23D81A3 sat inside one aligned 16-byte window, so the whole 5-byte call went in one interlocked write. On
// 3.00.02 the call is at +265BE5F, offset 15 of its 16-byte line: the 5 bytes straddle every aligned window, the single
// write refused, and the live log said "call write failed" (GroupTimer120 never ran on 3.00.02; 3.00.01's +265A8C7 still fits
// one 16-byte window). The opcode is already E8 and stays E8, so only the rel32 has to change; those 4 bytes sit in one
// window on both DLC2 builds (one interlocked write, a thread fetching the call sees the old or the new target, never a mix).
// Last resort (a build where even the rel32 straddles): the 5 bytes with every other thread suspended outside them.
#pragma once
#include <windows.h>

#include <cstdint>
#include <cstring>

#include "../shared/codepatch.h"

namespace groupthink120 {

enum RetargetHow { kRetargetFailed = 0, kRetargetWhole = 1, kRetargetRel32 = 2, kRetargetFrozen = 3 };

inline RetargetHow RetargetCall(uintptr_t site, uintptr_t to) {
    const intptr_t d = (intptr_t)to - (intptr_t)(site + 5);
    if (d < INT32_MIN || d > INT32_MAX) return kRetargetFailed;
    uint8_t nb[5] = {0xE8, 0, 0, 0, 0};
    const int32_t rel = (int32_t)d;
    memcpy(nb + 1, &rel, 4);
    uint8_t* p = (uint8_t*)site;
    if (p[0] != 0xE8) return kRetargetFailed;  // not the call the byte checks saw: never write
    if (codepatch::PatchAtomic(p, nb, 5)) return kRetargetWhole;
    if (codepatch::PatchAtomic(p + 1, nb + 1, 4)) return kRetargetRel32;
    if (codepatch::FrozenWriteBytes(p, nb, 5)) return kRetargetFrozen;
    return kRetargetFailed;
}

}  // namespace groupthink120

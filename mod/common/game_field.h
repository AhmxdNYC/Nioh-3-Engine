// game_field.h - a field offset read out of the game's own code. The game moves fields between versions, so a number written down here is right
// on some of them only. Needs B in scope. Two instructions must name the same field: anything else is 0 = not known, and then nobody may use it.
#pragma once
#include <stdint.h>
#include <string.h>
// a1, a2: where the two instructions are (Grva, 0 = not on this version); d1, d2: where their 32-bit offset begins
static __attribute__((noinline)) uint32_t GameField2(uint32_t a1, int d1, uint32_t a2, int d2) {
    uint32_t v1 = 0, v2 = 0;
    if (!a1 || !a2) return 0;
    __try { memcpy(&v1, (const void*)(B + a1 + d1), 4); memcpy(&v2, (const void*)(B + a2 + d2), 4); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return v1 == v2 && v1 >= 0x100 && v1 < 0x10000 ? v1 : 0;
}

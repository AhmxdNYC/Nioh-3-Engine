// dodge_row.h - is the player's current move a dodge: the game's own marker. Read only. Needs Rd64 (mod_base.h).
#pragma once
#include <stdint.h>
// human 2026-12-04: the game's dodge marker on the player's current action row R = [[ctrl+0xE8]+0x20] (only when [P] == act): R+0x02 bit 0x20
// and R+0xF8 bit 0x10 = a dodge move; *evade = R+0x02 bit 0x02 too (the Ninja Evade, 0x22). Returns 1 dodge, 0 not / unreadable. Read only.
static __attribute__((noinline)) int SmDodgeRow(uint64_t ctrl, uint32_t act, int* evade) {
    *evade = 0; uint64_t p = 0, r = 0; uint8_t b2 = 0, f8 = 0;
    if (!ctrl || act == 0xFFFFFFFFu || !Rd64(ctrl + 0xE8, &p) || p < 0x10000) return 0;
    __try {
        if (*(volatile uint32_t*)p != act) return 0;
        r = *(volatile uint64_t*)(p + 0x20); if (r < 0x10000) return 0;
        b2 = *(volatile uint8_t*)(r + 0x02); f8 = *(volatile uint8_t*)(r + 0xF8);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (!(b2 & 0x20) || !(f8 & 0x10)) return 0;
    *evade = (b2 & 0x02) != 0; return 1;
}

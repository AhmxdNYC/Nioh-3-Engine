#include "game.h"

#include <string.h>

#include "../shared/gamerva.h"
#include "rt.h"

// mov rax,[kPlayerTab]; test rax,rax; je; mov rax,[rax+slotOff] (+0x1338 on v2.02, +0x1360 on DLC2)
static const uintptr_t kPlayerSlotSite = 0xDBD68;

static uint32_t PlayerSlotOff(uint64_t base) {
    static uint32_t cached = 0;
    if (cached) return cached;
    if (!base || !Grva(kPlayerSlotSite)) return (uint32_t)0xCD * 0x18;
    uint8_t b[7] = {0};
    if (Rd((uintptr_t)(base + Grva(kPlayerSlotSite) + 0x10), b, sizeof b) && b[0] == 0x48 && b[1] == 0x8B && b[2] == 0x80) {
        uint32_t off = 0;
        memcpy(&off, b + 3, 4);
        if (off >= 0x100 && off < 0x4000 && (off & 7u) == 0) {
            cached = off;
            return off;
        }
    }
    return (uint32_t)0xCD * 0x18;
}

int Player(uint64_t base, uint64_t* actor, float pos[4]) {
    uint64_t tab = 0, pl = 0;
    *actor = 0;
    if (!base || !Grva(kPlayerTab) || !Rd64(base + Grva(kPlayerTab), &tab) || !tab) return 0;
    if (!Rd64(tab + (uint64_t)PlayerSlotOff(base), &pl) || !pl) return 0;
    if (!Rd(pl + 0x110, pos, 16)) return 0;
    *actor = pl;
    return 1;
}

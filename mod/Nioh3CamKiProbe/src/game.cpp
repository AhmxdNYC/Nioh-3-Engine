#include "game.h"

#include "gamerva.h"
#include "rt.h"

int Player(uint64_t base, uint64_t* actor, float pos[4]) {
    uint64_t tab = 0, pl = 0;
    *actor = 0;
    if (!base || !Rd64(base + Grva(kPlayerTab), &tab) || !tab) return 0;
    if (!Rd64(tab + (uint64_t)0xCD * 0x18, &pl) || !pl) return 0;
    if (!Rd(pl + 0x110, pos, 16)) return 0;
    *actor = pl;
    return 1;
}

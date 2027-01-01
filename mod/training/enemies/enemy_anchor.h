// enemy_anchor.h - the game keys a spawned character by the placement it is built on: a second one on the same placement gives the first one back and
// brings nobody (common/boss_gauge_calc.h, #153920). The summon service's regular enemies stand on such placements too and are in no boss list, so
// Training's owner pick asks here before it takes one. Pure: the service comes in as an argument. Tests: mod/Nioh3Training/tests/enemy_anchor_test.c.
#pragma once
#include <stdint.h>
#include "../../shared/abi/summon_abi.h"
// 1 = one of the service's enemies (any mod's; waiting to appear, alive or dead) is built on this placement. s 0 or too old = 0, as before.
static inline int EnAnchorTaken(const N3SummonApi* s, uint32_t id) {
    if (id <= 1 || id >= 0x10000000u || !N3_SVC_HAS(s, N3SummonApi, enemy_is)) return 0;
    for (uint32_t d = 1; d <= 7; ++d) if (s->enemy_is(d << 28 | id)) return 1;  // the top digit of the handle: 1, 2, 3 and 6 seen
    return 0;
}

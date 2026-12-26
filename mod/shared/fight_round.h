// fight_round.h - the same boss fight starts again in place (Boss instant reset): whoever measures a fight (Style Meter, DPS Meter, Attack Names) begins it
// anew. The Combat tool counts the rounds (combat_abi.h fight_round); without the tool the key is never there and nothing happens. C and C++.
#ifndef N3_FIGHT_ROUND_H
#define N3_FIGHT_ROUND_H
#include <stdint.h>
#include "../n3engine/src/core_api.h"
#include "abi/combat_abi.h"
// 1 once per round (*seen starts at 0). A meter that starts in the middle sees one at once, with nothing to put back yet
static inline int N3FightRoundEdge(const Nioh3CoreApi* core, int64_t* seen) {
    const int64_t n = NIOH3_CORE_HAS_V4(core) && core->ctx_get ? core->ctx_get(N3CTX_FIGHT_ROUND, 0) : 0, was = *seen;
    *seen = n;
    return n != was && n != 0;
}
#endif

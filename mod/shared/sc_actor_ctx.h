// sc_actor_ctx.h - soul-core yokai actors as Core v4 ctx keys (n3engine/src/core_api.h ctx_set / ctx_get). C and C++. No code that runs.
// Rules 3 / 13: the module that sees a soul-core summon spawn (today Boss Rematch's seal note) writes them; Training's 'Soul core damage'
// scaling reads them per hit and never looks a module up. No writer = every actor reads 0 (no soul-core scaling), as before.
//   sc.actor.c<i>  i < N3_SC_ACTOR_SLOTS: a yokai actor address (0 = empty slot)
//   sc.actor.v<i>  its note: (GetTickCount() of the last sighting) * 4 + kind (1 = summon, 2 = seen during a Soul Transformation form)
#pragma once
#include <stdio.h>
#include <stdint.h>
#define N3_SC_ACTOR_SLOTS 8
#define N3_SC_ACTOR_LIVE_MS 60000u
static inline void N3ScActorKey(char out[48], char cv, int i) { snprintf(out, 48, "sc.actor.%c%d", cv, i); }
static inline int64_t N3ScActorPack(uint32_t tick, int kind) { return (int64_t)tick * 4 + (kind & 3); }
// kind of actor at GetTickCount() now: 0 = not a live soul-core yokai, 1 summon, 2 form
static inline int N3ScActorKind(int64_t packed, uint32_t now) {
    if (packed <= 0) return 0;
    const uint32_t t = (uint32_t)(packed / 4);
    return now - t < N3_SC_ACTOR_LIVE_MS ? (int)(packed % 4) : 0;
}

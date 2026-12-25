// assist_read.h - the player's assists as they are now (shared/assist_ctx.h): no mod is asked, only Core's ctx keys are read. Needs core_api.h. No publisher = no help.
#pragma once
#include <cstdio>
#include "../shared/assist_ctx.h"
#include "assist_calc.h"

inline n3assist::AssistIn N3AssistRead(const Nioh3CoreApi* core, uint64_t nowMs) {
    n3assist::AssistIn a;
    if (!NIOH3_CORE_HAS_V4(core)) return a;
    const int64_t beat = core->ctx_get(N3_ASSIST_BEAT, 0);
    if (beat <= 0 || (int64_t)nowMs - beat >= N3_ASSIST_FRESH_MS) return a;
    const auto stat = [core](int id) { char k[48]; snprintf(k, sizeof k, N3_ASSIST_PS_FMT, id); return (int)core->ctx_get(k, -1); };  // ids: practice/practice_stats.h PS_*
    a.cantDie = (int)core->ctx_get(N3_ASSIST_CANT_DIE, -1);
    a.infKi = stat(0); a.dmgDealtPct = stat(1); a.dmgTakenPct = stat(2); a.bossKiDrain = stat(3); a.bossSpeedPct = stat(4); a.infNin = stat(5); a.playerSpeedPct = stat(6);
    a.kiDealtPct = stat(8); a.oneHitKi = stat(9); a.holdKi = stat(11); a.kiFloorPct = stat(16); a.infSoul = stat(35);
    const int f = (int)core->ctx_get(N3_ASSIST_FREEZE, -1);
    a.frozen = f >= 0 ? f & 1 : -1;
    return a;
}

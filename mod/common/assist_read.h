// assist_read.h - the player's assists as they are now (Bosses tool v8 snapshot, shared/abi/bosses_abi.h): no mod is asked. No publisher = no help.
#pragma once
#include "../shared/abi/bosses_abi.h"
#include "assist_calc.h"

inline n3assist::AssistIn N3AssistRead(const N3BossesApi* bosses) {
    n3assist::AssistIn a;
    if (!bosses || !N3_SVC_HAS(bosses, N3BossesApi, assist_get) || !bosses->assist_get) return a;
    N3BossAssist s;
    s.size = sizeof s;
    if (!bosses->assist_get(&s)) return a;
    const auto stat = [&s](int id) { return id >= 0 && id < N3_BOSSES_ASSIST_PS_MAX ? s.ps[id] : -1; };  // ids: practice/practice_stats.h PS_*
    a.cantDie = s.cant_die;
    a.infKi = stat(0); a.dmgDealtPct = stat(1); a.dmgTakenPct = stat(2); a.bossKiDrain = stat(3); a.bossSpeedPct = stat(4); a.infNin = stat(5); a.playerSpeedPct = stat(6);
    a.kiDealtPct = stat(8); a.oneHitKi = stat(9); a.holdKi = stat(11); a.kiFloorPct = stat(16); a.infSoul = stat(35);
    a.frozen = s.freeze >= 0 ? s.freeze & 1 : -1;
    return a;
}

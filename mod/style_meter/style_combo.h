// style_combo.h - what the Style Meter asks other mods for its combos (rule 4), each through that mod's Core service. A mod that is off or
// not installed answers 0: nothing held, no soul form. Game thread. Test: stylemeter/tests/style_combo_test.c.
#ifndef N3_STYLE_COMBO_H
#define N3_STYLE_COMBO_H
#include "../common/combo_bind.h"
#include "../common/soul_form_tick.h"
#include "../shared/abi/bossrush_abi.h"
#include "../shared/abi/match_abi.h"
// Boss Rush: 1 while a run or its end card is up (the meter keeps its own result cards until that is gone)
static int SmRushHoldAt(const Nioh3CoreApi* core, ULONGLONG now) {
    static N3ComboSlot slot;
    const N3BossRushSvc* s = (const N3BossRushSvc*)N3ComboBind(&slot, core, N3_BOSSRUSH_SVC, 1, now);
    return s && s->result_hold ? s->result_hold() != 0 : 0;
}
// Boss Rematch: 1 = it is there (the result card follows its fights), with its match state; 0 = off or not installed: scoring only
static int SmMatchAt(const Nioh3CoreApi* core, ULONGLONG now, int* in, int* phase) {
    static N3ComboSlot slot;
    const N3MatchSvc* s = (const N3MatchSvc*)N3ComboBind(&slot, core, N3_MATCH_SVC, 1, now);
    *in = 0; *phase = N3MATCH_IDLE;
    if (!s || !s->in_match || !s->phase) return 0;
    *in = s->in_match(); *phase = s->phase();
    return 1;
}
#endif

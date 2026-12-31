// style_combo.h - what the Style Meter asks other mods for its combos (rule 4), each through that mod's Core service. A mod that is off or
// not installed answers 0: nothing held, no soul form. Game thread. Test: stylemeter/tests/style_combo_test.c.
#ifndef N3_STYLE_COMBO_H
#define N3_STYLE_COMBO_H
#include "../common/combo_bind.h"
#include "../common/soul_form_tick.h"
#include "../shared/abi/bossrush_abi.h"
#include "../shared/abi/match_abi.h"
// Boss Rush: 1 while a run or its end card is up (the meter keeps its own result cards until that is gone). Not the bonus (that is the score on
// Boss Rush's card, bossrush/bossrush_style.h) but what keeps the two cards apart: it also holds with the combo switched off.
static int SmRushHoldAt(const Nioh3CoreApi* core, ULONGLONG now) {
    static N3ComboSlot slot;
    const N3BossRushSvc* s = (const N3BossRushSvc*)N3SlotBind(&slot, core, N3_BOSSRUSH_SVC, 1, now);
    return s && s->result_hold ? s->result_hold() != 0 : 0;
}
// the same for a run without a service of its own (Roguelike's Boss run): it calls the meter's result_hold while its run or end card is up, so
// the hold ends by itself soon after the last call. Any thread.
#define SM_RUN_HOLD_MS 1500
static volatile LONG64 g_smRunHoldUntil;
static void SmRunHoldSet(ULONGLONG now, int on) { InterlockedExchange64(&g_smRunHoldUntil, on ? (LONG64)(now + SM_RUN_HOLD_MS) : 0); }
static int SmRunHoldAt(ULONGLONG now) { return (LONG64)now < InterlockedCompareExchange64(&g_smRunHoldUntil, 0, 0); }
// Boss Rush's One boss: 1 = it is there (the result card follows its fights), with its match state; 0 = off or not installed: the fights are rated, no card
static int SmMatchAt(const Nioh3CoreApi* core, ULONGLONG now, int* in, int* phase) {
    static N3ComboSlot slot;
    const N3MatchSvc* s = (const N3MatchSvc*)N3SlotBind(&slot, core, N3_MATCH_SVC, 1, now);
    *in = 0; *phase = N3MATCH_IDLE;
    if (!s || !s->in_match || !s->phase) return 0;
    *in = s->in_match(); *phase = s->phase();
    return 1;
}
// The bonus with Boss Rush, the rank card after a boss fight (the score on a run's clear card is Boss Rush's to ask): 0 = switched off. The fights are still rated: Boss Rush and the best scores need that.
static int SmRankCardAt(const Nioh3CoreApi* core, ULONGLONG now) {
    static N3ComboSlot slot;
    return N3ComboIsOn(&slot, core, "StyleMeter", "BossRush", now);
}
#endif

// soul_form_tick.h - GetTickCount of the last soul core form Soul Cores started ("soulcores" service), 0 = none or no Soul Cores.
// Used by the Style Meter only: its use counter (stylemeter.c) and style_meter/style_combo.h. One thread (the game thread).
#ifndef N3_SOUL_FORM_TICK_H
#define N3_SOUL_FORM_TICK_H
#include "combo_bind.h"
#include "../shared/abi/soulcores_abi.h"
N3TB_FN uint32_t N3SoulFormTick(const Nioh3CoreApi* core, ULONGLONG now) {
    static N3ComboSlot slot;
    const N3SoulCoresSvc* s = (const N3SoulCoresSvc*)N3ComboBind(&slot, core, "StyleMeter", "SoulCores", N3_SOULCORES_SVC, 1, now);
    return s && s->form_use_tick ? s->form_use_tick() : 0;
}
#endif

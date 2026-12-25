// cc_style_rank.h - the combo with Style Meter (Combo=StyleMeter in manifest.ini): its live rank, from its Core service "stylemeter", decides when the
// style glow runs, and the colour Style Meter has for that rank is its colour (cc_rainbow.h). Style Meter off, not installed or too old for rank() = -1: Combat Colors works as without the combo.
// Included by combatcolors.c after ap_fx_game.h. Needs g_mt_core (mod_tick.h).
#ifndef N3_CC_STYLE_RANK_H
#define N3_CC_STYLE_RANK_H
#include "../common/combo_bind.h"
#include "../shared/abi/stylemeter_abi.h"
static const N3StyleMeterSvc* CcStyleSvc(void) {  // game thread
    static N3ComboSlot slot;
    return g_mt_core ? (const N3StyleMeterSvc*)N3ComboBind(&slot, g_mt_core, "CombatColors", "StyleMeter", N3_STYLEMETER_SVC, 2, GetTickCount64()) : 0;
}
static int CcStyleRank(void) {
    const N3StyleMeterSvc* s = CcStyleSvc();
    return s && N3_SVC_HAS(s, N3StyleMeterSvc, rank) && s->rank ? s->rank() : -1;
}
static uint32_t CcStyleRgb(int rank) {  // as a colour word, its brightest channel full: the effects keep their own light and dark. 0 = no Style Meter that says it
    const N3StyleMeterSvc* s = CcStyleSvc(); const uint32_t c = s && N3_SVC_HAS(s, N3StyleMeterSvc, rank_rgb) && s->rank_rgb ? s->rank_rgb(rank) & 0xFFFFFFu : 0;
    uint32_t top = 0, w = 0; for (int i = 0; i < 24; i += 8) if ((c >> i & 255) > top) top = c >> i & 255;
    if (!top) return 0;
    for (int i = 0; i < 24; i += 8) w |= (c >> i & 255) * 255u / top << i;
    return COLOR_ON | 100u << 24 | w;
}
#endif

// rush_step_seam.c - the Combat tool's side of shared/tests/contract_seams.h: its real Boss Rush timer, for another module's test.
#include <string.h>
#include "../rush_beat.h"
#include "../rush_event.h"
#include "../../../shared/tests/contract_seams.h"
static N3RushState g_st;
static N3RushBeat g_bt;
void CombatRushReset(uint32_t seed) { memset(&g_st, 0, sizeof g_st); N3RushReset(&g_st, seed); N3BeatReset(&g_bt, seed); }
int CombatRushBeat(const N3RushCfg* cfg, uint64_t ms, int hpPct, uint64_t row, int hit, int* kind) {
    const N3BeatAct a = {1, row != 0, row, hit};
    const int pct = N3BeatStep(cfg, &g_bt, ms, hpPct, &a);
    *kind = g_bt.kind;
    return pct;
}
int CombatRushStep(const N3RushCfg* cfg, uint64_t ms, int hpPct, int* kind) {
    const int pct = N3RushStep(cfg, &g_st, ms, hpPct);
    *kind = g_st.kind;
    return pct;
}
int CombatRushEventPct(const N3RushCfg* cfg, int kind) { return N3EvPct(cfg, kind); }
int CombatRushSpeedStock(const N3RushCfg* cfg) { return N3RushSpeedStock(cfg); }

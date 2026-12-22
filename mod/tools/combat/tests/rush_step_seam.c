// rush_step_seam.c - the Combat tool's side of shared/tests/contract_seams.h: its real Boss Rush timer, for another module's test.
#include <string.h>
#include "../rush_speed.h"
#include "../../../shared/tests/contract_seams.h"
static N3RushState g_st;
void CombatRushReset(uint32_t seed) { memset(&g_st, 0, sizeof g_st); N3RushReset(&g_st, seed); }
int CombatRushStep(const N3RushCfg* cfg, uint64_t ms, int hpPct, int* kind) {
    const int pct = N3RushStep(cfg, &g_st, ms, hpPct);
    *kind = g_st.kind;
    return pct;
}
int CombatRushSpeedStock(const N3RushCfg* cfg) { return N3RushSpeedStock(cfg); }

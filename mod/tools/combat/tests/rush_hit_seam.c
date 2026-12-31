// rush_hit_seam.c - the Combat tool's side of shared/tests/contract_seams.h: the real Boss Rush rule for one hit's percentage.
#include "../combat_calc.h"
#include "../../../shared/tests/contract_seams.h"
int CombatRushHitPct(int live, int pct, uint32_t flags, int vicIsBoss, int atkIsBoss, int toBoss, int byBoss) {
    uint32_t f = 0;
    return N3CbRushHit(live, pct, flags, vicIsBoss, atkIsBoss, toBoss, byBoss, &f);
}

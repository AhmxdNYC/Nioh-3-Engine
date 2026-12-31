// hit_pct_seam.c - Training's side of shared/tests/contract_seams.h: what its damage percentages make of a hit (TrHpScale's rule).
#include "../../practice/practice_stats.h"
#include "../../shared/tests/contract_seams.h"
int TrainingHitPct(int have, uint32_t flags, int atkIsBoss, int dealt, int boss) {
    return PstPctOnTop(have, PstDmgPct((flags & N3CB_HIT_ATK_PLAYER) != 0, atkIsBoss, (flags & N3CB_HIT_VIC_PLAYER) != 0, dealt, boss));
}

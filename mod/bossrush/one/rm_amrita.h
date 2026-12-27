// rm_amrita.h - dying in a Boss Rush fight costs no Amrita (amrita_keep_calc.h has the rule).
#pragma once
#include "rm_attempt.h"

namespace addon {
namespace rematch {
void PrepareAmritaKeep();
uint32_t PlayerDeaths();       // the Bosses tool counts them; 0 = it cannot
void AmritaTick(ULONGLONG t);  // each game tick
}  // namespace rematch
}  // namespace addon

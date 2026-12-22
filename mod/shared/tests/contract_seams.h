// contract_seams.h - test only. A check that needs two modules at once (one's numbers on the other's real rules) links one object of each
// through these functions; each side includes only its own files and the shared ABI, as the game's services do. No module build uses this:
// mod/tests/contracts/run_contract_tests.py builds both sides and runs the checks.
#ifndef N3_TEST_CONTRACT_SEAMS_H
#define N3_TEST_CONTRACT_SEAMS_H
#include <stdint.h>
#include "../abi/combat_abi.h"
#include "../abi/stylemeter_abi.h"
#ifdef __cplusplus
extern "C" {
#endif
// Combat tool (tools/combat/tests/rush_step_seam.c): one Boss Rush timer. Returns the boss speed %, kind = the phase running now (N3R_*).
void CombatRushReset(uint32_t seed);
int CombatRushStep(const N3RushCfg* cfg, uint64_t ms, int hpPct, int* kind);
int CombatRushSpeedStock(const N3RushCfg* cfg);  // 1 = this config never changes the boss speed
// Style Meter (stylemeter/tests/grade_run_seam.c): the service's grade_run with the default [StyleMeter] Result* settings.
int StyleMeterGradeRun(const N3SmRunGradeIn* in, N3SmRunGradeOut* out);
// Streaming (streaming/tests/boot_seam.cpp): 1 = its hooks go in now, with this ef.boot value and every mod loaded.
int StreamingHooksMayStart(int64_t efBoot);
#ifdef __cplusplus
}
#endif
#endif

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
// Combat tool (tools/combat/tests/rush_step_seam.c): one Boss Rush timer (the fallback). Returns the boss speed %, kind = the phase running now (N3R_*).
void CombatRushReset(uint32_t seed);
int CombatRushStep(const N3RushCfg* cfg, uint64_t ms, int hpPct, int* kind);
// The same config on the boss's attacks (rush_beat.h): row = the attack running now (a new number = a new attack, 0 = none), hit = its first hit frame.
int CombatRushBeat(const N3RushCfg* cfg, uint64_t ms, int hpPct, uint64_t row, int hit, int* kind);
// The speed events he really plays (rush_event.h): kind 0 normal, 1 slower, 2 faster, 3 a lot faster -> %.
int CombatRushEventPct(const N3RushCfg* cfg, int kind);
int CombatRushSpeedStock(const N3RushCfg* cfg);  // 1 = this config never changes the boss speed
// Combat tool (tools/combat/tests/rush_hit_seam.c): what a Boss Rush makes of a hit's %, toBoss / byBoss = the run's own percentages.
int CombatRushHitPct(int live, int pct, uint32_t flags, int vicIsBoss, int atkIsBoss, int toBoss, int byBoss);
// Combat tool (tools/combat/tests/run_room_seam.c): the plan of an endless run's room, and whether run_set would take this list.
int CombatRunPlan(const N3RunAsk* ask, N3RunPlan* out);
int CombatRunRoomOk(const N3RunRoom* room);
// Training (Nioh3Training/tests/hit_pct_seam.c): the hit's % after Practice's player damage and boss damage.
int TrainingHitPct(int have, uint32_t flags, int atkIsBoss, int dealt, int boss);
// Style Meter (stylemeter/tests/grade_run_seam.c): the service's grade_run with the default [StyleMeter] Result* settings.
int StyleMeterGradeRun(const N3SmRunGradeIn* in, N3SmRunGradeOut* out);
// Streaming (streaming/tests/boot_seam.cpp): 1 = its hooks go in now, with this ef.boot value and every mod loaded.
int StreamingHooksMayStart(int64_t efBoot);
#ifdef __cplusplus
}
#endif
#endif

// run_room_seam.c - the Combat tool's side of shared/tests/contract_seams.h for an endless run: its real plan of a room and its real check of a list.
#include "../combat_level_calc.h"
#include "../../../shared/tests/contract_seams.h"
int CombatRunPlan(const N3RunAsk* ask, N3RunPlan* out) { return N3RnPlan(ask, out); }
int CombatRunRoomOk(const N3RunRoom* room) { return N3RnRoomOk(room); }

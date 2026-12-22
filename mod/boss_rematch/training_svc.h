// training_svc.h - everything Boss Rematch asks of Training, through its "training" service (shared/abi/training_abi.h), and what holds
// without it (Training off, not installed, or older): the value each function returns when the service has no such call. Never Training's
// DLL. Any thread; nothing is kept between calls. Test: Nioh3BossRematch/tests/training_svc_test.cpp.
#pragma once
#include "../common/tool_bind.h"
#include "../shared/abi/training_abi.h"

inline const N3TrainingSvc* BrTrainingSvc() { return (const N3TrainingSvc*)N3SvcGet(N3ToolCore(), N3_TRAINING_SVC, 1); }
#define BR_TR(field) (N3_SVC_HAS(s, N3TrainingSvc, field) && s->field)
// a multi-boss roster Training runs across the game's own boss-mode phases. None: every boss mode is its own fight
inline bool BrRosterPending() { const N3TrainingSvc* s = BrTrainingSvc(); return BR_TR(roster_pending) && s->roster_pending() != 0; }
inline void BrNativePhase(int phase) { const N3TrainingSvc* s = BrTrainingSvc(); if (BR_TR(native_phase)) s->native_phase(phase); }
// a member of that roster is still missing: the mission's end gadget waits. None: it comes as the mission script says
inline bool BrNativeRosterPending() { const N3TrainingSvc* s = BrTrainingSvc(); return BR_TR(native_roster_pending) && s->native_roster_pending() != 0; }
// a boss door our request waits on / opened, for a fight whose arrival Training runs. None: we place the player and watch the door ourselves
inline void BrNativeGatePending(uint32_t mission) { const N3TrainingSvc* s = BrTrainingSvc(); if (BR_TR(native_gate_pending)) s->native_gate_pending(mission); }
inline void BrNativeGateOpened(uint32_t mission) { const N3TrainingSvc* s = BrTrainingSvc(); if (BR_TR(native_gate_opened)) s->native_gate_opened(mission); }
// the mission whose exit opens our gate page instead of ending it. None (0): the game's own exit
inline uint32_t BrNativeGateMission() { const N3TrainingSvc* s = BrTrainingSvc(); return BR_TR(native_gate_mission) ? s->native_gate_mission() : 0u; }
// a lesson's waves began (1) / were won (2), for Training's Fights record. None: nobody to tell
inline void BrWavesFight(int phase) { const N3TrainingSvc* s = BrTrainingSvc(); if (BR_TR(waves_fight)) s->waves_fight(phase); }
// 'Fight again' in Training's arena session. None: no row (there is no such session)
inline bool BrGateFightAgainThere() { const N3TrainingSvc* s = BrTrainingSvc(); return BR_TR(gate_fight_again); }
inline int BrGateFightAgain() { const N3TrainingSvc* s = BrTrainingSvc(); return BR_TR(gate_fight_again) ? s->gate_fight_again() : 0; }
// 'Train here' (summon the boss where the player stands). None: no row; asked anyway = 0, refused
inline bool BrTrainHereThere() { const N3TrainingSvc* s = BrTrainingSvc(); return BR_TR(train_here); }
inline int BrTrainHere(uint32_t mission) { const N3TrainingSvc* s = BrTrainingSvc(); return BR_TR(train_here) ? s->train_here(mission) : 0; }
// an open-world boss: warp, hold until the ground is there, Training's summon. None: refused with a message
inline bool BrFieldArriveThere() { const N3TrainingSvc* s = BrTrainingSvc(); return BR_TR(field_arrive); }
inline int BrFieldArrive(const float at[4], uint32_t chr) { const N3TrainingSvc* s = BrTrainingSvc(); return BR_TR(field_arrive) ? s->field_arrive(at[0], at[1], at[2], at[3], chr) : 0; }
#undef BR_TR

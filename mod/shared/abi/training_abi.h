// training_abi.h - "training" service: Training's side of a Boss Match. C and C++. No code that runs.
// RETIRED: Boss Matches and Training are separate mods. Nobody publishes or reads this service; the layout stays because a published one never changes.
// Append-only: a new field bumps the version (N3_SVC_HAS before use).
#ifndef N3_TRAINING_ABI_H
#define N3_TRAINING_ABI_H
#include <stddef.h>
#include <stdint.h>
#include "n3svc.h"

#define N3_TRAINING_SVC "training"
#define N3_TRAINING_SVC_VERSION 2u  // 2: native_roster_pending .. field_arrive (were DLL exports)

typedef struct N3TrainingSvc {
    N3SvcHeader hdr;                      // N3_SVC_HDR(N3TrainingSvc, N3_TRAINING_SVC_VERSION)
    int (*roster_pending)(void);          // 1 = Training still owns a running roster: a boss-mode end is not the result yet
    void (*native_phase)(int phase);      // the game's own boss mode began (1) or ended (2); call from its hook, before the fight log acts
    // ---- version 2
    int (*native_roster_pending)(void);   // 1 = the native fight's roster still misses a member: the mission's end gadget must wait
    void (*native_gate_pending)(uint32_t mission);  // this fight's boss start waits for a door the caller will open
    void (*native_gate_opened)(uint32_t mission);   // the caller opened it
    uint32_t (*native_gate_mission)(void);  // the running native fight whose exit is the caller's gate page; 0 = none
    void (*waves_fight)(int phase);         // a lesson's waves began (1) / were won (2)
    int (*gate_fight_again)(void);          // restart the arena session's fight; 1 = queued, 0 = no session
    int (*train_here)(uint32_t mission);    // summon this mission's boss where the player stands; 1 = queued, 0 = busy / not owned
    int (*field_arrive)(float x, float y, float z, float yaw, uint32_t chr);  // warp, wait for the ground, summon chr; 1 = started
    // ---- append new fields below, bump N3_TRAINING_SVC_VERSION ----
} N3TrainingSvc;
N3_SVC_ASSERT_HDR(N3TrainingSvc);

#endif  // N3_TRAINING_ABI_H

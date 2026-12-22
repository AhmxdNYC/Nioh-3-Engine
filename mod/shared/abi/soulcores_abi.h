// soulcores_abi.h - "soulcores" service: what Nioh3SoulCores.dll tells other mods about its forms. C and C++. No code that runs.
// Users: the Style Meter and Training's infinite soul cores (form_use_tick, through common/soul_form_tick.h), Camera Customization
// (camera_*, camki/cam_soul.h). Each is a combo bonus (rule 4): no service = Soul Cores off or not installed = no form, camera as before.
//
//     const N3SoulCoresSvc* s = (const N3SoulCoresSvc*)N3SvcGet(core, N3_SOULCORES_SVC, 1);
//
// Every call is a lock-free read of one published value, any thread. Append-only: a new field bumps the version (N3_SVC_HAS before use).
#ifndef N3_SOULCORES_ABI_H
#define N3_SOULCORES_ABI_H
#include <stddef.h>
#include <stdint.h>
#include "n3svc.h"

#define N3_SOULCORES_SVC "soulcores"
#define N3_SOULCORES_SVC_VERSION 1u

typedef struct N3SoulCoresSvc {
    N3SvcHeader hdr;                      // N3_SVC_HDR(N3SoulCoresSvc, N3_SOULCORES_SVC_VERSION)
    uint32_t (*form_use_tick)(void);      // GetTickCount of the last soul core form start (any core, any start path); 0 = none yet
    uint64_t (*camera_session)(void);     // the running form's camera session (1, 2, ...); 0 = no form to follow now
    float (*camera_target)(void);         // the form's height over the player at the form start, game cm; 0 = none
    float (*camera_scale)(void);          // camera distance factor for the form's drawn size, 1 = the game's own
    // ---- append new fields below, bump N3_SOULCORES_SVC_VERSION ----
} N3SoulCoresSvc;
N3_SVC_ASSERT_HDR(N3SoulCoresSvc);

#endif  // N3_SOULCORES_ABI_H

// ef_ctx_keys.h - Fight Context keys (Core v4 ctx_set / ctx_get, n3engine/src/core_api.h) that EngineFix writes for other mods to read.
// Audit #25 (rule 13): the Player Log used to read Nioh3EngineFix.ini and call Nioh3EngineFix_HitStopInfo. EngineFix now publishes
// the same values here (dllmain.cpp efctx::Thread, every 100 ms, a key is written only when its value changes); a reader passes a
// default (N3CTX_EF_NONE) and shows "-" when EngineFix is not loaded. Read only, information for logs: never a decision.
// C and C++.
//   ef.hs.fix        HitStopFix live (1 / 0)                       ef.hs.p11       P11 hit-stop hook installed (1 / 0)
//   ef.vrr.fps       VRR armed this frame: the measured fps (0 = stock frame)
//   ef.vrr.tier      VRR tier (30 / 60 / 120)                      ef.hs.k1000     hit-stop drain scale x1000 this frame
//   ef.vrr.speed_k1000   game seconds per real second x1000 over the last ~0.5 s rates window (0 = not known); ef_present.cpp
//   ef.cfg.maxfps    [VRR] MaxFps      ef.cfg.fg  [Patches] FG      ef.cfg.fgtoggle  [Menu] FrameGenToggle  (EngineFix's saved ini)
#ifndef N3_EF_CTX_KEYS_H
#define N3_EF_CTX_KEYS_H
#include <stdint.h>
#define N3CTX_EF_HS_FIX "ef.hs.fix"
#define N3CTX_EF_HS_P11 "ef.hs.p11"
#define N3CTX_EF_VRR_FPS "ef.vrr.fps"
#define N3CTX_EF_VRR_TIER "ef.vrr.tier"
#define N3CTX_EF_VRR_SPEED "ef.vrr.speed_k1000"
#define N3CTX_EF_HS_K1000 "ef.hs.k1000"
#define N3CTX_EF_MAXFPS "ef.cfg.maxfps"
#define N3CTX_EF_FG "ef.cfg.fg"
#define N3CTX_EF_FGTOGGLE "ef.cfg.fgtoggle"
// audit #10: [General] ControllerFeatures as this session runs it (1 / 0), set once by the menu module at its start (controller_features.h)
#define N3CTX_EF_CTLFEAT "ef.cfg.controller_features"
// for the heartbeat and stall lines of a report (Reports tool): Engine Fix's pipeline boot list, and whether the mod menu is open
#define N3CTX_EF_MENU_OPEN "ef.menu.open"  // 1 / 0
#define N3CTX_EF_PSO_BOOT "ef.pso.boot"  // 0 = not used, else creates << 8 | 1 | (done ? 2 : 0) | (the list runs now ? 4 : 0)
#define N3CTX_EF_NONE INT64_MIN  // the default a reader passes: still this value = EngineFix has not published the key
#endif

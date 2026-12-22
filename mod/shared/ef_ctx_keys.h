// ef_ctx_keys.h - Fight Context keys (Core v4 ctx_set / ctx_get, n3engine/src/core_api.h) that EngineFix writes for other mods to read.
// Audit #25 (rule 13): the Player Log used to read Nioh3EngineFix.ini and call Nioh3EngineFix_HitStopInfo. EngineFix now publishes
// the same values here (dllmain.cpp efctx::Thread, every 100 ms, a key is written only when its value changes); a reader passes a
// default (N3CTX_EF_NONE) and shows "-" when EngineFix is not loaded. Read only, information for logs: never a decision (but
// for ef.boot*, start order). C and C++.
//   ef.hs.fix        HitStopFix live (1 / 0)                       ef.hs.p11       P11 hit-stop hook installed (1 / 0)
//   ef.vrr.fps       VRR armed this frame: the measured fps (0 = stock frame)
//   ef.vrr.tier      VRR tier (30 / 60 / 120)                      ef.hs.k1000     hit-stop drain scale x1000 this frame
//   ef.vrr.speed_k1000   game seconds per real second x1000 over the last ~0.5 s rates window (0 = not known); ef_present.cpp
//   ef.cfg.maxfps    [VRR] MaxFps      ef.cfg.fg  [Patches] FG      ef.cfg.fgtoggle  [Menu] FrameGenToggle  (EngineFix's saved ini)
//   ef.tg.ticks_k1000 / ef.tg.rendered_k1000   the frame governor's engine ticks/s and rendered fps x1000 (last ~0.5 s stats window)
//   ef.tg.cap        governor's limiter target (0 = none)          ef.tg.state     0 off, 1 governing, 2 refused, 3 VRR not armed, 4 idle
//                    The four ef.tg.* keys are absent until the first stats window; Frame Pacing's AILOG lines then say "TG unknown".
//   ef.boot        how far EngineFix's start is (N3EF_BOOT_*). Absent = it is not loaded (yet: loader_ctx.h
//                  says when the loader is done). It always ends at DONE, also when it is
//                  switched off in its own ini, so a reader that waits for it can not wait forever.
//   ef.boot.worker_cap  [Patches] WorkerCap: the job-pool cap it is about to write (from before the game sizes its pools), and from
//                  N3EF_BOOT_POOLS on the cap really in force. 0 = the game's own pool size.
//   ef.loader_cap  how many resource loads the game runs at once (10; more with [Patches] LC). Set before N3EF_BOOT_DONE.
//   Reader: Nioh3Streaming.dll (TrySync pool weight, LoadStats, and starting its hooks after EngineFix's). With the keys absent it
//   uses the game's own values.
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
#define N3CTX_EF_TG_TICKS "ef.tg.ticks_k1000"
#define N3CTX_EF_TG_RENDERED "ef.tg.rendered_k1000"
#define N3CTX_EF_TG_CAP "ef.tg.cap"
#define N3CTX_EF_TG_STATE "ef.tg.state"
// audit #10: [General] ControllerFeatures as this session runs it (1 / 0), set once by the menu module at its start (controller_features.h)
#define N3CTX_EF_CTLFEAT "ef.cfg.controller_features"
#define N3CTX_EF_BOOT "ef.boot"
#define N3EF_BOOT_NONE 0      // the default a reader passes: EngineFix is not here (yet)
#define N3EF_BOOT_STARTING 1  // loaded, waiting for the game's code
#define N3EF_BOOT_POOLS 2     // its boot-time patches are written or given up
#define N3EF_BOOT_DONE 3      // its patches are installed (or it stopped early)
#define N3CTX_EF_WORKER_CAP "ef.boot.worker_cap"
#define N3CTX_EF_LOADER_CAP "ef.loader_cap"
#define N3EF_LOADER_CAP_STOCK 10
// for the heartbeat and stall lines of a report (Reports tool): Engine Fix's pipeline boot list, and whether the mod menu is open
#define N3CTX_EF_MENU_OPEN "ef.menu.open"  // 1 / 0
#define N3CTX_EF_PSO_BOOT "ef.pso.boot"  // 0 = not used, else creates << 8 | 1 | (done ? 2 : 0) | (the list runs now ? 4 : 0)
#define N3CTX_EF_NONE INT64_MIN  // the default a reader passes: still this value = EngineFix has not published the key
#endif

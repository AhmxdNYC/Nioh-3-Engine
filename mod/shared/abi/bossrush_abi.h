// bossrush_abi.h - "bossrush" service: what Nioh3BossRush.dll tells other mods about its run. C and C++. No code that runs.
// User: the Style Meter (style_meter/style_combo.h), which keeps its own result cards back while Boss Rush's end card is due or up.
// No service = Boss Rush off or not installed = nothing is held.
// Append-only: a new field bumps the version (N3_SVC_HAS before use).
#ifndef N3_BOSSRUSH_ABI_H
#define N3_BOSSRUSH_ABI_H
#include <stddef.h>
#include <stdint.h>
#include "n3svc.h"

#define N3_BOSSRUSH_SVC "bossrush"
#define N3_BOSSRUSH_SVC_VERSION 1u

typedef struct N3BossRushSvc {
    N3SvcHeader hdr;                  // N3_SVC_HDR(N3BossRushSvc, N3_BOSSRUSH_SVC_VERSION)
    int32_t (*result_hold)(void);     // 1 while a run or its end card is up, else 0 (any thread)
    // ---- append new fields below, bump N3_BOSSRUSH_SVC_VERSION ----
} N3BossRushSvc;
N3_SVC_ASSERT_HDR(N3BossRushSvc);

// ---- the Core ctx key (n3engine/src/core_api.h ctx_get) for move cancelling. Writer: Boss Rush only: 1 = its switch [BossRush] MoveCancel
// is on, 0 = that switch or Boss Rush is off. Reader: the Combat tool: 1 = put the decide-frame hook in early, at stock speed. Never
// written (no Boss Rush, no Core v4) = not early; a run that asks for it still gets it.
#define N3CTX_RUSH_MOVE_CANCEL "rush.move_cancel"

#endif  // N3_BOSSRUSH_ABI_H

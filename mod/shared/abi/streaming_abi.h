// streaming_abi.h - "streaming" service: Nioh3Streaming.dll's live load counters for other mods (audit #1: Diagnostics' hitch
// log reads them directly instead of through EngineFix). C and C++. No code that runs.
//
//     const N3StreamingSvc* s = (const N3StreamingSvc*)N3SvcGet(core, N3_STREAMING_SVC, N3_STREAMING_SVC_VERSION);
//     int act[2], pend[2]; if (s && s->loader_queues(act, pend)) ...
// Both calls are lock-free reads of counters, any thread. A missing service (Streaming off or not installed) means "no data"
// (show "-"), never an error. Append-only: a new field bumps N3_STREAMING_SVC_VERSION (N3_SVC_HAS before use).
#ifndef N3_STREAMING_ABI_H
#define N3_STREAMING_ABI_H
#include <stddef.h>
#include <stdint.h>
#include "n3svc.h"

#define N3_STREAMING_SVC "streaming"  // offered to others: the game's loader queues, for any mod that wants to show them
#define N3_STREAMING_SVC_VERSION 1u

typedef struct N3StreamingSvc {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3StreamingSvc, N3_STREAMING_SVC_VERSION)
    // The game's two loader queues: active and pending jobs now. 0 = LoadStats is not running (no counters).
    int32_t (*loader_queues)(int32_t act[2], int32_t pend[2]);
    // zlib chunks being inflated right now (all threads); -1 = not measured.
    int32_t (*inflates_now)(void);
    // ---- append new fields below, bump N3_STREAMING_SVC_VERSION ----
} N3StreamingSvc;
N3_SVC_ASSERT_HDR(N3StreamingSvc);

#endif  // N3_STREAMING_ABI_H

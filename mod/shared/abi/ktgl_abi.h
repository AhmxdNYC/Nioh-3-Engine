// ktgl_abi.h - the Ktgl tool's service (Nioh3Ktgl.dll, mod/tools/ktgl; spec tools/README-tools.md). C and C++.
// The engine's KtglTokenHandlerTable (185 x u64 handler pointers, v2.02 RVA 3C02220, found by each user with Grva) is wrapped by two
// modules of two mods: frame overlap (FO, Nioh3FramePacing.dll) swaps 7 entries and first checks they still hold the engine's
// handlers; the replay profiler (RPF, Nioh3Diagnostics.dll) wraps all 185 and chains whatever is there. So FO must go in before RPF.
// This tool is the one process-wide owner of that order (it used to be a flag inside EngineFix both DLLs called back into).
//   start_wrapper(w, owner): call it first in a wrapper's Start. 1 = go (no later wrapper has started yet; w is now the latest);
//                            0 = a later wrapper already started: stay out of the table (log it). Atomic, any thread.
//   started():               the latest wrapper that started (N3KTGL_WRAP_NONE when none).
// Types only, no code that runs.
#ifndef N3_KTGL_ABI_H
#define N3_KTGL_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_KTGL_SVC "ktgl"
#define N3_KTGL_VERSION 1

// wrappers in install order (a lower value must start first)
#define N3KTGL_WRAP_NONE 0
#define N3KTGL_WRAP_FO 1   // frame overlap (FramePacing)
#define N3KTGL_WRAP_RPF 2  // replay profiler (Diagnostics)

typedef struct N3KtglApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3KtglApi, N3_KTGL_VERSION)
    uint32_t token_count;  // 185 (the table's entries)
    uint32_t reserved;
    int32_t (*start_wrapper)(int32_t wrapper, const char* owner);
    int32_t (*started)(void);
} N3KtglApi;
N3_SVC_ASSERT_HDR(N3KtglApi);
#endif

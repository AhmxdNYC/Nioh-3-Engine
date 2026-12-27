// start_abi.h - Core's service "start": how far the work on the game's own start is. C and C++. Types only.
// Two mods may patch the same code while the game starts, so one waits until the other is through. Whoever patches says how far it is; whoever has to come
// after reads the keys below. The keys name nobody: the reader does not learn, or need to know, which mod it is.
// Core writes the keys (ctx_get reads them on any thread, also in a DLL that starts before the services). Absent = nobody works on the start (yet:
// shared/loader_ctx.h says when every mod is loaded).
// One owner: the first that says a stage. Another name is refused, so nobody can end a wait that is not his. Whoever says STARTING must say DONE on every
// way out, else the others wait until their own time limit.
#ifndef N3_START_ABI_H
#define N3_START_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_START_SVC "start"
#define N3_START_VERSION 1

#define N3CTX_START_STAGE "start.stage"  // N3START_*
#define N3START_NONE 0      // the default a reader passes: nobody works on it (yet)
#define N3START_STARTING 1  // loaded, waiting for the game's code
#define N3START_POOLS 2     // what has to be in before the game sizes its thread pools is written or given up
#define N3START_DONE 3      // every patch is in (or it stopped early)

// How many threads the game's job pool may get: the cap about to be written, and from N3START_POOLS on the one really in force. 0 = the game's own size
#define N3CTX_START_WORKER_CAP "start.worker_cap"
// How many resource loads the game runs at once. Said before N3START_DONE. Absent = the game's own number
#define N3CTX_START_LOADER_CAP "start.loader_cap"
#define N3START_LOADER_CAP_STOCK 10
#define N3START_CAP_NONE INT64_MIN  // the default a reader passes for a cap

typedef struct N3StartApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3StartApi, N3_START_VERSION)
    // Any thread, but not in a DllMain (no call into another module there): Nioh3Mod_Init runs before the next mod is loaded. 1 = said, 0 = no name, or somebody else works on the start.
    int32_t (*stage)(const char* owner, int32_t stage);
    int32_t (*worker_cap)(const char* owner, int32_t cap);
    int32_t (*loader_cap)(const char* owner, int32_t cap);
    // ---- append below, bump N3_START_VERSION ----
} N3StartApi;
N3_SVC_ASSERT_HDR(N3StartApi);
#endif

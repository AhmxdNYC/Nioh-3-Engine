// Tokoyami Watch split (TASK #197465, human #197461): Dark Realm enter / exit log as its own mod (Nioh3TokoyamiWatch.dll).
// Training gives the DLL one callback that names the bosses it tracks (AcdCollect); the DLL does not link Training.
#ifndef N3_TK_HOST_H
#define N3_TK_HOST_H
#include <stdint.h>
#define N3_TK_VERSION 1
#define N3_TK_HOST_VERSION 1
typedef struct TkHost {
    uint32_t version;
    void (*BossSummary)(char* out, int cap);  // "name (chr X, HP a/b, Ki c/d); ..." or "none"
} TkHost;
typedef struct TokoyamiWatchApi {
    uint32_t version;
    void (*LoadIni)(const char* ini);  // [Summon] TokoyamiLog (default 1)
    void (*Tick)(void);                // game thread, every pump tick
} TokoyamiWatchApi;
#endif

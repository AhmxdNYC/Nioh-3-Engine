// loaderwaits.h - Loading and streaming waits, and the loader request cap (LC, LW, MLM, TSQ, TSM, UTM).
#pragma once
#include "../ef_feature.h"

extern "C" {
void caveLdWait();
void caveLdSig();
void caveMlm();
void caveTsqReq();
void caveTsqSync();
void caveTsmStep();
void caveTsmCheck();
void caveUtm();
}

namespace loaderwaits {

// [Patches] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
    int lc = 0, lw = 0;  // 1.7.14 (loading / game-logic; ini only, next launch)
    int mlm = 1, tsq = 1, tsm = 1, utm = 1;  // v1.9.18 streaming & cache spin-lock fixes (default ON)
};
extern Settings set;

extern const ef::Feature kLC, kLW, kMLM, kTSQ, kTSM, kUTM;

extern int g_loaderCap;    // told to Core's service "start" (loader_cap), for load statistics
extern int g_lcCapWanted;  // read by BuildRepl (dllmain.cpp)

// 30 s log lines: dllmain's stats thread calls them where these lines have always been, so the log order stays
void LogSpins(int sec);  // MLM, TSQ, TSM, UTM
void LogLwTotals();

}  // namespace loaderwaits

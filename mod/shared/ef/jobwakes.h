// jobwakes.h - Job system: wake gate, wake counters, wake-one gate, effect skip, wake order, priority loads, help-step backoff (WK, WS, WG, ED, WF, J2, NS, PFG, RWb).
#pragma once
#include "../ef_feature.h"

extern "C" {
void caveWakeGate();
void caveWs0();
void caveWs1();
void caveWs2();
void caveWs3();
void caveWs4();
void caveWs5();
void caveWsSleep();
void caveEdKick();
void caveEdJoin();
void caveJ2Prio1();
void caveJ2Prio2();
void caveJ2Prio3();
void caveJ2Prio4();
void caveJ2Prio5();
void caveNoSleepPause();
// the menu: WK's live switch and counts
extern uint32_t wk_enable, wk_skipped, wk_kept;
}

namespace jobwakes {

// [Patches] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
    int wk = 1;
    // worker wakes (1.3.0)
    int wakeStats = 0, ed = 0;
    int wg = 0, wgMaxPending = 1, wgWindowUs = 2000, wgAuto = 0;
    int rwb = 0;
    // v1.9.18 KIDS Job Scheduler Batch 1 (WF/J2 default ON; NS/PFG opt-in)
    int wf = 1, j2 = 1, ns = 0, pfg = 0;
    int nsPauses = 8, nsYieldEvery = 32;
};
extern Settings set;

extern const ef::Feature kWK, kWS, kWG, kED, kWF, kJ2, kNS, kPFG, kRWb;
// only read settings: these [Tuning] keys are read later than their fix's own key
extern const ef::Feature kWGTuning, kNSTuning;

bool WkInstalled();
volatile long long* WgSkipped();  // the menu's count of skipped wakes

// 30 s log lines: dllmain's stats thread calls them where these lines have always been, so the log order stays
void LogWakeStats(int sec);
void LogWg(int sec);
void StartWkRate();  // WK's part of "stats/s" counts from here

}  // namespace jobwakes

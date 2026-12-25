// kidswaits.h - Busy waits of the KIDS task system turned into real waits (RD, MW, AW, AX, PD, FWP).
#pragma once
#include "../ef_feature.h"

extern "C" void caveRDWait();
extern "C" void caveRDWake();
extern "C" void caveMW();
extern "C" void caveMWWake();
extern "C" void caveAJ();
extern "C" void caveAR();
extern "C" void caveAWWake();
extern "C" void caveSRJ();
extern "C" void caveMWC();
extern "C" void cavePDS();
extern "C" void caveFwp();

namespace kidswaits {

// [Patches] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
    int mw = 0, rd = 0;
    int aw = 0;  // #751 KIDS worker-task waits (0 stock, 1 wait/wake, 2 = 1 + kick once per round)
    int ax = 0;  // #185491 AW extras SRJ + MWC (needs AW installed)
    int pd = 0;  // #185491 present-queue drain spin backoff
    int fwp = 0, fwpSpinUs = 200, fwpSleepUs = 100;  // #101247 frame-wait park (0 stock, 1 park, 2 measure-only)
    int waitSpinUs = 0;  // MW / AW: check this long before the sleep while a processor is free (0 = sleep at once)
};
extern Settings set;

extern const ef::Feature kRD, kMW, kAW, kAX, kPD, kFWP;

// the groups' publication flags: ApplyGroup (dllmain.cpp) sets them on a rollback it cannot confirm
extern bool g_rdInstallUncertain, g_mwInstallUncertain, g_awInstallUncertain, g_axInstallUncertain, g_pdInstallUncertain;

// 30 s log lines: dllmain's stats thread calls them where these lines have always been, so the log order stays
void LogFwp(int sec, int64_t qpcFreq);
void LogTotals();  // RD, MW, AW, AX, PD

}  // namespace kidswaits

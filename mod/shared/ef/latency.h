// latency.h - Input latency: late input kick and the timestamp probes (IK, TS).
#pragma once
#include "../ef_feature.h"

extern "C" {
// caves.asm (patches_gen.h target table)
void caveIkKick();
void caveIkPadWait();
void caveTsL();
void caveTsW();
void caveTsB();
void caveTsP();
// what dllmain hands to a profiler (diag_feed.h: Diagnostics' PadLatency)
extern uint32_t lat_ts;
extern uint64_t lat_ringidx;
extern uint8_t lat_ring[];
}

namespace latency {

// [Patches] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
    // input latency (1.2.0)
    int ik = 0, ts = 0, ikCapMs = 0;
    bool tsForPad = false;  // 1.7.35: TS probes on only because Diagnostics' PadLatency needs their frame stamps
};
extern Settings set;

extern const ef::Feature kIK, kTS;

void WantStamps();                  // before the installs: a profiler reads lat_ring, so the TS probes go in though [Patches] TS is off
bool TsInstalled();                 // the TS probes write lat_ring this session
void StatsBegin();                  // the stats thread starts: the first 30 s line counts from here
extern volatile long g_tsInDispUs;  // input -> display of the last probes, microseconds, -1 = not known (menu)

}  // namespace latency

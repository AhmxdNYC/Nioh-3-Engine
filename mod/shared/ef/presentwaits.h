// presentwaits.h - Present and GPU-fence waits, and the frame-latency handle leak (W6, GF, WL).
#pragma once
#include "../ef_feature.h"

// caves.asm (patches_gen.h target table)
extern "C" {
void caveW6();
void caveW6Wake();
void caveGf1();
void caveGf2();
void caveWL();
void caveDpwWait(uint8_t* dev);
void caveDpwUpdate(void* pool, uint8_t* dev);
}

namespace presentwaits {

// [Patches] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
    int w6 = 0, w6SpinUs = 50, w6TimeoutMs = 1;
    // GPU-fence waits (1.4.0)
    int gf = 0, gfTimeoutMs = 100;
    // waitable-handle leak fix (1.5.0): on by default (Windows leaks one handle per frame; never triggers under Proton)
    int wl = 1;
    // LoadOnlyCpuFixes (loadonly.cpp): GF / W6 installed but on only inside 58A; *User = the keys as written in the ini
    int gfUser = 0, w6User = 0;
    int dpw = 0;  // DPW: the frame's first token goes over before the wait for the last Present (0 stock, 1 on, 2 installed but off)
};
extern Settings set;

extern const ef::Feature kW6, kGF, kWL, kDPW;

void ApplyLoadOnly(bool loadOnly);  // end of LoadConfig: keeps the user's own choice, then installs W6 and GF for LoadOnly
volatile uint32_t* GfSwitch();      // the live switch, null = not installed
volatile uint32_t* W6Switch();
// DPW asks this once a second: true = the frame rates are measured and no generated frames reach the screen. null = not known
extern bool (*noGeneratedFrames)();
void StatsBegin();                  // the stats thread starts: the first 30 s line counts from here

// counters for the menu and a profiler
extern volatile long g_w6Waits, g_w6Sleeps, g_gfWaits, g_gfFallbacks;
extern volatile long long g_w6Ticks, g_gfTicks;

}  // namespace presentwaits

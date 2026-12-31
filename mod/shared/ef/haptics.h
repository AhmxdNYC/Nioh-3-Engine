// haptics.h - PlayStation pad haptics thread spin (HV).
#pragma once
#include "../ef_feature.h"

extern "C" void caveHapSleep();  // #165354: haptic stream loop pacing

namespace haptics {

// [Patches] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
    int hv = 1;  // #165354 (report #193): sleeps 1 ms per pass of the PlayStation-pad haptic stream loop (stock: spins a core)
};
extern Settings set;

extern const ef::Feature kHV;

}  // namespace haptics

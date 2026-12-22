// haptics.h - PlayStation pad haptics thread spin (HV).
#pragma once
#include "../ef_feature.h"

namespace haptics {

// [Patches] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
};
extern Settings set;

extern const ef::Feature kHV;

}  // namespace haptics

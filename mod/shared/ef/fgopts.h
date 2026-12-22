// fgopts.h - FSR frame generation: copy-job guard, one more queued frame, async compute, composite wait (FGC, FGQ, FGA, FGU).
#pragma once
#include "../ef_feature.h"

namespace fgopts {

// [Patches] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
};
extern Settings set;

extern const ef::Feature kFGC, kFGQ, kFGA, kFGU;

}  // namespace fgopts

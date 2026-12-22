// loaderwaits.h - Loading and streaming waits, and the loader request cap (LC, LW, MLM, TSQ, TSM, UTM).
#pragma once
#include "../ef_feature.h"

namespace loaderwaits {

// [Patches] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
};
extern Settings set;

extern const ef::Feature kLC, kLW, kMLM, kTSQ, kTSM, kUTM;

}  // namespace loaderwaits

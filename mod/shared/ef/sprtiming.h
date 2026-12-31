// sprtiming.h - SPR: runtime PSO create / upload-heap fallback timing (measurement only).
#pragma once
#include "../ef_feature.h"

extern "C" {
void caveSprG();
void caveSprU();
}

namespace sprtiming {

// Values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
    int spr = 0;
};
extern Settings set;

extern const ef::Feature kSPR;

}  // namespace sprtiming

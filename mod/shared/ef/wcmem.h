// wcmem.h - Read-modify-write on write-combined memory: W1 (glyph padding clear) and W2 (four independent sites), patched in place.
#pragma once
#include "../ef_feature.h"

namespace wcmem {

// Values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
    int w1 = 1, w2 = 1;
};
extern Settings set;

extern const ef::Feature kW1, kW2;

}  // namespace wcmem

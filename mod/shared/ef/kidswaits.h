// kidswaits.h - Busy waits of the KIDS task system turned into real waits (RD, MW, AW, AX, PD, FWP).
#pragma once
#include "../ef_feature.h"

namespace kidswaits {

// [Patches] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
};
extern Settings set;

extern const ef::Feature kRD, kMW, kAW, kAX, kPD, kFWP;

}  // namespace kidswaits

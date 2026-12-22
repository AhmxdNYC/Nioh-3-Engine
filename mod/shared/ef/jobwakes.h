// jobwakes.h - Job system: wake gate, wake counters, wake-one gate, effect skip, wake order, priority loads, help-step backoff (WK, WS, WG, ED, WF, J2, NS, PFG, RWb).
#pragma once
#include "../ef_feature.h"

namespace jobwakes {

// [Patches] / [Tuning] values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
};
extern Settings set;

extern const ef::Feature kWK, kWS, kWG, kED, kWF, kJ2, kNS, kPFG, kRWb;

}  // namespace jobwakes

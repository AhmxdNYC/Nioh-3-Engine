// trip_label_abi.h - forwarder for one release: N3TripLabel moved into the Arena Trip tool's ABI (shared/abi/trips_abi.h, batch C).
// The layout and N3TRIPLABEL_VERSION are unchanged. New code includes abi/trips_abi.h and calls N3TripsApi.label.
#pragma once
#include "abi/trips_abi.h"
// The old Training export (kept as a forwarder to the Trips tool for one release).
typedef int (*N3TripLabelSetFn)(const N3TripLabel* label);
#define N3TRIPLABEL_EXPORT "Nioh3Training_TripLabel"

// trip_label_abi.h - what the next arena trip is, for its loading screen: Nioh3BossRematch (the menu / Boss Rush driver that starts the
// trip, any thread) -> Nioh3Training_TripLabel (Training, which owns the entry loading screen and hands its two lines to
// Nioh3EngineFix_LoadScreen). Plain C, fixed size, no pointers.
// Training uses a label only for the trip it names (bossMission / arenaMission match the trip) and only for N3TRIPLABEL_LEASE_MS after it
// was sent; otherwise it builds the lines from its own view of the trip (mode from the export that started it, names from its arena table).
// Grow only by appending fields and raising N3TRIPLABEL_VERSION; Training accepts size >= N3TRIPLABEL_V1_SIZE (the newer fields of an older
// sender read as zero). An older Training has no export: the sender skips it and the screen keeps its old generic text.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define N3TRIPLABEL_VERSION 1
#define N3TRIPLABEL_LEASE_MS 120000u  // a cross-world trip can hold its cover ~60 s; the native entry route waits for the mission load too

enum { N3TRIP_UNKNOWN = 0, N3TRIP_BOSS_MATCH = 1, N3TRIP_TRAINING = 2, N3TRIP_BOSS_RUSH = 3, N3TRIP_MODE_COUNT = 4 };  // mode

typedef struct N3TripLabel {
    uint32_t size, version;
    int32_t mode;                        // N3TRIP_*
    uint32_t bossMission, arenaMission;  // the trip this label is for (Training's arena table missions); 0 = none (an arena-only trip has no boss)
    int32_t index, total;                // Boss Rush: the 1-based boss of the run and the run's length; 0 = unknown
    char run[48];                        // Boss Rush: the run's name (preset / "Custom"); "" = unknown
    char boss[48];                       // the boss fought on this trip; "" = none / unknown
    char arena[48];                      // the arena's display name; "" = unknown
} N3TripLabel;
#define N3TRIPLABEL_V1_SIZE ((uint32_t)sizeof(N3TripLabel))  // version 1 ends with arena

// Training export: copies the label (null = forget the last one). Returns 1 when kept, 0 when refused (bad size / version / mode).
typedef int (*N3TripLabelSetFn)(const N3TripLabel* label);
#define N3TRIPLABEL_EXPORT "Nioh3Training_TripLabel"

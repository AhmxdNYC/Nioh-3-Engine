// ef_boot_calc.h - which copy of Engine Fix may say how far the start is (shared/abi/start_abi.h), and what. Pure: tests/boot_copies_test.cpp.
// Streaming puts its hooks in when the stage says DONE (streaming/st_boot_calc.h), so only the copy that patches the game may say it
// while it still patches. Two copies in one process happen: an ASI loader and Nioh3ModLoader each load one.
#pragma once
#include <cstdint>

#include "../../shared/abi/start_abi.h"

namespace efboot {

enum class End {
    kRan,         // this copy patched the game
    kDisabled,    // [General] Enabled=0 in its ini: it never asked to be the one copy
    kSecondCopy,  // another copy patches the game
};

// Right after the load: a value that is there already belongs to a copy that was loaded before this one.
inline bool SayStarting(int64_t boot) { return boot <= N3START_NONE; }

// The start is over. otherRuns: another copy is the one copy (efrt::AnyCopyRuns, asked by a disabled copy).
inline bool SayDone(End end, bool otherRuns) { return end == End::kRan || (end == End::kDisabled && !otherRuns); }

}  // namespace efboot

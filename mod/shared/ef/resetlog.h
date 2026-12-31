// resetlog.h - RS: logs the result of every display reset, swapchain / device recreate (GitHub #215/#216; measurement only).
#pragma once
#include "../ef_feature.h"

extern "C" void caveRs();  // pmode.asm

namespace resetlog {

// Values as resolved at start (tests/golden_config.cpp checks every field by name)
struct Settings {
    // GitHub #215/#216 [Debug] ResetLog: log the result of every display reset (swapchain/device recreate); measurement only
    int rsLog = 1;
};
extern Settings set;

extern const ef::Feature kRS;

}  // namespace resetlog

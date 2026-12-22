// cf_look.h - the color filter's drawer (cf_look.cpp): the game's LUT composite PSOs get a graded twin through the Pso tool
// (shared/abi/pso_abi.h, "pso"); the tool's command-list hook binds the twin while the look is on.
#pragma once
#include <cstddef>
#include <cstdint>
#include "../n3engine/src/core_api.h"
#include "../shared/abi/colorfilters_abi.h"

namespace cflook {

// The look to draw now (Color Filters' own state: Off while the mod is off) and its generation; live = [Look] Live.
using CurrentFn = uint32_t (*)(N3CfSettings* out, int32_t* live);
using LogFn = void (*)(const char* fmt, ...);

// From Nioh3Mod_Init, after the ini is read. Arms (registers a PSO observer with the Pso tool) when Live = 1 or the look is on;
// writes ctx N3CTX_LOOK_ARMED. No Pso tool: one log line, the filter stays off.
void Start(const Nioh3CoreApi* core, CurrentFn current, LogFn log);
bool Armed();
// "ON: 2 composite PSO(s), 2 twin(s) made, 0 failed, 0 skipped, 12345 binds, patch 40 us"
const char* Status(char* buf, size_t n);

}  // namespace cflook

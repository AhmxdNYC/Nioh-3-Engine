// loadphases.h - [Profiler] LoadPhases: how long each phase of the game's start and of every load takes. Measurement only: reads the
// game's memory every 5 ms, no hook. One "LoadPhases #n" line per start or load. Also runs with [Patches] ShortLoadEnd.
#pragma once
#include "ioctx.h"

namespace loadphases {
bool Wants(const ioctx::Ctx& io);
void Start(const ioctx::Ctx& io);  // after gamerva::Verify
}

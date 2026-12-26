// openfiles.h - the game's cap of 64 open archive files: [Profiler] OpenFileLog measures it, [Patches] OpenFileLimit raises it when the
// tables of the file layer below have the room (openfiles_calc.h).
#pragma once
#include "ioctx.h"

namespace openfiles {
bool Wants(const ioctx::Ctx& io);  // either key is on
void Start(const ioctx::Ctx& io);  // after gamerva::Verify; does nothing when both are off
}

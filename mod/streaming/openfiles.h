// openfiles.h - the game's cap of 64 open archive files: [Profiler] OpenFileLog measures it, [Patches] OpenFileLimit raises it when the
// tables of the file layer below have the room (openfiles_calc.h).
#pragma once
#include "ioctx.h"

namespace openfiles {
bool Wants(const ioctx::Ctx& io);  // either key is on, or [Profiler] LateLog
bool Asked(const ioctx::Ctx& io);  // one of its own two keys: a missing address is a line in the report
void Start(const ioctx::Ctx& io);  // after gamerva::Verify; does nothing when both are off
bool AtLimit();                    // the cap is reached at this moment; false while nothing measures
}

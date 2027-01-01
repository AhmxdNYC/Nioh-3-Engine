// proporder.h - [Patches] NearFirst: props close to the player are loaded before far ones. [Profiler] PropLog: how long they take.
// (proporder_calc.h)
#pragma once
#include "ioctx.h"

namespace proporder {
bool Asked(const ioctx::Ctx& io);  // one of its own two keys: a missing address is a line in the report
bool Wants(const ioctx::Ctx& io);  // either key is on
void Start(const ioctx::Ctx& io);  // after gamerva::Verify; does nothing when both are off
}

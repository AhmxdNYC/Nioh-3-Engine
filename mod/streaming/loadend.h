// loadend.h - [Patches] ShortLoadEnd: after everything is loaded the game holds the player for 1.67 s more (docs/loading-ideas.md). It has
// a shorter wait of 0.5 s for some cases; with this on it takes that one in every solo load. Online nothing changes.
#pragma once
#include "ioctx.h"

namespace loadend {
bool Wants(const ioctx::Ctx& io);
void Start(const ioctx::Ctx& io);  // after gamerva::Verify; does nothing when off
}

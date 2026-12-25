// rm_endbox.h - the end gate of a Boss Match or Picture Scroll opens our page (Fight again / Leave) instead of the game's own box.
// The box itself is the Trips tool's (tools/trips/trips_gate_box.h): here is only when that gate is ours. A fight in place (rm_reach.h) has the tool's Return object instead. Owns no state but "held".
#pragma once

namespace addon {
namespace rematch {
void EndBoxTick();  // every game tick
}  // namespace rematch
}  // namespace addon

// ef_early.h - what starts before the game's code is unpacked and before the engine creates its D3D12 device: what Engine Fix
// wants from the Pso tool.
#pragma once
#include "ef_start.h"

namespace efearly {
void Start(const efstart::Ctx& c);
}

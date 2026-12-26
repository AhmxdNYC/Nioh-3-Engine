// ef_fgstate.h - the game's frame generation as Engine Fix reads it for its Frame Gen page (texts: shared/fg_state_calc.h).
#pragma once
#include <cstdint>
#include "../../shared/fg_state_calc.h"

namespace fgstate {

inline const char* const kSites[] = {"ef_fgstate.cpp", nullptr};  // whose game addresses Read needs (gamerva::LayoutOk)

// Any thread. base = Nioh3.exe; only after LayoutOk(kSites). The rates come from the Present tool, the pause from the GameState tool:
// without one of them the state is less exact ("measuring...").
Status Read(const uint8_t* base);

}  // namespace fgstate

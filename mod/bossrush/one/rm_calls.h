// rm_calls.h - the game functions Boss Rematch calls: replay menu, cleared check, mission request and return, Picture Scroll request.
// Owns: nothing. Game thread only.
#pragma once
#include "rm_base.h"

namespace addon {
namespace rematch {

int ReplayMenuBusy();
int CallOpenReplay();
bool CallCleared(uint64_t db, uint32_t id, uint8_t& out);
int CallRequestById(uint16_t id, uint8_t slot, uint32_t start);
int CallLoadingScreenEnd();
int StageWorld(int* stage);
int CallEmakiRequest(const N3ScrollKey& key);
int CallReturn();
}  // namespace rematch
}  // namespace addon

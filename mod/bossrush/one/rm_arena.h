// rm_arena.h - what is learned about an arena while playing (position, ids, white dot), and whether a row can be started.
// Owns: nothing that outlives a call, except the recording's own counters.
#pragma once
#include "rm_base.h"

namespace addon {
namespace rematch {

void HkLesson(uint64_t ctx, uint64_t, uint64_t, uint64_t, const uint64_t*);
void HkDotIndex(uint64_t ctx, uint64_t, uint64_t, uint64_t, const uint64_t*);
void HkDot(uint64_t ctx, uint64_t, uint64_t, uint64_t, const uint64_t*);
void HkArena(uint64_t, uint64_t, uint64_t, uint64_t, const uint64_t*);
const char* CanStart(int row, uint32_t& kind);
const char* CanFight(int row);
const char* CanShrine(int row);
const char* CanArena(int row);
}  // namespace rematch
}  // namespace addon

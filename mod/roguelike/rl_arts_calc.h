// rl_arts_calc.h - Roguelike: questions about the list of all Martial Arts (rl_arts_gen.h). Pure. Tests: tests/rl_content_test.cpp.
#pragma once
#include "rl_arts_gen.h"

namespace rl {
inline const FullArt* FullArtOf(uint16_t id) { for (const FullArt& a : kFull) if (id && a.id == id) return &a; return nullptr; }
// the art a level, a follow-up or another form belongs to; anything else is itself. A rule on an art then holds for all of it
inline uint16_t ArtRoot(uint16_t id) { const FullArt* a = FullArtOf(id); return a && a->root ? a->root : id; }
}  // namespace rl

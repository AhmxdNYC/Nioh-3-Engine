// game_rvas.h - named v2.02 RVAs that BossRematch uses at more than one place (rewrite M10 P7).
// Always used as Grva(kName): Grva (gamerva.h) maps the v2.02 RVA to this build's address through rvas.json, and
// tools/check_fixed_rvas.py resolves `Grva(kName)` through these definitions (keep the `kName = 0x...` form).
// One-off addresses stay inline at their use. S25: the soul core form addresses moved to mod/soulcores/sc_game_rvas.h.
#pragma once
#include <cstdint>

// globals
constexpr uint32_t kClearDbGlobal = 0x4751848;     // sites g:ClearDb: [+8] = mission state (LvSync, mission ids)


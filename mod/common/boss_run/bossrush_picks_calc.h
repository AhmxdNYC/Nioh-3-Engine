// bossrush_picks_calc.h - Boss Rush "Run picks": the run's cards (common/run_cards_calc.h and its parts, shared with Roguelike) under Boss Rush's names,
// and what is Boss Rush's alone. Pure: common/tests/rush_picks_test.cpp.
#pragma once
#include <string>
#include "../run_cards_offer_calc.h"

namespace brush {
using namespace n3run;

// runs with picks keep records of their own. "picks3": cards for builds, elite fights and the trader (2026-12-24), a code gives other cards than before; a fixed code is known beforehand, so it is its own record too
inline std::string PickRecTag(bool on, int fixedCode) { return !on ? std::string() : fixedCode ? "-picks3-" + std::to_string(fixedCode) : std::string("-picks3"); }

}  // namespace brush

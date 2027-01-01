// propsteps_sites.h - the game code that proves what propsteps.h reads is where it says (keys of rvas.json, 3.00.02 in brackets). Nothing is
// changed there. The patterns hold the offsets and numbers themselves, so a game that moved them has no "PropSteps:" and "PropPlaces:" lines.
#pragma once
#include <cstdint>
#include "../shared/gamerva.h"

namespace propsteps {
constexpr uint32_t kSiteLine = 0x1FEE45;    // [9D505] the loader's second list: +200h and +210h
constexpr uint32_t kSitePlaces = 0x1FEC03;  // [9D323] its places: +238h (end), +230h (begin)
constexpr uint32_t kSiteFiles = 0x49B3E;    // [9ED76] a request's step +0Ch = 28h
constexpr uint32_t kSiteFiner = 0x49B88;    // [9EDC0] = 29h
constexpr uint32_t kSiteDetail = 0x49D05;   // [9EF3D] = 2Ah, then -1
inline bool Known(bool knownBuild) {
    return gamerva::SitesOk(knownBuild, "propsteps_sites.h") && Grva(kSiteLine) && Grva(kSitePlaces) && Grva(kSiteFiles) && Grva(kSiteFiner) && Grva(kSiteDetail);
}
}  // namespace propsteps

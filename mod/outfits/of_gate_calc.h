// of_gate_calc.h - may the next change run on this frame? The GameState tool's sample (abi/gamestate_abi.h) turned into the menu /
// control half of outfits::Gate. Pure; tests/of_gate_test.cpp. Anything that is not known counts as "not now".
#pragma once
#include <cstdint>
#include "../shared/abi/gamestate_abi.h"

namespace ofgate {

constexpr uint32_t kNeedCaps = N3GS_CAP_FLAGS | N3GS_CAP_MENU | N3GS_CAP_CONTROL;    // what the tool must have found
constexpr uint32_t kNeedKnown = N3GS_MENU | N3GS_PAUSED | N3GS_CONTROL_OFF;          // what a sample must be able to say
constexpr uint32_t kFreshMs = 250;   // an older sample = frames stopped ("the game is paused")
constexpr uint32_t kSettleMs = 300;  // the tool's own debounce is 120-250 ms: its first samples after a start say nothing yet

enum Found { kSearching, kReady, kNotHere };
inline Found CapsFound(uint32_t caps) {
    if (!(caps & N3GS_CAP_SEARCHED)) return kSearching;
    return (caps & kNeedCaps) == kNeedCaps ? kReady : kNotHere;
}
struct Menus {
    bool usable = false;               // the sample may be trusted now
    bool gameMenu = true, controlOff = true;
};
// Follows one stretch of samples (from svc_acquire to svc_release): usable once they have run for kSettleMs without a gap.
struct Watch {
    uint64_t since = 0;
    void Reset() { since = 0; }
    Menus Read(bool have, const N3GameState& s, uint64_t now) {
        Menus m;
        if (!have || !s.samples || s.age_ms > kFreshMs) {
            since = 0;
            return m;
        }
        if (!since) since = now ? now : 1;
        m.usable = now - since >= kSettleMs;
        if ((s.known & kNeedKnown) != kNeedKnown) return m;  // can't tell: both stay "on"
        m.gameMenu = (s.on & N3GS_GATE_PAD) != 0;
        m.controlOff = (s.on & N3GS_CONTROL_OFF) != 0;
        return m;
    }
};

}  // namespace ofgate

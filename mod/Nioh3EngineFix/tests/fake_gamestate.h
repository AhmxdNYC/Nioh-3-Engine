// fake_gamestate.h - a GameState tool for the menu tests: it answers what the test puts in g_state. Install() puts it where the menu
// looks (common/game_menu.h). The tool's rules and the menu's gates: tools/gamestate/tests.
#pragma once
#include "../../common/game_menu.h"

namespace fakegs {
inline N3GameState g_state;
inline int g_flags = 0;  // stop_flags(): the live stop bytes
inline void Say(uint32_t on, int reason, int blocks = 0) {  // one sample: every signal known, these on
    ++g_state.samples;
    g_state.known = 0x7F;
    g_state.on = on;
    g_state.reason = reason;
    g_state.input_blocks = blocks;
}
inline uint32_t Caps() { return N3GS_CAP_SEARCHED | N3GS_CAP_FLAGS | N3GS_CAP_MENU | N3GS_CAP_CONTROL | N3GS_CAP_BLOCKS; }
inline int32_t Get(N3GameState* o) { *o = g_state; o->size = sizeof *o; return g_state.samples != 0; }
inline int32_t Flags() { return g_flags; }
inline int32_t MenuNow() { return (g_state.on & N3GS_MENU_NOW) ? 1 : 0; }
inline int32_t Sample() { return 0; }
inline uint32_t Mask(uint32_t) { return N3GS_STOP_PAUSED; }
inline const N3GameStateApi g_api = {N3_SVC_HDR(N3GameStateApi, N3_GAMESTATE_VERSION), Caps, Get, Flags, MenuNow, Sample, Mask};
inline void Install(bool there) { g_n3gm = {}; if (there) g_n3gm.api = &g_api; }
}  // namespace fakegs

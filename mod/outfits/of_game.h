// of_game.h - the two game reads the safety gate needs besides the GameState tool: is this an online / co-op session, is a player
// loaded. Addresses: of_addr.h. No hook, no call, no write.
#pragma once
#include <windows.h>
#include <cstdint>
#include "of_addr.h"

namespace ofgame {

// The net manager's "connected" byte or the play mode's online word. Not found / not readable = treat as online.
inline bool OnlineNow() {
    const ofaddr::Session& s = ofaddr::g.session;
    if (!s.net || !s.mode) return true;
    __try {
        const uint8_t* net = *reinterpret_cast<uint8_t* const*>(s.net);
        if (net && net[outfits::kNetConnectedOff]) return true;
        const uint8_t* pm = *reinterpret_cast<uint8_t* const*>(s.mode);
        return pm && *reinterpret_cast<const int32_t*>(pm + outfits::kModeOnlineOff) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
}
// 1 local player loaded, 0 none, -1 can't tell (then the save's own data decides, outfits::GameTick)
inline int PlayerNow() {
    const ofaddr::Session& s = ofaddr::g.session;
    if (!s.players) return -1;
    __try {
        const uintptr_t t = *reinterpret_cast<const uintptr_t*>(s.players);
        if (!t) return 0;
        return *reinterpret_cast<const uintptr_t*>(t + s.playerSlot0) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

}  // namespace ofgame

// ef_fgstate.cpp - see ef_fgstate.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../../common/game_menu.h"
#include "../../shared/abi/present_abi.h"
#include "../../shared/gamerva.h"
#include "ef_fgstate.h"
#include "ef_present.h"

namespace fgstate {
namespace {
constexpr uint32_t kRvaFrameGen = 0x45BB008;  // the game's option values
constexpr uint32_t kRvaUpscaler = 0x45BAFF8;

int Option(const uint8_t* base, uint32_t rva) {
    int v = -1;
    __try {
        v = *reinterpret_cast<const volatile int*>(base + Grva(rva));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return TypeName(v) ? v : -1;
}
int PauseReason() {
    const N3GameStateApi* g = N3GameStateGet("EngineFix");
    if (!g) return N3GS_REASON_UNKNOWN;
    N3GameState s = {};
    s.size = sizeof s;
    const int have = g->get(&s);
    return N3GmReason(&s, have, g->stop_flags());
}
}  // namespace

Status Read(const uint8_t* base) {
    Status s;
    if (base) {
        s.setting = Option(base, kRvaFrameGen);
        s.upscaler = Option(base, kRvaUpscaler);
    }
    N3PrRates r{};
    if (efpresent::Rates(r)) {
        s.measured = true;
        s.active = r.active != 0;
        s.presenter = r.presenter_recent != 0;
        s.realFps = r.rendered;
        s.presentFps = r.displayed;
    }
    s.pauseReason = PauseReason();
    s.state = StateOf(s);
    return s;
}

}  // namespace fgstate

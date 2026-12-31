// ef_gameopt.h - Frame generation, the DLSS multiplier, VSync and the frame limit of the game, switched from the mod menu.
//
// Everything goes the game's own way: its option functions set the value (they refuse what the PC cannot do), its own watcher sees the
// change and rebuilds the picture chain, and its own function writes its config, once the change has held for ten seconds. So a crash
// right after a switch leaves the old setting. All of it runs on the game's thread (Core's tick); a press only leaves a wish.
//
// Under Proton frame generation and VSync are status only: the game crashed there when FSR was switched off live (1 of 1).
// Without DeviceResetGuard (crash_guards/devresetguard.h) they are not switched either: a failed rebuild would crash the game.
#pragma once
#include <cstdint>
#include "ef_gameopt_calc.h"

namespace gameopt {

struct StartInfo {
    const uint8_t* base = nullptr;
    bool knownBuild = false, wine = false;
    void (*log)(const char* fmt, ...) = nullptr;
};
void Start(const StartInfo& info);
void Poll();  // a thread of ours, every half second: takes Core's tick as soon as there is one

// Any thread, never waits.
int Shown(Opt o);        // the value on its way, else the game's; -1 = not known
bool Pending(Opt o);     // still on its way to the game
bool Can(Opt o);         // the row can be switched here and now
unsigned Values(Opt o);  // bit v = this PC can use value v
void Want(Opt o, int v);

}  // namespace gameopt

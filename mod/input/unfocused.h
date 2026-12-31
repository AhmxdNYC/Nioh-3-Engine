// unfocused.h - KeepRunningUnfocused ([Debug], 0 by default; 1.7.37, split from the virtual pad in 2.0.28).
// The game ignores pads while its window is inactive (WM_ACTIVATEAPP -> GameMain+1ABh, IsAppActive 436CF8) and opens its pause menu
// on focus loss when its 'pause in background' option is set. Three call sites of IsAppActive (pad update 436758, pad slot read
// 436A20, focus-loss pause 89B2FD) are retargeted to a thunk that answers "active" while the switch is on (al + flags only, like the
// original). The mouse / keyboard / cursor callers keep the real answer: an unfocused game never reads the player's mouse buttons or
// moves the cursor. Also opts the process out of Windows power throttling (EcoQoS + timer-resolution coarsening of hidden windows).
#pragma once
#include <cstdint>

namespace unfocused {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;
    uint8_t* base = nullptr;  // Nioh3.exe image base
    bool knownBuild = false;
};

// dllmain worker. Reads [Debug] KeepRunningUnfocused; installs nothing when it is 0.
void Start(const StartInfo& info);
uint8_t* TestBuildThunk(void* isActive);  // tests/run_unfocused_test.py: the thunk on a fresh page (+28h switch, +2Ch count)

}  // namespace unfocused

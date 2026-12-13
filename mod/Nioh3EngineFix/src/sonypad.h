// sonypad.h - hide a PlayStation pad from the game while the mod menu is open (GitHub #223). See sonypad_core.h.
// The game reads DualShock / DualSense pads through its own HID code, not XInput, so the menu's XInput blank never covered
// them: buttons pressed to drive the mod menu also acted in the game behind it. One call site, PadPollDevices 435016
// `call ScePadReadState AE56F0` (patches.json SNY1, its only caller), is retargeted to a near jump into ReadState below,
// which calls the original and then applies sonypad_core::Filter. Bytes verified first; other builds go through Grva patterns.
#pragma once
#include <cstdint>

namespace sonypad {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    uintptr_t base = 0;              // Nioh3.exe image base
    bool (*menuOpen)() = nullptr;    // menu::IsOpen
};

bool Start(const StartInfo& info);
long BlankedReads();  // reads blanked so far (menu open + latch), for tests / logs

}  // namespace sonypad

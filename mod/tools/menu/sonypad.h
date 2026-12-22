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
    bool (*menuOpen)() = nullptr;    // 1 while the mod menu has the pad; called on the game's pad thread
    const char* owner = nullptr;     // short name of the DLL this is built into ("EngineFix"): the report's "skipped" line carries it
};

// Built into the DLL that draws the menu. The host fills StartInfo (log, base, menuOpen and owner are all required), has the addresses
// 435016 and AE56F0 in its own rvas.json, has run gamerva::Init + Verify, and calls this only when ControllerFeatures is on.
// false = nothing was changed in the game; the reason is in the log.
bool Start(const StartInfo& info);
long BlankedReads();  // reads blanked so far (menu open + latch), for tests / logs

}  // namespace sonypad

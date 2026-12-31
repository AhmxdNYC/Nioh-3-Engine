// sonypad_core.h - what the game may see of a PlayStation pad read through its own HID path while the mod menu owns the pad
// (GitHub #223). Pure logic, no Windows calls: tests/sonypad_test.cpp runs it offline.
//
// The game reads DualShock / DualSense pads with its own libScePad-like code (no XInput): PadPollDevices 434E18 calls
// ScePadReadState AE56F0(handle, data) once per open handle per input frame (call site 435016, its only caller), into
// PadMgr+698B8+slot*80h+8. Layout written by AE4910 (static, re/Nioh3.dump.exe):
//   +0 u32 buttons, +4 u8 left stick X, +5 u8 left stick Y, +6 u8 right stick X, +7 u8 right stick Y, +8 u8 L2, +9 u8 R2
//   (+0Ch on: motion and touch data, not used for actions).
// The menu's XInput hook (menu.cpp PadFeed) blanks the XInput state while the mod menu is open; this is the same rule for
// the HID path: no buttons, left stick centred (0x80), triggers released, the right stick (camera) stays live (#38155).
// After the menu closes, a pad that still holds a button or trigger stays blanked until all are released (like the XInput
// latch), so a held A that closed the menu never reaches the game as a fresh press.
#pragma once
#include <cstdint>

namespace sonypad_core {

constexpr uint8_t kStickCentre = 0x80;
constexpr int kOffButtons = 0, kOffLX = 4, kOffLY = 5, kOffRX = 6, kOffRY = 7, kOffL2 = 8, kOffR2 = 9;
constexpr int kTouched = 10;  // bytes this filter reads / writes (0..9)

inline uint32_t Buttons(const uint8_t* d) {
    return (uint32_t)d[0] | ((uint32_t)d[1] << 8) | ((uint32_t)d[2] << 16) | ((uint32_t)d[3] << 24);
}

// A trigger counts as pressed above the same dead zone the XInput path uses (menu.cpp PadFeed: bLeftTrigger > 30 = B_LT):
// a worn L2/R2 resting at 1..30 must not hold the latch, or the whole pad stays blank after the menu closes.
constexpr uint8_t kTriggerPressed = 30;

// Anything pressed that the game would act on (buttons or a trigger). The sticks do not count: a resting stick drifts.
inline bool AnyPressed(const uint8_t* d) {
    return Buttons(d) != 0 || d[kOffL2] > kTriggerPressed || d[kOffR2] > kTriggerPressed;
}

// Per pad handle: 1 = still hidden after the menu closed, until everything is released.
struct Latch {
    bool on = false;
};

enum Result : int { kPassed = 0, kBlankedOpen = 1, kBlankedLatch = 2 };

// d = the game's freshly read ScePadData (read succeeded). menuOpen = the mod menu owns the pad this frame.
inline Result Filter(uint8_t* d, bool menuOpen, Latch& l) {
    if (menuOpen) {
        l.on = true;
    } else if (l.on) {
        if (!AnyPressed(d)) {
            l.on = false;
            return kPassed;
        }
    } else {
        return kPassed;
    }
    d[0] = d[1] = d[2] = d[3] = 0;
    d[kOffLX] = d[kOffLY] = kStickCentre;
    d[kOffL2] = d[kOffR2] = 0;
    if (!menuOpen) d[kOffRX] = d[kOffRY] = kStickCentre;  // latch after close: the whole pad waits (XInput latch blanks it all)
    return menuOpen ? kBlankedOpen : kBlankedLatch;
}

}  // namespace sonypad_core

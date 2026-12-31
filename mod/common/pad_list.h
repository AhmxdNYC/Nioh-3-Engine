// pad_list.h - the HID joysticks / gamepads Windows lists right now (vendor / product ids). A few user32 calls, no state: the mod menu's
// pad glyphs and Engine Fix's haptics log line each ask for themselves.
#pragma once
#include <windows.h>
#include <cstdint>
#include "../controller_features.h"

namespace padlist {

// Pad = any struct with uint16_t vid, pid. Returns how many were filled (at most cap); 0 with Controller features off.
template <class Pad>
int Connected(Pad* out, int cap) {
    if (!ControllerFeaturesOn()) return 0;
    RAWINPUTDEVICELIST list[64];
    UINT n = 64;
    n = GetRawInputDeviceList(list, &n, sizeof(RAWINPUTDEVICELIST));
    if (n == (UINT)-1) return 0;
    int k = 0;
    for (UINT i = 0; i < n && k < cap; ++i) {
        if (list[i].dwType != RIM_TYPEHID) continue;
        RID_DEVICE_INFO info{};
        info.cbSize = sizeof(info);
        UINT sz = sizeof(info);
        if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICEINFO, &info, &sz) == (UINT)-1) continue;
        if (info.hid.usUsagePage != 1 || (info.hid.usUsage != 4 && info.hid.usUsage != 5)) continue;  // generic desktop joystick / gamepad
        out[k].vid = (uint16_t)info.hid.dwVendorId;
        out[k++].pid = (uint16_t)info.hid.dwProductId;
    }
    return k;
}

}  // namespace padlist

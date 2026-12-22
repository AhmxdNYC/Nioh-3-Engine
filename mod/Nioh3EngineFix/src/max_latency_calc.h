// max_latency_calc.h - the value of [Latency] MaxFrameLatency: 0 = the game's own, 1..16 = that many frames, -1 in the ini = automatic
// (1 under Wine/Proton: lowest latency, explicit under vkd3d; 0 on Windows, where the game's own 1 is already the lowest). Pure.
#pragma once

namespace maxlatency {

struct Setting {
    int want = 0;          // 0..16, what the swapchains get
    int automatic = 0;     // what -1 gave
    bool isAuto = false;   // the ini says -1

    void SetIni(int v, bool wine) {
        isAuto = v < 0;
        want = isAuto ? (wine ? 1 : 0) : v > 16 ? 16 : v;
        automatic = isAuto ? want : 0;
    }
    int Ini() const { return isAuto && want == automatic ? -1 : want; }  // an unchanged automatic value stays automatic
};

struct Status {
    int want = 0;   // the setting
    int game = 0;   // the game's own value before it was changed, 0 = not known yet
    int cur = 0;    // the swapchain's value now
    int state = 0;  // 0 = no swapchain seen yet, 1 = applicable, 2 = the swapchain was not created with the waitable flag
};

}  // namespace maxlatency

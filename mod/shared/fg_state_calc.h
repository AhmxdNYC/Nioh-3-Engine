// fg_state_calc.h - the game's frame generation as one state and one text, from the game's setting and the measured frame rates. Pure:
// whoever shows it reads the numbers itself (Engine Fix's rows: Nioh3EngineFix/src/ef_fgstate.cpp).
#pragma once
#include <cstddef>
#include <cstdio>

namespace fgstate {

enum : int { kOff = 0, kRunning = 1, kPaused = 2, kNotRunning = 3, kStarting = 4, kUnknown = 5 };
struct Status {
    int setting = -1;        // FRAME_GENERATION: 0 OFF, 1 DLSS, 2 FSR, 3 XeSS; -1 = not known
    int upscaler = -1;       // RESOLUTION_SCALING, the same numbers
    bool measured = false;   // the frame rates are known
    bool active = false;     // generated frames reach the screen
    bool presenter = false;  // the FidelityFX presenter thread presented lately
    double realFps = 0, presentFps = 0;  // rendered / displayed frames per second
    int pauseReason = 0;     // why the game stands still (N3GS_REASON_*): 0 no, 1 a game menu, 2 stopped, 3 loading
    int state = kUnknown;    // StateOf
};

inline const char* TypeName(int v) {  // nullptr = out of range
    static const char* const k[4] = {"OFF", "DLSS", "FSR", "XeSS"};
    return v >= 0 && v < 4 ? k[v] : nullptr;
}
// switching: the setting changed a moment ago, the game rebuilds its swapchain.
inline int StateOf(const Status& s, bool switching = false) {
    if (s.setting < 0) return kUnknown;
    if (s.setting == 0) return kOff;
    if (s.active) return kRunning;
    if (!s.measured || switching) return kStarting;
    return s.pauseReason > 0 || s.presenter ? kPaused : kNotRunning;  // the presenter runs without extra frames: menu, loading, cutscene
}
// Returns the color class: 0 grey, 1 green, 2 orange, 3 yellow.
inline int StateText(const Status& s, char* buf, size_t n) {
    switch (s.state) {
        case kOff: std::snprintf(buf, n, "OFF"); return 0;
        case kRunning: std::snprintf(buf, n, "ON - running (%.0f -> %.0f fps)", s.realFps, s.presentFps); return 1;
        case kPaused:
            std::snprintf(buf, n, "ON - paused (%s)", s.pauseReason == 1 ? "game menu open" : s.pauseReason == 2 ? "game paused"
                                                     : s.pauseReason == 3 ? "loading" : "menu/loading/cutscene");
            return 2;
        case kNotRunning: std::snprintf(buf, n, "ON - NOT running (no presenter thread)"); return 3;
        case kStarting: std::snprintf(buf, n, "ON - %s", s.measured ? "switching..." : "measuring..."); return 3;
        default: std::snprintf(buf, n, "unknown build"); return 0;
    }
}

}  // namespace fgstate

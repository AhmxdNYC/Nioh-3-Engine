// fgrates.h - rendered / displayed fps and the FG-running decision of the overlay (osd.cpp UpdateStats), pure so the
// tests can drive it (tests/fgrates_test.cpp).
//
// Three ways to see the real (rendered) rate, best first:
//  1. thread mode (PC, 1.7.13): the game thread's presents reach our bottom DXGI hook, the "AMD FSR Presenter Thread"
//     presents real + generated frames: real = game thread, displayed = presenter thread.
//  2. proxy mode (#154769, Ally/Proton): the game thread presents to the FidelityFX FG proxy swapchain (GfxDevice+7730h)
//     whose Present never reaches the bottom hook (game thread 0/s). osd.cpp counts the proxy's own Present calls:
//     real = proxy presents, displayed = the busiest chain. Before this the engine TICK rate stood in for "real", and at a
//     60 cap ticks run at ~60 while the game renders ~31 -> ratio 62/60 = 1.03 -> "paused" though FG doubled the frames.
//  3. fallback (unchanged): two chains -> the quieter one; one chain carrying generated frames -> the tick rate.
#pragma once

namespace fgrates {

struct In {
    double gameR = 0, fsrR = 0;  // bottom-hook presents/s of the game thread / the FSR presenter thread
    double proxyR = 0;           // FG proxy chain presents/s (0 = not hooked / not counted)
    double hi = 0, lo = 0;       // busiest / quietest active swapchain presents/s
    int chains = 0;
    double tickFps = 0;          // engine ticks/s
    bool presenterRecent = false;  // the FSR presenter presented in the last second
    bool wasActive = false;        // FG was judged running last window (hysteresis)
};

enum Mode { kFallback = 0, kThread = 1, kProxy = 2 };

struct Out {
    double rendered = 0, displayed = 0, ratio = 0;
    bool active = false;
    Mode mode = kFallback;
};

inline Out Pick(const In& in) {
    Out o;
    o.displayed = in.hi;
    double rendered = in.chains >= 2 ? in.lo : in.hi;
    if (in.chains < 2 && in.tickFps > 5 && (in.presenterRecent || in.hi > 1.4 * in.tickFps)) rendered = in.tickFps;
    o.ratio = rendered > 0.5 ? in.hi / rendered : 0.0;
    bool active = in.wasActive;
    if (in.fsrR >= 5.0 && in.gameR >= 5.0) {  // 1. thread mode
        o.mode = kThread;
        rendered = in.gameR;
        o.displayed = in.fsrR;
        o.ratio = in.fsrR / in.gameR;
        active = o.ratio > (in.wasActive ? 1.08 : 1.15);
    } else if (in.proxyR >= 5.0 && in.presenterRecent && in.hi >= 5.0) {  // 2. proxy mode
        o.mode = kProxy;
        rendered = in.proxyR;
        o.ratio = in.hi / in.proxyR;
        active = o.ratio > (in.wasActive ? 1.08 : 1.15);
    } else if (in.presenterRecent && rendered > 5 && o.ratio >= (in.wasActive ? 1.08 : 1.15)) active = true;
    else if (!in.wasActive && rendered > 5 && o.ratio > 1.4) active = true;
    else if (in.wasActive && (o.ratio < 1.2 || rendered <= 5)) active = false;
    o.rendered = rendered;
    o.active = active;
    return o;
}

}  // namespace fgrates

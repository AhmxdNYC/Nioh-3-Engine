// fgvo_calc.h - FGVO (#168806) window math: VideoOut 10F17E0 CPU time per drawing-swapchain Present. Pure, no game access:
// tests/fgvo_test.cpp checks it. fgstamp.cpp adds one call per VideoOut run and logs Summ() every 30 s.
#pragma once
#include <cstdint>

namespace fgvo {

struct Acc {
    uint64_t calls = 0;
    double sumUs = 0, maxUs = 0;
};

inline void AddCall(Acc& a, double us) {
    if (us < 0) us = 0;
    ++a.calls;
    a.sumUs += us;
    if (us > a.maxUs) a.maxUs = us;
}

struct Row {
    double presentsPerSec = 0, callsPerPresent = 0, usPerCall = 0, usPerPresent = 0, msPerSec = 0;
};

// presents = drawing-swapchain Presents in the window (FG ON: real + generated frames the proxy presents), sec = window length
inline Row Summ(const Acc& a, long presents, double sec) {
    Row r;
    const double s = sec > 0 ? sec : 1;
    r.presentsPerSec = presents / s;
    r.callsPerPresent = presents > 0 ? (double)a.calls / presents : 0;
    r.usPerCall = a.calls ? a.sumUs / (double)a.calls : 0;
    r.usPerPresent = presents > 0 ? a.sumUs / presents : 0;
    r.msPerSec = a.sumUs / 1000.0 / s;
    return r;
}

}  // namespace fgvo

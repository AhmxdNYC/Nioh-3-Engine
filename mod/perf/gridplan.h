// gridplan.h - which 0x4A2E00 hook gridfast.cpp installs for [Debug] GridProbe / GridFast (#642, #160086). Pure, tested offline.
#pragma once
#include <cstdint>

namespace gridplan {
enum class Hook : uint8_t { None, Probe, FastOnly };
struct Plan {
    Hook hook;
    uint8_t fastMode;  // 0 off, 1 on, 2 FAST/PLAIN per probe report window
    bool fastModeDropped;  // GridFast = 2 without GridProbe
};
inline Plan Resolve(int probe, int fast) {
    Plan p{Hook::None, (uint8_t)((fast < 0 || fast > 2) ? 0 : fast), false};
    if (p.fastMode == 2 && !probe) { p.fastMode = 0; p.fastModeDropped = true; }  // the A/B windows are the probe's
    if (probe) p.hook = Hook::Probe;
    else if (p.fastMode == 1) p.hook = Hook::FastOnly;
    return p;
}
}  // namespace gridplan

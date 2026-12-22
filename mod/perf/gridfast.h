// gridfast.h - the menu / UI cell-grid walk 0x12AA5C (call 0x4A2E00). Off by default.
//   [Debug] GridFast = 1   the same walk with a side-effect-free early-out inline (same result, fewer calls); 2 = A/B with GridProbe
//   [Debug] GridProbe = 1  times the walk: "OSS grid[..]" lines every 600 frames. It is GridFast's A/B on the same call site, so the
//                          two stay together; the other OSS probes are in mod/diagnostics/ossprobe.cpp.
#pragma once
#include <cstdint>

namespace gridfast {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;
    uintptr_t base = 0;
    bool knownBuild = false;
    long long (*gameFrames)() = nullptr;  // frames the game presented; 0 = use a 60 Hz QPC clock
};

bool Start(const StartInfo& info);

}  // namespace gridfast

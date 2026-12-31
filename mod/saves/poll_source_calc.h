// poll_source_calc.h - who drives the title watch (savefiles::Poll). Pure: tests/saves_calc_test.cpp.
// The present thread is preferred: that is where the title reload has always been asked for. Core's game-thread tick takes over when
// nobody presents to us (Engine Fix off or missing), so the first safety copy of the saves is still made.
#pragma once
#include <cstdint>

namespace pollsrc {

enum Source : int { kTick = 0, kFgPresent = 1, kGamePresent = 2, kSources = 3 };

// role of a present call (shared/abi/present_abi.h): 1 = the frame-generation presenter, 0 = another thread, -1 = not known yet
inline Source OfPresent(int32_t role) { return role == 1 ? kFgPresent : kGamePresent; }

constexpr uint64_t kSilentMs = 1000;  // a source this long silent lets the next one drive

struct Picker {
    uint64_t last[kSources] = {};
    bool Drives(Source s, uint64_t now) {
        last[s] = now ? now : 1;
        for (int i = s + 1; i < kSources; ++i)
            if (last[i] && now - last[i] < kSilentMs) return false;
        return true;
    }
};

}  // namespace pollsrc

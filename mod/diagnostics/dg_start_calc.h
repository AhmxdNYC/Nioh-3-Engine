// dg_start_calc.h - when Diagnostics' worker starts its probes and reports (pure, tests/dg_start_calc_test.cpp). A module that feeds
// (EngineFix, through the Probe tool) is loaded after this one, so "no feed yet" and "no feed at all" look the same for a moment.
#pragma once
#include <cstdint>

namespace dgstart {

constexpr uint32_t kGraceMs = 2000;     // the loader starts the modules one after the other: this long without a feed = none comes (an old loader does not say when it is done)
constexpr uint32_t kSessionMs = 30000;  // the feed is there, its own installs are not finished

enum class Go {
    kWait,
    kFed,      // the feeding module is done with its installs (or does not tell, or takes too long)
    kAlone,    // nobody feeds
};
struct Seen {
    bool feed;         // a feed is set
    bool tellsWhen;    // ... and it reports the end of its installs
    bool done;         // ... which came
    bool loaderDone;   // every mod of this launch is loaded (shared/loader_ctx.h): a feed that is not there now never comes
};
// msAlone: since the wait began; msFed: since the feed was first seen
inline Go MayStart(const Seen& s, uint32_t msAlone, uint32_t msFed) {
    if (!s.feed) return s.loaderDone || msAlone >= kGraceMs ? Go::kAlone : Go::kWait;
    return !s.tellsWhen || s.done || msFed >= kSessionMs ? Go::kFed : Go::kWait;
}

}  // namespace dgstart

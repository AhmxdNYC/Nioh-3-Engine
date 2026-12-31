// ef_stats.h - Engine Fix's "stats/s" log lines: wake rates and the counts of the fixes, so a log from a handheld shows them working
// without a profiler.
#pragma once
#include <cstddef>

namespace efstats {

struct Async {  // the async compute queues the engine created
    bool known;    // the slot table was found
    bool slot0On;  // AS0 / AS switched slot 0 on
};

void Begin();                             // once, before the first Second(): the counts start here
void Second(int sec, const Async& async);  // once a second, always from the same thread

// The GPU options' state for the menu. Their own line reports rates since its last call, so only Second() asks for it.
const char* GpuOptStatus(char* buf, size_t n);

}  // namespace efstats

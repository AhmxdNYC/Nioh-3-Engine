// st_boot_calc.h - Streaming's start rules (pure, tests/st_boot_calc_test.cpp). What EngineFix is doing arrives as the Core values
// ef.boot / ef.boot.worker_cap (shared/ef_ctx_keys.h); without EngineFix they are absent and the game's own values count.
#pragma once
#include <cstdint>
#include "../shared/code_ready.h"
#include "../shared/ef_ctx_keys.h"

namespace stboot {

// ---- is the game's code unpacked? The rule Frame Pacing and Diagnostics start by too.
using codeready::CodeReady;

// ---- may TSY / SH look their addresses up yet? tableFits: Streaming's own address table (rvas_gen.h) was made from this very build
// (gamerva::g_known, not "a build known_build.h lists"), so the addresses are fixed and an early try costs nothing. Any other build:
// they are found by pattern and a miss is remembered for the session, so only once the code is unpacked (CodeReady).
inline bool MayLookUp(bool tableFits, bool codeReady) { return tableFits || codeReady; }

// ---- hooks go in after EngineFix's own: both may patch the same call (LoadStats and [Patches] LW), and EngineFix looks its code up
// by pattern before it patches.
// loaderDone (shared/loader_ctx.h, read BEFORE efBoot): every mod is loaded, so without ef.boot EngineFix is off or missing.
enum class Go { kWait, kNow, kNoEngineFix, kTimeout };
constexpr uint32_t kGraceMs = 30000;   // the loader never said it is done (a mod hangs while loading, an older loader)
constexpr uint32_t kMaxMs = 120000;    // it reports DONE on every way out; this only covers a stuck start
inline Go HooksMayStart(int64_t efBoot, bool loaderDone, uint32_t msSinceReady) {
    if (efBoot >= N3EF_BOOT_DONE) return Go::kNow;
    if (efBoot <= N3EF_BOOT_NONE) return loaderDone || msSinceReady >= kGraceMs ? Go::kNoEngineFix : Go::kWait;
    return msSinceReady >= kMaxMs ? Go::kTimeout : Go::kWait;
}

// ---- TSY: the worker cap its pool weight is computed for. Update returns true when the weight must be checked again.
struct WorkerCap {
    int cap = 0;         // 0 = the game's own pool size
    bool final = false;  // EngineFix has settled it
    bool Update(int64_t efBoot, int64_t efCap) {
        const int c = efBoot > N3EF_BOOT_NONE && efCap > 0 && efCap < 256 ? (int)efCap : 0;
        const bool f = efBoot >= N3EF_BOOT_POOLS;
        if (c == cap && f == final) return false;
        cap = c;
        final = f;
        return true;
    }
};

}  // namespace stboot

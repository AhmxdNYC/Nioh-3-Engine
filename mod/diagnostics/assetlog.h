// assetlog.h - LOADTIME + ASSETS: how long every level load took and which assets failed / were slow / came from Mod Forge
// outfits, for player reports. MEASUREMENT ONLY: every hook calls the game's own function with the same arguments and returns
// its result; nothing the game loads changes.
//
// LOADTIME (always on, polling only - no hooks): the 58A level-load window (GameMain+58Ah, DLC2 +592h) and stage ready
// ([45B9E58]+760h == 3) at 20 Hz. Per load: total, set->ready / ready->clear, process disk reads (GetProcessIoCounters), process
// CPU-s, inflate CPU-s when [Profiler] LoadStats is on, and the asset counts below. One "LOADTIME #n" log line per load.
//
// ASSETS ([Debug] AssetLog, default 0 = no hooks; 1 = failures + 30 s summary; 2 = verbose; menu row: SetMode). Signatures (assetlog_core.h,
// unique on 3.00.02 and 3.00.01) locate three game functions; their E8 call sites are retargeted:
//   Create (5 sites): C++ pass-through, timed; hash via the game's own HashOf (the one its "can't create resource" line uses),
//                     type = req+8. Records FAIL (result 0), SLOW (>= 250 ms), MODDED (hash belongs to an enabled Mod Forge outfit).
//   Lookup (24 sites): register-neutral thunk, only a miss (-1) on a resource table calls out -> MISS.
//   ErrLog (19 sites): tail-jump thunk; the game's own resource / inflate error lines -> GAMEERR / INFLATE (+ hash when the line has one).
// Ring of the last 200 events + the 10 slowest creates; log lines rate-limited (10 per 10 s); a 30 s summary when anything happened.
// Report box + crash report: "-- loading times --" and "-- asset loading --" sections, handed over through the Probe tool
// (dg_sink.cpp; static data only).
#pragma once
#include <cstddef>
#include <cstdint>

namespace assetlog {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;  // [Debug] AssetLog
    uintptr_t base = 0;                // Nioh3.exe image base (code already decrypted)
};
void Start(const StartInfo& info);

// Mod menu row "Asset loading log" (Report tab + Debug and logging page; diagnostics.cpp) and live control's "Tuning.AssetLog": 0 Off, 1 Basic,
// 2 Verbose. Applied by the poller thread on its next 50 ms tick that is not inside a level load; the first switch to >= 1
// installs the hooks exactly as Start would have. Off later stops recording (the hooks stay as pass-throughs until restart).
// false (reply says "takes effect after restart") when Start has not run / the poller thread is missing.
bool SetMode(int mode, char* reply, size_t n);
bool Running();  // the poller is up: a new mode applies without a restart

// GH #299: the level load running now (the LOADTIME window, GameMain+58A / DLC2 +592h, polled every 50 ms): its number (the
// "-- loading times --" table's #) and ms since it began. Number 0 = no load running. false = not known
// (LOADTIME not started, or the load flag was not found on this game version).
bool CurrentLoad(uint32_t* number, uint32_t* ageMs);

// Report sections. crash = true on the crash path (no locks waited on, static data only).
size_t LoadTimesText(char* out, size_t cap, bool crash);
size_t AssetText(char* out, size_t cap, bool crash);

}  // namespace assetlog

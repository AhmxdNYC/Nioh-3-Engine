// padmaplock.h - PadMapLock ([General] PadMapLock = 1 by default; GitHub #51 / #87 / #88, PadMapProbe #171763 / #171783).
// Root-cause fix of the pad-map boot/load throw: the game's key-config rebuild of the pad manager's two binding objects
// (worker thread) and the main thread's per-frame pad walks over the same unordered_maps now take one lock, so a walk never
// sees a half-rebuilt map (key in the first map, not yet in the second -> at() throws). Sites + reasoning: padmaplock_core.h.
// Logs "PADMAPLOCK: installed ..." once and "PADMAPLOCK: key map rebuild N (...)" per rebuild (rate-limited).
#pragma once
#include <cstdint>

namespace padmaplock {
struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;  // [General] PadMapLock (default 1)
    uintptr_t base = 0;                // Nioh3.exe image base
    bool knownBuild = false;           // other builds: sites found by pattern (Grva) and still byte-verified
};
// Verifies all four sites (installs all or nothing: a lock on one side only would not serialize), builds the thunks and
// writes the site jumps with all other threads suspended. Call after the code is decrypted.
void Start(const StartInfo& info);
bool Installed();
long Rebuilds();     // rebuilds that ran under the lock
long WalksWaited();  // per-frame walks that found a rebuild in progress and waited for it (each one = a throw avoided window)
}  // namespace padmaplock

// exitguard.h - ExitGuard: closing the game ends the process instead of leaving it behind, invisible and doing nothing.
//
// The last thing the game's WinMain does is a cleanup function (3.00.02 +13E8DC0) that gives the game's whole heap back to Windows.
// By then the game thread has finished and the window is gone, but the renderer object is not always destroyed (its global,
// 3.00.02 +48ECDC8, is still set in three crash dumps of 2026-12-23) and its threads still run. KTGLGraph.Cache.Release, still
// letting go of textures, then reads the memory that has just been freed (+1C6706A, +598B4). The game's own crash handler shows
// "Fatal error!" from that thread, the main thread faults on the same freed heap and waits for that handler, and nobody sees the
// box: the process stays at zero CPU until it is ended by hand. Why the renderer object survives is NOT proven.
//
// The guard takes the place of that cleanup function. Nothing the game still wants done comes after it (COM, the timer
// resolution, the heap: Windows takes all of it back when a process ends), so it lets the last file writes finish and ends the
// process there. The heap is never freed under a running thread, and no DLL waits at exit for a thread that is already gone.
//
// Found by byte pattern on any build; a pattern that is missing or not unique leaves the game alone and says so in the log.
#pragma once
#include <cstdint>

namespace exitguard {

using LogFn = void (*)(const char* fmt, ...);

// base: the image base; call once the game code is decrypted. onEnd (may be null) runs first when the game has closed.
// Returns the replaced function, null = not installed.
uint8_t* Start(uintptr_t base, LogFn log, void (*onEnd)());

}  // namespace exitguard

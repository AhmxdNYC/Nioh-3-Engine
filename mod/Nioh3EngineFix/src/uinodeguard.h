// uinodeguard.h - UiNodeGuard ([General] UiNodeGuard = 1 by default): a menu / HUD piece whose pointer leads nowhere.
//
// The game updates every layout as a tree of nodes and trusts each child pointer. Two crashes: 24 Dec 2026, 3.00.02, +2A871F with a null
// child (a damage number layout that had been on screen before; the pointer was right in memory afterwards) and 4 Dec, 2.02, +66577
// (+2A84FB / +2A864D / +35B10D on 3.00.02) with a child pointer 16D78CD9D80 next to a parent at 17D78CD9B60, one wrong bit.
//
// The guard is a vectored exception handler: nothing is patched and nothing runs while nothing faults. It acts when the first read through
// the pointer to a piece fails at one of these places, recognised by the code around them (the same bytes in 2.02, 3.00.01 and 3.00.02),
// and leaves this one piece out for this frame:
//   - the entry of both tree walks (+2A8708 update, +2A8A38 the pass before it) and of the animation step (+2A66EC): return at once;
//     nothing but rbx has changed at that point;
//   - the child test inside the second walk (+2A8BE0), the animation list in their caller (+2A7F4B) and the three walks that put a
//     question to every piece (+2A84FB, +2A864D, +35B10D): go on with the next one.
// A wrong pointer to readable memory does not fault here; what the game does with it is left to the game.
#pragma once
#include <cstdint>

namespace uinodeguard {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;  // [General] UiNodeGuard (default 1)
    uintptr_t base = 0;                // Nioh3.exe image base
    bool knownBuild = false;           // not used: the places are recognised by their code
    void (*onSkip)(long skipped, const char* last) = nullptr;  // on the guard's own thread
};

void Start(const StartInfo& info);
bool Installed();
long Skipped();

}  // namespace uinodeguard

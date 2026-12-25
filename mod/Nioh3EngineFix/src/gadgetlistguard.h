// gadgetlistguard.h - GadgetListGuard ([General] GadgetListGuard = 1 by default): a stage object's part list with a part that is not there.
//
// Every stage object (and character) keeps its parts in one sorted list: 16-byte entries {key, part}, array at +10h, count at +18h. Most of
// the game's loops over it trust the part pointer. Crash 24 Dec 2026, 3.00.02, +4D430 on a StgGdtUpd thread: the first of two entries had a
// null part. The game knows that case: its loops at +4ABE2F and +2B5B398 over the same list test for it and take the next entry.
//
// How a null gets there is not known: the game's one place that adds an entry (+64FE94) writes the finished part before it raises the count,
// and removing one only moves entries. Minutes after the crash the same entry held a good part.
//
// The guard is a vectored exception handler: nothing is patched and nothing runs while nothing faults. It acts only when the first read of a
// part fails in one of the loops below. It reads the entry again; if that gives a part that can be read, the loop goes on with it. If not, it
// does what the game's two loops do: go on with the next entry. The part keeps its state, so what it was
// due for (a moved position, a switch on or off) comes with the next pass over the list, where the game makes one.
// The loops that take parts apart (+24D0478, +24D0648, +24D03D0) are left to the game, and so is a wrong pointer to readable memory.
//
// The first ten faults of a session each get a "proof" line: the part in the register, read again, read past the processor's cache and some
// microseconds later, the entries next to it, the list and whether it changed, and the thread. How to read it: right when read again and the
// list the same = the read went wrong, or something wrote there and took it back; the same null each time = it is in the list; a list that
// changed = another thread was at work on it.
//
// Each loop is found by byte pattern on any build. One that is missing or not unique is not guarded and is named in the log.
#pragma once
#include <cstdint>

namespace gadgetlistguard {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;  // [General] GadgetListGuard (default 1)
    uintptr_t base = 0;                // Nioh3.exe image base, code decrypted
    bool knownBuild = false;           // not used: the loops are found by pattern
    void (*onSkip)(long count, const char* last) = nullptr;  // on the guard's own thread
};

void Start(const StartInfo& info);
bool Installed();
long Skipped();      // passed over
long ReadAgainOk();  // the entry was right when read again

}  // namespace gadgetlistguard

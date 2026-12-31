// ct_freeze.h - after a mistake the game stands still for a moment. It uses the game's own pause counter (common/stop_request.h): time stops, drawing goes on.
// Never left on: the mod's thread takes the request back (time, menu, a load, the mod off, the player gone), and should that thread be stuck, a timer of
// Windows does it after CT_GUARD_MS. Never online or in co-op, and not when the game's online check cannot be read.
// Where the counter is comes out of the game's code: "lea rcx,[manager + flags]; call latch" - behind the flags (8 bytes) stand the counters, the fourth is ours.
// In "Full" the game never stands still: he is back at the start at once and plays on.
// Needs mod_base.h (B, Rd64, Grva, Log) before it.
#pragma once
#include "../common/scene_read.h"
#include "../common/stop_request.h"
#define CT_FREEZE_MS 1800   // how long the player looks at the mistake
#define CT_LOOK_MS 600      // and a button ends it only after this
#define CT_GUARD_MS 4000
enum { CTF_LOOK, CTF_ONE };

static SRWLOCK g_ctFzLock = SRWLOCK_INIT;  // the timer: the game's thread may begin a standstill, too (ct_one.h)
static struct { volatile LONG held, hold; volatile LONG* at; HANDLE timer; ULONGLONG since; } g_ctFz;  // hold = CTF_*: ONE = of ct_one.h

static __attribute__((noinline)) volatile LONG* CtStopCounter() {
    const uint32_t site = Grva(0x5AD64A), var = Grva(0x4759910);
    uint64_t g = 0;
    if (!site || !var) return nullptr;
    __try {
        const uint8_t* c = (const uint8_t*)(B + site);
        uint32_t flags;
        memcpy(&flags, c - 4, 4);
        if (c[0] != 0xE8 || memcmp(c - 7, "\x48\x8D\x8F", 3) || flags > 0x4000 || flags & 3 || !Rd64(B + var, &g) || !g) return nullptr;
        volatile LONG* p = (volatile LONG*)(g + flags + 8 + 4 * 3);
        return *p >= 0 && *p <= 1000 ? p : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
static __attribute__((noinline)) void CtThaw(const char* why) {  // any thread, any number of times
    if (InterlockedCompareExchange(&g_ctFz.held, 0, 1) != 1) return;
    __try { N3StopTake(g_ctFz.at); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    Log("the game goes on (%s, after %llu ms)", why, (unsigned long long)(GetTickCount64() - g_ctFz.since));
}
static void CALLBACK CtGuard(void*, BOOLEAN) { CtThaw("the mod's thread did not do it"); }
static void CtTimerOff() { if (g_ctFz.timer) { DeleteTimerQueueTimer(nullptr, g_ctFz.timer, nullptr); g_ctFz.timer = nullptr; } }
static void CtThawNow(const char* why, bool all = true) {  // the mod's own thread. all = false: not one of ct_one.h, which the game's thread may begin at this very moment
    AcquireSRWLockExclusive(&g_ctFzLock);
    if (all || !g_ctFz.hold) {
        CtThaw(why);
        CtTimerOff();
        g_ctFz.hold = 0;
    }
    ReleaseSRWLockExclusive(&g_ctFzLock);
}
static __attribute__((noinline)) const char* CtFreezeIn(int guard) {  // the lock is held
    if (g_ctFz.held) return nullptr;
    CtTimerOff();
    const int online = N3OnlineRead();
    if (online) return online > 0 ? "online or co-op" : "it is not known if this is online";
    if (!(g_ctFz.at = CtStopCounter())) return "the game's pause counter was not found";
    g_ctFz.since = GetTickCount64();
    if (!CreateTimerQueueTimer(&g_ctFz.timer, nullptr, CtGuard, nullptr, (DWORD)guard, 0, WT_EXECUTEONLYONCE)) { g_ctFz.timer = nullptr; return "no timer to end it"; }
    InterlockedExchange(&g_ctFz.held, 1);
    __try { N3StopAdd(g_ctFz.at); } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&g_ctFz.held, 0); CtTimerOff(); return "the pause counter could not be written"; }
    return nullptr;
}
static const char* CtFreeze(int hold = 0) {  // nullptr = it stands still; else why not. hold = at most this long, for ct_one.h; 0 = the look at the mistake, by the mod's own thread
    AcquireSRWLockExclusive(&g_ctFzLock);
    if (hold) g_ctFz.hold = CTF_ONE;
    const char* const why = CtFreezeIn(hold ? hold : CT_GUARD_MS);
    if (why) g_ctFz.hold = 0;
    ReleaseSRWLockExclusive(&g_ctFzLock);
    return why;
}

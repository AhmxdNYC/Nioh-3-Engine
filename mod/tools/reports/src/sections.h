// sections.h - the parts of a report other modules write (section_add of shared/abi/reports_abi.h), and the threads that run them.
// Each callback runs on one of kWorkers threads made at the start, into that thread's own buffer. One that faults or needs longer than
// its time loses its part, never the report: the writer goes on, a thread that hangs is left alone and the next one takes over, and its
// buffer is not read. Crash path: no lock, no allocation, no new thread. Test: tests/sections_test.cpp.
#pragma once
#include <windows.h>
#include <malloc.h>
#include <cstdint>
#include <cstring>
#include "../../../shared/abi/reports_abi.h"

namespace sections {

constexpr int kMax = 32, kWorkers = 4;
constexpr uint32_t kText = 64 * 1024;  // one section
constexpr DWORD kCrashMs = 700, kCalmMs = 2000;

struct Slot {
    volatile LONG state;    // 0 free, 1 being filled, 2 in use, 3 going away
    volatile LONG running;  // callbacks inside right now
    volatile LONG gen;
    LONG seq;
    N3ReportSection s;
};
struct Worker {
    HANDLE go, done;
    volatile LONG busy;  // 0 free, 1 runs a job, 2 runs one nobody waits for any more, 3 done and its text is being read
    N3RpWriteFn write;
    void* ctx;
    volatile LONG* running;
    uint32_t flags, n;
    DWORD fault;
    char text[kText];
};
inline Slot g_slot[kMax];
inline Worker g_worker[kWorkers];
inline volatile LONG g_seq, g_started;

inline uint32_t Guarded(Worker& w) {
    uint32_t n = 0;
    __try {
        n = w.write(w.ctx, w.text, kText, w.flags);
    } __except (w.fault = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
        n = 0;
    }
    if (w.fault == EXCEPTION_STACK_OVERFLOW) _resetstkoflw();
    return n < kText ? n : kText - 1;
}
inline DWORD WINAPI Work(LPVOID p) {
    Worker& w = *static_cast<Worker*>(p);
    for (;;) {
        if (WaitForSingleObject(w.go, INFINITE) != WAIT_OBJECT_0) return 0;
        w.text[0] = 0;
        w.fault = 0;
        w.n = Guarded(w);
        w.text[w.n] = 0;
        if (w.running) InterlockedDecrement(w.running);
        const bool read = InterlockedCompareExchange(&w.busy, 3, 1) == 1;
        SetEvent(w.done);  // before 0: whoever takes the worker next clears it
        if (!read) InterlockedExchange(&w.busy, 0);
    }
}
inline bool Start() {
    if (InterlockedExchange(&g_started, 1)) return true;
    for (Worker& w : g_worker) {
        w.go = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        w.done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        w.busy = 1;
        if (!w.go || !w.done) continue;
        w.busy = 0;
        if (HANDLE h = CreateThread(nullptr, 256 * 1024, Work, &w, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr)) CloseHandle(h);
        else w.busy = 1;
    }
    return true;
}

enum class Ran { Text, Nothing, Faulted, TooLong, NoThread };
// Runs one callback, then use(ran, text, n, fault) here; text is valid inside use. Any thread, several at a time.
template <class F>
Ran Run(N3RpWriteFn write, void* ctx, uint32_t flags, DWORD ms, F&& use, volatile LONG* running = nullptr) {
    for (Worker& w : g_worker) {
        if (!w.go || InterlockedCompareExchange(&w.busy, 1, 0) != 0) continue;
        ResetEvent(w.done);
        w.write = write;
        w.ctx = ctx;
        w.flags = flags;
        w.running = running;
        if (running) InterlockedIncrement(running);
        SetEvent(w.go);
        if (WaitForSingleObject(w.done, ms) != WAIT_OBJECT_0 && InterlockedCompareExchange(&w.busy, 2, 1) == 1) {
            use(Ran::TooLong, "", 0u, (DWORD)0);
            return Ran::TooLong;
        }
        const Ran r = w.fault ? Ran::Faulted : w.n ? Ran::Text : Ran::Nothing;
        use(r, r == Ran::Text ? w.text : "", r == Ran::Text ? w.n : 0u, w.fault);
        InterlockedExchange(&w.busy, 0);
        return r;
    }
    use(Ran::NoThread, "", 0u, (DWORD)0);
    return Ran::NoThread;
}

inline int32_t Add(const N3ReportSection* s) {
    if (!s || s->size < sizeof(N3ReportSection) || !s->owner || !s->title || !s->write) return 0;
    for (int i = 0; i < kMax; ++i) {
        Slot& d = g_slot[i];
        if (InterlockedCompareExchange(&d.state, 1, 0) != 0) continue;
        d.s = *s;
        d.seq = InterlockedIncrement(&g_seq);
        const LONG gen = InterlockedIncrement(&d.gen) & 0x3FFFFF;
        InterlockedExchange(&d.state, 2);
        return (int32_t)(gen << 8 | (i + 1));
    }
    return 0;
}
inline void Remove(int32_t handle) {
    const int i = (handle & 0xFF) - 1;
    if (handle <= 0 || i < 0 || i >= kMax) return;
    Slot& d = g_slot[i];
    if ((d.gen & 0x3FFFFF) != handle >> 8 || InterlockedCompareExchange(&d.state, 3, 2) != 2) return;
    while (InterlockedCompareExchange(&d.running, 0, 0)) Sleep(1);
    InterlockedExchange(&d.state, 0);
}

inline bool Before(const Slot& a, const Slot& b) {
    if (a.s.order != b.s.order) return a.s.order < b.s.order;
    const int o = strcmp(a.s.owner, b.s.owner);
    return o ? o < 0 : a.seq < b.seq;
}
// Every section in order: each(section, ran, text, n, fault). The slot is held while its callback starts, so Remove waits for it.
template <class F>
void Each(uint32_t flags, F&& each) {
    const DWORD ms = flags & N3RP_WRITE_CRASH ? kCrashMs : kCalmMs;
    int idx[kMax], n = 0;
    for (int i = 0; i < kMax; ++i) {
        InterlockedIncrement(&g_slot[i].running);  // holds the slot's strings and callback for the whole walk
        if (g_slot[i].state != 2) { InterlockedDecrement(&g_slot[i].running); continue; }
        int at = n++;
        for (; at > 0 && Before(g_slot[i], g_slot[idx[at - 1]]); --at) idx[at] = idx[at - 1];
        idx[at] = i;
    }
    for (int k = 0; k < n; ++k) {
        Slot& s = g_slot[idx[k]];
        Run(s.s.write, s.s.ctx, flags, ms, [&](Ran r, const char* text, uint32_t len, DWORD fault) { each(s.s, r, text, len, fault); }, &s.running);
        InterlockedDecrement(&s.running);
    }
}

}  // namespace sections

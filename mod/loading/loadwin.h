// loadwin.h - one load-window source for the read path (M3 I-F3, docs/dev/rewrite-m3-io-notes.md F3).
// One thread reads [GameMain]+58Ah every 10 ms and hands the sample to each subscriber in subscription order:
// loadstats (LoadStats windows), readfix (RC/AQ/SR gate) and readprobe (ReadProbe windows). Before, each of them ran
// its own 10 ms thread. Every subscriber keeps its own window number ("#n" in its log lines), its own edge rule and its
// own rule for an unreadable sample, so the log text is unchanged. Header-only: the offline harnesses #include the .cpp
// files of the read path and build one translation unit.
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>

#include "../shared/gamerva.h"

namespace loadwin {

// ---- v2.02 addresses (RVAs). Sources: notes\loading.md §2, notes\loading-ally-fixed.md 8.1 ----
constexpr uint32_t kGameMainPtr = 0x4759910;  // g_GameMainPtr
constexpr uint32_t kGm58A = 0x592;            // level-load window byte (Pause::SetFlag index 2, DLC2 +8)
constexpr uint32_t kGmFrames = 0x618;         // +1 per rendered frame (DLC2 +8)

inline uint64_t Qpc() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return (uint64_t)q.QuadPart;
}

// SEH-guarded reads of game memory (polling threads, never the game's own threads)
inline bool SafeCopy(void* dst, const void* src, size_t n) {
    __try {
        memcpy(dst, src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T>
bool Rd(uintptr_t a, T& v) {
    return a > 0x10000 && SafeCopy(&v, (const void*)a, sizeof(T));
}

// One 10 ms sample. gmRead/gm: [base+kGameMainPtr]; flagRead/f: [gm+58Ah], tried only when gm != 0 (Rd rule).
struct Sample {
    bool gmRead = false;
    uintptr_t gm = 0;
    bool flagRead = false;
    uint8_t f = 0;
};
using Handler = void (*)(const Sample& s);

namespace detail {
constexpr int kMax = 4;
inline Handler g_h[kMax] = {};
inline std::atomic<int> g_n{0};
inline uintptr_t g_base = 0;
inline HANDLE g_thread = nullptr;
inline SRWLOCK g_lock = SRWLOCK_INIT;

inline DWORD WINAPI Poll(void*) {
    for (;;) {
        Sleep(10);
        Sample s;
        s.gmRead = Rd(g_base + Grva(kGameMainPtr), s.gm);
        if (!s.gmRead) s.gm = 0;
        if (s.gm) s.flagRead = Rd(s.gm + kGm58A, s.f);
        const int n = g_n.load(std::memory_order_acquire);
        for (int i = 0; i < n; ++i) g_h[i](s);
    }
}
}  // namespace detail

// Adds h to the 10 ms poll of the image at base; the first call starts the thread. aboveNormal raises the thread to
// THREAD_PRIORITY_ABOVE_NORMAL (the ReadProbe and LoadStats samplers keep their cadence under load; the readfix gate
// alone runs at normal priority, as its own thread did). False when the thread could not be created.
inline bool Subscribe(uintptr_t base, Handler h, bool aboveNormal) {
    using namespace detail;
    AcquireSRWLockExclusive(&g_lock);
    const int n = g_n.load(std::memory_order_relaxed);
    if (n < kMax) {
        g_h[n] = h;
        if (!g_thread) g_base = base;
        g_n.store(n + 1, std::memory_order_release);
    }
    if (!g_thread) g_thread = CreateThread(nullptr, 0, &Poll, nullptr, 0, nullptr);
    if (g_thread && aboveNormal) SetThreadPriority(g_thread, THREAD_PRIORITY_ABOVE_NORMAL);
    const bool ok = g_thread != nullptr && n < kMax;
    ReleaseSRWLockExclusive(&g_lock);
    return ok;
}

}  // namespace loadwin

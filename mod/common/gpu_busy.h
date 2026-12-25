#pragma once
// gpu_busy.h - how much of the time the graphics card works on the game's picture. No hook and no other mod: the caller hands over the
// game's graphics queue (every Present names it), any vendor, any game version.
//
// An own thread puts a fence signal into the queue at random moments, 25 or 50 a second, and looks at once whether it is done. An idle card
// does it within microseconds. A working card first has to finish what the game gave it before. The share of the "not at once" is the
// share of the time the card is busy. What "at once" means is learned from the shortest answer of the last minutes; without a short one
// only a card that is nearly always milliseconds behind is counted, as busy; else the share reads "not known". Checked against timestamps
// of the card with a known load (docs/fps-gpu.md).
//
// Not used, because Windows' own count (D3DKMTQueryStatistics, the "GPU Engine" counters of the Task Manager) stands still on a Radeon
// RX 9070 while the card is busy.
#include <windows.h>
#include <d3d12.h>
#include <intrin.h>

#include "gpu_busy_calc.h"
namespace gpubusy {
namespace detail {
inline SRWLOCK g_lock = SRWLOCK_INIT;         // guards the queue and the reading
inline ID3D12CommandQueue* g_queue = nullptr; // one reference held
inline bool g_new = false;
inline Reading g_now;
inline volatile LONG g_running = 0, g_perSecond = 0, g_failed = 0;
inline volatile LONG g_unsure = 0;            // looks in a row that could not be counted

struct Io {  // what LookOnce needs
    ID3D12CommandQueue* q;
    ID3D12Fence* fence;
    UINT64 value;
    HANDLE timer;
    double tick;
    bool failed = false;
    double Us() const {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        return (double)t.QuadPart * tick;
    }
    bool Signal() { return !(failed = FAILED(q->Signal(fence, value))); }
    bool Done() const { return fence->GetCompletedValue() >= value; }
    void Spin() const { for (int i = 0; i < 32; ++i) _mm_pause(); }
    void Wait(double us) const {
        LARGE_INTEGER due;
        due.QuadPart = -(LONGLONG)(us * 10) - 1;
        if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, 100);
        else Sleep((DWORD)(us / 1000) + 1);
    }
};

inline DWORD WINAPI Loop(void*) {
    // With every core busy a normal thread wakes many ms late, and such looks are dropped: none was left in a test. This one needs well under
    // 0.5 ms per look, mostly 0.06
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    ID3D12CommandQueue* q = nullptr;
    ID3D12Fence* fence = nullptr;
    UINT64 value = 0;
    LARGE_INTEGER f, t;
    QueryPerformanceFrequency(&f);
    unsigned dice = GetTickCount() | 1;
    AtOnce atOnce;
    Sure sure;
    // Sleep() can take 15 ms, too late to see what was still waiting after 2. Missing (before Windows 10 1803) = Sleep
    const HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 2 /*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
    auto unsure = [] { if (g_unsure < 1000000) InterlockedIncrement(&g_unsure); };
    auto count = [&](double us, bool late) {  // us < 0 = not done; late = seen waiting kSureMs after its signal
        QueryPerformanceCounter(&t);
        const double limit = atOnce.Limit();
        atOnce.Add(us, (double)t.QuadPart / (double)f.QuadPart);
        const bool known = atOnce.Known();
        if (known) sure = {};
        else if (!sure.Add(late)) {
            unsure();
            return;
        }
        InterlockedExchange(&g_unsure, 0);
        AcquireSRWLockExclusive(&g_lock);
        g_now.busy += known ? us < 0 || us > limit : late, ++g_now.watched;
        ReleaseSRWLockExclusive(&g_lock);
    };
    auto drop = [&] {
        if (fence) fence->Release();
        if (q) q->Release();
        fence = nullptr, q = nullptr;
    };
    for (;;) {
        const LONG n = g_perSecond;
        dice = dice * 1664525u + 1013904223u;
        // between half and one and a half times the mean gap: never in step with the frames
        Sleep(n > 0 ? (DWORD)(500 / n + (dice >> 16) % (unsigned)(1000 / n + 1)) : 500);
        if (n <= 0) continue;
        AcquireSRWLockExclusive(&g_lock);
        const bool fresh = g_new;
        ID3D12CommandQueue* const next = g_queue;
        if (fresh && next) next->AddRef();
        g_new = false;
        ReleaseSRWLockExclusive(&g_lock);
        if (fresh) {
            drop();
            q = next, value = 0;
            ID3D12Device* dev = nullptr;
            if (q && SUCCEEDED(q->GetDevice(IID_PPV_ARGS(&dev)))) {
                if (FAILED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) fence = nullptr;
                dev->Release();
            }
            if (!fence) drop(), InterlockedExchange(&g_failed, 1);
            sure = {};
        }
        if (!fence || fence->GetCompletedValue() != value) {
            if (fence && fence->GetCompletedValue() == ~0ull) drop();  // the device is gone
            else if (fence) count(-1, true);  // at least 10 ms: the last signal still waits behind the game's work: the card is busy
            continue;
        }
        Io io{q, fence, ++value, timer, 1e6 / (double)f.QuadPart};
        const Seen seen = LookOnce(io, atOnce.Limit(), atOnce.Known(), timer ? 1000 : 16000);
        if (io.failed) {
            drop();
            InterlockedExchange(&g_failed, 1);
        } else if (seen.counts) count(seen.us, seen.late);
        else unsure();
    }
}
}  // namespace detail

// Any thread. 0 = pause. The thread starts with the first use.
inline void Watch(int perSecond) {
    InterlockedExchange(&detail::g_perSecond, perSecond);
    if (perSecond > 0 && InterlockedCompareExchange(&detail::g_running, 1, 0) == 0) {
        if (const HANDLE h = CreateThread(nullptr, 0, detail::Loop, nullptr, 0, nullptr)) CloseHandle(h);
        else InterlockedExchange(&detail::g_running, 0);
    }
}
// Every Present: the queue the game draws with.
inline void OnPresent(void* gameQueue) {
    using namespace detail;
    if (!gameQueue || g_queue == gameQueue || !g_perSecond) return;
    auto* const q = static_cast<ID3D12CommandQueue*>(gameQueue);
    q->AddRef();
    AcquireSRWLockExclusive(&g_lock);
    ID3D12CommandQueue* const old = g_queue;
    g_queue = q, g_new = true;
    ReleaseSRWLockExclusive(&g_lock);
    if (old) old->Release();
}
inline Reading Now() {
    AcquireSRWLockShared(&detail::g_lock);
    const Reading r = detail::g_now;
    ReleaseSRWLockShared(&detail::g_lock);
    return r;
}
inline bool Missing() { return detail::g_failed && !Now().watched; }  // it was tried and there is nothing to read
inline bool Unsure() { return detail::g_unsure >= 500; }  // for 10 - 20 s no answer short enough to tell idle from busy
}  // namespace gpubusy

#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include "../shared/ef/waitspin.h"

// Startup-only paired patch. The native caller still rechecks the completion byte.
// No waiter-count gate: every completion signals its exact address, eliminating
// enrollment-vs-clear races without another shared hot cache line.
namespace meshletwait {
inline bool KnownThread(DWORD id, DWORD self, const DWORD* ids, size_t count) {
    if (!id) return false;
    if (id == self) return true;
    for (size_t i = 0; i < count; ++i) if (id == ids[i]) return true;
    return false;
}
struct Site { uint8_t* address; const uint8_t* original; const uint8_t* replacement; size_t size; };
enum class Publication { Applied, Unchanged, Uncertain };
// Caller owns a verified frozen process. No allocation, logging, or loader work.
template<class Flush> Publication Publish(const Site* sites, size_t count, Flush flush) {
    for (size_t i = 0; i < count; ++i)
        if (memcmp(sites[i].address, sites[i].original, sites[i].size)) return Publication::Unchanged;
    for (size_t i = 0; i < count; ++i)
        memcpy(sites[i].address, sites[i].replacement, sites[i].size);
    bool verified = flush();
    for (size_t i = 0; i < count; ++i)
        if (memcmp(sites[i].address, sites[i].replacement, sites[i].size)) verified = false;
    if (verified) return Publication::Applied;
    for (size_t i = 0; i < count; ++i)
        memcpy(sites[i].address, sites[i].original, sites[i].size);
    verified = flush();
    for (size_t i = 0; i < count; ++i)
        if (memcmp(sites[i].address, sites[i].original, sites[i].size)) verified = false;
    return verified ? Publication::Unchanged : Publication::Uncertain;
}
using WaitFn = BOOL(WINAPI*)(volatile VOID*, PVOID, SIZE_T, DWORD);
using WakeFn = VOID(WINAPI*)(PVOID);
struct State {
    WaitFn wait = nullptr;
    WakeFn wake = nullptr;
    bool enabled = false;
    volatile LONG rounds = 0, timeouts = 0, wakes = 0, errors = 0;
    void Round(volatile uint8_t* flag) {
        if (!enabled || !wait || !wake) { Sleep(0); return; }
        // Native 256-iteration polling already precedes this call. Compare the
        // expected busy value inside WaitOnAddress; an earlier clear cannot sleep.
        uint8_t busy = *flag;
        if (!busy) return;
        // [Tuning] WaitSpinUs (off by default): a short check first while a processor is free
        if (waitspin::budget && waitspin::gate.Free() && waitspin::spinMw.Try(waitspin::budget, [&] { return *flag != busy; })) return;
        InterlockedIncrement(&rounds);
        if (!wait(flag, &busy, 1, 1)) {
            if (GetLastError() == ERROR_TIMEOUT) InterlockedIncrement(&timeouts);
            else { InterlockedIncrement(&errors); Sleep(0); }
        }
        // Spurious wake/timeout is fine: native 3FD46 rechecks; never clear here.
    }
    void Complete(volatile uint8_t* flag) {
        *flag = 0; // displaced original instruction, AFTER the original job returns
        if (enabled && wait && wake) {
            MemoryBarrier();
            wake(const_cast<uint8_t*>(flag));
            InterlockedIncrement(&wakes);
        }
    }
};
// AW (#751): KIDS worker task P, dword state at P+0, bit0 = run requested/in progress (bit31 = quit). The game clears
// bit0 with its own atomic RMW (0x42050) inside the worker; TaskComplete runs AFTER that call and only wakes, never
// writes the game's dword. The waiter compares the whole dword, so any concurrent state change ends its sleep.
struct TaskState {
    WaitFn wait = nullptr;
    WakeFn wake = nullptr;
    bool enabled = false;
    volatile LONG rounds = 0, timeouts = 0, wakes = 0, errors = 0;
    void Round(volatile LONG* state) {
        if (!enabled || !wait || !wake || !state) { Sleep(0); return; }
        LONG seen = *state;  // native 256 polls (and their kicks) already ran
        if (!(seen & 1)) return;
        if (waitspin::budget && waitspin::gate.Free() && waitspin::spinAw.Try(waitspin::budget, [&] { return *state != seen; })) return;
        InterlockedIncrement(&rounds);
        if (!wait(state, &seen, sizeof(seen), 1)) {
            if (GetLastError() == ERROR_TIMEOUT) InterlockedIncrement(&timeouts);
            else { InterlockedIncrement(&errors); Sleep(0); }
        }
        // Spurious wake/timeout is fine: the native loop re-checks bit0 atomically; never clear here.
    }
    void Complete(volatile LONG* state) {  // the game's lock cmpxchg already ordered the clear (full barrier)
        if (enabled && wait && wake && state) {
            wake(const_cast<LONG*>(state));
            InterlockedIncrement(&wakes);
        }
    }
};
// AX SRJ (#185491 item 3): MeshletRequestJob 4A2D0 joins the MMM_SubReqLoad array P = ((LONG**)[M+5D0h])[i], i < N
// (bit0 = busy, cleared by the same KIDS worker completion AW's writer wakes). The waiter picks the first busy task;
// nullptr = none busy, so the native round re-checks all of them and exits. Reads only, never writes the game's state.
inline volatile LONG* FirstBusyTask(const uint8_t* m, uint32_t n) {
    if (!m) return nullptr;
    volatile LONG* const* arr = *reinterpret_cast<volatile LONG* const* const volatile*>(m + 0x5D0);
    if (!arr) return nullptr;
    for (uint32_t i = 0; i < n; ++i) {
        volatile LONG* p = arr[i];
        if (p && (*p & 1)) return p;
    }
    return nullptr;
}
// PD (#185491 item 2): present-queue drain leaf 252730 spins `while ([q+2Ch] != [q+30h])` (push vs pop count) with no
// pause/yield. Backoff re-checks up to 64 times with PAUSE, then yields the rest of the quantum once (SwitchToThread).
// It never decides completion: the native re-check at 252732 does, so a spurious return is always safe.
struct PresentDrain {
    using YieldFn = BOOL(WINAPI*)();
    YieldFn yield = nullptr;
    bool enabled = false;
    volatile LONG rounds = 0, quick = 0, yields = 0;
    void Backoff(const volatile uint8_t* q) {
        if (!enabled || !q) return;
        InterlockedIncrement(&rounds);
        const volatile LONG* push = reinterpret_cast<const volatile LONG*>(q + 0x2C);
        const volatile LONG* pop = reinterpret_cast<const volatile LONG*>(q + 0x30);
        for (int i = 0; i < 64; ++i) {
            if (*push == *pop) { InterlockedIncrement(&quick); return; }
            YieldProcessor();
        }
        if (*push == *pop) { InterlockedIncrement(&quick); return; }
        InterlockedIncrement(&yields);
        if (yield) yield(); else Sleep(0);
    }
};
}

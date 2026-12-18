// #751 AW TaskState: KIDS worker task dword (bit0 busy). The game's own atomic RMW clears bit0; Complete only wakes.
#include "../../perf/meshletwait.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <thread>

using meshletwait::TaskState;
static TaskState* enrolling;
static meshletwait::WaitFn nativeWait;
static volatile LONG* expected;
static LONG ClearBit0(volatile LONG* p) { return InterlockedAnd(p, ~1L); }  // stands in for 0x42050(P,1,0)
static BOOL WINAPI ClearDuringEnrollment(volatile VOID* p, PVOID value, SIZE_T size, DWORD timeout) {
    assert(p == expected && size == 4 && timeout == 1);
    assert(*static_cast<LONG*>(value) & 1);
    ClearBit0(expected); enrolling->Complete(expected);  // clear + wake before kernel enrollment
    return nativeWait(p, value, size, timeout);
}
int main() {
    HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
    nativeWait = reinterpret_cast<meshletwait::WaitFn>(GetProcAddress(kb, "WaitOnAddress"));
    auto wake = reinterpret_cast<meshletwait::WakeFn>(GetProcAddress(kb, "WakeByAddressAll"));
    assert(nativeWait && wake);
    TaskState s; s.wait = nativeWait; s.wake = wake; s.enabled = true;
    alignas(4) volatile LONG t = 0;
    s.Round(&t); assert(s.rounds == 0);                       // idle task: no wait
    t = 0x40000000; s.Round(&t); assert(s.rounds == 0);       // other bits without bit0: no wait
    t = 1; s.enabled = false; s.Round(&t); assert(t == 1 && s.rounds == 0);
    s.Complete(&t); assert(t == 1 && s.wakes == 0);           // writer never touches the game's dword
    s.enabled = true; s.Round(nullptr); assert(s.rounds == 0);
    s.wake = nullptr; s.Round(&t); assert(s.rounds == 0);
    s.wake = wake;
    s.Complete(&t); assert(t == 1 && s.wakes == 1);           // wake only, no store
    enrolling = &s; expected = &t; s.wait = ClearDuringEnrollment;
    t = 1; s.Round(&t); assert(t == 0 && s.rounds == 1);
    s.wait = nativeWait;
    t = 1; s.Round(&t); assert(t == 1 && s.timeouts > 0);    // timeout returns to the native re-check
    // quit bit set while busy (shutdown): still bounded by the 1 ms timeout
    t = (LONG)0x80000001; LONG before = s.timeouts; s.Round(&t); assert(s.timeouts == before + 1);
    // another bit changing while busy ends the sleep (whole-dword compare)
    for (int run = 0; run < 50; ++run) {
        t = 1; volatile LONG other = 1;
        std::atomic<bool> entered{false}, returned{false};
        std::thread reader([&] { entered = true; while (t & 1) s.Round(&t); returned = true; });
        while (!entered) Sleep(0);
        wake(const_cast<LONG*>(&other)); Sleep(2); assert(!returned && (t & 1));
        s.Complete(&t); Sleep(1); assert(!returned && (t & 1));  // wake without clear cannot complete
        InterlockedOr(&t, 2); s.Complete(&t); Sleep(1); assert(!returned);  // other bit: wakes, re-check keeps waiting
        ClearBit0(&t); s.Complete(&t);
        reader.join(); assert(returned && !(t & 1));
    }
    assert(s.errors == 0);

    // AX SRJ (#185491): FirstBusyTask over the SubReqLoad array [M+5D0h], N entries, bit0 = busy
    alignas(16) static uint8_t m[0x600] = {};
    alignas(4) static volatile LONG w0 = 0, w1 = 0x40000000, w2 = 1;
    static volatile LONG* arr[4] = {&w0, nullptr, &w1, &w2};
    assert(meshletwait::FirstBusyTask(nullptr, 4) == nullptr);
    assert(meshletwait::FirstBusyTask(m, 4) == nullptr);                    // null array pointer
    *reinterpret_cast<volatile LONG***>(m + 0x5D0) = arr;
    assert(meshletwait::FirstBusyTask(m, 0) == nullptr);                    // N = 0
    assert(meshletwait::FirstBusyTask(m, 3) == nullptr);                    // none busy within N (null + other-bit skipped)
    assert(meshletwait::FirstBusyTask(m, 4) == &w2);                        // first busy within N
    w0 = 1; assert(meshletwait::FirstBusyTask(m, 4) == &w0);
    w0 = 0; w2 = 0; assert(meshletwait::FirstBusyTask(m, 4) == nullptr);   // all idle -> the native round exits
    {   // busy task: the SRJ wait ends when the worker clears bit0 and AWW wakes it
        w2 = 1; const LONG r0 = s.rounds;
        std::thread worker([&] { Sleep(3); ClearBit0(&w2); s.Complete(&w2); });
        while (volatile LONG* p = meshletwait::FirstBusyTask(m, 4)) s.Round(p);
        worker.join(); assert(!(w2 & 1) && s.rounds > r0);
    }

    // PD (#185491): PresentDrain backoff on q+2Ch (push) vs q+30h (pop)
    alignas(16) static uint8_t q[0x40] = {};
    volatile LONG* push = reinterpret_cast<volatile LONG*>(q + 0x2C);
    volatile LONG* pop = reinterpret_cast<volatile LONG*>(q + 0x30);
    meshletwait::PresentDrain pd;
    *push = 5; *pop = 4;
    pd.Backoff(q); assert(pd.rounds == 0 && *push == 5 && *pop == 4);      // disabled: no-op
    static volatile LONG yieldsSeen = 0;
    pd.yield = []() -> BOOL { InterlockedIncrement(&yieldsSeen); return TRUE; };
    pd.enabled = true;
    *pop = 5; pd.Backoff(q); assert(pd.rounds == 1 && pd.quick == 1 && pd.yields == 0 && yieldsSeen == 0);  // equal: back at once
    *pop = 4; pd.Backoff(q); assert(pd.rounds == 2 && pd.yields == 1 && yieldsSeen == 1);                  // unequal: one yield
    assert(*push == 5 && *pop == 4);                                          // never writes the queue
    pd.Backoff(nullptr); assert(pd.rounds == 2);
    {   // the consumer catches up: native re-check + backoff loop ends
        pd.yield = nullptr;  // Sleep(0) fallback
        std::thread consumer([&] { Sleep(2); InterlockedExchange(pop, 5); });
        while (*push != *pop) pd.Backoff(q);
        consumer.join(); assert(*push == *pop && pd.rounds > 2);
    }
    std::printf("PASS: SRJ none-busy/first-busy/null/N=0 + wait ends on clear+wake; PD disabled/equal/unequal/never-writes + consumer catch-up; pd rounds=%ld yields=%ld\n", pd.rounds, pd.yields);
    std::printf("PASS: idle/other-bit no-wait, disabled + missing API stock, writer never stores, enrollment race, timeout recheck, quit bit bounded, 50 concurrent bit0 clear/wake cycles; rounds=%ld timeouts=%ld wakes=%ld\n", s.rounds, s.timeouts, s.wakes);
}

// #751 AW TaskState: KIDS worker task dword (bit0 busy). The game's own atomic RMW clears bit0; Complete only wakes.
#include "../src/meshletwait.h"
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
    std::printf("PASS: idle/other-bit no-wait, disabled + missing API stock, writer never stores, enrollment race, timeout recheck, quit bit bounded, 50 concurrent bit0 clear/wake cycles; rounds=%ld timeouts=%ld wakes=%ld\n", s.rounds, s.timeouts, s.wakes);
}

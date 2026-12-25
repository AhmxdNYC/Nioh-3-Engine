// stagewait.cpp - see ../shared/ef/stagewait.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../shared/ef/stagewait.h"
#ifndef SJW_TEST
#include "../Nioh3EngineFix/src/patcher.h"
#include "../shared/pattern_skip.h"
#endif

namespace stagewait {

volatile long enabled = 0, gaveUp = 0;

namespace {
Api g_api;
int64_t g_lateTicks = 0;
volatile LONG g_calls = 0, g_slept = 0, g_woken = 0, g_late = 0, g_few = 0, g_lateNow = 0;

int64_t Qpc() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
}  // namespace

void Init(volatile uint8_t* flag, const Api& api) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g_lateTicks = f.QuadPart * 2 / 1000;
    g_api = api;
    sjw_wake = (uint64_t)(uintptr_t)api.wake;
    sjw_flag = (uint64_t)(uintptr_t)flag;
}

Counts Count() { return {(uint32_t)g_calls, (uint32_t)g_slept, (uint32_t)g_woken, (uint32_t)g_late, (uint32_t)g_few}; }

}  // namespace stagewait

// Instead of `call 378A0` (12DD115), in the game's loop: flag set and under 2 ms? call; again.
extern "C" void SjwWait(void* job) {
    using namespace stagewait;
    g_api.stock(job);
    if (!enabled || gaveUp) return;
    volatile uint8_t* const flag = reinterpret_cast<volatile uint8_t*>((uintptr_t)sjw_flag);
    uint8_t v = *flag;
    if (!v) return;
    InterlockedIncrement(&g_calls);
    const uint8_t* const pool = *reinterpret_cast<uint8_t* const*>(static_cast<uint8_t*>(job) + 8);
    const uint8_t* const workers = *reinterpret_cast<uint8_t* const*>(pool + 0x440);
    if (*reinterpret_cast<const uint32_t*>(workers + 0x28) < kMinWorkers) {  // nobody else to take a job that arrives now
        InterlockedIncrement(&g_few);
        return;
    }
    const int64_t t0 = Qpc();
    InterlockedIncrement(reinterpret_cast<volatile LONG*>(&sjw_waiting));  // full barrier, then WaitOnAddress looks at the flag again
    const bool woken = g_api.wait(flag, &v, 1, kSleepMs) != 0;
    InterlockedDecrement(reinterpret_cast<volatile LONG*>(&sjw_waiting));
    InterlockedIncrement(&g_slept);
    if (woken) InterlockedIncrement(&g_woken);
    if (Qpc() - t0 > g_lateTicks) {
        InterlockedIncrement(&g_late);
        if (InterlockedIncrement(&g_lateNow) >= kLateLimit) InterlockedExchange(&gaveUp, 1);
    } else if (g_lateNow > 0) {
        InterlockedDecrement(&g_lateNow);
    }
}

#ifndef SJW_TEST
namespace stagewait {

Settings set;

namespace {

bool g_on = false;

void Load(const ef::LoadCtx& c) { set.sjw = c.num(L"Patches", L"SJW", set.sjw); }

void Install(const ef::InstallCtx& cx) {
    g_on = cx.on("SJW", [&] {
        const HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
        Api api = {};
        api.wait = kb ? reinterpret_cast<decltype(api.wait)>(GetProcAddress(kb, "WaitOnAddress")) : nullptr;
        api.wake = kb ? reinterpret_cast<decltype(api.wake)>(GetProcAddress(kb, "WakeByAddressAll")) : nullptr;
        const uint8_t *w = cx.item("SJW1")->addr, *c1 = cx.item("SJW2")->addr, *c2 = cx.item("SJW3")->addr, *c3 = cx.item("SJW4")->addr;
        const auto at = [](const uint8_t* end) { return (uintptr_t)end + *reinterpret_cast<const int32_t*>(end - 4); };
        const uintptr_t flag = at(w + 12);  // movzx eax,byte ptr [flag] behind the call
        const bool same = flag == at(c1 + 6) && flag == at(c2 + 6) && flag == at(c3 + 6);
        // 378A0 reads the pool and its worker count where SjwWait does: mov rsi,[rcx+8] / mov r8,[rsi+440h] / mov ebp,[r8+28h]
        const uint8_t* const run = w[0] == 0xE8 ? reinterpret_cast<const uint8_t*>(ef::Callee(w)) : nullptr;
        const bool known = run && cx.inModule((uintptr_t)run) && !memcmp(run + 0x16, "\x48\x8B\x71\x08", 4) && !memcmp(run + 0x6B, "\x4C\x8B\x86\x40\x04\x00\x00", 7) &&
                           !memcmp(run + 0x83, "\x41\x8B\x68\x28", 4);
        if (!api.wait || !api.wake || !known || !same || !cx.inModule(flag)) {
            PSkip_Off("EngineFix", "SJW", "SJW");
            return false;
        }
        api.stock = reinterpret_cast<void (*)(void*)>((uintptr_t)run);
        Init(reinterpret_cast<volatile uint8_t*>(flag), api);
        enabled = set.sjw == 1;
        return true;
    });
    if (g_on) cx.log("SJW: the stage worker sleeps on its flag (12DD115; woken at 63C9A7, 221D610, 2222A4A): %s (live: Tuning.SJW = 0 / 1)", enabled ? "on" : "installed, off");
}

void Tick(unsigned sec) {
    static bool said = false;
    if (sec % 30 || !g_on) return;
    static Counts p = {};
    const Counts n = Count();
    if (n.calls != p.calls)
        N3EngineFix_Log("stats SJW: 30 s: %u waits, %u slept (%u woken, %u late), %u left to the game (few workers)", n.calls - p.calls, n.slept - p.slept, n.woken - p.woken,
                        n.late - p.late, n.few - p.few);
    p = n;
    if (gaveUp && !said) {
        said = true;
        N3EngineFix_Log("SJW: this PC wakes the worker too late, the game's own wait is back (Tuning.SJW = 1 tries again)");
    }
}

bool Tune(const char* key, const char* val, char* reply, size_t n) {
    if (_stricmp(key, "SJW") != 0) return false;
    if (strcmp(val, "0") != 0 && strcmp(val, "1") != 0) {
        snprintf(reply, n, "SJW must be 0 or 1 (got %s)", val);
        return false;
    }
    if (!g_on) {
        snprintf(reply, n, "SJW is not installed: set [Patches] SJW = 1 or 2 and start the game again");
        return false;
    }
    const long was = InterlockedExchange(&enabled, atoi(val));
    if (atoi(val)) {
        InterlockedExchange(&g_lateNow, 0);
        InterlockedExchange(&gaveUp, 0);
    }
    snprintf(reply, n, "SJW = %s (was %ld)", val, was);
    N3EngineFix_Log("LIVE tuning: %s", reply);
    return true;
}

}  // namespace

const ef::Feature kSJW = {"SJW", &Load, &Install, &Tick, nullptr, &Tune};

}  // namespace stagewait
#endif

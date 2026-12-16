// groupthink120.cpp - GroupTimer120 ([General] GroupTimer120 = 1 by default). See groupthink120.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "gamerva.h"

#include <cstdint>
#include <cstring>

#include "groupthink120.h"
#include "groupthink120_calc.h"
#include "groupthink120_thunk.h"
#include "fullrate120.h"
#include "../../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace groupthink120 {
namespace {

// ---- v2.02 RVAs ----
constexpr uint32_t kNative = 0x23D8178;      // Groupthink::GetNumberToBeAddedToTimerByFPS (bind table .rdata 397E040)
constexpr uint32_t kValueAt = 0x23D819E;     // mov ecx,1 ; call 20E8F8 ; lea edx,[rcx+1] ; test al,al ; cmovne ecx,edx
constexpr uint32_t kCallAt = 0x23D81A3;      // the call 20E8F8, retargeted to the thunk
constexpr uint32_t kIs30 = 0x20E8F8;         // bool Is30FpsMode(): [[475A148]+1Eh]
constexpr uint32_t kModeGlobal = 0x475A148;  // mode object pointer: +1Ch frame parity, +1Dh 120 mode, +1Eh 30 mode
constexpr uint32_t kFpsGlobal = 0x4759910;   // frame-timing object G: +610h game tick counter, +614h fps (VRR: measured)

const uint8_t kValueBytes[] = {0xB9, 0x01, 0x00, 0x00, 0x00, 0xE8, 0x50, 0x67, 0xE3, 0xFD,
                               0x8D, 0x51, 0x01, 0x84, 0xC0, 0x0F, 0x45, 0xCA};
// 20E8F8: mov rax,[rip+454B849] ; test rax,rax ; je +4 ; mov al,[rax+1Eh] ; ret ; ret
const uint8_t kIs30Bytes[] = {0x48, 0x8B, 0x05, 0x49, 0xB8, 0x54, 0x04, 0x48, 0x85, 0xC0, 0x74, 0x04, 0x8A, 0x40, 0x1E, 0xC3, 0xC3};
// native head: sub rsp,158h
const uint8_t kNativeHead[] = {0x48, 0x81, 0xEC, 0x58, 0x01, 0x00, 0x00};

void (*g_log)(const char*, ...) = nullptr;
uintptr_t g_base = 0;
uint8_t* g_page = nullptr;
bool g_installed = false;
RUNTIME_FUNCTION g_fn{};
SRWLOCK g_lock = SRWLOCK_INIT;
Acc g_acc;
volatile long g_calls = 0;
volatile long g_adds = 0;
volatile long g_lastFps = 0, g_lastMode = 0;

int GetAdd() {
    InterlockedIncrement(&g_calls);
    const uint8_t* mode = *(uint8_t* const volatile*)(g_base + Grva(kModeGlobal));
    const uint8_t* g = *(uint8_t* const volatile*)(g_base + Grva(kFpsGlobal));
    const bool is30 = mode && mode[0x1E] != 0;
    if (!mode || !g) return StockAdd(is30);
    // FullRate120's AI cadence (#186675) runs the group scripts' AI steps every 2nd frame like 120 mode; tick parity
    // stands in for the frame parity +1Ch (which only flips in 120 mode)
    const bool mode120 = mode[0x1D] != 0;
    const bool is120 = mode120 || fullrate120::AiCadenceOn();
    const int fps = *(const volatile int32_t*)(g + 0x61C);
    const uint32_t tick = *(const volatile uint32_t*)(g + 0x618);
    AcquireSRWLockExclusive(&g_lock);
    const int n = Add(g_acc, fps, is30, is120, mode120 ? mode[0x1C] : (uint8_t)(tick & 1), tick);
    ReleaseSRWLockExclusive(&g_lock);
    InterlockedExchangeAdd(&g_adds, n);
    g_lastFps = fps;
    g_lastMode = is120 ? 120 : is30 ? 30 : 60;
    return n;
}

uintptr_t CallTarget(uintptr_t site) {
    const uint8_t* p = (const uint8_t*)site;
    if (p[0] != 0xE8) return 0;
    int32_t rel;
    memcpy(&rel, p + 1, 4);
    return site + 5 + (intptr_t)rel;
}

uint8_t* AllocIn(uintptr_t from, uintptr_t to, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t gr = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (from + gr - 1) & ~(gr - 1); a < to;) {
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (rb + gr - 1) & ~(gr - 1);
            if (c >= from && c + size <= re && c + size <= to)
                if (void* p = VirtualAlloc((void*)c, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return (uint8_t*)p;
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}
uint8_t* AllocNear(uintptr_t lo, uintptr_t hi, size_t size) {
    const uintptr_t reach = 0x7FF00000ull - (hi - lo);
    if (uint8_t* p = AllocIn(hi, hi + reach, size)) return p;
    return AllocIn(lo > reach + 0x10000 ? lo - reach : 0x10000, lo, size);
}

// 5-byte call rel32 in one interlocked compare-exchange (8 or 16 bytes wide). Instruction boundaries stay as they were: a
// thread inside 20E8F8 at that moment returns to 23D81A8 with the stock value.
bool Retarget(uintptr_t site, uintptr_t to) {
    const intptr_t d = (intptr_t)to - (intptr_t)(site + 5);
    if (d < INT32_MIN || d > INT32_MAX) return false;
    uint8_t nb[5] = {0xE8, 0, 0, 0, 0};
    const int32_t rel = (int32_t)d;
    memcpy(nb + 1, &rel, 4);
    const uintptr_t w8 = site & ~uintptr_t(7), w16 = site & ~uintptr_t(15);
    const bool fit8 = site + 5 <= w8 + 8;
    if (!fit8 && site + 5 > w16 + 16) return false;
    void* win = fit8 ? (void*)w8 : (void*)w16;
    const size_t wlen = fit8 ? 8 : 16;
    DWORD old = 0;
    if (!VirtualProtect(win, wlen, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok;
    if (fit8) {
        volatile LONG64* q = (volatile LONG64*)w8;
        const LONG64 cur = *q;
        LONG64 nw = cur;
        memcpy((uint8_t*)&nw + (site - w8), nb, 5);
        ok = InterlockedCompareExchange64(q, nw, cur) == cur;
    } else {
        volatile LONG64* q = (volatile LONG64*)w16;
        alignas(16) LONG64 cur[2] = {q[0], q[1]};
        LONG64 nw[2] = {cur[0], cur[1]};
        memcpy((uint8_t*)nw + (site - w16), nb, 5);
        ok = _InterlockedCompareExchange128(q, nw[1], nw[0], cur) != 0;
    }
    VirtualProtect(win, wlen, old, &old);
    FlushInstructionCache(GetCurrentProcess(), win, wlen);
    return ok;
}

uint32_t Tick() {
    const uint8_t* g = *(uint8_t* const volatile*)(g_base + Grva(kFpsGlobal));
    return g ? *(const volatile uint32_t*)(g + 0x618) : 0;
}

// once a minute while the native runs: calls, game ticks and counts added, per second (the 60 vs 120 cap A/B)
DWORD WINAPI Watch(void*) {
    long lastCalls = g_calls, lastAdds = g_adds;
    uint32_t lastTick = Tick();
    ULONGLONG lastT = GetTickCount64();
    for (;;) {
        Sleep(60000);
        const long c = g_calls, ad = g_adds;
        const uint32_t tick = Tick();
        const ULONGLONG now = GetTickCount64();
        const double s = (now - lastT) / 1000.0;
        const long dc = c - lastCalls, da = ad - lastAdds;
        const uint32_t dt = tick - lastTick;
        if (dc > 0 && s > 0)
            g_log("GROUPTHINK120: %.0f s: %ld calls (%.1f/s), %u game ticks (%.1f/s, %.2f calls/tick), %ld counts added "
                  "(%.1f/s, 60/s = real time), cap mode %ld, fps %ld",
                  s, dc, dc / s, dt, dt / s, dt ? (double)dc / dt : 0.0, da, da / s, (long)g_lastMode, (long)g_lastFps);
        lastCalls = c;
        lastAdds = ad;
        lastTick = tick;
        lastT = now;
    }
}

}  // namespace

bool Installed() { return g_installed; }
long Calls() { return g_calls; }

void Start(const StartInfo& info) {
    g_log = info.log;
    if (!g_log || !info.base || !info.iniPath || g_installed) return;
    const int want = (int)GetPrivateProfileIntW(L"General", L"GroupTimer120", 1, info.iniPath);
    if (want == 0) {
        g_log("GROUPTHINK120: off ([General] GroupTimer120 = 0) - enemy group-AI timers stock (count frames, not time)");
        return;
    }
    if (!info.knownBuild) {
        g_log("GROUPTHINK120: not installed (v2.02 only)");
        PSkip_UnknownBuild("EngineFix", "GroupTimer120", "GroupTimer120");  // #169438
        return;
    }
    const uintptr_t b = info.base;
    g_base = b;
    const uintptr_t is30 = b + Grva(kIs30), at = b + Grva(kValueAt), callAt = b + Grva(kCallAt);
    bool ok = memcmp((const void*)(b + Grva(kNative)), kNativeHead, sizeof kNativeHead) == 0 &&
              memcmp((const void*)is30, kIs30Bytes, 3) == 0 &&
              memcmp((const void*)(is30 + 7), kIs30Bytes + 7, sizeof kIs30Bytes - 7) == 0 &&
              is30 + 7 + *(const int32_t*)(is30 + 3) == b + Grva(kModeGlobal) && callAt == at + 5;
    // the value code; its call is checked as a target (a moved call would mean another patch)
    ok = ok && memcmp((const void*)at, kValueBytes, 5) == 0 && CallTarget(callAt) == is30 &&
         memcmp((const void*)(callAt + 5), kValueBytes + 10, sizeof kValueBytes - 10) == 0;
    if (!ok) {
        g_log("GROUPTHINK120: not installed (Groupthink timer code bytes differ - another patch or build)");
        PSkip_Off("EngineFix", "GROUPTHINK120", "GroupTimer120");  // #163749
        return;
    }
    const auto* dos = (const IMAGE_DOS_HEADER*)b;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(b + dos->e_lfanew);
    g_page = AllocNear(b, b + nt->OptionalHeader.SizeOfImage, 4096);
    if (!g_page) {
        g_log("GROUPTHINK120: not installed (no executable page within 2 GB of the image)");
        return;
    }
    const auto L = groupthink120_thunk::Build(g_page, (uintptr_t)&GetAdd);
    g_fn = {(DWORD)L.code, (DWORD)L.codeEnd, (DWORD)L.unwind};
    if (!RtlAddFunctionTable(&g_fn, 1, (DWORD64)g_page)) {
        g_log("GROUPTHINK120: not installed (thunk unwind registration failed)");
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), g_page, groupthink120_thunk::kEnd);
    if (!Retarget(callAt, (uintptr_t)(g_page + L.code))) {
        g_log("GROUPTHINK120: not installed (call write failed)");
        return;
    }
    g_installed = true;
    if (HANDLE h = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr)) CloseHandle(h);
    g_log("GROUPTHINK120: installed - [General] GroupTimer120 = %d, Groupthink::GetNumberToBeAddedToTimerByFPS (+23D8178, "
          "call +23D81A3) adds 60 * frames / real fps per tick, so enemy group-AI timers count real time (a cap held at full "
          "speed = stock 2/1/1)",
          want);
}

}  // namespace groupthink120

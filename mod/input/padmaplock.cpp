// padmaplock.cpp - PadMapLock ([General] PadMapLock = 1 by default). See padmaplock.h / padmaplock_core.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../shared/gamerva.h"
#include <tlhelp32.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "padmaplock.h"
#include "padmaplock_core.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace padmaplock {
namespace {

namespace core = padmaplock_core;
using Fn = uintptr_t (*)(void*, void*, void*, void*);

void (*g_log)(const char*, ...) = nullptr;
uint8_t* g_page = nullptr;
bool g_on = false;
CRITICAL_SECTION g_cs;
Fn g_walk440 = nullptr, g_walk4E0 = nullptr, g_rebuild4E0 = nullptr, g_rebuild440 = nullptr;
volatile long g_rebuilds = 0, g_walkWaits = 0, g_rebuildWaits = 0;

struct Hold {
    explicit Hold(volatile long* waits) {
        if (!TryEnterCriticalSection(&g_cs)) {
            InterlockedIncrement(waits);
            EnterCriticalSection(&g_cs);
        }
    }
    ~Hold() { LeaveCriticalSection(&g_cs); }
    Hold(const Hold&) = delete;
    Hold& operator=(const Hold&) = delete;
};

// The wrappers forward rcx/rdx/r8/r9 and rax unchanged (the hooked functions take one pointer and return void; forwarding all
// four argument registers keeps them exact either way). A C++ exception thrown inside (at() miss elsewhere) unwinds through
// the Hold and releases the lock.
uintptr_t Walk440(void* a, void* b, void* c, void* d) {
    Hold h(&g_walkWaits);
    return g_walk440(a, b, c, d);
}
uintptr_t Walk4E0(void* a, void* b, void* c, void* d) {
    Hold h(&g_walkWaits);
    return g_walk4E0(a, b, c, d);
}
uintptr_t Rebuild4E0(void* a, void* b, void* c, void* d) {
    Hold h(&g_rebuildWaits);
    const uintptr_t r = g_rebuild4E0(a, b, c, d);
    InterlockedIncrement(&g_rebuilds);
    return r;
}
uintptr_t Rebuild440(void* a, void* b, void* c, void* d) {
    Hold h(&g_rebuildWaits);
    const uintptr_t r = g_rebuild440(a, b, c, d);
    InterlockedIncrement(&g_rebuilds);
    return r;
}

uint8_t* AllocIn(uintptr_t from, uintptr_t to, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t g = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (from + g - 1) & ~(g - 1); a < to;) {
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (rb + g - 1) & ~(g - 1);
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

struct Write {
    uint8_t* at;
    uint8_t bytes[5];
};

// Same scheme as padguard.cpp FrozenWrite: all other threads suspended; a thread stopped strictly inside a 5-byte site retries.
// Each site is one whole instruction (call rel32 / mov [rsp+10h],rbx), so a thread at its first byte runs the new jump.
bool FrozenWrite(Write* w, int n) {
    DWORD oldProt[core::kNumHooks] = {};
    for (int i = 0; i < n; ++i)
        if (!VirtualProtect(w[i].at, 5, PAGE_EXECUTE_READWRITE, &oldProt[i])) {
            for (int j = 0; j < i; ++j) { DWORD t; VirtualProtect(w[j].at, 5, oldProt[j], &t); }
            return false;
        }
    const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    constexpr int kMaxT = 1024;
    static DWORD tids[kMaxT];
    static HANDLE hs[kMaxT];
    static bool sus[kMaxT];
    bool written = false;
    for (int attempt = 0; attempt < 200 && !written; ++attempt) {
        int nt = 0;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snap != INVALID_HANDLE_VALUE) {
            THREADENTRY32 te{};
            te.dwSize = sizeof(te);
            for (BOOL ok = Thread32First(snap, &te); ok && nt < kMaxT; ok = Thread32Next(snap, &te))
                if (te.th32OwnerProcessID == pid && te.th32ThreadID != self) tids[nt++] = te.th32ThreadID;
            CloseHandle(snap);
        }
        int nh = 0;
        for (int i = 0; i < nt; ++i)
            if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tids[i])) hs[nh++] = h;
        // ---- frozen section: no heap / CRT use ----
        for (int i = 0; i < nh; ++i) sus[i] = SuspendThread(hs[i]) != (DWORD)-1;
        bool clash = false;
        for (int i = 0; i < nh && !clash; ++i) {
            if (!sus[i]) continue;
            CONTEXT ctx{};
            ctx.ContextFlags = CONTEXT_CONTROL;
            if (!GetThreadContext(hs[i], &ctx)) continue;
            for (int k = 0; k < n; ++k)
                if (ctx.Rip > (uintptr_t)w[k].at && ctx.Rip < (uintptr_t)w[k].at + 5) { clash = true; break; }
        }
        if (!clash) {
            for (int k = 0; k < n; ++k) memcpy(w[k].at, w[k].bytes, 5);
            FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
            written = true;
        }
        for (int i = 0; i < nh; ++i)
            if (sus[i]) ResumeThread(hs[i]);
        // ---- end frozen section ----
        for (int i = 0; i < nh; ++i) CloseHandle(hs[i]);
        if (!written) Sleep(1 + attempt % 4);
    }
    for (int i = 0; i < n; ++i) { DWORD t; VirtualProtect(w[i].at, 5, oldProt[i], &t); }
    if (!written) return false;
    for (int i = 0; i < n; ++i)
        if (memcmp(w[i].at, w[i].bytes, 5) != 0) return false;
    return true;
}

// One line per rebuild up to the 20th, then at most one line per 10 s.
DWORD WINAPI Watch(void*) {
    long seen = 0, lines = 0;
    ULONGLONG last = 0;
    for (;;) {
        Sleep(200);
        const long n = g_rebuilds;
        const ULONGLONG now = GetTickCount64();
        if (n == seen || (lines >= 20 && now - last < 10000)) continue;
        seen = n;
        last = now;
        ++lines;
        g_log("PADMAPLOCK: key map rebuild %ld done under the lock (pad walks that waited for a rebuild: %ld, rebuilds that "
              "waited for a walk: %ld)%s",
              n, (long)g_walkWaits, (long)g_rebuildWaits, lines == 20 ? " - further lines: one per 10 s" : "");
    }
}

}  // namespace

bool Installed() { return g_on; }
long Rebuilds() { return g_on ? g_rebuilds : 0; }
long WalksWaited() { return g_on ? g_walkWaits : 0; }

void Start(const StartInfo& info) {
    g_log = info.log;
    if (!g_log || !info.base || !info.iniPath || g_on) return;
    if (GetPrivateProfileIntW(L"General", L"PadMapLock", 1, info.iniPath) == 0) {
        g_log("PADMAPLOCK: off ([General] PadMapLock = 0) - key map rebuilds and pad walks run unlocked (stock)");
        return;
    }
    const uintptr_t b = info.base;
    // Grva: 0 on another build when the pattern is missing / not unique -> the address equals b and the site is refused below
    using core::kCallWalk440, core::kWalk440, core::kCallWalk4E0, core::kWalk4E0, core::kRebuild4E0, core::kRebuild440;
    const uintptr_t callW440 = info.base + Grva(kCallWalk440);
    const uintptr_t w440 = info.base + Grva(kWalk440);
    const uintptr_t callW4E0 = info.base + Grva(kCallWalk4E0);
    const uintptr_t w4E0 = info.base + Grva(kWalk4E0);
    const uintptr_t r4E0 = info.base + Grva(kRebuild4E0);
    const uintptr_t r440 = info.base + Grva(kRebuild440);
    const char* why = nullptr;
    if (callW440 == b || w440 == b || callW4E0 == b || w4E0 == b || r4E0 == b || r440 == b) why = "a site is missing on this build";
    else if (!core::CallsTo((const uint8_t*)callW440, callW440, w440) || !core::CallsTo((const uint8_t*)callW4E0, callW4E0, w4E0))
        why = "PadMgrUpdate's walk calls differ";
    else if (memcmp((const void*)w440, core::kWalk440Head, sizeof core::kWalk440Head) ||
             memcmp((const void*)w4E0, core::kWalk4E0Head, sizeof core::kWalk4E0Head))
        why = "the walk functions differ";
    else if (memcmp((const void*)r4E0, core::kEntryOrig, core::kEntryLen) || memcmp((const void*)r440, core::kEntryOrig, core::kEntryLen))
        why = "the rebuild entries differ (another patch or build)";
    if (why) {
        g_log("PADMAPLOCK: not installed (%s) - stock pad code", why);
        PSkip_Off("EngineFix", "PADMAPLOCK", "PadMapLock");  // #163749
        return;
    }
    const auto* dos = (const IMAGE_DOS_HEADER*)b;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(b + dos->e_lfanew);
    g_page = AllocNear(b, b + nt->OptionalHeader.SizeOfImage, 4096);
    if (!g_page) {
        g_log("PADMAPLOCK: not installed (no executable page within 2 GB of the image)");
        return;
    }
    InitializeCriticalSectionAndSpinCount(&g_cs, 4000);
    uint8_t* const p = g_page;
    memset(p, 0xCC, 4096);
    const uintptr_t stub4E0 = (uintptr_t)p + core::kStubOff, stub440 = stub4E0 + core::kStubSize;
    if (!core::EntryStub(p + core::kStubOff, stub4E0, r4E0 + core::kEntryLen) ||
        !core::EntryStub(p + core::kStubOff + core::kStubSize, stub440, r440 + core::kEntryLen)) {
        g_log("PADMAPLOCK: not installed (entry stub out of rel32 reach)");
        return;
    }
    g_walk440 = (Fn)w440;
    g_walk4E0 = (Fn)w4E0;
    g_rebuild4E0 = (Fn)stub4E0;
    g_rebuild440 = (Fn)stub440;
    const uintptr_t wrap[core::kNumHooks] = {(uintptr_t)&Walk440, (uintptr_t)&Walk4E0, (uintptr_t)&Rebuild4E0, (uintptr_t)&Rebuild440};
    const uintptr_t site[core::kNumHooks] = {callW440, callW4E0, r4E0, r440};
    const uint8_t op[core::kNumHooks] = {0xE8, 0xE8, 0xE9, 0xE9};
    Write w[core::kNumHooks];
    for (int k = 0; k < core::kNumHooks; ++k) {
        uint8_t* thunk = p + core::kThunkSize * k;
        core::AbsJmp(thunk, wrap[k]);
        w[k].at = (uint8_t*)site[k];
        if (!core::SiteBytes(w[k].bytes, op[k], site[k], (uintptr_t)thunk)) {
            g_log("PADMAPLOCK: not installed (thunk out of rel32 reach)");
            return;
        }
    }
    DWORD t;
    VirtualProtect(p, 4096, PAGE_EXECUTE_READ, &t);
    FlushInstructionCache(GetCurrentProcess(), p, 4096);
    if (!FrozenWrite(w, core::kNumHooks)) {
        g_log("PADMAPLOCK: not installed (site write failed)");
        return;
    }
    g_on = true;
    g_log("PADMAPLOCK: installed - key map rebuilds +%X / +%X and the pad walks (calls at +%X / +%X) share one lock "
          "(#51 / #87 / #88: no half-rebuilt pad map)",
          (unsigned)(r4E0 - b), (unsigned)(r440 - b), (unsigned)(callW440 - b), (unsigned)(callW4E0 - b));
    if (HANDLE h = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr)) CloseHandle(h);
}

}  // namespace padmaplock

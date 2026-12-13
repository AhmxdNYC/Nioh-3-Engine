// occlmemo.cpp - see occlmemo.h. Hooks the one call FFF915 -> 71C200. Bytes are checked before the write.
#include "occlmemo.h"
#include "occlmemo_core.h"
#include "gamerva.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>

#include <cstdio>
#include <cstring>

namespace occlmemo {
namespace {

constexpr uint32_t kOffStart = 0x00;
constexpr uint32_t kOffEnd = 0x10;
constexpr uint32_t kOffPtrs = 0x30;
constexpr uint32_t kOffCount = 0x38;
constexpr uint32_t kOffRecA = 0x40;
constexpr uint32_t kOffRecB = 0x48;
constexpr uint32_t kOffFlags0 = 0x50;
constexpr uint32_t kOffFlags1 = 0x58;
constexpr uint32_t kOffParam = 0x60;
constexpr uint32_t kOffMode = 0x64;

using RayFn = void(__fastcall*)(void*, uint8_t*);

void (*g_log)(const char*, ...) = nullptr;
RayFn g_orig = nullptr;
Slot* g_slots = nullptr;
SRWLOCK g_lock = SRWLOCK_INIT;
Stats g_stats{};
volatile LONG g_installed = 0;
int g_verify = 1;

#define OMLOG(...) do { if (g_log) g_log(__VA_ARGS__); } while (0)

bool FrozenWrite5(uint8_t* at, const uint8_t* bytes) {
    DWORD old = 0;
    if (!VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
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
            if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tids[i]))
                hs[nh++] = h;
        for (int i = 0; i < nh; ++i) sus[i] = SuspendThread(hs[i]) != (DWORD)-1;
        bool clash = false;
        for (int i = 0; i < nh && !clash; ++i) {
            if (!sus[i]) continue;
            CONTEXT ctx{};
            ctx.ContextFlags = CONTEXT_CONTROL;
            if (!GetThreadContext(hs[i], &ctx)) continue;
            if (ctx.Rip > (uintptr_t)at && ctx.Rip < (uintptr_t)at + 5) clash = true;
        }
        if (!clash) {
            memcpy(at, bytes, 5);
            FlushInstructionCache(GetCurrentProcess(), at, 5);
            written = true;
        }
        for (int i = 0; i < nh; ++i)
            if (sus[i]) ResumeThread(hs[i]);
        for (int i = 0; i < nh; ++i) CloseHandle(hs[i]);
        if (!written) Sleep(1 + attempt % 4);
    }
    VirtualProtect(at, 5, old, &old);
    return written && memcmp(at, bytes, 5) == 0;
}

uint8_t* AllocIn(uintptr_t from, uintptr_t to, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t gran = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (from + gran - 1) & ~(gran - 1); a < to;) {
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (rb + gran - 1) & ~(gran - 1);
            if (c >= from && c + size <= re && c + size <= to)
                if (void* p = VirtualAlloc((void*)c, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE))
                    return (uint8_t*)p;
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}

uint8_t* AllocNear(uintptr_t site, size_t size) {
    const uintptr_t reach = 0x7FF00000ull;
    if (uint8_t* p = AllocIn(site, site + reach, size)) return p;
    return AllocIn(site > reach + 0x10000 ? site - reach : 0x10000, site, size);
}

int ReadKey(const uint8_t* q, Key* k) {
    __try {
        memset(k, 0, sizeof(*k));
        memcpy(k->start, q + kOffStart, 12);
        memcpy(k->end, q + kOffEnd, 12);
        memcpy(&k->flags0, q + kOffFlags0, 8);
        memcpy(&k->flags1, q + kOffFlags1, 8);
        memcpy(&k->param, q + kOffParam, 4);
        k->mode = q[kOffMode];
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

int ReadFinger(const uint8_t* q, Finger* f) {
    __try {
        memset(f, 0, sizeof(*f));
        const uint32_t n = *reinterpret_cast<const uint32_t*>(q + kOffCount);
        if (n > kMaxHits) return 0;
        f->count = n;
        if (n == 0) return 1;
        const auto ptrs = *reinterpret_cast<const uint64_t*>(q + kOffPtrs);
        const auto a = *reinterpret_cast<const uint64_t*>(q + kOffRecA);
        const auto b = *reinterpret_cast<const uint64_t*>(q + kOffRecB);
        if (!ptrs || !a || !b) return 0;
        memcpy(f->ptrs, reinterpret_cast<const void*>(ptrs), n * sizeof(uint64_t));
        memcpy(f->a, reinterpret_cast<const void*>(a), n * kRec);
        memcpy(f->b, reinterpret_cast<const void*>(b), n * kRec);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

int WriteFinger(uint8_t* q, const Finger* f) {
    __try {
        if (f->count > kMaxHits) return 0;
        *reinterpret_cast<uint32_t*>(q + kOffCount) = f->count;
        if (f->count == 0) return 1;
        const auto ptrs = *reinterpret_cast<uint64_t*>(q + kOffPtrs);
        const auto a = *reinterpret_cast<uint64_t*>(q + kOffRecA);
        const auto b = *reinterpret_cast<uint64_t*>(q + kOffRecB);
        if (!ptrs || !a || !b) return 0;
        memcpy(reinterpret_cast<void*>(ptrs), f->ptrs, f->count * sizeof(uint64_t));
        memcpy(reinterpret_cast<void*>(a), f->a, f->count * kRec);
        memcpy(reinterpret_cast<void*>(b), f->b, f->count * kRec);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void __fastcall Thunk(void* world, uint8_t* q) {
    Key key{};
    const int keyOk = q && ReadKey(q, &key);
    Finger saved{};
    int skip = 0;
    AcquireSRWLockExclusive(&g_lock);
    g_stats.calls++;
    if (!keyOk) g_stats.bad++;
    else skip = LookupSkip(g_slots, key, g_verify, &saved) ? 1 : 0;
    ReleaseSRWLockExclusive(&g_lock);
    if (!keyOk) {
        g_orig(world, q);
        return;
    }
    if (skip && WriteFinger(q, &saved)) {
        AcquireSRWLockExclusive(&g_lock);
        g_stats.skip++;
        ReleaseSRWLockExclusive(&g_lock);
        return;
    }
    g_orig(world, q);
    Finger fin{};
    if (!ReadFinger(q, &fin)) {
        AcquireSRWLockExclusive(&g_lock);
        g_stats.bad++;
        ReleaseSRWLockExclusive(&g_lock);
        return;
    }
    AcquireSRWLockExclusive(&g_lock);
    Store(g_slots, g_stats, key, fin);
    ReleaseSRWLockExclusive(&g_lock);
}

DWORD WINAPI StatusThread(LPVOID) {
    for (;;) {
        Sleep(10000);
        char buf[400];
        StatusLine(buf, sizeof(buf), 10);
        if (g_log && buf[0]) g_log("%s", buf);
    }
}

}  // namespace

bool Enabled() { return g_installed != 0; }

void StatusLine(char* buf, unsigned n, unsigned secs) {
    if (!buf || !n) return;
    buf[0] = 0;
    if (!g_installed) return;
    (void)secs;
    AcquireSRWLockShared(&g_lock);
    const Stats s = g_stats;
    const int verify = g_verify;
    ReleaseSRWLockShared(&g_lock);
    const double pct = s.calls ? 100.0 * (double)s.repeat / (double)s.calls : 0.0;
    _snprintf_s(buf, n, _TRUNCATE,
                "occlmemo: verify=%d calls=%llu repeat=%llu (%.1f%%) miss=%llu mismatch=%llu skip=%llu bad=%llu "
                "collide=%llu (10 s)",
                verify, (unsigned long long)s.calls, (unsigned long long)s.repeat, pct,
                (unsigned long long)s.miss, (unsigned long long)s.mismatch, (unsigned long long)s.skip,
                (unsigned long long)s.bad, (unsigned long long)s.collide);
}

void Start(const StartInfo& info) {
    g_log = info.log;
    if (!info.base || !info.iniPath) return;
    const int on = GetPrivateProfileIntW(L"Patches", L"OcclMemo", 0, info.iniPath);
    if (on == 0) {
        OMLOG("occlmemo: OcclMemo = 0, module idle");
        return;
    }
    g_verify = GetPrivateProfileIntW(L"Patches", L"OcclMemoVerify", 1, info.iniPath) != 0 ? 1 : 0;
    // v2.02: FFF6C0 builds the query then `call 71C200` at FFF915 (sole caller). 71C200 calls 71C280.
    constexpr uint32_t kSite = 0xFFF915, kRay = 0x71C200;
    const uint32_t siteRva = Grva(kSite);
    const uint32_t rayRva = Grva(kRay);
    if (!siteRva || !rayRva) {
        OMLOG("occlmemo: RVA not found on this exe (site %X ray %X), not installed", siteRva, rayRva);
        return;
    }
    auto* site = reinterpret_cast<uint8_t*>(info.base + Grva(kSite));
    g_orig = reinterpret_cast<RayFn>(info.base + Grva(kRay));
    int32_t rel = 0;
    memcpy(&rel, site + 1, 4);
    const uintptr_t tgt = reinterpret_cast<uintptr_t>(site) + 5 + rel;
    if (site[0] != 0xE8 || tgt != reinterpret_cast<uintptr_t>(g_orig)) {
        OMLOG("occlmemo: site 0x%X is not call 71C200, not installed", siteRva);
        return;
    }
    g_slots = static_cast<Slot*>(VirtualAlloc(nullptr, sizeof(Slot) * kSlots, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!g_slots) {
        OMLOG("occlmemo: table allocation failed");
        return;
    }
    void* dest = reinterpret_cast<void*>(&Thunk);
    const int64_t rel64 = reinterpret_cast<int64_t>(dest) - reinterpret_cast<int64_t>(site + 5);
    if (rel64 < INT32_MIN || rel64 > INT32_MAX) {
        uint8_t* stub = AllocNear(reinterpret_cast<uintptr_t>(site), 16);
        if (!stub) {
            OMLOG("occlmemo: thunk out of rel32 range and no near stub, not installed");
            return;
        }
        stub[0] = 0x48;
        stub[1] = 0xB8;
        memcpy(stub + 2, &dest, 8);
        stub[10] = 0xFF;
        stub[11] = 0xE0;
        dest = stub;
    }
    uint8_t patch[5] = {0xE8, 0, 0, 0, 0};
    const int32_t r32 = static_cast<int32_t>(reinterpret_cast<int64_t>(dest) - reinterpret_cast<int64_t>(site + 5));
    memcpy(patch + 1, &r32, 4);
    if (!FrozenWrite5(site, patch)) {
        OMLOG("occlmemo: call-site write failed, not installed");
        return;
    }
    InterlockedExchange(&g_installed, 1);
    HANDLE th = CreateThread(nullptr, 0, &StatusThread, nullptr, 0, nullptr);
    if (th) CloseHandle(th);
    OMLOG("occlmemo: installed at 0x%X -> 0x%X verify=%d slots=%u (census while verify=1; ceiling <=0.04 core)",
          siteRva, rayRva, g_verify, kSlots);
}

}  // namespace occlmemo

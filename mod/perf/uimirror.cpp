// uimirror.cpp - UQ: UiQuadBuild 0x1CD690 builds on a cached copy of its write-combined vertex buffer (see uimirror.h).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <intrin.h>

#include "uimirror.h"
#include "../shared/gamerva.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

namespace uimirror {
namespace {

void (*g_log)(const char*, ...) = nullptr;
uintptr_t g_base = 0;

// v2.02 sites (all `call rel32`, E8): Map 0x4FD84(buf, &ptr, mode, offset, size), Unmap 0x4FBD4(buf)
constexpr uint32_t kMap = 0x4FD84, kUnmap = 0x4FBD4;
constexpr uint32_t kMapSite = 0x1CD74A;                                     // UiQuadBuild: Map([rdi+378h], &[rdi+358h], 3, 0, [buf+58h])
// normal exit + failure path 19602DC (a producer failed). The other failure path's call 19602CF straddles a 16-byte line, so it
// cannot be retargeted atomically: a build that leaves there (no index buffer) is dropped at the next Map (g_aborted).
constexpr uint32_t kUnmapSites[] = {0x1CD949, 0x19602E3};
constexpr uint32_t kOpacityFlagPtr = 0x4BD0AC0, kOpacityFlagOff = 0x368;    // 1CD7CD: mov rax,[4BD0AC0]; cmp byte [rax+368h],0
constexpr uint64_t kMaxBytes = 64ull << 20;

using MapFn = uint64_t (*)(void*, void**, uint64_t, uint64_t, uint64_t);
using UnmapFn = uint64_t (*)(void*, uint64_t, uint64_t, uint64_t);
MapFn g_map = nullptr;
UnmapFn g_unmap = nullptr;

struct Tls {
    void* buf = nullptr;    // buffer whose mapping is mirrored right now
    void* real = nullptr;   // the real (write-combined) mapping
    uint64_t bytes = 0;
};
thread_local Tls t_tls;

// one scratch buffer: UiQuadBuild runs on the render main thread; a second thread meeting a busy scratch gets the original
std::atomic<DWORD> g_owner{0};
uint8_t* g_scratch = nullptr;
uint64_t g_cap = 0;

std::atomic<uint64_t> g_builds{0}, g_mirrored{0}, g_copied{0}, g_copyQpc{0}, g_skipped{0}, g_aborted{0};
LARGE_INTEGER g_freq{};

bool OpacityPassOn() {
    const uint32_t r = Grva(kOpacityFlagPtr);
    if (!r) return false;
    const uint8_t* const* pp = (const uint8_t* const*)(g_base + r);
    const uint8_t* p = *pp;
    return p && p[kOpacityFlagOff] != 0;
}

uint64_t MapHook(void* buf, void** pp, uint64_t mode, uint64_t offset, uint64_t size) {
    const uint64_t r = g_map(buf, pp, mode, offset, size);
    g_builds.fetch_add(1, std::memory_order_relaxed);
    Tls& t = t_tls;
    if (t.buf) {  // the last mirrored build on this thread left through 19602CF (failed, nothing drawn): drop it
        t.buf = nullptr;
        t.real = nullptr;
        t.bytes = 0;
        g_owner.store(0);
        g_aborted.fetch_add(1, std::memory_order_relaxed);
    }
    if (!pp || !*pp || mode != 3 || offset != 0 || size == 0 || size > kMaxBytes || !OpacityPassOn()) return r;
    const DWORD self = GetCurrentThreadId();
    DWORD none = 0;
    if (!g_owner.compare_exchange_strong(none, self) && none != self) {
        g_skipped.fetch_add(1, std::memory_order_relaxed);
        return r;
    }
    if (size > g_cap) {
        if (g_scratch) VirtualFree(g_scratch, 0, MEM_RELEASE);
        const uint64_t cap = (size + 0xFFFFF) & ~0xFFFFFull;
        g_scratch = (uint8_t*)VirtualAlloc(nullptr, (SIZE_T)cap, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        g_cap = g_scratch ? cap : 0;
        if (!g_scratch) {
            g_owner.store(0);
            return r;
        }
    }
    t.buf = buf;
    t.real = *pp;
    t.bytes = size;
    *pp = g_scratch;
    return r;
}

uint64_t UnmapHook(void* buf, uint64_t a1, uint64_t a2, uint64_t a3) {
    Tls& t = t_tls;
    if (t.buf && t.buf == buf) {
        LARGE_INTEGER q0, q1;
        QueryPerformanceCounter(&q0);
        memcpy(t.real, g_scratch, (size_t)t.bytes);  // sequential stores: what write-combined memory is for
        QueryPerformanceCounter(&q1);
        g_copyQpc.fetch_add((uint64_t)(q1.QuadPart - q0.QuadPart), std::memory_order_relaxed);
        g_copied.fetch_add(t.bytes, std::memory_order_relaxed);
        g_mirrored.fetch_add(1, std::memory_order_relaxed);
        t.buf = nullptr;
        t.real = nullptr;
        t.bytes = 0;
        g_owner.store(0);
    }
    return g_unmap(buf, a1, a2, a3);
}

DWORD WINAPI Reporter(void*) {
    uint64_t b0 = 0, m0 = 0, c0 = 0, q0 = 0, s0 = 0;
    for (;;) {
        Sleep(30000);
        const uint64_t b = g_builds.load(), m = g_mirrored.load(), c = g_copied.load(), q = g_copyQpc.load(), s = g_skipped.load();
        const uint64_t db = b - b0, dm = m - m0, dc = c - c0, dq = q - q0, ds = s - s0;
        b0 = b, m0 = m, c0 = c, q0 = q, s0 = s;
        const double ms = g_freq.QuadPart ? 1000.0 * (double)dq / (double)g_freq.QuadPart : 0.0;
        if (g_log)
            g_log("UQ: %llu UI builds, %llu mirrored, %llu skipped (other thread), %llu aborted (total) in 30 s; copy %.2f MB/build, %.3f ms/build",
                  (unsigned long long)db, (unsigned long long)dm, (unsigned long long)ds, (unsigned long long)g_aborted.load(), dm ? (double)dc / dm / 1048576.0 : 0.0,
                  dm ? ms / (double)dm : 0.0);
    }
}

uint8_t* AllocIn(uintptr_t from, uintptr_t to) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t g = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (from + g - 1) & ~(g - 1); a < to;) {
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (rb + g - 1) & ~(g - 1);
            if (c >= from && c + 4096 <= re && c + 4096 <= to)
                if (void* p = VirtualAlloc((void*)c, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return (uint8_t*)p;
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}
uint8_t* AllocNear(uintptr_t lo, uintptr_t hi) {
    const uintptr_t reach = 0x7FF00000ull - (hi - lo);
    if (uint8_t* p = AllocIn(hi, hi + reach)) return p;
    return AllocIn(lo > reach + 0x10000 ? lo - reach : 0x10000, lo);
}

// 5-byte call retarget in one atomic 8- or 16-byte compare-exchange (a thread may execute the site meanwhile)
bool FitsAtomic(uintptr_t a, size_t len) {  // inside one aligned 8- or 16-byte window
    return a + len <= (a & ~uintptr_t(7)) + 8 || a + len <= (a & ~uintptr_t(15)) + 16;
}
bool PatchAtomic(uint8_t* p, const uint8_t* bytes, size_t len) {
    const uintptr_t a = (uintptr_t)p, w8 = a & ~uintptr_t(7), w16 = a & ~uintptr_t(15);
    const bool fit8 = a + len <= w8 + 8, fit16 = a + len <= w16 + 16;
    if (!fit8 && !fit16) return false;
    void* win = fit8 ? (void*)w8 : (void*)w16;
    const size_t wlen = fit8 ? 8 : 16;
    DWORD old = 0;
    if (!VirtualProtect(win, wlen, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok;
    if (fit8) {
        volatile LONG64* q = (volatile LONG64*)w8;
        const LONG64 cur = *q;
        LONG64 nw = cur;
        memcpy((uint8_t*)&nw + (a - w8), bytes, len);
        ok = InterlockedCompareExchange64(q, nw, cur) == cur;
    } else {
        volatile LONG64* q = (volatile LONG64*)w16;
        alignas(16) LONG64 cur[2] = {q[0], q[1]};
        LONG64 nw[2] = {cur[0], cur[1]};
        memcpy((uint8_t*)nw + (a - w16), bytes, len);
        ok = _InterlockedCompareExchange128(q, nw[1], nw[0], cur) != 0;
    }
    VirtualProtect(win, wlen, old, &old);
    FlushInstructionCache(GetCurrentProcess(), win, wlen);
    return ok;
}

bool CallsTo(uint32_t site, uint32_t callee) {
    const uint32_t sr = Grva(site), cr = Grva(callee);
    if (!sr || !cr) return false;
    const uint8_t* p = (const uint8_t*)(g_base + sr);
    return p[0] == 0xE8 && (uintptr_t)p + 5 + *(const int32_t*)(p + 1) == g_base + cr;
}

}  // namespace

bool Start(const StartInfo& info) {
    g_log = info.log;
    g_base = info.base;
    if (!g_log || !g_base || !info.iniPath) return false;
    if (GetPrivateProfileIntW(L"Debug", L"UiQuadMirror", 0, info.iniPath) != 1) return false;
    uint32_t miss = 0;
    int nMiss = 0;
    if (!gamerva::SitesOk(info.knownBuild, "uimirror.cpp", &miss, &nMiss)) {  // #anybuild
        g_log("UQ UiQuadMirror: not started on this game build - %s", gamerva::SitesWhy(info.knownBuild, miss, nMiss));
        PSkip_UnknownBuild("EngineFix", "UQ UiQuadMirror", "UiQuadMirror");
        return false;
    }
    if (!info.knownBuild) g_log("UQ UiQuadMirror: other game build - call sites found by pattern, each checked before it is retargeted");
    bool ok = CallsTo(kMapSite, kMap);
    for (uint32_t s : kUnmapSites) ok = ok && CallsTo(s, kUnmap);
    if (!ok) {
        g_log("UQ UiQuadMirror: call sites differ (another patch or another build) - off");
        PSkip_Off("EngineFix", "UQ UiQuadMirror", "UiQuadMirror");
        return false;
    }
    // #anybuild: every call is retargeted in one atomic 8/16-byte write; a site that straddles a 16-byte line on this build
    // cannot be, so nothing is patched (checked before the first write: no half-hooked map / unmap pair)
    ok = FitsAtomic(g_base + Grva(kMapSite), 5);
    for (uint32_t s : kUnmapSites) ok = ok && FitsAtomic(g_base + Grva(s), 5);
    if (!ok) {
        g_log("UQ UiQuadMirror: a call site straddles a 16-byte line on this build (no atomic retarget) - off");
        PSkip_Off("EngineFix", "UQ UiQuadMirror", "UiQuadMirror");
        return false;
    }
    const auto* dos = (const IMAGE_DOS_HEADER*)g_base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
    uint8_t* page = AllocNear(g_base, g_base + nt->OptionalHeader.SizeOfImage);
    if (!page) {
        g_log("UQ UiQuadMirror: no executable page within 2 GB - off");
        return false;
    }
    QueryPerformanceFrequency(&g_freq);
    g_map = (MapFn)(g_base + Grva(kMap));
    g_unmap = (UnmapFn)(g_base + Grva(kUnmap));
    // stubs: +0 map, +16 unmap (jmp [rip]; dq target)
    auto stub = [&](uint8_t* s, uint64_t target) {
        static const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};
        memcpy(s, jmp, 6);
        memcpy(s + 6, &target, 8);
    };
    stub(page, (uint64_t)&MapHook);
    stub(page + 16, (uint64_t)&UnmapHook);
    FlushInstructionCache(GetCurrentProcess(), page, 32);
    auto retarget = [&](uint32_t site, uint8_t* to) {
        const uint32_t sr = Grva(site);
        if (!sr) return false;
        uint8_t* p = (uint8_t*)(g_base + sr);
        uint8_t nb[5] = {0xE8};
        const int32_t rel = (int32_t)((intptr_t)to - ((intptr_t)p + 5));
        memcpy(nb + 1, &rel, 4);
        return PatchAtomic(p, nb, 5);
    };
    // unmap sites first: a build that maps through the hook must also unmap through it
    int done = 0;
    for (uint32_t s : kUnmapSites) done += retarget(s, page + 16) ? 1 : 0;
    constexpr int kSites = (int)(sizeof kUnmapSites / sizeof kUnmapSites[0]);
    const bool mapOk = done == kSites && retarget(kMapSite, page);
    g_log("UQ UiQuadMirror: %s (Map 1CD74A, Unmap 1CD949/19602E3: %d of %d)", mapOk ? "on" : "PATCH FAILED - off", done, kSites);
    if (!mapOk) return false;  // unmap hooks without the map hook pass straight through (t_tls.buf stays null)
    if (HANDLE h = CreateThread(nullptr, 0, Reporter, nullptr, 0, nullptr)) CloseHandle(h);
    return true;
}

}  // namespace uimirror

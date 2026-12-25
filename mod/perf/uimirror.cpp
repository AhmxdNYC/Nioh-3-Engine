// uimirror.cpp - UQ: UiQuadBuild 0x1CD690 builds on a cached copy of its write-combined vertex buffer (see uimirror.h).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <emmintrin.h>
#include <intrin.h>

#include "uimirror.h"
#include "../shared/gamerva.h"
#include "../shared/older_layout.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off
#include "../shared/codepatch.h"

namespace uimirror {
namespace {

void (*g_log)(const char*, ...) = nullptr;
uintptr_t g_base = 0;

// v2.02 sites (all `call rel32`, E8): Map 0x4FD84(buf, &ptr, mode, offset, size), Unmap 0x4FBD4(buf)
constexpr uint32_t kMap = 0x4FD84, kUnmap = 0x4FBD4;
constexpr uint32_t kMapSite = 0x1CD74A;                                     // UiQuadBuild: Map([rdi+378h], &[rdi+358h], 3, 0, [buf+58h])
// The normal exit. The two failure paths (19602CF, 19602E3) are left alone: such a build draws nothing, and the next Map drops its copy.
constexpr uint32_t kUnmapSites[] = {0x1CD949};
constexpr uint32_t kOpacityFlagPtr = 0x4BD0AC0, kOpacityFlagOff = 0x368;    // 1CD7CD: mov rax,[4BD0AC0]; cmp byte [rax+368h],0
const char* const kAnyBuildUiMirror[] = {"uimirror.cpp", nullptr};
constexpr uint64_t kMaxBytes = 64ull << 20;

using MapFn = uint64_t (*)(void*, void**, uint64_t, uint64_t, uint64_t);
using UnmapFn = uint64_t (*)(void*, uint64_t, uint64_t, uint64_t);
MapFn g_map = nullptr;
UnmapFn g_unmap = nullptr;

struct Tls {
    void* buf = nullptr;    // buffer whose mapping is mirrored right now
    void* real = nullptr;   // the real (write-combined) mapping
    void** cursor = nullptr;  // the builder's write position: starts at the mapping, moves past every quad
    uint64_t bytes = 0;
};
thread_local Tls t_tls;

// one scratch buffer: UiQuadBuild runs on the render main thread; a second thread meeting a busy scratch gets the original
std::atomic<DWORD> g_owner{0};
uint8_t* g_scratch = nullptr;
uint64_t g_cap = 0;

// only the thread that owns the scratch writes these
uint64_t g_builds = 0, g_copied = 0, g_whole = 0, g_copyQpc = 0;
LARGE_INTEGER g_freq{};

// How much of the buffer the builder filled. It keeps that twice: the position it writes at, and 44h after it the number of bytes
// (3.00.02: [obj+358h], [obj+39Ch]). Both say the same = that is it; anything else (another build's object) = the whole buffer.
uint64_t Filled(void* const* cursor, const void* start, uint64_t size) {
    const uint64_t moved = (uint64_t)((const uint8_t*)*cursor - (const uint8_t*)start);
    uint32_t counted;
    memcpy(&counted, (const uint8_t*)cursor + 0x44, sizeof counted);
    return moved == counted && moved <= size ? moved : size;
}

// Past the cache, in order: what write-combined memory is for.
void CopyOut(void* to, const void* from, uint64_t n) {
    uint8_t* d = (uint8_t*)to;
    const uint8_t* s = (const uint8_t*)from;
    if (((uintptr_t)d & 15) == 0) {
        for (; n >= 64; n -= 64, d += 64, s += 64)
            for (int i = 0; i < 64; i += 16) _mm_stream_si128((__m128i*)(d + i), _mm_loadu_si128((const __m128i*)(s + i)));
        _mm_sfence();
    }
    memcpy(d, s, (size_t)n);
}

bool OpacityPassOn() {
    const uint32_t r = Grva(kOpacityFlagPtr);
    if (!r) return false;
    const uint8_t* const* pp = (const uint8_t* const*)(g_base + r);
    const uint8_t* p = *pp;
    return p && p[kOpacityFlagOff] != 0;
}

uint64_t MapHook(void* buf, void** pp, uint64_t mode, uint64_t offset, uint64_t size) {
    const uint64_t r = g_map(buf, pp, mode, offset, size);
    Tls& t = t_tls;
    if (t.buf) {  // the last mirrored build on this thread failed (nothing drawn): drop it
        t.buf = nullptr;
        t.real = nullptr;
        t.bytes = 0;
        g_owner.store(0);
    }
    if (!pp || !*pp || mode != 3 || offset != 0 || size == 0 || size > kMaxBytes || !OpacityPassOn()) return r;
    const DWORD self = GetCurrentThreadId();
    DWORD none = 0;
    if (!g_owner.compare_exchange_strong(none, self) && none != self) return r;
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
    t.cursor = pp;
    *pp = g_scratch;
    return r;
}

uint64_t UnmapHook(void* buf, uint64_t a1, uint64_t a2, uint64_t a3) {
    Tls& t = t_tls;
    if (t.buf && t.buf == buf) {
        LARGE_INTEGER q0, q1;
        QueryPerformanceCounter(&q0);
        const uint64_t n = Filled(t.cursor, g_scratch, t.bytes);
        CopyOut(t.real, g_scratch, n);
        QueryPerformanceCounter(&q1);
        g_copyQpc += (uint64_t)(q1.QuadPart - q0.QuadPart);
        g_copied += n;
        g_whole += n == t.bytes;
        if (++g_builds == 5000)
            g_log("UQ: 5000 UI builds on a cached copy: %.1f KB and %.4f ms per build, whole buffer (%.0f KB) %llu times", (double)g_copied / 5000 / 1024,
                  1000.0 * (double)g_copyQpc / (double)g_freq.QuadPart / 5000, (double)t.bytes / 1024, (unsigned long long)g_whole);
        t.buf = nullptr;
        t.real = nullptr;
        t.bytes = 0;
        g_owner.store(0);
    }
    return g_unmap(buf, a1, a2, a3);
}

// Points a live `call rel32` somewhere else while threads may run it. The opcode stays E8, so where the 5 bytes cross a 16-byte line (the
// Map call in 3.00.01 / 3.00.02, 47044F) the 4 bytes of the target in one write do the same.
bool OneWrite(uintptr_t a, size_t len) {  // inside one aligned 8- or 16-byte window
    return a + len <= (a & ~uintptr_t(7)) + 8 || a + len <= (a & ~uintptr_t(15)) + 16;
}
bool CanRetarget(uintptr_t call) { return OneWrite(call, 5) || OneWrite(call + 1, 4); }
bool Retarget(uint8_t* call, const uint8_t* to) {
    uint8_t nb[5] = {0xE8};
    const int32_t rel = (int32_t)((intptr_t)to - ((intptr_t)call + 5));
    memcpy(nb + 1, &rel, 4);
    return codepatch::PatchAtomic(call, nb, 5) || codepatch::PatchAtomic(call + 1, nb + 1, 4);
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
    if (GetPrivateProfileIntW(L"Patches", L"UQ", 1, info.iniPath) != 1) return false;
    const char* why = nullptr;
    if (!gamerva::LayoutOk(info.base, info.knownBuild, kAnyBuildUiMirror, nullptr, 0, &why)) {  // #anybuild
        g_log("UQ: not started on this game build - %s", why);
        PSkip_UnknownBuild("EngineFix", "UQ (UI vertex copy)", "UQ");
        return false;
    }
    if (!info.knownBuild) g_log("UQ: other game build - call sites found by pattern, each checked before it is retargeted");
    bool ok = CallsTo(kMapSite, kMap);
    for (uint32_t s : kUnmapSites) ok = ok && CallsTo(s, kUnmap);
    if (!ok) {
        g_log("UQ: call sites differ (another patch or another build) - off");
        PSkip_Off("EngineFix", "UQ (UI vertex copy)", "UQ");
        return false;
    }
    // checked before the first write: no half-hooked map / unmap pair
    ok = CanRetarget(g_base + Grva(kMapSite));
    for (uint32_t s : kUnmapSites) ok = ok && CanRetarget(g_base + Grva(s));
    if (!ok) {
        g_log("UQ: a call site has no safe way to be changed on this build - off");
        PSkip_Off("EngineFix", "UQ (UI vertex copy)", "UQ");
        return false;
    }
    const auto* dos = (const IMAGE_DOS_HEADER*)g_base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
    uint8_t* page = codepatch::AllocNear(g_base, g_base + nt->OptionalHeader.SizeOfImage, 4096);
    if (!page) {
        g_log("UQ: no executable page within 2 GB - off");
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
    auto retarget = [&](uint32_t site, const uint8_t* to) {
        const uint32_t sr = Grva(site);
        return sr && Retarget((uint8_t*)(g_base + sr), to);
    };
    // unmap sites first: a build that maps through the hook must also unmap through it
    int done = 0;
    for (uint32_t s : kUnmapSites) done += retarget(s, page + 16) ? 1 : 0;
    constexpr int kSites = (int)(sizeof kUnmapSites / sizeof kUnmapSites[0]);
    const bool mapOk = done == kSites && retarget(kMapSite, page);
    g_log("UQ: %s (Map 1CD74A, Unmap 1CD949: %d of %d)", mapOk ? "on" : "PATCH FAILED - off", done, kSites);
    if (!mapOk) return false;  // unmap hooks without the map hook pass straight through (t_tls.buf stays null)
    return true;
}

}  // namespace uimirror

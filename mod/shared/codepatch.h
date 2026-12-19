// codepatch.h - the code-patch helpers every C++ mod copied (rewrite M2, cx-pc #157168; decision log docs/dev/rewrite-M2.md D5).
// AllocIn / AllocNear: an RWX block within rel32 reach of an image. FrozenWrite / FrozenWriteBytes: write code bytes with every
// other thread suspended and none stopped strictly inside them. WritePtr: swap one pointer slot. WriteRelay: `mov rax, imm64;
// jmp rax`. PatchAtomic / PatchSpin / Patch: change a live instruction head without freezing threads (one interlocked
// 8/16-byte compare-exchange, else park the head on `jmp $`, write the tail, then the head).
// Everything sits in an unnamed namespace: each .cpp gets its own copy, exactly like the per-file copies it replaces (each frozen
// writer keeps its own static thread tables, so two mods' installers never share them). Include after <windows.h> + <tlhelp32.h>.
#pragma once
#include <windows.h>
#include <tlhelp32.h>
#include <intrin.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace codepatch {
namespace {

// First free, allocation-granular block of `size` bytes inside [from, to) (VirtualQuery walk, lowest address first).
inline uint8_t* AllocIn(uintptr_t from, uintptr_t to, size_t size) {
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
// A block reachable by rel32 from every byte of [lo, hi): above the image first, then below it.
inline uint8_t* AllocNear(uintptr_t lo, uintptr_t hi, size_t size) {
    const uintptr_t reach = 0x7FF00000ull - (hi - lo);
    if (uint8_t* p = AllocIn(hi, hi + reach, size)) return p;
    return AllocIn(lo > reach + 0x10000 ? lo - reach : 0x10000, lo, size);
}

// The frozen section shared by both writers: up to 200 tries; each suspends every other thread of the process, and if none
// stands strictly inside a range (clash(rip) == false) runs write() while they are stopped. No heap / CRT use in there.
// Returns whether write() ran. The static tables are per instantiation (per caller), as in the copies.
template <class Clash, class Write>
bool FrozenRun(Clash clash, Write write) {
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
        // ---- frozen section ----
        for (int i = 0; i < nh; ++i) sus[i] = SuspendThread(hs[i]) != (DWORD)-1;
        bool hit = false;
        for (int i = 0; i < nh && !hit; ++i) {
            if (!sus[i]) continue;
            CONTEXT ctx{};
            ctx.ContextFlags = CONTEXT_CONTROL;
            if (!GetThreadContext(hs[i], &ctx)) continue;
            hit = clash((uintptr_t)ctx.Rip);
        }
        if (!hit) {
            write();
            written = true;
        }
        for (int i = 0; i < nh; ++i)
            if (sus[i]) ResumeThread(hs[i]);
        // ---- end frozen section ----
        for (int i = 0; i < nh; ++i) CloseHandle(hs[i]);
        if (!written) Sleep(1 + attempt % 4);
    }
    return written;
}

// One range: n code bytes at `at` (was frameoverlap FrozenWrite, cbvupload / psomemo FrozenWrite5 with n = 5).
// Flushes just the range; true when written and read back equal.
inline bool FrozenWriteBytes(uint8_t* at, const uint8_t* bytes, size_t n) {
    DWORD old = 0;
    if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    const bool written = FrozenRun([&](uintptr_t rip) { return rip > (uintptr_t)at && rip < (uintptr_t)at + n; },
                                   [&] {
                                       memcpy(at, bytes, n);
                                       FlushInstructionCache(GetCurrentProcess(), at, n);
                                   });
    VirtualProtect(at, n, old, &old);
    return written && memcmp(at, bytes, n) == 0;
}

// Several writes at once, all or none (was asyncslots / drawprep / padguard FrozenWrite). W has `uint8_t* at`, `bytes[]`,
// `unsigned len`; kMax = the caller's array size (drawprep 1.7.42: the saved-protection array must hold every write).
// Flushes the whole cache; true when written and every write reads back equal.
template <int kMax, class W>
bool FrozenWrite(W* w, int n) {
    if (n < 0 || n > kMax) return false;
    DWORD oldProt[kMax] = {};
    for (int i = 0; i < n; ++i)
        if (!VirtualProtect(w[i].at, w[i].len, PAGE_EXECUTE_READWRITE, &oldProt[i])) {
            for (int j = 0; j < i; ++j) { DWORD t; VirtualProtect(w[j].at, w[j].len, oldProt[j], &t); }
            return false;
        }
    const bool written = FrozenRun(
        [&](uintptr_t rip) {
            for (int k = 0; k < n; ++k)
                if (rip > (uintptr_t)w[k].at && rip < (uintptr_t)w[k].at + w[k].len) return true;
            return false;
        },
        [&] {
            for (int k = 0; k < n; ++k) memcpy(w[k].at, w[k].bytes, w[k].len);
            FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
        });
    for (int i = 0; i < n; ++i) { DWORD t; VirtualProtect(w[i].at, w[i].len, oldProt[i], &t); }
    if (!written) return false;
    for (int i = 0; i < n; ++i)
        if (memcmp(w[i].at, w[i].bytes, w[i].len) != 0) return false;
    return true;
}

// Swap one pointer slot (vtable / import / global) under PAGE_READWRITE; false only if the page could not be unlocked
// (was replayprof WritePtr; frameoverlap's adds a read-back: WritePtr(...) && *(uintptr_t*)at == v).
inline bool WritePtr(void** at, void* v) {
    DWORD old, t;
    if (!VirtualProtect(at, sizeof(void*), PAGE_READWRITE, &old)) return false;
    InterlockedExchangePointer(at, v);
    VirtualProtect(at, sizeof(void*), old, &t);
    return true;
}

// 12-byte relay at r: mov rax, imm64 fn ; jmp rax (rax holds no argument; fine for any call whose return value lands in rax).
inline void WriteRelay(uint8_t* r, void* fn) {
    r[0] = 0x48;
    r[1] = 0xB8;
    const uint64_t a = (uint64_t)(uintptr_t)fn;
    memcpy(r + 2, &a, 8);
    r[10] = 0xFF;
    r[11] = 0xE0;
}

// One interlocked compare-exchange of the aligned 8-byte window holding [p, p+len), else of the 16-byte one; false when the
// range fits neither (or the page could not be unlocked, or the bytes changed under us). Was the identical copy in aitimer120,
// autocont, loadonly, loadstats, readprobe, tour, vpad, thrsched (FpwPatchAtomic) and BR hooks.cpp (rewrite M6 ask #157399).
inline bool PatchAtomic(uint8_t* p, const uint8_t* bytes, size_t len) {
    const uintptr_t a = (uintptr_t)p, w8 = a & ~uintptr_t(7), w16 = a & ~uintptr_t(15);
    const bool fit8 = a + len <= w8 + 8, fit16 = a + len <= w16 + 16;
    if (!fit8 && !fit16) return false;
    void* win = fit8 ? (void*)w8 : (void*)w16;
    const size_t wlen = fit8 ? 8 : 16;
    DWORD old = 0;
    if (!VirtualProtect(win, wlen, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok = false;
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

// A head that straddles 16 bytes (len >= 3, p is one instruction start, so no thread is strictly inside it): park the first
// 2 bytes on `jmp $` (EB FE), write bytes[2..len), then the real first 2 bytes. A thread reaching p meanwhile spins until
// the head lands. If the tail page cannot be unlocked the original head goes back and it returns false.
inline bool PatchSpin(uint8_t* p, const uint8_t* bytes, size_t len) {
    static const uint8_t spin[2] = {0xEB, 0xFE};
    uint8_t orig[2] = {p[0], p[1]};
    if (len < 3 || !PatchAtomic(p, spin, 2)) return false;
    DWORD old = 0;
    if (!VirtualProtect(p + 2, len - 2, PAGE_EXECUTE_READWRITE, &old)) {
        PatchAtomic(p, orig, 2);
        return false;
    }
    memcpy(p + 2, bytes + 2, len - 2);
    VirtualProtect(p + 2, len - 2, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, len);
    return PatchAtomic(p, bytes, 2);
}

// Atomic when it fits one window, else the spin park (was `Patch` in autocont, loadstats, readprobe, tour, vpad, BR hooks.cpp
// and thrsched FpwPatch).
inline bool Patch(uint8_t* p, const uint8_t* bytes, size_t len) { return PatchAtomic(p, bytes, len) || PatchSpin(p, bytes, len); }

// Patch, else (a head whose first 2 bytes straddle every aligned window, so neither the whole write nor the `jmp $` park
// fits one compare-exchange) the bytes with every other thread suspended outside them. DLC2 AiStepReal IntB +5F362F sits at
// offset 15 of its 16-byte line: Patch alone refused there ("site +273317 write failed", 3.00.01 and 3.00.02).
inline bool PatchOrFreeze(uint8_t* p, const uint8_t* bytes, size_t len) {
    return Patch(p, bytes, len) || FrozenWriteBytes(p, bytes, len);
}

}  // namespace
}  // namespace codepatch

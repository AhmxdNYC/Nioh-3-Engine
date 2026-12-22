// codepatch.h - the code-patch helpers every C++ mod copied (rewrite M2, cx-pc #157168; decision log docs/dev/rewrite-M2.md D5).
// AllocIn / AllocNear: an RWX block within rel32 reach of an image. FrozenWrite / FrozenWriteBytes: write code bytes with every
// other thread suspended and none stopped strictly inside them. WritePtr: swap one pointer slot. WriteRelay: `mov rax, imm64;
// jmp rax`. PatchAtomic / PatchSpin / Patch: change a live instruction head without freezing threads (one interlocked
// 8/16-byte compare-exchange, else park the head on `jmp $`, write the tail, then the head).
// Everything sits in an unnamed namespace: each .cpp gets its own copy, exactly like the per-file copies it replaces. What the copies
// share is the guard of freeze_guard.h: one patcher at a time in the process, whichever module it is in. Include after <windows.h> + <tlhelp32.h>.
#pragma once
#include <windows.h>
#include <tlhelp32.h>
#include <intrin.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "freeze_guard.h"  // FreezeGuard, PageUnlock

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

// One try of FrozenRun, under the guard: 1 = write() ran, 0 = a thread stands inside a range, -1 = clash() / write() faulted.
// Every suspended thread is resumed in all three cases. Its own function: __try and FreezeGuard's destructor cannot share one.
template <class Clash, class Write>
int FrozenTry(const FreezeGuard&, Clash& clash, Write& write) {
    const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    constexpr int kMaxT = 1024;
    static DWORD tids[kMaxT];
    static HANDLE hs[kMaxT];
    static bool sus[kMaxT];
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
        if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tids[i])) sus[nh] = false, hs[nh++] = h;
    int result = 0;
    // ---- frozen section ----
    __try {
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
            result = 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        result = -1;
    }
    for (int i = 0; i < nh; ++i)
        if (sus[i]) ResumeThread(hs[i]);
    // ---- end frozen section ----
    for (int i = 0; i < nh; ++i) CloseHandle(hs[i]);
    return result;
}

// f() under a fault handler: false = it faulted. For a caller that has threads suspended and must reach its own resume loop.
template <class F>
bool RunCaught(F& f) {
    __try {
        f();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The frozen section shared by both writers: up to 200 tries; each suspends every other thread of the process, and if none
// stands strictly inside a range (clash(rip) == false) runs write() while they are stopped. No heap / CRT use in there.
// Returns whether write() ran to its end. One freezer at a time in the whole process (FreezeGuard); the static tables are per
// instantiation (per caller) and the guard covers them too.
template <class Clash, class Write>
bool FrozenRun(Clash clash, Write write) {
    const FreezeGuard guard;
    if (!guard) return false;
    for (int attempt = 0; attempt < 200; ++attempt) {
        if (const int r = FrozenTry(guard, clash, write)) return r > 0;
        Sleep(1 + attempt % 4);
    }
    return false;
}

// One range: n code bytes at `at` (was frameoverlap FrozenWrite, cbvupload / psomemo FrozenWrite5 with n = 5).
// Flushes just the range; true when written and read back equal. The guard also covers the page protection (freeze_guard.h). The page is
// unlocked once more while everything is stopped: a DLL built with an older copy of this header may still patch without the guard.
inline bool FrozenWriteBytes(uint8_t* at, const uint8_t* bytes, size_t n) {
    const FreezeGuard guard;
    DWORD old = 0;
    if (!guard || !VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    const bool written = FrozenRun([&](uintptr_t rip) { return rip > (uintptr_t)at && rip < (uintptr_t)at + n; },
                                   [&] {
                                       DWORD t;
                                       if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &t)) return;
                                       memcpy(at, bytes, n);
                                       FlushInstructionCache(GetCurrentProcess(), at, n);
                                   });
    VirtualProtect(at, n, old, &old);
    return written && memcmp(at, bytes, n) == 0;
}

// Several ranges of one writer: range(i) gives {address, length}. The caller holds the guard. Two ranges can lie on one page: the later one
// saved the earlier one's unlocked state as "old", so the protection goes back last first, on the failure path too (first to last
// leaves the page writable for good). GetLastError is VirtualProtect's.
struct CodeRange {
    void* at;
    size_t n;
};
template <class R>
void RelockAll(const FreezeGuard&, R range, size_t n, const DWORD* old) {
    for (size_t i = n; i-- > 0;) {
        const CodeRange r = range(i);
        DWORD t;
        VirtualProtect(r.at, r.n, old[i], &t);
    }
}
template <class R>
bool UnlockAll(const FreezeGuard& guard, R range, size_t n, DWORD* old) {
    for (size_t i = 0; i < n; ++i) {
        const CodeRange r = range(i);
        if (VirtualProtect(r.at, r.n, PAGE_EXECUTE_READWRITE, &old[i])) continue;
        const DWORD e = GetLastError();
        RelockAll(guard, range, i, old);
        SetLastError(e);
        return false;
    }
    return true;
}

// Several writes at once, all or none (was asyncslots / drawprep / padguard FrozenWrite). W has `uint8_t* at`, `bytes[]`,
// `unsigned len`; kMax = the caller's array size (drawprep 1.7.42: the saved-protection array must hold every write).
// Flushes the whole cache; true when written and every write reads back equal. Guard and second unlock: see FrozenWriteBytes.
template <int kMax, class W>
bool FrozenWrite(W* w, int n) {
    if (n < 0 || n > kMax) return false;
    DWORD oldProt[kMax] = {};
    const FreezeGuard guard;
    const auto range = [&](size_t i) { return CodeRange{w[i].at, w[i].len}; };
    if (!guard || !UnlockAll(guard, range, (size_t)n, oldProt)) return false;
    const bool written = FrozenRun(
        [&](uintptr_t rip) {
            for (int k = 0; k < n; ++k)
                if (rip > (uintptr_t)w[k].at && rip < (uintptr_t)w[k].at + w[k].len) return true;
            return false;
        },
        [&] {
            DWORD t;
            for (int k = 0; k < n; ++k)
                if (!VirtualProtect(w[k].at, w[k].len, PAGE_EXECUTE_READWRITE, &t)) return;  // none written
            for (int k = 0; k < n; ++k) memcpy(w[k].at, w[k].bytes, w[k].len);
            FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
        });
    RelockAll(guard, range, (size_t)n, oldProt);
    if (!written) return false;
    for (int i = 0; i < n; ++i)
        if (memcmp(w[i].at, w[i].bytes, w[i].len) != 0) return false;
    return true;
}

// Swap one pointer slot (vtable / import / global) under PAGE_READWRITE; false only if the page could not be unlocked
// (was replayprof WritePtr; frameoverlap's adds a read-back: WritePtr(...) && *(uintptr_t*)at == v).
inline bool WritePtr(void** at, void* v) {
    PageUnlock page(at, sizeof(void*), PAGE_READWRITE);
    if (!page) return false;
    InterlockedExchangePointer(at, v);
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
// range fits neither (or the page could not be unlocked, or the guard is not ours, or the bytes changed under us). Was the identical copy in aitimer120,
// autocont, loadonly, loadstats, readprobe, tour, vpad, thrsched (FpwPatchAtomic) and BR hooks.cpp (rewrite M6 ask #157399).
inline bool PatchAtomic(uint8_t* p, const uint8_t* bytes, size_t len) {
    const uintptr_t a = (uintptr_t)p, w8 = a & ~uintptr_t(7), w16 = a & ~uintptr_t(15);
    const bool fit8 = a + len <= w8 + 8, fit16 = a + len <= w16 + 16;
    if (!fit8 && !fit16) return false;
    void* win = fit8 ? (void*)w8 : (void*)w16;
    const size_t wlen = fit8 ? 8 : 16;
    PageUnlock page(win, wlen);
    if (!page) return false;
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
    page.Close();
    FlushInstructionCache(GetCurrentProcess(), win, wlen);
    return ok;
}

// A head that straddles 16 bytes (len >= 3, p is one instruction start, so no thread is strictly inside it): park the first
// 2 bytes on `jmp $` (EB FE), write bytes[2..len), then the real first 2 bytes. A thread reaching p meanwhile spins until
// the head lands. If the tail page cannot be unlocked the original head goes back and it returns false. One guard over all three steps:
// no other patcher sees (or freezes the process on) a parked head.
inline bool PatchSpin(uint8_t* p, const uint8_t* bytes, size_t len) {
    static const uint8_t spin[2] = {0xEB, 0xFE};
    const FreezeGuard guard;
    if (!guard || len < 3) return false;
    uint8_t orig[2] = {p[0], p[1]};
    if (!PatchAtomic(p, spin, 2)) return false;
    PageUnlock tail(p + 2, len - 2);
    if (!tail) {
        PatchAtomic(p, orig, 2);
        return false;
    }
    memcpy(p + 2, bytes + 2, len - 2);
    tail.Close();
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

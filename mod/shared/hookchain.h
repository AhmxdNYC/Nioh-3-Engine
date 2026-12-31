// hookchain.h - chain-correct code patches for sites that more than one mod patches (TASK #163042, hazards found in #162981).
// C and C++ (Training is C, BossRematch / EngineFix are C++). Include after <windows.h>.
//
// The rule every installer follows:
//   1. read the site's bytes now,
//   2. point its own stub's exit at what those bytes lead to (the native code or another mod's thunk),
//   3. compare-exchange the site from exactly the bytes it read to its own jump/call.
// If another mod wrote the site between 1 and 3, the exchange fails and the installer starts again from 1, so it always chains
// to the current hook and never overwrites one it did not see. Load order and install timing no longer matter.
//
// The exchange is one locked cmpxchg of 8 bytes covering the patched bytes: the aligned 8-byte word when they fit in it, else
// an 8-byte window inside their 64-byte cache line (x86 locked operations are atomic at any alignment, and inside one line a
// thread fetching the instruction sees the old or the new bytes, never a mix), else (the bytes cross a cache line) a
// split-locked cmpxchg at the site, still atomic. Longer heads: see HcSwap.
#pragma once
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <intrin.h>
#include "freeze_guard.h"  // one patcher per page at a time; the compare-exchange alone does not cover the page protection
#if defined(__clang__) && defined(__x86_64__) && !defined(__CX16__) && !defined(__cplusplus)
unsigned char _InterlockedCompareExchange128(volatile long long*, long long, long long, long long*);  // hidden for generic x64
#endif

#define HC_OK 1         // written
#define HC_CHANGED 0    // the bytes changed under us: re-read and try again
#define HC_PROTECT -1   // the page could not be unlocked
#define HC_RANGE -2     // stub out of rel32 reach
#define HC_FOREIGN -3   // the site holds neither the stock bytes nor a rel32 jump/call we can chain to
#define HC_BUSY -4      // still changing after 64 tries

static inline uintptr_t HcWindow(uintptr_t a, unsigned n) {
    const uintptr_t w8 = a & ~(uintptr_t)7, lineEnd = (a | 63) + 1;
    if (a + n <= w8 + 8) return w8;
    if (a + n <= lineEnd) return lineEnd - 8 < a ? lineEnd - 8 : a;
    return a;
}

static inline int HcCas8(uint8_t* p, uintptr_t w, const uint8_t* expect, const uint8_t* repl, unsigned n) {
    volatile LONG64* q = (volatile LONG64*)w;
    LONG64 cur, want, nw;
    memcpy(&cur, (const void*)w, 8);
    want = cur;
    memcpy((uint8_t*)&want + ((uintptr_t)p - w), expect, n);
    nw = want;
    memcpy((uint8_t*)&nw + ((uintptr_t)p - w), repl, n);
    return InterlockedCompareExchange64(q, nw, want) == want;
}
// Windows x64 has CMPXCHG16B; clang's generic x64 target would lower the intrinsic to a runtime helper (BR hooks.cpp note).
#if defined(__clang__) && defined(__x86_64__)
__attribute__((target("cx16")))
#endif
static inline int HcCas16(uint8_t* p, uintptr_t w, const uint8_t* expect, const uint8_t* repl, unsigned n) {
    volatile LONG64* q = (volatile LONG64*)w;
    __declspec(align(16)) LONG64 want[2];
    LONG64 nw[2];
    memcpy(want, (const void*)w, 16);
    memcpy((uint8_t*)want + ((uintptr_t)p - w), expect, n);
    memcpy(nw, want, 16);
    memcpy((uint8_t*)nw + ((uintptr_t)p - w), repl, n);
    return _InterlockedCompareExchange128(q, nw[1], nw[0], want) != 0;
}

// Replace n (1..16) bytes at p by repl, only if they still equal expect. HC_OK / HC_CHANGED / HC_PROTECT.
// n <= 8: one 8-byte cmpxchg (HcWindow). 9..16 inside an aligned 16-byte word: cmpxchg16b. Else (only long, non-chained
// heads): park the first 2 bytes on `jmp $` (EB FE) by compare-exchange, check the rest still equals expect (no other
// installer can change it while parked: each of them must exchange the head first and sees EB FE), write the tail, then
// exchange the head from EB FE to repl. A thread reaching the head meanwhile spins until it lands (BR PatchSpin, with compare).
static inline int HcSwap(uint8_t* p, const uint8_t* expect, const uint8_t* repl, unsigned n) {
    static const uint8_t spin[2] = {0xEB, 0xFE};
    const uintptr_t a = (uintptr_t)p, w16 = a & ~(uintptr_t)15;
    uintptr_t w;
    N3Page pg;
    int ok;
    if (n < 1 || n > 16) return HC_PROTECT;
    if (n <= 8 || a + n <= w16 + 16) {
        w = n <= 8 ? HcWindow(a, n) : w16;
        if (!N3PageOpen(&pg, (void*)w, n <= 8 ? 8 : 16, PAGE_EXECUTE_READWRITE)) return HC_PROTECT;
        ok = n <= 8 ? HcCas8(p, w, expect, repl, n) : HcCas16(p, w, expect, repl, n);
        N3PageClose(&pg);
        FlushInstructionCache(GetCurrentProcess(), (void*)w, 16);
        return ok ? HC_OK : HC_CHANGED;
    }
    w = HcWindow(a, 2);
    if (!N3PageOpen(&pg, (void*)(a < w ? a : w), 24, PAGE_EXECUTE_READWRITE)) return HC_PROTECT;
    ok = HcCas8(p, w, expect, spin, 2);
    if (ok && memcmp(p + 2, expect + 2, n - 2)) {
        HcCas8(p, w, spin, expect, 2);
        ok = 0;
    }
    if (ok) {
        memcpy(p + 2, repl + 2, n - 2);
        FlushInstructionCache(GetCurrentProcess(), p, n);
        HcCas8(p, w, spin, repl, 2);
    }
    N3PageClose(&pg);
    FlushInstructionCache(GetCurrentProcess(), p, n);
    return ok ? HC_OK : HC_CHANGED;
}

static inline uintptr_t HcRel32Dest(const uint8_t* p, const uint8_t* bytes) {
    int32_t rel;
    memcpy(&rel, bytes + 1, 4);
    return (uintptr_t)p + 5 + (intptr_t)rel;
}
static inline int HcRel32(const uint8_t* p, uintptr_t to, uint8_t op, uint8_t out[5]) {
    const intptr_t d = (intptr_t)to - (intptr_t)(p + 5);
    int32_t r;
    if (d < INT32_MIN || d > INT32_MAX) return 0;
    r = (int32_t)d;
    out[0] = op;
    memcpy(out + 1, &r, 4);
    return 1;
}

// TASK #197728: another module's entry hook at `cur` (the bytes read at `site`, at least 14 readable). Hook libraries that
// third-party mods use write one of these jump forms over a function head; returns its length (0 = none) and *dest = where it
// goes. E9 rel32 (MinHook, ours) / FF 25 00000000 abs64 / 48 B8 abs64 FF E0 (mov rax; jmp rax) / 49 BB abs64 41 FF E3
// (mov r11; jmp r11) / 68 lo32 C7 44 24 04 hi32 C3 (push; mov [rsp+4]; ret). The bytes after the jump are whatever that
// library left (MinHook keeps the tail of the stock instructions), so callers must not require NOPs there.
static inline unsigned HcForeignJump(const uint8_t* site, const uint8_t* cur, uintptr_t* dest) {
    uint64_t a = 0;
    uint32_t lo, hi;
    if (cur[0] == 0xE9) { *dest = HcRel32Dest(site, cur); return 5; }
    if (cur[0] == 0xFF && cur[1] == 0x25 && !cur[2] && !cur[3] && !cur[4] && !cur[5]) { memcpy(&a, cur + 6, 8); *dest = (uintptr_t)a; return 14; }
    if (cur[0] == 0x48 && cur[1] == 0xB8 && cur[10] == 0xFF && cur[11] == 0xE0) { memcpy(&a, cur + 2, 8); *dest = (uintptr_t)a; return 12; }
    if (cur[0] == 0x49 && cur[1] == 0xBB && cur[10] == 0x41 && cur[11] == 0xFF && cur[12] == 0xE3) { memcpy(&a, cur + 2, 8); *dest = (uintptr_t)a; return 13; }
    if (cur[0] == 0x68 && cur[5] == 0xC7 && cur[6] == 0x44 && cur[7] == 0x24 && cur[8] == 0x04 && cur[13] == 0xC3) {
        memcpy(&lo, cur + 1, 4); memcpy(&hi, cur + 9, 4); *dest = (uintptr_t)(((uint64_t)hi << 32) | lo); return 14;
    }
    return 0;
}

// An executable page within rel32 reach of `site` (for an E9 stub), or 0. TASK #163188.
static inline uint8_t* HcNearPage(const uint8_t* site, SIZE_T size) {
    uintptr_t a;
    for (a = ((uintptr_t)site - 0x70000000) & ~(uintptr_t)0xFFFF; a < (uintptr_t)site + 0x70000000; a += 0x10000) {
        void* p = VirtualAlloc((void*)a, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (p) return (uint8_t*)p;
    }
    return 0;
}

// E8 rel32 call site: make it call `stub`. publish(ctx, prev) must store prev where the stub's exit reads it (the stub is not
// reachable yet when it runs). *prevOut = what the stub chains to. HC_OK when written or the site already calls the stub.
typedef void (*HcPublishCall)(void* ctx, uintptr_t prev);
static inline int HcChainCall(uint8_t* site, uintptr_t stub, HcPublishCall publish, void* ctx, uintptr_t* prevOut) {
    int i;
    for (i = 0; i < 64; ++i) {
        uint8_t cur[5], nb[5];
        uintptr_t prev;
        int r;
        memcpy(cur, (const void*)site, 5);
        if (cur[0] != 0xE8) return HC_FOREIGN;
        prev = HcRel32Dest(site, cur);
        if (prev == stub) return HC_OK;
        if (!HcRel32(site, stub, 0xE8, nb)) return HC_RANGE;
        publish(ctx, prev);
        MemoryBarrier();
        r = HcSwap(site, cur, nb, 5);
        if (r == HC_OK && prevOut) *prevOut = prev;
        if (r != HC_CHANGED) return r;
    }
    return HC_BUSY;
}

// Function entry hook: E9 rel32 to `stub` over the first n (5..16) bytes (whole instructions; NOPs after the 5th).
// stock = the n stock bytes. Each try reads the head: a jump (HcForeignJump) -> another mod's entry hook, chain to its target; == stock -> run the
// relocated stock head. back(ctx, head, chained, prev) must write the stub's exit: chained -> jmp prev, else the n head bytes
// then jmp site+n. Then the head is exchanged against exactly the bytes read. *chainedOut / *prevOut say what it chained to.
typedef void (*HcPublishHead)(void* ctx, const uint8_t* head, int chained, uintptr_t prev);
static inline int HcChainHead(uint8_t* site, const uint8_t* stock, unsigned n, uintptr_t stub, HcPublishHead back, void* ctx,
                              int* chainedOut, uintptr_t* prevOut) {
    int i;
    if (n < 5 || n > 16) return HC_RANGE;
    for (i = 0; i < 64; ++i) {
        uint8_t cur[16], nb[16];
        int chained, r;
        uintptr_t prev = 0;
        memcpy(cur, (const void*)site, n < 14 ? 14 : n);  // 14: the longest foreign jump form (HcForeignJump)
        if (cur[0] == 0xEB && cur[1] == 0xFE) {  // another installer is mid-way through a long head (HcSwap): wait
            Sleep(1);
            continue;
        }
        chained = memcmp(cur, stock, n) && HcForeignJump(site, cur, &prev);  // TASK #197728: E9 or another library's jump form
        if (chained) {
            if (prev == stub) return HC_OK;
        } else if (memcmp(cur, stock, n)) {
            return HC_FOREIGN;
        }
        memset(nb, 0x90, sizeof nb);
        if (!HcRel32(site, stub, 0xE9, nb)) return HC_RANGE;
        back(ctx, cur, chained, prev);
        MemoryBarrier();
        r = HcSwap(site, cur, nb, chained ? 5 : n);
        if (r == HC_OK) {
            if (chainedOut) *chainedOut = chained;
            if (prevOut) *prevOut = prev;
        }
        if (r != HC_CHANGED) return r;
    }
    return HC_BUSY;
}

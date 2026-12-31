// hookpatch.h - the one call-site patch unit for our IO hooks (Streaming's read / inflate sites, EngineFix's asset log) (rewrite M3 I-F1; decision log docs/dev/rewrite-m3.md,
// problem list docs/dev/rewrite-m3-io-notes.md F1: H3 copied patch engine, two different "NewSaveThunk", H6 readfix borrowing
// readprobe's page through a function pointer, U1 HookCallForFix).
// The page allocator and the live writers are M2's shared codepatch.h (AllocNear, Patch = PatchAtomic else PatchSpin), so
// readprobe and loadstats no longer carry their own copies. This header adds what only the IO call-site hooks need:
//   - ThunkPage: one 4 KB executable page within rel32 reach of the image, filled front to back (each owner keeps its own
//     page, so page addresses, thunk offsets and the rel32 bytes written at the sites stay what they were);
//   - thunks named by the ABI they keep: JmpThunk(pre), KeepR10R11Thunk, KeepVolatilesThunk(stackArgs 1|3),
//     CountingCallThunk (machine code byte-identical to the readprobe / loadstats copies it replaces);
//   - site checks IsCallTo (E8 rel32 -> callee) / IsIatCall (FF 15 [rip] -> import slot) and CallSite, which writes
//     "E8 rel32" (5 bytes) or "E8 rel32; nop" (6 bytes, over an FF 15) pointing at a thunk.
// Return codes kept from the copies: 0 ok, 1 bytes differ (another build / another hook owns the site), 2 no room / not atomic.
#pragma once
#include <windows.h>
#include <tlhelp32.h>
#include <intrin.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "codepatch.h"

namespace hookpatch {

constexpr size_t kPageSize = 4096;

struct ThunkPage {
    uint8_t* base = nullptr;  // null until Alloc succeeded
    size_t used = 0;
};

// A page every rel32 from inside [lo, hi) reaches: above the image first, else below it (codepatch::AllocNear).
inline bool Alloc(ThunkPage& pg, uintptr_t lo, uintptr_t hi) {
    pg.base = codepatch::AllocNear(lo, hi, kPageSize);
    return pg.base != nullptr;
}

// `pre` bytes, then jmp qword [rip+0] -> target. Slot = 16-byte rounded (was loadstats NewThunk).
inline uint8_t* JmpThunk(ThunkPage& pg, const uint8_t* pre, size_t preLen, const void* target) {
    const size_t need = (preLen + 14 + 15) & ~size_t(15);
    if (pg.used + need > kPageSize) return nullptr;
    uint8_t* t = pg.base + pg.used;
    if (preLen) memcpy(t, pre, preLen);
    static const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};  // jmp qword [rip+0]
    memcpy(t + preLen, jmp, 6);
    memcpy(t + preLen + 6, &target, 8);
    pg.used += need;
    return t;
}

// Call thunk that keeps r10/r11 across the hook (was loadstats NewSaveThunk). LoadIsLoadEnd 3B3424 loads r11 before the LG6
// call and reuses it (mov rcx, r11) at LG8 after LG6/LG7 return: the compiler knows those callees leave r11 alone, a C++ hook
// does not. 1.7.17 crashed there (0xC0000005 at 3B3A56, mov rdi,[r9+560h] with r9 = clobbered r11). Forwards rcx/rdx/r8/r9 only.
inline uint8_t* KeepR10R11Thunk(ThunkPage& pg, const void* target) {
    static const uint8_t code[23] = {0x41, 0x52, 0x41, 0x53, 0x48, 0x83, 0xEC, 0x28,  // push r10; push r11; sub rsp,28h
                                     0xFF, 0x15, 0x09, 0x00, 0x00, 0x00,              // call qword [rip+9] (the target below)
                                     0x48, 0x83, 0xC4, 0x28, 0x41, 0x5B, 0x41, 0x5A,  // add rsp,28h; pop r11; pop r10
                                     0xC3};                                            // ret
    const size_t need = (sizeof(code) + 8 + 15) & ~size_t(15);
    if (pg.used + need > kPageSize) return nullptr;
    uint8_t* t = pg.base + pg.used;
    memcpy(t, code, sizeof(code));
    memcpy(t + sizeof(code), &target, 8);
    pg.used += need;
    return t;
}

// Call thunk that keeps every volatile argument register (rcx, rdx, r8, r9, r10, r11) and forwards the caller's stack
// arguments (was readprobe NewSaveThunk / NewSaveThunk7). rax = the target's result. Entry rsp = 8 mod 16, 6 pushes + the
// frame -> 16-aligned at the call.
//   stackArgs <= 1 (64-byte slot): sub rsp,38h; [rsp+20h] = the 5th argument (entry rsp + 28h).
//   stackArgs  > 1 (96-byte slot, 7-argument callees such as CreateFileW): sub rsp,48h; the 3 stack arguments from entry
//                  rsp + 28h/30h/38h (= rsp + A0h/A8h/B0h) go to [rsp+20h/28h/30h].
inline uint8_t* KeepVolatilesThunk(ThunkPage& pg, const void* target, int stackArgs) {
    if (stackArgs > 1) {
        static const uint8_t code[74] = {
            0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53,  // push rcx rdx r8 r9 r10 r11
            0x48, 0x83, 0xEC, 0x48,                                      // sub rsp,48h
            0x48, 0x8B, 0x84, 0x24, 0xA0, 0x00, 0x00, 0x00,              // mov rax,[rsp+A0h]
            0x48, 0x89, 0x44, 0x24, 0x20,                                // mov [rsp+20h],rax
            0x48, 0x8B, 0x84, 0x24, 0xA8, 0x00, 0x00, 0x00,              // mov rax,[rsp+A8h]
            0x48, 0x89, 0x44, 0x24, 0x28,                                // mov [rsp+28h],rax
            0x48, 0x8B, 0x84, 0x24, 0xB0, 0x00, 0x00, 0x00,              // mov rax,[rsp+B0h]
            0x48, 0x89, 0x44, 0x24, 0x30,                                // mov [rsp+30h],rax
            0xFF, 0x15, 0x15, 0x00, 0x00, 0x00,                          // call [rip+15h] -> qword at +80
            0x48, 0x83, 0xC4, 0x48,                                      // add rsp,48h
            0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59,  // pop r11 r10 r9 r8 rdx rcx
            0xC3};
        if (pg.used + 96 > kPageSize) return nullptr;
        uint8_t* t = pg.base + pg.used;
        memset(t, 0xCC, 96);
        memcpy(t, code, sizeof(code));
        memcpy(t + 80, &target, 8);
        pg.used += 96;
        return t;
    }
    static const uint8_t code[48] = {
        0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53,  // push rcx rdx r8 r9 r10 r11
        0x48, 0x83, 0xEC, 0x38,                                      // sub rsp,38h
        0x48, 0x8B, 0x84, 0x24, 0x90, 0x00, 0x00, 0x00,              // mov rax,[rsp+90h]   (entry rsp + 28h)
        0x48, 0x89, 0x44, 0x24, 0x20,                                // mov [rsp+20h],rax
        0xFF, 0x15, 0x0F, 0x00, 0x00, 0x00,                          // call [rip+0Fh] -> qword at +48
        0x48, 0x83, 0xC4, 0x38,                                      // add rsp,38h
        0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59,  // pop r11 r10 r9 r8 rdx rcx
        0xC3};
    if (pg.used + 64 > kPageSize) return nullptr;
    uint8_t* t = pg.base + pg.used;
    memcpy(t, code, sizeof(code));
    memcpy(t + 48, &target, 8);
    pg.used += 64;
    return t;
}

// Register-neutral counting thunk around a 5-argument call (was readprobe NewCacheThunk, R3 FsReadCacheLookup): only rax and
// flags change, as across the original call. *calls counts every call, *hits the calls returning > 0 (both live in the slot).
inline uint8_t* CountingCallThunk(ThunkPage& pg, const void* target, volatile uint64_t** calls, volatile uint64_t** hits) {
    static const uint8_t code[45] = {
        0xF0, 0x48, 0xFF, 0x05, 0x30, 0x00, 0x00, 0x00,  // lock inc qword [rip+30h] -> calls at +56
        0x48, 0x83, 0xEC, 0x38,                          // sub rsp,38h (entry 8 mod 16 -> aligned)
        0x48, 0x8B, 0x44, 0x24, 0x60,                    // mov rax,[rsp+60h]  (5th argument, entry rsp + 28h)
        0x48, 0x89, 0x44, 0x24, 0x20,                    // mov [rsp+20h],rax
        0xFF, 0x15, 0x14, 0x00, 0x00, 0x00,              // call [rip+14h] -> target at +48
        0x48, 0x83, 0xC4, 0x38,                          // add rsp,38h
        0x85, 0xC0,                                      // test eax,eax
        0x7E, 0x08,                                      // jle +8
        0xF0, 0x48, 0xFF, 0x05, 0x14, 0x00, 0x00, 0x00,  // lock inc qword [rip+14h] -> hits at +64
        0xC3};
    if (pg.used + 80 > kPageSize) return nullptr;
    uint8_t* t = pg.base + pg.used;
    memset(t, 0xCC, 80);
    memcpy(t, code, sizeof(code));
    memcpy(t + 48, &target, 8);
    memset(t + 56, 0, 16);
    *calls = reinterpret_cast<volatile uint64_t*>(t + 56);
    *hits = reinterpret_cast<volatile uint64_t*>(t + 64);
    pg.used += 80;
    return t;
}

inline bool RelFits(const uint8_t* from, const uint8_t* to) {
    const intptr_t d = (intptr_t)to - (intptr_t)from;
    return d >= INT32_MIN && d <= INT32_MAX;
}

// p holds "E8 rel32" calling `callee` (absolute address).
inline bool IsCallTo(const uint8_t* p, uintptr_t callee) {
    if (p[0] != 0xE8) return false;
    int32_t rel;
    memcpy(&rel, p + 1, 4);
    return (uintptr_t)(p + 5 + rel) == callee;
}

// p holds "FF 15 rel32" (call qword [rip+rel32]) reading the import slot at `iat` (absolute address).
inline bool IsIatCall(const uint8_t* p, uintptr_t iat) {
    if (p[0] != 0xFF || p[1] != 0x15) return false;
    int32_t rel;
    memcpy(&rel, p + 2, 4);
    return (uintptr_t)(p + 6 + rel) == iat;
}

// Points the call at p to `thunk`: len 5 = "E8 rel32" (over an E8), len 6 = "E8 rel32; nop" (over an FF 15; the call returns to
// the nop, then p+6 as before). 0 ok; 2 when the thunk is null, out of rel32 reach, or the bytes could not be written safely.
inline int CallSite(uint8_t* p, const uint8_t* thunk, size_t len) {
    if (!thunk || !RelFits(p + 5, thunk)) return 2;
    uint8_t nb[6] = {0xE8, 0, 0, 0, 0, 0x90};
    const int32_t nrel = (int32_t)((intptr_t)thunk - (intptr_t)(p + 5));
    memcpy(nb + 1, &nrel, 4);
    return codepatch::PatchOrFreeze(p, nb, len) ? 0 : 2;  // game 3.01.01 has read site 1FD9CA3 at byte 15 of its 16: no single write fits there
}

// FF 15 [iat] at p -> E8 KeepVolatilesThunk(hook, stackArgs) + nop (was readprobe HookIatCall; readfix's open/close hooks and
// the read sites use it). 0 ok, 1 bytes differ, 2 no room / not atomic.
inline int HookIatCall(ThunkPage& pg, uint8_t* p, uintptr_t iat, const void* hook, int stackArgs) {
    if (!IsIatCall(p, iat)) return 1;
    return CallSite(p, KeepVolatilesThunk(pg, hook, stackArgs), 6);
}

}  // namespace hookpatch

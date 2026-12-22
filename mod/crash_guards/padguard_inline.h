// padguard_inline.h - PadListGuard for the ninth caller of at() (GitHub #96). On 3.00.x the compiler put a copy of the lookup into that
// caller (4E3EFC, v2.02 438604), so the guard in at() itself never sees it: a missing pad still throws there, a null node still faults.
//
// What the caller does with the value: nothing but clear it. For every pad of the list [obj+18h] it looks up node = map[pad] and, when one
// of its buttons is held, writes zero into node+16h..19h and 1Ch..1Fh. It returns nothing and keeps nothing of the node. So for a pad that is not in the
// map there is nothing to clear, and the guard goes on with the next pad at `mov rax,[rax] ; jmp walk` (4E4023). Registers the walk needs
// there: rax (this list node), rsi (list head), r8 (obj), r14 (1). The lookup changes only rcx, rdx, r9, r10 and r11, and the walk sets all
// of those again. All of this is in kInlineFn, which is checked before anything is written.
//
//   4E3FA0  je miss                               bucket is empty
//   4E3FAA  cmp r11d,[r9+10h] ; jne cold          <- null guard: r9 can be 0 as in at() (padguard_cave.h, #167794)
//   4E3FB4  test r9,r9 ; je miss
//   cold    cmp r9,r10 ; je miss ; mov r9,[r9+8] ; jmp 4E3FAA
//   miss    lea rcx,[msg] ; call thrower          <- becomes: lock inc [hits] ; jmp 4E4023   (the same 12 bytes, no cave)
#pragma once
#include <cstdint>
#include <cstring>

#include "../shared/codehash_calc.h"
#include "padguard_cave.h"

namespace padguard_cave {

// the walk from its loop head (4E3F4B) to the end of the function
constexpr codehash::Region kInlineFn = {0x438659, 0x105, 0xA22C1DCD, {0x57, 0x65, 0x6E, 0x8D, 0x96}};
constexpr uint32_t kInlineHead = 0x43866E;  // v2.02: the call of at(); 3.00.x: 4E3FAA, the compare of the copied lookup
constexpr size_t kInlineHeadOff = 0x5F, kInlineNextOff = 0xD8;  // the compare / `mov rax,[rax]` in kInlineFn
inline constexpr NodeRead kInlineNode = {{0x4D, 0x85, 0xC9}, 4, {0x45, 0x3B, 0x59, 0x10}};  // test r9,r9 ; cmp r11d,[r9+10h]
constexpr unsigned kInlineLen = 10;  // that compare + jne rel32

struct InlineLayout {
    size_t cave, missCounter, nullCounter, unwind;
};
inline constexpr InlineLayout kInline = {0xD80, 0xE00, 0xE04, 0xE10};
static_assert(kNull2.unwind + 16 <= kInline.cave && kInline.cave + kNullBlock <= kInline.missCounter && kInline.unwind + 16 <= 0x1000 &&
                  kTable + 12 * (kNumSites + 5) <= kMapCave, "inlined lookup page layout");

struct InlineSite {
    uintptr_t head = 0, cold = 0, miss = 0, next = 0;  // head = 0: not the code we know
};
// walk / head: where the patterns found the loop head and the compare; thrower: what at()'s own miss path calls
inline InlineSite FindInline(uintptr_t walk, uintptr_t head, uintptr_t thrower) {
    const auto to = [](uintptr_t rel32) {
        int32_t d;
        memcpy(&d, (const void*)rel32, 4);
        return rel32 + 4 + (intptr_t)d;
    };
    InlineSite s;
    if (head != walk + kInlineHeadOff || !codehash::Is((const uint8_t*)walk, kInlineFn)) return s;
    const uintptr_t cold = to(head + 6), miss = to(head - 8);
    static const uint8_t kCold[10] = {0x4D, 0x3B, 0xCA, 0x74, 0x52, 0x4D, 0x8B, 0x49, 0x08, 0xE9};
    static const char kMsg[] = "invalid unordered_map<K, T> key";
    const uint8_t* m = (const uint8_t*)miss;
    if (to(head + 15) != miss || memcmp((const void*)cold, kCold, sizeof kCold) != 0 || cold + 5 + 0x52 != miss || to(cold + 10) != head ||
        m[0] != 0x48 || m[1] != 0x8D || m[2] != 0x0D || m[7] != 0xE8 || CallTarget(miss + 7) != thrower ||
        memcmp((const void*)to(miss + 3), kMsg, sizeof kMsg) != 0)
        return s;
    s.head = head, s.cold = cold, s.miss = miss, s.next = walk + kInlineNextOff;
    return s;
}

// The 12 bytes of the miss path: lock inc dword [counter] ; jmp next. false when either is out of rel32 reach.
inline bool InlineMissBytes(uint8_t* out, uintptr_t miss, uintptr_t counter, uintptr_t next) {
    const intptr_t c = (intptr_t)counter - (intptr_t)(miss + 7), j = (intptr_t)next - (intptr_t)(miss + kAtMissLen);
    if (c < INT32_MIN || c > INT32_MAX || j < INT32_MIN || j > INT32_MAX) return false;
    const int32_t vc = (int32_t)c, vj = (int32_t)j;
    out[0] = 0xF0, out[1] = 0xFF, out[2] = 0x05;
    memcpy(out + 3, &vc, 4);
    out[7] = 0xE9;
    memcpy(out + 8, &vj, 4);
    return true;
}

}  // namespace padguard_cave

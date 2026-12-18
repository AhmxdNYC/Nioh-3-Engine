// padmaplock_core.h - PadMapLock ([General] PadMapLock = 1): site table + byte builders, shared by padmaplock.cpp and
// tests\padmaplock_harness.cpp (the test installs these exact bytes on a fake image and races them).
//
// Root cause of the boot/load throw "invalid unordered_map<K, T> key" (0xE06D7363; GitHub #51 / #87 / #88 / #115 / #118 / #63):
// the game rebuilds both pad-binding objects of the pad manager from the key config, on a worker thread
// (KIDSTaskScheduler0, PadMapProbe #171763 / #171783: the only writer on all 6 boots), while the main thread's per-frame
// pad update walks the same maps:
//   writer  ConfigApply 297D61C (and 16 other config / options callers) -> 134B174(root+4E0h) and 134B304(root+440h):
//           each clears its two unordered_maps (+10h/+50h resp. +08h/+48h) and re-inserts key 0..127 one pair at a time
//           (first map, then second map).
//   readers PadMgrUpdate 43671C -> 435454(root+440h) -> 435478 -> 433A4C / InputActionMapUpdateStates 2978640 and
//           PadMgrUpdate -> 4385B8(root+4E0h) -> 42FAC8 / 430B58 / 438604 / InputActionMapResolveBindings 297896C:
//           walk the first map's node list and look each key up in the second map with at().
// Between the writer's insert into the first map and its insert into the second, the walk sees the key in the first map and
// at() misses in the second -> throw (#88: at() 431690 from 42FC16; #51/#87: at() 431E6C from 433B1B). The same window also
// gives the null links of #79 / #55 / #123 (walk of a list being cleared / relinked).
// Fix: the rebuilds and the two per-frame walks run under one lock, so a walk sees either the old or the fully rebuilt maps.
//   - call sites 436792 / 43679E (PadMgrUpdate's `call 435454` / `call 4385B8`, E8 rel32): retargeted to a thunk -> wrapper
//     that takes the lock and calls the original function.
//   - entries 134B174 / 134B304 (first instruction `mov [rsp+10h], rbx`, 5 bytes, no rip-relative operand): `jmp thunk` ->
//     wrapper that takes the lock and calls a stub = the original instruction + `jmp entry+5`.
// The lock is a CRITICAL_SECTION (recursive: a rebuild reached from inside a walk on the same thread cannot self-deadlock).
// Neither side waits on anything else while holding it (the walks and rebuilds only read DataMgr tables and the maps).
#pragma once
#include <cstdint>
#include <cstring>

namespace padmaplock_core {

// ---- v2.02 RVAs (rvas.json, verified against the decrypted dump by tests\run_padmaplock_harness.py) ----
constexpr uint32_t kCallWalk440 = 0x436792;  // PadMgrUpdate: call 435454 (lea rcx,[rbx+440h] before it)
constexpr uint32_t kWalk440 = 0x435454;
constexpr uint32_t kCallWalk4E0 = 0x43679E;  // PadMgrUpdate: call 4385B8 (lea rcx,[rbx+4E0h] before it)
constexpr uint32_t kWalk4E0 = 0x4385B8;
constexpr uint32_t kRebuild4E0 = 0x134B174;  // clears +10h/+50h, re-inserts 128 keys (maps of at() 431690)
constexpr uint32_t kRebuild440 = 0x134B304;  // clears +08h/+48h, re-inserts 128 keys (maps of at() 431E6C)
constexpr uint8_t kEntryLen = 5;
inline constexpr uint8_t kEntryOrig[kEntryLen] = {0x48, 0x89, 0x5C, 0x24, 0x10};  // mov [rsp+10h], rbx
// first bytes of the walk targets (checked so a retargeted call still lands on the expected function)
inline constexpr uint8_t kWalk440Head[4] = {0x48, 0x83, 0xEC, 0x28};              // sub rsp,28h
inline constexpr uint8_t kWalk4E0Head[6] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20};  // push rbx ; sub rsp,20h

enum Hook { kHookWalk440, kHookWalk4E0, kHookRebuild4E0, kHookRebuild440, kNumHooks };

// thunk page layout: one 16-byte absolute jump per hook, then one 16-byte entry stub per rebuild
constexpr size_t kThunkSize = 16, kStubOff = kThunkSize * kNumHooks, kStubSize = 16;

inline bool Rel32(uintptr_t next, uintptr_t to, int32_t* rel) {
    const intptr_t d = (intptr_t)to - (intptr_t)next;
    if (d < INT32_MIN || d > INT32_MAX) return false;
    *rel = (int32_t)d;
    return true;
}

// `call rel32` at `site` whose target is `target`
inline bool CallsTo(const uint8_t* site, uintptr_t siteAddr, uintptr_t target) {
    if (site[0] != 0xE8) return false;
    int32_t r;
    memcpy(&r, site + 1, 4);
    return siteAddr + 5 + (intptr_t)r == target;
}

// jmp [rip+0] ; dq to  (14 bytes, padded with int3 to kThunkSize). No rsp change: a stack walk inside it sees a leaf.
inline void AbsJmp(uint8_t* out, uintptr_t to) {
    memset(out, 0xCC, kThunkSize);
    out[0] = 0xFF, out[1] = 0x25;
    memset(out + 2, 0, 4);
    memcpy(out + 6, &to, 8);
}

// entry stub at `stubAddr`: the original first instruction, then jmp rel32 to `resume` (entry + 5). false when out of reach.
inline bool EntryStub(uint8_t* out, uintptr_t stubAddr, uintptr_t resume) {
    memset(out, 0xCC, kStubSize);
    memcpy(out, kEntryOrig, kEntryLen);
    int32_t r;
    if (!Rel32(stubAddr + kEntryLen + 5, resume, &r)) return false;
    out[kEntryLen] = 0xE9;
    memcpy(out + kEntryLen + 1, &r, 4);
    return true;
}

// 5 bytes written at a hooked site: E8 (call sites) or E9 (entries) rel32 to the thunk
inline bool SiteBytes(uint8_t* out, uint8_t opcode, uintptr_t siteAddr, uintptr_t thunk) {
    int32_t r;
    if (!Rel32(siteAddr + 5, thunk, &r)) return false;
    out[0] = opcode;
    memcpy(out + 1, &r, 4);
    return true;
}

}  // namespace padmaplock_core

// meshflags_core.h - C419 core (game-independent, header-only so tests/meshflags_harness.cpp runs it against the stock
// bytes). MeshletUpdateEntryFlags 419A8(M = MeshletSys+169DD0) runs once per rendered frame on [App]Game, from
// RenderFrameBegin 4A529C -> 5D214 -> 5B278 (tail jmp). Per active entry (M+568h, 20h bytes, flag dword at +0) the stock
// code does up to 4 separate CAS loops (bit0 := ready, bit7 := bit6, bit6 := bit5, bit5 := 0) - at least 3 locked RMWs on
// every active entry every frame, even when nothing changes - plus 14 locked "atomic loads" (MA turns those into plain loads).
// C419 computes the same new word once and writes it with ONE CAS, and with NO locked op when the word is unchanged
// (entries not referenced for 2+ frames: bits 5..7 already 0, ready unchanged). notes/meshlet-mainthread.md (C419),
// notes/framebegin-169586.md.
// Concurrency: TS_MESHLET_REQ workers change entry flags only by CAS (bit 200h). One CAS of the combined word is one of the
// interleavings the stock code already allows (no worker write between its four RMWs); a failed CAS recomputes bits 5..7
// from the fresh word and keeps `ready`, exactly as each stock loop re-reads the word. Not writing an unchanged word equals
// the stock CAS writing the same value back.
#pragma once
#include <cstdint>

namespace meshflags {

struct Counters {
    uint64_t calls = 0;    // 419A8 runs (~ rendered frames)
    uint64_t active = 0;   // active entries visited
    uint64_t writes = 0;   // entries whose word changed (one CAS each, + retries)
    uint64_t retries = 0;  // CAS lost to a worker write
};

// cas(p, expected, desired) -> value seen (== expected on success)
template <class Cas>
inline void UpdateEntryFlags(uint8_t* M, Counters& c, Cas cas) {
    ++c.calls;
    // 4A5768 inlined: cap != 0 && !(1AC & A0000000h); then 1AC & 40000000h (the stock code reads 1AC twice too)
    const uint32_t cap = *(volatile uint32_t*)(M + 0x11C);
    if (cap == 0 || (*(volatile uint32_t*)(M + 0x1AC) & 0xA0000000u)) return;
    if (*(volatile uint32_t*)(M + 0x1AC) & 0x40000000u) return;
    const uint32_t want = *(volatile uint32_t*)(M + 0x4C0);  // active entry count (stop after the want-th active entry)
    uint32_t seen = 0;
    for (uint32_t i = 0; i < cap; ++i) {
        uint8_t* const tbl = *(uint8_t* volatile*)(M + 0x568);
        volatile uint32_t* const e = (volatile uint32_t*)(tbl + (uint64_t)i * 0x20);
        uint32_t cur = *e;
        if (!(cur & 2)) continue;
        ++seen;
        ++c.active;
        // ready = active && !(100h|4|8|10h) && 400h && (M+18C == 0 || obj(+8)->D0 & 8)
        bool ready = (cur & 0x51Eu) == 0x402u;
        if (ready && *(volatile uint32_t*)(M + 0x18C) != 0) {
            const uint8_t* obj = *(uint8_t* const volatile*)((uint8_t*)e + 8);
            ready = (*(volatile uint32_t*)(obj + 0xD0) & 8) != 0;
        }
        for (bool first = true;; first = false) {
            const uint32_t nw = (cur & ~0xE1u) | (ready ? 1u : 0u) | ((cur & 0x60u) << 1);
            if (nw == cur) break;
            if (first) ++c.writes;
            const uint32_t prev = cas(e, cur, nw);
            if (prev == cur) break;
            ++c.retries;
            cur = prev;
        }
        if (seen >= want) break;
    }
}

}  // namespace meshflags

// move_shots.h - the bullets a move lets go itself; they are no hitbox rows of the move. Pure (no game access; the caller guards MvShotOf).
// A move row names up to 16 events: +40 + 6 k u16 number, s16 frame. A number under the move file's own event count is a record of that file (the action's
// +30 = the file, its +180 list, +18A count); the record makes a bullet when its +1B is a kind (not FF) and its +1C a number, or when an event it calls (+68) does.
#pragma once
#include <stdint.h>
#include <string.h>
static inline unsigned MvU16(const uint8_t* p, int o) { uint16_t v; memcpy(&v, p + o, 2); return v; }
static inline int MvShotMakes(const uint8_t* const* ev, unsigned n, unsigned id) {
    for (int hop = 0; hop < 8 && id < n && ev[id]; ++hop) {
        uint32_t b; memcpy(&b, ev[id] + 0x1C, 4);
        if (ev[id][0x1B] != 0xFF && b) return 1;
        id = MvU16(ev[id], 0x68);
    }
    return 0;
}
// The frame his last own bullet leaves at; -1 = none.
static inline int MvShotLast(const uint8_t* row, const uint8_t* const* ev, unsigned n) {
    int best = -1;
    for (int k = 0; k < 16; ++k) {
        const int f = (int16_t)MvU16(row, 0x42 + 6 * k);
        if (f > best && MvShotMakes(ev, n, MvU16(row, 0x40 + 6 * k))) best = f;
    }
    return best;
}
static inline int MvShotOf(uint64_t act, const uint8_t* row) {
    const uint64_t file = *(volatile uint64_t*)(act + 0x30); if (!file) return -1;
    const uint64_t ev = *(volatile uint64_t*)(file + 0x180); const unsigned n = *(volatile uint16_t*)(file + 0x18A);
    return ev && n ? MvShotLast(row, (const uint8_t* const*)ev, n) : -1;
}

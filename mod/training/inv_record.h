// inv_record.h (Nioh3Training, pure logic, no game access) - user 2026-12-23: one 0xE8-byte inventory item record (Round items).
// Facts (game v3.00.01, read offline from Nioh3.exe):
//   inventory = [[g:Inventory]]: item lists of 0xE8-byte records, u16 item id at +0:
//     inv+0x927D8 (used count u64 at inv+0xE7738, max 1500), inv+0x1E0AD0 (used count u64 at inv+0x1EC010, max 200).
//   held count (fn 25D55D54): flags u32 +0x18 bit 0x800000 = gear (always 1); bit 0x200000 = big stack: count = u32 at +4;
//   else count = u16 at +4 (+6 is then the item's level, fn 259875DC caps it at 200, so it must not be touched).
#pragma once
#include <stdint.h>
#include <string.h>

#define MAT_F_GEAR 0x800000u
#define MAT_F_BIG 0x200000u
#define MAT_REC 0xE8u

// count of one 0xE8 record (fn 25D55D54)
static inline uint32_t MatRecCount(const uint8_t* r) {
    uint32_t f, c; uint16_t s;
    memcpy(&f, r + 0x18, 4);
    if (f & MAT_F_GEAR) return 1;
    if (f & MAT_F_BIG) { memcpy(&c, r + 4, 4); return c; }
    memcpy(&s, r + 4, 2); return s;
}
// highest count this record can hold: the item's own max, and 65535 when the record keeps a u16 count
static inline uint32_t MatRecCap(const uint8_t* r, uint32_t itemMax) {
    uint32_t f; memcpy(&f, r + 0x18, 4);
    if (f & MAT_F_GEAR) return 0;
    return (f & MAT_F_BIG) ? itemMax : (itemMax < 65535u ? itemMax : 65535u);
}
// writes the count into a record the way the game stores it; 0 = gear record (refused)
static inline int MatRecSet(uint8_t* r, uint32_t n) {
    uint32_t f; memcpy(&f, r + 0x18, 4);
    if (f & MAT_F_GEAR) return 0;
    if (f & MAT_F_BIG) { memcpy(r + 4, &n, 4); return 1; }
    const uint16_t s = (uint16_t)(n > 65535u ? 65535u : n);
    memcpy(r + 4, &s, 2);  // +6 (level) untouched
    return 1;
}

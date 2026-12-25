// item_counts.h - the player's items as the game keeps them: a table of records, each with an item id and a count. Where the table is, how big a record is and
// where the number of records stands come out of the game's own "give me record n" (one match on every version seen).
// A count written back is what the d-pad shows and the next use takes (proven in the game for soul cores, common/soul_use_game.h; the table is one for all
// items one can use up). Needs B, Rd64, Grva, GrParse / GrScan.
#ifndef N3_ITEM_COUNTS_H
#define N3_ITEM_COUNTS_H
#include <stdint.h>
#include <string.h>
static const char kN3ItemPat[] = "4C 8B 01 49 81 C0 ?? ?? ?? ?? 8B C2 49 3B 80 ?? ?? 00 00 73 0B 48 69 C0 ?? ?? ?? ?? 49 03 C0 C3";
typedef struct { uint32_t table, count, size; int ok; } N3ItemPlace;  // ok 0 = not looked for, 1 yes, -1 no
static __attribute__((unused)) int N3ItemPlaceOf(const uint8_t* m, N3ItemPlace* o) {
    memcpy(&o->table, m + 6, 4); memcpy(&o->count, m + 15, 4); memcpy(&o->size, m + 24, 4);
    return o->ok = o->table < 0x1000000 && o->count < 0x100000 && o->size >= 8 && o->size <= 0x1000 && !((o->table | o->size) & 7) ? 1 : -1;
}
// The first record; *n = how many there are, *size = bytes from one to the next. 0 = not on this game version, or no game loaded.
static __attribute__((noinline, unused)) uint8_t* N3Items(int* n, uint32_t* size) {
    static N3ItemPlace at;
    uint64_t a = 0, inv = 0, cnt = 0;
    if (!at.ok) { GrPat p; const uint8_t* m = 0; if (!GrParse(kN3ItemPat, &p) || GrScan(&p, &m) != 1 || N3ItemPlaceOf(m, &at) != 1) at.ok = -1; }
    const uint32_t g = Grva(0x4751530);
    if (at.ok != 1 || !g || !Rd64(B + g, &a) || !a || !Rd64(a, &inv) || !inv || !Rd64(inv + at.table + at.count, &cnt) || !cnt || cnt > 0x4000) return 0;
    *n = (int)cnt; *size = at.size;
    return (uint8_t*)(inv + at.table);
}
// A record: +0 id, +2 the same id again, +4 count. 0 = empty.
static inline __attribute__((unused)) uint16_t N3ItemId(const uint8_t* r) { const uint16_t id = *(const volatile uint16_t*)r; return id == *(const volatile uint16_t*)(r + 2) ? id : 0; }
#endif

// player_items_calc.h - elixirs and ammo when a fight starts again. Two parts: where the game's own functions for it are, read out of the code it runs at a
// shrine, and the rules for how much may come back. No game address, no memory access of its own. The game part: mod/tools/trips/trips_items.h.
//   stock(items)      what the game does at a shrine (common/player_refill_calc.h names it). For every line of its table that the player knows: count, base
//                     number, one free add up to it. After that it takes from the storehouse, so stock() itself is never called: we call the free part.
//   add(items, out, item, 0, 0)  puts an item into the player's list and keeps the player's carry limit itself.
// The rules (the user's, 12-24): back to the number at the start of the fight, or to the number the game gives for free at a shrine, whichever is higher.
// Never over the carry limit. The storehouse and every other item stay as they are. What does not match is left alone and logged.
// Tests: mod/tools/trips/tests/trips_items_test.c, on the dumps player_refill_patterns_test.py.
#ifndef N3_PLAYER_ITEMS_CALC_H
#define N3_PLAYER_ITEMS_CALC_H
#include "player_refill_calc.h"
enum { N3IT_TABLE = 0, N3IT_KNOWN, N3IT_COUNT, N3IT_MAKE, N3IT_ADD, N3IT_LOOKUP, N3IT_ELIXIR, N3IT_PARTS };
static const char* const kN3ItStock[N3IT_PARTS] = {  // inside stock(): one place each
    "48 8B 05 ?? ?? ?? ?? 45 33 ?? ?? 8B ?? 48 8B 90 ?? ?? ?? ?? 48 8B 12 8B 42 04 85 C0",
    "E8 ?? ?? ?? ?? 84 C0 0F 84",
    "0F B7 D3 ?? 8B ?? E8 ?? ?? ?? ?? ?? 8B ?? 48 8D",
    "45 0F 4D ?? E8 ?? ?? ?? ?? 45 33 C9",
    "E8 ?? ?? ?? ?? ?? 8B 35 ?? ?? ?? ?? ?? 85 F6",
    "48 8B 0D ?? ?? ?? ?? 0F B7 D3 48 8B 49 ?? E8 ?? ?? ?? ?? 48 85 C0 74 ?? 80 B8 ?? ?? ?? ?? 08",
    "41 ?? ?? ?? 00 00 0F B7 1F",
};
static const char kN3ItOwnBase[] = "66 41 3B ?? 0F 84 ?? ?? ?? ??";  // the elixir's own base number: the one of these jumps that lands on a call
static const char kN3ItOther[] = "41 8A 96 ?? ?? ?? ??";             // 3.00 on: a byte of the save data, not 0 = a mode with its own elixir runs
static const char kN3ItList[] = "48 81 C1 ?? ?? ?? ?? 33 D2 E8 ?? ?? ?? ?? 44 0F B7 07 4C 8B E0 48 8B C8 44 8B CB B8 ?? ?? ?? ?? 48 8B D3 41 BA ?? ?? ?? ??";  // inside add()
static const char kN3ItLimit[] = "49 63 C7 49 8B CE 4C 69 ?? ?? 00 00 00 4D 03 ?? E8 ?? ?? ?? ??";                                                           // inside add()
static const char kN3ItOne[] = "48 69 C8 ?? ?? ?? ?? 49 03 CA 48 83 C4 28 E9 ?? ?? ?? ??";   // the end of count(): the number of one line of the list
static const char kN3ItSerial[] = "48 8B 11 48 8B 4A ?? 48 8D 41 01 48 89 42 ??";                                                                            // inside make()
#define N3IT_STOCK_LOOK 0x200
#define N3IT_ADD_LOOK 0x1000
#define N3IT_MAKE_LOOK 0x140
#define N3IT_COUNT_LOOK 0x80
#define N3IT_AMMO 800000000u  // the kind of an item, u32 at +0x64 of its master record (common/item_master.h)
typedef struct {
    const uint8_t *items, *data;                               // *items: the player's items (its first pointer = the save data); *data: the game's tables
    const uint8_t *known, *count, *count1, *make, *add, *lookup, *base, *limit;
    uint32_t table, master, list, size, n, serial, other; uint16_t elixir;
} N3ItOffs;
// 1 = everything is there, else 0 (and then nothing is ever added)
static inline int N3ItDecode(const uint8_t* items, const uint8_t* stock, const uint8_t* lo, const uint8_t* hi, N3ItOffs* o) {
    const uint8_t* p[N3IT_PARTS];
    memset(o, 0, sizeof *o);
    if (!items || !stock || !N3RfIn(stock, lo, hi - N3IT_STOCK_LOOK)) return 0;
    for (int i = 0; i < N3IT_PARTS; ++i) if (!(p[i] = N3PsPlace(stock, N3IT_STOCK_LOOK, kN3ItStock[i]))) return 0;
    o->items = items; o->data = N3PsCall(p[N3IT_TABLE], 3); o->table = N3PsU32(p[N3IT_TABLE], 16);
    o->known = N3PsCall(p[N3IT_KNOWN], 1); o->count = N3PsCall(p[N3IT_COUNT], 7); o->make = N3PsCall(p[N3IT_MAKE], 5); o->add = N3PsCall(p[N3IT_ADD], 1);
    o->lookup = N3PsCall(p[N3IT_LOOKUP], 15); o->master = p[N3IT_LOOKUP][13]; o->elixir = (uint16_t)N3PsU32(p[N3IT_ELIXIR], 2);
    if (N3PsCall(p[N3IT_LOOKUP], 3) != o->data || !(p[N3IT_COUNT] < p[N3IT_MAKE] && p[N3IT_MAKE] < p[N3IT_ADD])) return 0;
    for (int i = 0; i + 10 < N3IT_STOCK_LOOK; ++i) {
        if (!N3PsMatch(stock + i, stock + N3IT_STOCK_LOOK, kN3ItOwnBase)) continue;
        const uint8_t* t = N3PsCall(stock + i, 6);
        if (!N3RfIn(t, lo, hi - 8) || *t != 0xE8) continue;
        if (o->base) return 0;
        o->base = N3PsCall(t, 1);
    }
    { const uint8_t* f = N3PsPlace(stock, N3IT_STOCK_LOOK, kN3ItOther); if (f) o->other = N3PsU32(f, 3); }
    const uint8_t* const fn[] = {o->known, o->count, o->make, o->add, o->lookup, o->base};
    for (int i = 0; i < 6; ++i) { if (!N3RfIn(fn[i], lo, hi - N3IT_ADD_LOOK)) return 0; for (int k = 0; k < i; ++k) if (fn[k] == fn[i]) return 0; }
    const uint8_t *l = N3PsPlace(o->add, N3IT_ADD_LOOK, kN3ItList), *m = N3PsPlace(o->add, N3IT_ADD_LOOK, kN3ItLimit), *s = N3PsPlace(o->make, N3IT_MAKE_LOOK, kN3ItSerial),
                  *c = N3PsPlace(o->count, N3IT_COUNT_LOOK, kN3ItOne);
    if (!l || !m || !s || !c || s[6] != s[14] || N3PsU32(c, 3) != N3PsU32(l, 28)) return 0;
    o->list = N3PsU32(l, 3); o->size = N3PsU32(l, 28); o->n = N3PsU32(l, 37); o->limit = N3PsCall(m, 17); o->serial = s[6]; o->count1 = N3PsCall(c, 15);
    return N3RfIn(o->data, lo, hi - 8) && N3RfIn(o->limit, lo, hi) && N3RfIn(o->count1, lo, hi) && o->table < 0x4000 && !(o->table & 7) && o->list < 0x1000000 && !(o->list & 7) && o->size >= 0x20 &&
           o->size <= 0x400 && o->n && o->n <= 0x4000 && o->elixir && o->other < 0x1000000;
}

// ---- what he had when the fight began
#define N3IT_ROWS 16
#define N3IT_STEP 3         // more gone than this from one look to the next (every tick) is not shooting or drinking: sold, stored or thrown away
#define N3IT_SERIALS 2000   // the save counts the items it ever made: backwards, or this far on at once, is another save
typedef struct { uint16_t id; uint16_t off; int slot, start, last, limit; } N3ItRow;  // off: something did not match, this item is left alone until the next fight
typedef struct { int on, n; uint64_t save, serial; N3ItRow r[N3IT_ROWS]; } N3ItLedger;
enum { N3IT_OK = 0, N3IT_TAKEN = 1, N3IT_MOVED = 2, N3IT_LIMIT = 3, N3IT_NOLIMIT = 4, N3IT_BROKEN = 5 };
static inline const char* N3ItWhy(int w) {
    static const char* const k[] = {"", "it was sold, stored or thrown away", "it stands at another place in the bag", "the carry limit changed", "it has no carry limit", "its numbers make no sense"};
    return w >= 0 && w < 6 ? k[w] : "?";
}
static inline N3ItRow* N3ItFind(N3ItLedger* l, uint16_t id) { for (int i = 0; i < l->n; ++i) if (l->r[i].id == id) return &l->r[i]; return 0; }
static inline void N3ItBegin(N3ItLedger* l, uint64_t save, uint64_t serial) { memset(l, 0, sizeof *l); l->on = 1; l->save = save; l->serial = serial; }
static inline int N3ItSame(N3ItLedger* l, uint64_t save, uint64_t serial) {  // 0 = another save: what is remembered is not his
    if (!l->on || save != l->save || serial < l->serial || serial - l->serial > N3IT_SERIALS) return 0;
    l->serial = serial;
    return 1;
}
static inline void N3ItAdd(N3ItLedger* l, uint16_t id, int slot, int count, int limit) {
    if (l->n >= N3IT_ROWS || N3ItFind(l, id)) return;
    N3ItRow* r = &l->r[l->n++];
    r->id = id; r->slot = slot; r->start = r->last = count; r->limit = limit;
    r->off = (uint16_t)(limit <= 0 ? N3IT_NOLIMIT : count < 0 || count > limit ? N3IT_BROKEN : N3IT_OK);
}
// slot -1 = not in the bag (the last one was used, or somebody took it). Returns the reason the first time something does not match.
static inline int N3ItSee(N3ItRow* r, int slot, int count) {
    if (r->off) return 0;
    if (slot < 0) count = 0;
    if (count < 0) r->off = N3IT_BROKEN;
    else if (r->last - count > N3IT_STEP) r->off = N3IT_TAKEN;
    else if (slot >= 0 && r->slot >= 0 && slot != r->slot && r->last > 0) r->off = N3IT_MOVED;
    else { r->last = count; r->slot = count ? slot : -1; }
    return r->off;
}
// How many to add now. base: the game's free number (0 = none). *why = N3IT_OK, or why it is left alone.
static inline int N3ItGive(const N3ItRow* r, int count, int base, int limit, int* why) {
    *why = r ? r->off : N3IT_OK;
    if (*why) return 0;
    if (limit <= 0) { *why = N3IT_NOLIMIT; return 0; }
    if (r && limit != r->limit) { *why = N3IT_LIMIT; return 0; }
    if (count < 0 || count > limit || base < 0 || base > 9999) { *why = N3IT_BROKEN; return 0; }
    int to = r && r->start > base ? r->start : base;
    if (to > limit) to = limit;
    return to > count ? to - count : 0;
}
#endif

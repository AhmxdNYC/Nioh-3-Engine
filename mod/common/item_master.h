// item_master.h - what the game's own item table says about an item: which item ids are Summoning Seals (the d-pad item of a soul core).
// Soul Cores links a core to its seal with it (soul_cores/soul_core_swap.h), Training's infinite soul cores use it to tell a soul core
// from any other item (common/soul_use_game.h). The rows are the game's data and never change while it runs. No calls, no writes.
#ifndef N3_ITEM_MASTER_H
#define N3_ITEM_MASTER_H
#include <stdint.h>
#include <string.h>
#define N3IM_STRIDE 0x1A0u  // one row; the table is [[db+0x68]] with db = [45B9E30]: u32 rows at +4, rows from +8
#define N3IM_SEAL_CAT 700000000u
#define N3IM_MAX_SEALS 512
static inline uint16_t N3ImRowId(const uint8_t* r) { uint16_t v; memcpy(&v, r + 0x152, 2); return v; }
// A Summoning Seal: its category, its kind, and a yokai to call at +0x54.
static inline int N3ImIsSeal(const uint8_t* r) {
    uint32_t cat, chr; memcpy(&cat, r + 0x64, 4); memcpy(&chr, r + 0x54, 4);
    return cat == N3IM_SEAL_CAT && r[0x182] == 7 && chr && chr != 0xFFFFFFFFu;
}
// sorted insert, no duplicates; returns the new count
static inline int N3ImAddId(uint16_t* ids, int n, int cap, uint16_t id) {
    int lo = 0, hi = n;
    while (lo < hi) { int m = (lo + hi) / 2; if (ids[m] < id) lo = m + 1; else hi = m; }
    if ((lo < n && ids[lo] == id) || n >= cap) return n;
    memmove(ids + lo + 1, ids + lo, (size_t)(n - lo) * sizeof *ids);
    ids[lo] = id;
    return n + 1;
}
static inline int N3ImHasId(const uint16_t* ids, int n, uint16_t id) {
    int lo = 0, hi = n;
    while (lo < hi) { int m = (lo + hi) / 2; if (ids[m] < id) lo = m + 1; else hi = m; }
    return lo < n && ids[lo] == id;
}
#endif

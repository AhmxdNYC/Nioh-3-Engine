// chr_names.h - the game's own character table (C, pure logic over a read callback, no game access): a character id -> its name text id, and
// game text -> plain ASCII. Moved out of soul_cores/soul_core_name.h so Soul Cores (core names) and Training (the enemy list) read the
// same table with the same code; each mod compiles its own copy, nothing is shared at run time. The live reader: chr_names_game.h.
// A param table: u32 magic, u32 row count, rows from +8. Character rows: u32 +0x64 = character id, u32 +0xA0 = name text id (group 1 =
// names, id >> 22 == 1); stride 0x398 in game 2.02, 0x39C in 3.00.x.
// +0x64 is the id Load::Character and CreateDynamic take (static, dumps of 2.02, 3.00.01 and 3.00.02): the game builds the id -> row map of
// this table from +0x64 (2.02: 1BC5A3E, key = [row+64]) and Load::Character (3F9E58 -> 3FB62C -> 134358) looks its argument up in that map.
#ifndef N3_CHR_NAMES_H
#define N3_CHR_NAMES_H
#include <stdint.h>
#include <string.h>

#define SCN_CHR_STRIDE 0x39Cu
#define SCN_CHR_STRIDE_V202 0x398u
#define SCN_MAGIC 0x20042200u
#define SCN_GD_SLOTS 0x200  // GameData qword slots tried for the character table (0x1000 bytes)

// reader: 1 = read n bytes at a, 0 = fault
typedef int (*ScnRead)(void* ctx, uint64_t a, void* out, unsigned n);
typedef struct { uint64_t rows; uint32_t n; } ScnTable;

static inline int ScnRd32(ScnRead rd, void* c, uint64_t a, uint32_t* v) { return rd(c, a, v, 4); }
static inline int ScnRd16(ScnRead rd, void* c, uint64_t a, uint16_t* v) { return rd(c, a, v, 2); }
// wrapper = [gd+off], header = [wrapper]; header +0 magic, +4 count, rows from +8
static inline int ScnTableAt(ScnRead rd, void* c, uint64_t gd, uint32_t off, ScnTable* t) {
    uint64_t w = 0, h = 0; uint32_t m = 0, n = 0;
    if (!rd(c, gd + off, &w, 8) || w < 0x10000u || !rd(c, w, &h, 8) || h < 0x10000u) return 0;
    if (!ScnRd32(rd, c, h, &m) || m != SCN_MAGIC || !ScnRd32(rd, c, h + 4, &n) || !n || n > 200000u) return 0;
    t->rows = h + 8; t->n = n; return 1;
}
// step 4 in one table: the name text id of the first row with +0x64 == spawn and a group-1 name (0 = none)
static inline uint32_t ScnNameInChrStride(ScnRead rd, void* c, const ScnTable* ch, uint32_t spawn, uint32_t stride) {
    if (!spawn || ch->n > 20000u) return 0;
    for (uint32_t i = 0; i < ch->n; ++i) {
        const uint64_t r = ch->rows + (uint64_t)i * stride; uint32_t s = 0, nid = 0;
        if (!ScnRd32(rd, c, r + 0x64, &s)) return 0;
        if (s == spawn && ScnRd32(rd, c, r + 0xA0, &nid) && nid && (nid >> 22) == 1u) return nid;
    }
    return 0;
}
static inline uint32_t ScnNameInChr(ScnRead rd, void* c, const ScnTable* ch, uint32_t spawn) {
    const uint32_t n = ScnNameInChrStride(rd, c, ch, spawn, SCN_CHR_STRIDE);
    return n ? n : ScnNameInChrStride(rd, c, ch, spawn, SCN_CHR_STRIDE_V202);
}
// find the character table's GameData slot with a known spawn id (-1 = not found). Skips the item and soul-core slots.
static inline int ScnFindChr(ScnRead rd, void* c, uint64_t gd, uint32_t spawn) {
    for (uint32_t k = 0; k < SCN_GD_SLOTS; ++k) {
        const uint32_t off = k * 8u; ScnTable t;
        if (off == 0x68u || off == 0x118u || !ScnTableAt(rd, c, gd, off, &t)) continue;
        if (ScnNameInChr(rd, c, &t, spawn)) return (int)off;
    }
    return -1;
}
// The table has no fixed place in this code: a known id finds it. These three are story bosses of the base game (Yamagata Masakage, Takeda
// Shingen, Hino-enma): Training's arena table summons them by these ids on 2.02, 3.00.01 and 3.00.02. The next one is only tried when one fails.
static const uint32_t kScnKnown[] = {307259u, 42450u, 83953u};
static inline int ScnFindTable(ScnRead rd, void* c, uint64_t gd, ScnTable* t, uint32_t* stride) {  // GameData offset of the table, -1 = not found
    for (unsigned k = 0; k < sizeof kScnKnown / sizeof kScnKnown[0]; ++k) {
        const int off = ScnFindChr(rd, c, gd, kScnKnown[k]);
        if (off < 0 || !ScnTableAt(rd, c, gd, (uint32_t)off, t)) continue;
        *stride = ScnNameInChrStride(rd, c, t, kScnKnown[k], SCN_CHR_STRIDE) ? SCN_CHR_STRIDE : SCN_CHR_STRIDE_V202;
        return off;
    }
    return -1;
}
// game text (UTF-16) -> plain ASCII for the overlay's stroke font: drops ^XX~TAG~ colour / ruby markup, folds Latin accents (o-macron -> o).
// 0 = nothing printable or a letter the font cannot show (e.g. Japanese): the caller keeps 'Core <id>'.
static inline int ScnAscii(const uint16_t* w, int maxw, char* out, int n) {
    int k = 0;
    if (n <= 0) return 0;
    for (int i = 0; i < maxw && w[i]; ++i) {
        uint16_t ch = w[i];
        if (ch == '^' && i + 3 < maxw && w[i + 3] == '~') {  // ^XX~TAG~
            int j = i + 4; while (j < maxw && w[j] && w[j] != '~') ++j;
            if (j < maxw && w[j] == '~') { i = j; continue; }
        }
        if (ch == '\n' || ch == '\r' || ch == '\t') ch = ' ';
        char a = 0;
        if (ch >= 0x20 && ch < 0x7F) a = (char)ch;
        else if (ch >= 0xC0 && ch <= 0x17F) {  // Latin-1 / Latin Extended-A letters -> base letter
            static const char* const kL1 = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
            static const char* const kExtA = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
            a = ch < 0x100 ? kL1[ch - 0xC0] : kExtA[ch - 0x100];
            if (a == 'x' || a == '/') return 0;
        } else if (ch == 0x2019 || ch == 0x2018) a = '\'';
        else if (ch == 0x2013 || ch == 0x2014) a = '-';
        else return 0;
        if (a == ' ' && (k == 0 || out[k - 1] == ' ')) continue;
        if (k + 1 >= n) break;
        out[k++] = a;
    }
    while (k > 0 && out[k - 1] == ' ') --k;
    out[k] = 0;
    return k;
}
#endif

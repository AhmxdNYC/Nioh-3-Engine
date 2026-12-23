// enemy_list.h - the enemy list of Training's 'Add an enemy' page (C, pure logic over read callbacks, no game access): every named row of the
// game's own character table, and the file of enemies that worked. Tests: mod/Nioh3Training/tests/enemy_list_test.c. Live side: enemy_game.h.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../../common/chr_names.h"
// Rows that do not work once they are in the world, left out of the list. Only what a real game run has shown:
// 2427 Gaki (2.0.28 test): alive and can be hit, but invisible, its AI has no state (ai+1AA8 -1), no target. The Gaki that works is 448668.
static const uint32_t kEnDead[] = {2427u};
#define EN_MAX 2048    // rows kept (2.02's table has 1022)
#define EN_NAME 48
enum { EN_F_BOSS = 1, EN_F_NOLOAD = 2, EN_F_WORKS = 4, EN_F_FAILED = 8 };
typedef struct { uint32_t chr; int flags; char name[EN_NAME]; } EnRow;
typedef struct { int slot; uint32_t stride, rows; int listed, noName, twice, broken, dead; } EnStats;  // slot -1 = no table; broken = rows not read; dead = kEnDead
typedef int (*EnText)(void* ctx, uint32_t nid, uint16_t* w, int cap);
// The table has no fixed place in this code: a known id finds it. These three are story bosses of the base game (Yamagata Masakage, Takeda
// Shingen, Hino-enma): Training's arena table summons them by these ids on 2.02, 3.00.01 and 3.00.02. The next one is only tried when one fails.
static const uint32_t kEnKnown[] = {307259u, 42450u, 83953u};
// Load::Character skips a row with bit 0x10 of the byte +0x78 and loads nothing (3F9E58 -> 3FB62C; the same test on all three versions).
#define EN_ROW_FLAGS 0x78u
#define EN_ROW_NOLOAD 0x10u

static inline int EnFind(ScnRead rd, void* c, uint64_t gd, ScnTable* t, uint32_t* stride) {  // GameData offset of the table, -1 = not found
    for (unsigned k = 0; k < sizeof kEnKnown / sizeof kEnKnown[0]; ++k) {
        const int off = ScnFindChr(rd, c, gd, kEnKnown[k]);
        if (off < 0 || !ScnTableAt(rd, c, gd, (uint32_t)off, t)) continue;
        *stride = ScnNameInChrStride(rd, c, t, kEnKnown[k], SCN_CHR_STRIDE) ? SCN_CHR_STRIDE : SCN_CHR_STRIDE_V202;
        return off;
    }
    return -1;
}
// Every row with an id and a readable name, in table order; returns the count.
static inline int EnRead(ScnRead rd, EnText text, void* c, uint64_t gd, EnRow* out, int cap, EnStats* st) {
    ScnTable t; int n = 0;
    memset(st, 0, sizeof *st);
    st->slot = EnFind(rd, c, gd, &t, &st->stride);
    if (st->slot < 0) return 0;
    st->rows = t.n;
    for (uint32_t i = 0; i < t.n; ++i) {
        const uint64_t r = t.rows + (uint64_t)i * st->stride; uint32_t id = 0, nid = 0; uint8_t fl = 0; uint16_t w[96]; char name[EN_NAME];
        if (n >= cap || !ScnRd32(rd, c, r + 0x64, &id) || !rd(c, r + EN_ROW_FLAGS, &fl, 1) || !ScnRd32(rd, c, r + 0xA0, &nid)) { st->broken = (int)(t.n - i); break; }
        if (!id || (nid >> 22) != 1u || !text(c, nid, w, 96) || !ScnAscii(w, 96, name, EN_NAME)) { ++st->noName; continue; }
        int k = 0; while (k < (int)(sizeof kEnDead / sizeof kEnDead[0]) && kEnDead[k] != id) ++k;
        if (k < (int)(sizeof kEnDead / sizeof kEnDead[0])) { ++st->dead; continue; }
        k = 0; while (k < n && out[k].chr != id) ++k;
        if (k < n) { ++st->twice; continue; }  // the first row of an id counts, as in ScnNameInChr
        out[n].chr = id; out[n].flags = fl & EN_ROW_NOLOAD ? EN_F_NOLOAD : 0; memcpy(out[n].name, name, EN_NAME); ++n;
    }
    return st->listed = n;
}
// Right before a load: 1 = Load::Character will load this id, 0 = it is not in the table (any more), -1 = the row forbids it.
static inline int EnCanLoad(ScnRead rd, void* c, uint64_t gd, uint32_t slot, uint32_t stride, uint32_t chr) {
    ScnTable t;
    if (!chr || !ScnTableAt(rd, c, gd, slot, &t) || t.n > 20000u) return 0;
    for (uint32_t i = 0; i < t.n; ++i) {
        const uint64_t r = t.rows + (uint64_t)i * stride; uint32_t id = 0; uint8_t fl = 0;
        if (!ScnRd32(rd, c, r + 0x64, &id)) return 0;
        if (id == chr) return !rd(c, r + EN_ROW_FLAGS, &fl, 1) ? 0 : fl & EN_ROW_NOLOAD ? -1 : 1;
    }
    return 0;
}
// ---- enemies that worked: Nioh3Training_enemies_moved.txt, one character id a line; anything else in the file is skipped and never rewritten ----
static inline int EnMarkHas(const uint32_t* ids, int n, uint32_t chr) { for (int i = 0; i < n; ++i) if (ids[i] == chr) return 1; return 0; }
static inline int EnMarkParse(const char* s, uint32_t* ids, int cap) {
    int n = 0;
    while (*s) {
        char* e; const char* nl = strchr(s, '\n'); const char* end = nl ? nl : s + strlen(s);
        const unsigned long v = *s >= '1' && *s <= '9' ? strtoul(s, &e, 10) : 0;
        if (v && v < 0xFFFFFFFFul && (e == end || (*e == '\r' && e + 1 == end)) && n < cap && !EnMarkHas(ids, n, (uint32_t)v)) ids[n++] = (uint32_t)v;
        s = nl ? nl + 1 : end;
    }
    return n;
}

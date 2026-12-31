// an_row_calc.h - where a character's current move is (offsets out of the game's own code) and which weapon's move table a move row is in.
// Pure: reads only the memory it is given, the caller guards it. Tests: mod/attacknames/tests/an_calc_test.c.
// The row signature, the idle row that carries the weapon's hash and the hashes are Bonhomme's (Nioh 3 Skill Mod, used with permission).
#ifndef N3_AN_ROW_CALC_H
#define N3_AN_ROW_CALC_H
#include <stdint.h>
#include <string.h>
#include "an_names_gen.h"

typedef struct { uint32_t act, row, skill, id; } AoOffs;  // [ctrl+act] -> the action, [action+row] -> its row, dword [row+skill], word [row+id]

// The two code sites (an_sites.h) -> offsets. 0 = they do not agree with each other, or say something no struct has.
static inline int AoOffsets(const uint8_t* skill, const uint8_t* rowid, AoOffs* o) {
    uint32_t a, b, s, s2;
    memcpy(&a, skill + 3, 4); memcpy(&s, skill + 20, 4); memcpy(&s2, skill + 38, 4); memcpy(&b, rowid + 3, 4);
    o->act = a; o->row = skill[17]; o->skill = s; o->id = rowid[26];
    return a == b && s == s2 && skill[17] == rowid[15] && skill[17] == rowid[22] && a < 0x4000 && s < 0x150 && o->row >= 8 && o->row < 0x80 && o->id < 0x80;
}

#define AO_ROW 0x150          // bytes of one move row
#define AO_ROW_ANIM 0x20      // u16 animation
#define AO_ROW_WEAPON 0xF0    // u32 hash, tells the weapon in the first low-stance idle row
#define AO_ANIM_SAMURAI 0xFA0
#define AO_ANIM_NINJA 0x7D0
#define AO_ROWS_MAX 4000

static inline int AoIsRow(const uint8_t* r) {  // 80 % of the bytes every move row has
    int hit = 0;
    for (int i = 0; i < AO_SIG_N; ++i) hit += r[k_ao_sig[i].off] == k_ao_sig[i].v;
    return hit * 5 >= AO_SIG_N * 4;
}
static inline int AoWeaponOfHash(uint32_t h) {
    for (int i = 0; i < AO_WEAPONS_N; ++i) if (k_ao_weapons[i].hash == h) return i;
    return -1;
}
typedef struct { uintptr_t s, e; int w; } AoTable;  // first / last row, weapon (-1 = a table all weapons share, or an unknown one)
// The table around row r. 0 = r is no move row.
static inline int AoTableOf(uintptr_t r, AoTable* t) {
    uint32_t h = 0, ninja = 0; int have = 0;
    if (!AoIsRow((const uint8_t*)r)) return 0;
    t->s = t->e = r; t->w = -1;
    for (int k = 0; k < AO_ROWS_MAX && AoIsRow((const uint8_t*)(t->s - AO_ROW)); ++k) t->s -= AO_ROW;
    for (int k = 0; k < AO_ROWS_MAX && AoIsRow((const uint8_t*)(t->e + AO_ROW)); ++k) t->e += AO_ROW;
    for (uintptr_t x = t->s; x <= t->e; x += AO_ROW) {
        uint16_t an; memcpy(&an, (const void*)(x + AO_ROW_ANIM), 2);
        if (an == AO_ANIM_SAMURAI) { memcpy(&h, (const void*)(x + AO_ROW_WEAPON), 4); t->w = AoWeaponOfHash(h); break; }
        if (an == AO_ANIM_NINJA && !have) { memcpy(&ninja, (const void*)(x + AO_ROW_WEAPON), 4); have = 1; }
    }
    if (t->w < 0 && have) t->w = AoWeaponOfHash(ninja);
    return 1;
}
#define AO_TCACHE 8
typedef struct { AoTable t[AO_TCACHE]; int next, lastW; } AoTables;  // tables seen, and the weapon used last
static inline void AoTablesReset(AoTables* c) { memset(c, 0, sizeof *c); c->lastW = -1; }
static inline const AoTable* AoTableKnown(const AoTables* c, uintptr_t r) {
    for (int i = 0; i < AO_TCACHE; ++i) { const AoTable* t = &c->t[i]; if (t->s && r >= t->s && r <= t->e && (r - t->s) % AO_ROW == 0) return t; }
    return 0;
}
static inline const AoTable* AoTableAdd(AoTables* c, const AoTable* t) {
    AoTable* d = &c->t[c->next]; c->next = (c->next + 1) % AO_TCACHE; *d = *t; return d;
}
// The weapon of a move in table t (NULL = no table): a shared table keeps the weapon used last. *own = the row is in the weapon's own table.
static inline int AoWeaponIn(AoTables* c, const AoTable* t, int* own) {
    *own = t && t->w >= 0;
    if (*own) c->lastW = t->w;
    return c->lastW;
}
#endif

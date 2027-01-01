// enemy_list.h - the list of Training's pages 'Regular enemies' and 'Every boss by name' (C, pure logic over read callbacks, no game access): every named row of the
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
enum { EN_F_BOSS = 1, EN_F_NOLOAD = 2, EN_F_WORKS = 4, EN_F_FAILED = 8, EN_F_CORE = 16 /* the yokai a soul core calls */, EN_F_NOBODY = 32, EN_F_NODLC = 64 /* from a DLC the player does not own */, EN_F_KNOWN = 128 /* in our own boss lists: goes the bosses' way, whichever page it is on */, EN_F_WEAPON = 8 /* shift: index into kEnWeapon */ };
// What the row says about the character (3.00.02's 1163 rows; a table before 3.00 has the same places up to +0x260, its rows only end 4 bytes earlier):
// +0x18 health: 2427 (1000) had 3623 and 448668 (600) had 2173 in the same mission. +0x80 6 = every soul core's own yokai.
// +0x218 / +0x21C action files, +0x248 model, +0x258 moves (a hash of the set's name). All four 0 = nothing to show and nothing to play: 2427.
static const struct { const char *set, *name; } kEnWeapon[] = {{"", ""}, {"CP_HUMAN_KATANA", "sword"}, {"CP_HUMAN_NITOU", "dual swords"}, {"CP_HUMAN_YARI", "spear"},
    {"CP_HUMAN_ONO", "axe"}, {"CP_HUMAN_TACHI", "odachi"}, {"CP_HUMAN_NAGIGAMA", "switchglaive"}, {"CP_HUMAN_TASETSU", "splitstaff"}, {"CP_HUMAN_TEONO", "hatchets"},
    {"CP_HUMAN_HOKOTATE", "spear and shield"}, {"CP_HUMAN_KATANA_NINJA", "ninja sword"}};
enum { EN_WEAPONS = (int)(sizeof kEnWeapon / sizeof kEnWeapon[0]) };
static inline uint32_t EnHash(const char* s) { uint32_t h = 0, p = 31; for (; *s; ++s, p *= 31u) h += (uint32_t)(uint8_t)*s * p; return h; }
static inline int EnWeapon(uint32_t moves) { for (int i = 1; moves && i < EN_WEAPONS; ++i) if (EnHash(kEnWeapon[i].set) == moves) return i; return 0; }
// ---- which page a character is on: EN_F_BOSS = 'Every boss by name', without it = 'Regular enemies'. Each is on exactly one ----
// Our boss lists hold single characters. A name that is a boss there is a boss for all who carry it (other phases, other missions), except:
// ordinary yokai that are only in those lists because one of them holds an open field or a scroll: all of them are regular enemies;
static const char* const kEnCommon[] = {"Enki", "Gaki", "Gaki Chief", "Ichimokuren", "Itsumade", "Karasu Tengu", "Kyokotsu", "Mikoshi Nyudo", "Mujina", "Ninja Yoki", "Nozuchi",
    "Nuppeppo", "One-eyed Oni", "Raiju", "Tesso", "Tsurara-onna", "Waira", "Yamainu", "Yasha", "Yoki"};
// ordinary yokai of which one ends a mission: that one is a boss, the others are not;
static const char* const kEnOneBoss[] = {"Ippon-Datara", "Magatsu Warrior", "Red Kappa"};
// and bosses that none of our lists has.
static const char* const kEnMoreBosses[] = {"Boarhead Demon", "Deathblade Demon", "Dual Sword Samurai", "Feathered Demon", "Shuten Doji", "Tachibana Tadashige"};
#define EN_HAS(list, s) EnNameIn(list, (int)(sizeof(list) / sizeof(list)[0]), s)
static inline int EnNameIn(const char* const* l, int n, const char* s) { for (int i = 0; i < n; ++i) if (!strcmp(l[i], s)) return 1; return 0; }
static inline int EnCommon(const char* name) { return EN_HAS(kEnCommon, name); }
// Not a name: only question marks, or the game's own placeholder.
static inline int EnNoName(const char* s) { return !s[strspn(s, "? ")] || !strcmp(s, "Enemy A"); }
typedef struct { uint32_t chr; int flags; uint32_t hp; char name[EN_NAME]; } EnRow;  // hp = the table's health, before the mission level scales it
// Sets EN_F_BOSS from the names and EN_F_KNOWN; returns how many are bosses.
static inline int EnSides(EnRow* r, int n) {
    int bosses = 0;
    for (int i = 0; i < n; ++i) {
        int boss = (r[i].flags & EN_F_KNOWN) != 0;
        if (EnCommon(r[i].name)) boss = 0;
        else if (!boss && !EN_HAS(kEnOneBoss, r[i].name)) {
            boss = EN_HAS(kEnMoreBosses, r[i].name);
            for (int k = 0; !boss && k < n; ++k) boss = (r[k].flags & EN_F_KNOWN) && !strcmp(r[k].name, r[i].name);
        }
        r[i].flags = boss ? r[i].flags | EN_F_BOSS : r[i].flags & ~EN_F_BOSS; bosses += boss;
    }
    return bosses;
}
typedef struct { int slot; uint32_t stride, rows; int listed, noName, twice, broken, dead, noBody; } EnStats;  // slot -1 = no table; broken = rows not read; dead = kEnDead
typedef int (*EnText)(void* ctx, uint32_t nid, uint16_t* w, int cap);
// Load::Character skips a row with bit 0x10 of the byte +0x78 and loads nothing (3F9E58 -> 3FB62C; the same test on all three versions).
#define EN_ROW_FLAGS 0x78u
#define EN_ROW_NOLOAD 0x10u

static inline int EnFind(ScnRead rd, void* c, uint64_t gd, ScnTable* t, uint32_t* stride) { return ScnFindTable(rd, c, gd, t, stride); }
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
        if (!id || (nid >> 22) != 1u || !text(c, nid, w, 96) || !ScnAscii(w, 96, name, EN_NAME) || EnNoName(name)) { ++st->noName; continue; }
        int k = 0; while (k < (int)(sizeof kEnDead / sizeof kEnDead[0]) && kEnDead[k] != id) ++k;
        if (k < (int)(sizeof kEnDead / sizeof kEnDead[0])) { ++st->dead; continue; }
        k = 0; while (k < n && out[k].chr != id) ++k;
        if (k < n) { ++st->twice; continue; }  // the first row of an id counts, as in ScnNameInChr
        uint32_t v[6] = {0}; static const uint32_t at[6] = {0x18, 0x80, 0x218, 0x21C, 0x248, 0x258};
        for (k = 0; k < 6; ++k) if (!ScnRd32(rd, c, r + at[k], &v[k])) break;
        if (k < 6) { st->broken = (int)(t.n - i); break; }
        out[n].chr = id; out[n].hp = v[0];
        out[n].flags = (fl & EN_ROW_NOLOAD ? EN_F_NOLOAD : 0) | (v[1] == 6 ? EN_F_CORE : 0) | (v[2] | v[3] | v[4] | v[5] ? 0 : EN_F_NOBODY) | EnWeapon(v[5]) << EN_F_WEAPON; memcpy(out[n].name, name, EN_NAME); ++n;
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

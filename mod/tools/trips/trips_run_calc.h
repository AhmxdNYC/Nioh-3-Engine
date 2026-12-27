// trips_run_calc.h - the run hold's rules (trips_run_game.h): what counts as "the player's own character again", which save path is ours to hold, the marker
// that tells the next start of the game about a run that was cut off. Pure C, no game, no files. Test: tests/trips_run_test.c.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../common/save_crypt.h"

// ---- the states. Nothing but the compare at the end (or a start that never touched the character) leads back to OFF
enum { RN_OFF = 0,
       RN_SAVE,    // the game saves; the hold begins the moment that save is through
       RN_SECOND,  // held; a second save is asked for and only read: what differs from the first changes by itself (play time, clocks)
       RN_COPY,    // a thread reads the save back, copies the save folder, writes the marker
       RN_TRAVEL,  // on the way into the arena
       RN_IN,      // the player's items are put away: the run's own kit may be given
       RN_TITLE,   // asked for the title screen
       RN_LOAD,    // the title was there: whatever is loaded next is compared
       RN_CHECK,   // a character stands in the world: the game is asked for a save, which is compared before it may be written
       RN_STUCK }; // it does not match: nothing is written any more until the game is started again
static const char* RnName(int s) {
    static const char* const n[] = {"off", "saving", "second save", "copy", "travel", "in the run", "to the title", "waiting for a load", "comparing", "stuck"};
    return s >= 0 && s <= RN_STUCK ? n[s] : "?";
}
static int RnTouched(int s) { return s >= RN_IN; }  // from here on only a load of his own save leads out

// ---- paths
static wchar_t RnLow(wchar_t c) { return c == L'/' ? L'\\' : c >= L'A' && c <= L'Z' ? (wchar_t)(c - L'A' + L'a') : c; }
static int RnUnder(const wchar_t* path, const wchar_t* root) {  // path is root or inside of it. root without its last backslash
    size_t i = 0;
    if (!path || !root[0]) return 0;
    if (path[0] == L'\\' && path[1] == L'\\' && (path[2] == L'?' || path[2] == L'.') && path[3] == L'\\') path += 4;
    for (; root[i]; ++i) if (RnLow(path[i]) != RnLow(root[i])) return 0;
    return !path[i] || RnLow(path[i]) == L'\\';
}
// "...\Savedata\<account>\SAVEDATA01\" -> the slot's folder, the account's, the root of all ("...\Savedata"). 1 = it has that shape
typedef struct { wchar_t slot[300], account[300], root[300], name[40]; } RnPath;
static int RnCut(const wchar_t* from, wchar_t* out) {  // the parent of from; 0 = none
    size_t n = wcslen(from);
    while (n && RnLow(from[n - 1]) != L'\\') --n;
    if (n < 2) return 0;
    memmove(out, from, (n - 1) * sizeof *out); out[n - 1] = 0;
    return 1;
}
static int RnPathOf(const wchar_t* dir, RnPath* p) {
    memset(p, 0, sizeof *p);
    size_t n = dir ? wcsnlen(dir, 300) : 0;
    while (n && RnLow(dir[n - 1]) == L'\\') --n;
    if (n < 8 || n >= 299) return 0;
    memcpy(p->slot, dir, n * sizeof *dir);
    if (!RnCut(p->slot, p->account) || !RnCut(p->account, p->root)) return 0;
    const wchar_t *name = p->slot + wcslen(p->account) + 1, *acc = p->account + wcslen(p->root) + 1;
    if (!*name || wcslen(name) >= 40 || !*acc) return 0;
    for (const wchar_t* c = acc; *c; ++c) if (*c < L'0' || *c > L'9') return 0;  // the account's number: any other folder is not the game's
    wcscpy(p->name, name);
    return 1;
}
static int RnIsSaveSlot(const wchar_t* name) {  // SAVEDATA00: a character. SYSTEMSAVEDATA00 is not one
    static const wchar_t k[] = L"savedata"; int i = 0;
    for (; k[i]; ++i) if (RnLow(name[i]) != k[i]) return 0;
    if (!name[i]) return 0;
    for (; name[i]; ++i) if (name[i] < L'0' || name[i] > L'9') return 0;
    return 1;
}
// a file call that would change something. access / disposition as CreateFile gets them
static int RnOpenWrites(uint32_t access, uint32_t disposition, uint32_t flags) {
    return (access & (0x40000000u | 0x10000000u | 0x2u | 0x4u | 0x10u | 0x100u | 0x10000u | 0x40000u | 0x80000u | 0x02000000u)) || disposition != 3 || (flags & 0x04000000u);
}

static uint64_t RnHash(const uint8_t* p, size_t n) {  // FNV-1a, 8 bytes at a time
    uint64_t h = 0xcbf29ce484222325ull, v;
    for (; n >= 8; p += 8, n -= 8) { memcpy(&v, p, 8); h = (h ^ v) * 0x100000001b3ull; h ^= h >> 29; }
    for (; n; ++p, --n) h = (h ^ *p) * 0x100000001b3ull;
    return h;
}

// ---- a readable save's records {u32 hash, u32 size, data}, one behind the other from N3SV_RECS to at most 7 bytes before the checksum's seed
typedef struct { uint32_t hash, size, at; } RnRec;
static int RnNext(const uint8_t* s, uint32_t* pos, RnRec* r) {  // 1 = r, 0 = the end, -1 = not that shape
    const uint32_t end = N3SV_SEED, at = *pos;
    if (end - at < 8) return 0;
    memcpy(&r->hash, s + at, 4); memcpy(&r->size, s + at + 4, 4); r->at = at + 8;
    if (r->size > end - r->at) return -1;
    *pos = r->at + r->size;
    return 1;
}
static int RnCount(const uint8_t* s) { uint32_t pos = N3SV_RECS; RnRec r; int n = 0, k; while ((k = RnNext(s, &pos, &r)) == 1) ++n; return k ? -1 : n; }

// ---- what may differ. A mask names a piece of one record: the record's number, its hash, first byte and length
typedef struct { uint32_t rec, hash, off, len; } RnMask;
enum { RN_MASKS = 512, RN_MASK_BYTES = 4096 };
// What the game itself changes whenever a character is loaded. Test of 12-25 on 3.00.02: a plain start of the game and Continue changes the very same 57 of
// 93843 records as the way back from a run. 52 of them are lists in another order (RnReordered), two are clocks (RnLearn finds them), two belong to the
// item numbers (the counter: RnNumbers, the uses below), and the first one here is drawn anew. What moves only when he had walked on before the save: RnStood. By record hash; off / len as in RnMask, len 0 = the whole record.
// BBFB81A6 is the list of soul core uses (200 places). The game empties it and builds it anew from the equipped soul cores at every world start (3.00.02:
// 24BC164 -> 71B170, common/player_refill_calc.h cores()), so what a save says about it never counts: it comes back full. Seen on 12-26: one use was spent
// before the run, the load gave it back, and he was taken for somebody else. The soul cores themselves stand in other records and count as before
static const RnMask kRnLoad[] = {{0, 0xFB6A4334, 4, 4}, {0, 0xBBFB81A6, 0, 0}};  // the first: {8, then eight pairs 1, id}: only the first pair
static int RnMayLoad(const RnMask* load, int n, uint32_t hash, uint32_t off) {
    for (int i = 0; i < n; ++i) if (load[i].hash && load[i].hash == hash && (!load[i].len || (off >= load[i].off && off - load[i].off < load[i].len))) return 1;
    return 0;
}
// A list {u32 count, count entries of one size} whose entries are all there, only in another order: the game keeps these in hash tables, and reading one in turns
// neighbours round. Every byte of every entry still counts. Not for entries under 16 bytes (plain numbers and switches, where the place says whose it is), and
// an entry that moved must be the only one of its kind. 1 = that is all
enum { RN_ENTRY_MIN = 16 };
static void RnSift(uint32_t* v, uint32_t i, uint32_t n, const uint8_t* e, uint32_t size) {
    for (uint32_t c; (c = i * 2 + 1) < n; i = c) {
        if (c + 1 < n && memcmp(e + (size_t)v[c] * size, e + (size_t)v[c + 1] * size, size) < 0) ++c;
        if (memcmp(e + (size_t)v[i] * size, e + (size_t)v[c] * size, size) >= 0) return;
        const uint32_t t = v[i]; v[i] = v[c]; v[c] = t;
    }
}
static void RnSort(uint32_t* v, uint32_t n, const uint8_t* e, uint32_t size) {
    for (uint32_t i = n / 2; i-- > 0;) RnSift(v, i, n, e, size);
    for (uint32_t k = n; k-- > 1;) { const uint32_t t = v[0]; v[0] = v[k]; v[k] = t; RnSift(v, 0, k, e, size); }
}
static int RnReordered(const uint8_t* a, const uint8_t* b, uint32_t size) {
    uint32_t count, n = 0; int ok = 1;
    if (size < 8 || memcmp(a, b, 4)) return 0;
    memcpy(&count, a, 4);
    if (count < 2 || (size - 4) % count || (size - 4) / count < RN_ENTRY_MIN) return 0;
    const uint32_t e = (size - 4) / count; uint32_t* v = (uint32_t*)malloc((size_t)count * 8), *w = v ? v + count : 0;
    if (!v) return 0;
    a += 4; b += 4;
    for (uint32_t i = 0; i < count; ++i) if (memcmp(a + (size_t)i * e, b + (size_t)i * e, e)) { v[n] = w[n] = i; ++n; }
    RnSort(v, n, a, e); RnSort(w, n, b, e);
    for (uint32_t i = 0; i < n && ok; ++i) ok = !memcmp(a + (size_t)v[i] * e, b + (size_t)w[i] * e, e) && (!i || memcmp(a + (size_t)v[i - 1] * e, a + (size_t)v[i] * e, e));
    free(v);
    return ok && n > 1;
}
// Item numbers: a world start makes new items (the uses above), and each gets a number, counted on from the one in the save. The counter may only go up
enum { RN_NUM_COUNTER = 0x7BF6F8B4, RN_ITEM = 232, RN_ITEM_NUM = 0x28 };
static uint64_t RnCounter(const uint8_t* s) {  // 0 = none
    uint32_t pos = N3SV_RECS; RnRec r; uint64_t v = 0;
    while (RnNext(s, &pos, &r) == 1) if (r.hash == (uint32_t)RN_NUM_COUNTER) { if (r.size == 8) memcpy(&v, s + r.at, 8); break; }
    return v;
}
static int RnNumbers(uint32_t hash, uint32_t size, uint64_t from, uint64_t to) { return hash == (uint32_t)RN_NUM_COUNTER && size == 8 && from && to > from && to - from <= 1000000u; }
// Elixirs and ammo: the same world start fills them up (stock(), common/player_items_calc.h): in the bag to the game's free number, then on out of the
// storehouse. So who began a run with fewer comes back with more. free: those items and their free numbers, as the game has them now. Only their count may
// differ, in the bag only up and in the storehouse only down, and what is above the free number must be missing in the storehouse, to the last one (owed)
enum { RN_BAG = (int)0xE255E585, RN_STORE = 0x7E3D5D38, RN_FREE = 16 };
typedef struct { int n; struct { uint16_t id; int base; } r[RN_FREE]; } RnFree;
static int RnTopped(uint32_t hash, const uint8_t* a, const uint8_t* b, uint32_t size, const RnFree* f, uint64_t from, uint64_t to, int64_t* owed) {
    const int bag = hash == (uint32_t)RN_BAG;
    if (!f || (!bag && hash != RN_STORE) || size < 4 || (size - 4) % RN_ITEM || memcmp(a, b, 4)) return 0;
    for (uint32_t at = 4; at < size; at += RN_ITEM) {
        const uint8_t *x = a + at, *y = b + at; uint16_t ix, iy; uint32_t cx, cy; uint64_t num; int k = 0;
        if (!memcmp(x, y, RN_ITEM)) continue;
        memcpy(&ix, x, 2); memcpy(&iy, y, 2); memcpy(&cx, x + 4, 4); memcpy(&cy, y + 4, 4); memcpy(&num, y + RN_ITEM_NUM, 8);
        if (!ix && bag) { if (num < from || num >= to) return 0; cx = 0; ix = iy; }  // the last one had been used up: a new stack
        else if (!iy && !bag) cy = 0;                                              // the storehouse's last one
        else if (memcmp(x, y, 4) || memcmp(x + 8, y + 8, RN_ITEM - 8)) return 0;
        while (k < f->n && f->r[k].id != ix) ++k;
        if (k >= f->n || !ix || cx > 9999 || cy > 9999 || (bag ? cy <= cx : cy >= cx)) return 0;
        const int64_t base = f->r[k].base > (int)cx ? f->r[k].base : (int)cx;
        if (!bag) owed[k] -= cx - cy; else if ((int64_t)cy > base) owed[k] += cy - base;
    }
    return 1;
}
// Lifetime counters: {n, n numbers of 8 bytes}. They go up with whatever he does in the world before that save, and no save ever had a smaller one
enum { RN_COUNTERS = 0x36F6C11E };
static int RnCounted(uint32_t hash, const uint8_t* a, const uint8_t* b, uint32_t size) {
    uint32_t n; if (hash != RN_COUNTERS || size < 4 || memcmp(a, b, 4)) return 0;
    memcpy(&n, a, 4); if ((size - 4) / 8 != n || (size - 4) % 8) return 0;
    for (uint32_t at = 4; at < size; at += 8) { uint64_t x, y; memcpy(&x, a + at, 8); memcpy(&y, b + at, 8); if (y < x) return 0; }
    return 1;
}
// The place he stood on last. Record 73EA6E74 is {2, two entries of fields {key, size, value}}: the grave with its Amrita and, beside it, the ground a grave
// would be set on if he died now; the first entry is the open field's, the second a mission's. The game writes that ground on every load, when it puts him
// down (2.02: 1C0F24C -> 999778, from his position), again on every warp and while he walks (403388). So a save from anywhere but the very spot a load puts
// him on came back with these three numbers changed (test of 12-25, 5:16 PM: 4.6 m), by the title screen too. Only they, only in the open field's entry, and
// only where their keys stand before them: the grave itself, its Amrita and the mission's entry still count
enum { RN_STOOD = 0x73EA6E74 };
static int RnStood(uint32_t hash, const uint8_t* own, uint32_t size, uint32_t off) {
    static const struct { uint32_t off, key; } k[3] = {{66, 0xD7F224B6}, {78, 0xC8C32C15}, {90, 0xB9943374}};
    if (hash != RN_STOOD || size != 320) return 0;
    for (int i = 0; i < 3; ++i) { const uint32_t head[2] = {k[i].key, 4}; if (off >= k[i].off && off - k[i].off < 4) return !memcmp(own + k[i].off - 8, head, 8); }  // the keys in now are compared like any byte
    return 0;
}
// Two saves of the same character moments apart -> the pieces that change by themselves, in whole 4-byte words (a clock's upper bytes move later).
// The number of pieces, -1 = the two do not have the same records, -2 = too much changes
static int RnLearn(const uint8_t* a, const uint8_t* b, RnMask* m) {
    uint32_t pa = N3SV_RECS, pb = N3SV_RECS, rec = 0, bytes = 0; RnRec x, y; int n = 0;
    for (;; ++rec) {
        const int ka = RnNext(a, &pa, &x), kb = RnNext(b, &pb, &y);
        if (ka != kb || ka < 0) return -1;
        if (!ka) return n;
        if (x.hash != y.hash || x.size != y.size) return -1;
        if (!memcmp(a + x.at, b + y.at, x.size)) continue;
        for (uint32_t w = 0; w < x.size; w += 4) {
            const uint32_t len = x.size - w < 4 ? x.size - w : 4;
            if (!memcmp(a + x.at + w, b + y.at + w, len)) continue;
            if (n && m[n - 1].rec == rec && m[n - 1].off + m[n - 1].len == w) m[n - 1].len += len;
            else { if (n >= RN_MASKS) return -2; m[n].rec = rec; m[n].hash = x.hash; m[n].off = w; m[n].len = len; ++n; }
            if ((bytes += len) > RN_MASK_BYTES) return -2;
        }
    }
}
// ---- is it him again? own: the save on the disk, now: the one the game wants to write. told: called for every record that differs (may be 0)
typedef void (*RnTold)(void* ctx, uint32_t rec, const RnRec* own, const RnRec* now, uint32_t firstOff);
typedef struct { int records, differ, excused, order, topped, counted; const char* why; } RnResult;  // topped, counted: of the excused
static int RnSameIn(const uint8_t* own, const uint8_t* now, const RnMask* m, int nm, const RnMask* load, int nl, const RnFree* fr, RnTold told, void* ctx, RnResult* out) {
    int64_t owed[RN_FREE] = {0};
    uint32_t pa = N3SV_RECS, pb = N3SV_RECS, rec = 0; RnRec x, y; int k = 0;
    memset(out, 0, sizeof *out);
    const uint64_t from = RnCounter(own), to = RnCounter(now);
    for (;; ++rec) {
        const int ka = RnNext(own, &pa, &x), kb = RnNext(now, &pb, &y);
        if (ka < 0 || kb < 0) { out->why = "a save whose records cannot be read"; return 0; }
        if (ka != kb || (ka && x.hash != y.hash)) { out->why = "other records than in the file"; ++out->differ; if (told && ka && kb) told(ctx, rec, &x, &y, 0); return 0; }
        if (!ka) break;
        ++out->records;
        while (k < nm && m[k].rec < rec) ++k;
        if (x.size == y.size && !memcmp(own + x.at, now + y.at, x.size)) continue;
        if (x.size == y.size && RnReordered(own + x.at, now + y.at, x.size)) { ++out->order; continue; }
        if (x.size == y.size && RnNumbers(x.hash, x.size, from, to)) { ++out->excused; continue; }
        if (x.size == y.size && RnTopped(x.hash, own + x.at, now + y.at, x.size, fr, from, to, owed)) { ++out->excused; ++out->topped; continue; }
        if (x.size == y.size && RnCounted(x.hash, own + x.at, now + y.at, x.size)) { ++out->excused; ++out->counted; continue; }
        uint32_t bad = ~0u;
        if (x.size != y.size) { if (!RnMayLoad(load, nl, x.hash, 0xFFFFFFFFu)) bad = 0; }  // a new length is only excused for a whole record
        else for (uint32_t i = 0; i < x.size && bad == ~0u; ++i) {
            if (own[x.at + i] == now[y.at + i]) continue;
            int ok = RnMayLoad(load, nl, x.hash, i) || RnStood(x.hash, own + x.at, x.size, i);
            for (int j = k; !ok && j < nm && m[j].rec == rec; ++j) ok = m[j].hash == x.hash && i >= m[j].off && i - m[j].off < m[j].len;
            if (!ok) bad = i;
        }
        if (bad == ~0u) { ++out->excused; continue; }
        ++out->differ;
        if (told) told(ctx, rec, &x, &y, bad);
    }
    if (out->differ) out->why = "the character is not the one in the file";
    else for (int i = 0; i < RN_FREE; ++i) if (owed[i]) { ++out->differ; out->why = "elixirs or ammo that the game did not fill up"; break; }
    return !out->differ;
}
static int RnSame(const uint8_t* own, const uint8_t* now, const RnMask* m, int nm, const RnMask* load, int nl, RnTold told, void* ctx, RnResult* out) { return RnSameIn(own, now, m, nm, load, nl, 0, told, ctx, out); }

// ---- the marker: a run is on. Text, one line each; paths in UTF-8
typedef struct { char file[900], copy[900]; uint64_t hash, size, next; long long when; } RnMark;  // next: the save that ends the run, 0 = not there yet
static int RnMarkWrite(const RnMark* m, char* out, int n) {
    const int k = snprintf(out, (size_t)n, "nioh3 run hold 1\nfile=%s\ncopy=%s\nhash=%016llx\nsize=%llu\nnext=%016llx\nwhen=%lld\nend\n", m->file, m->copy,
                           (unsigned long long)m->hash, (unsigned long long)m->size, (unsigned long long)m->next, m->when);
    return k > 0 && k < n ? k : 0;
}
static int RnMarkLine(const char* t, const char* key, char* out, size_t n) {
    char k[16]; const int len = snprintf(k, sizeof k, "\n%s=", key); const char *p = strstr(t, k), *e;
    if (!p || !(e = strchr(p + len, '\n')) || (size_t)(e - p - len) >= n) return 0;
    memcpy(out, p + len, (size_t)(e - p - len)); out[e - p - len] = 0;
    return 1;
}
static int RnMarkRead(const char* t, RnMark* m) {  // 1 = whole; a torn one is no marker
    char b[40]; memset(m, 0, sizeof *m);
    if (strncmp(t, "nioh3 run hold 1\n", 17) || !strstr(t, "\nend\n")) return 0;
    if (!RnMarkLine(t, "file", m->file, sizeof m->file) || !RnMarkLine(t, "copy", m->copy, sizeof m->copy)) return 0;
    if (!RnMarkLine(t, "hash", b, sizeof b)) return 0; m->hash = strtoull(b, 0, 16);
    if (!RnMarkLine(t, "size", b, sizeof b)) return 0; m->size = strtoull(b, 0, 10);
    if (!RnMarkLine(t, "next", b, sizeof b)) return 0; m->next = strtoull(b, 0, 16);
    if (RnMarkLine(t, "when", b, sizeof b)) m->when = strtoll(b, 0, 10);
    return m->file[0] && m->size;
}
enum { RN_M_CLEAN = 0, RN_M_CHANGED, RN_M_GONE };
static int RnMarkJudge(const RnMark* m, int there, uint64_t hash, uint64_t size) {  // the file at the next start of the game
    if (!there) return RN_M_GONE;
    return size == m->size && (hash == m->hash || (m->next && hash == m->next)) ? RN_M_CLEAN : RN_M_CHANGED;
}

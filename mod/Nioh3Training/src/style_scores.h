// human 2026-11-26: best style scores per boss. The top SC_KEEP boss result card scores of each boss (or boss pair), with the mod build that
// scored them, kept in <game>\Nioh3Training_scores.tsv (local only, never sent anywhere). The mod menu lists them (Style meter > Best scores)
// and can delete one score or all of a boss's scores. Pure (no game access, no Win32 file calls); tests/style_scores_test.c.
// Glue: style_meter_game.h (ScRecordResult when a card is made, the Nioh3Training_Score* exports for the menu).
//
// Boss identity (key): the fight's boss character ids, sorted, "c:<hex>[+<hex>..]" (a duo or a second form = its own entry, same every time).
// A fight with no character id (a Picture Scroll boss on the HUD bar only) is not kept. The name is the card's title name.
// File: one line per score, tab separated: key, name, score (2 decimals), grade 0..6, fight ms, hits taken, mod version, date, then (1.8.48)
// the whole card: 'R<size>:<hex of the SrResult>' (the menu shows it again, both pages). A card of another size (another build) is not loaded;
// the score still is. '#' = comment.
#ifndef STYLE_SCORES_H
#define STYLE_SCORES_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "style_result.h"

#define SC_KEEP 3
#define SC_BOSSES 256
#define SC_KEY 64
#define SC_NAME 96
typedef struct { float score; int grade; double ms; uint32_t hits; char ver[16]; char date[20]; int hasCard; SrResult card; } ScRec;
#define SC_LINE 4096
// Older saved cards (each later build appended one count to SrCount and one earned[] source just before SM_PC_VERS):
//   SC_CARD_V1 (1.8.48 .. 1.8.51): 19 counts, no blockCounters / purifies, earned without SM_PC_BLOCKCTR / SM_PC_PURIFY
//   SC_CARD_V2 (1.8.52 .. 1.8.59): 20 counts, no purifies, earned without SM_PC_PURIFY (human 2026-11-28: Yokai Realm purifies)
//   SC_CARD_V3 (2026-11-28 dev builds): 21 counts, no repeats (human 2026-11-29: Repetitive! count for the Nioh rank)
//   SC_CARD_V4 (1.8.60): 22 counts, earned without SM_PC_JUMP / SM_PC_GAP (human 2026-11-29: Jump Dodges row on page 2; they were in Dodges)
//   SC_CARD_V5 (2026-11-29 dev builds): 22 counts, no gapClosers, earned without SM_PC_GAP (human 2026-11-29: Gap Closer!)
//   SC_CARD_V6 (1.8.61 .. 1.8.71): 23 counts, no juggles, earned without SM_PC_JUGGLE (human 2026-12-04: Juggle Combo!)
//   SC_CARD_V7 (1.8.73 .. 1.8.81): 24 counts, no lastSecDodges / perfectEvades, earned without SM_PC_LASTSEC / SM_PC_EVADE (human 2026-12-04)
//   SC_CARD_V8 (1.8.82 .. 1.8.87): 26 counts, no apLongestMs / apTotalMs, earned without SM_PC_AP (human 2026-12-07: Arts Proficiency)
// ScCardOld rebuilds this build's card from one (the new fields 0).
#define SC_CARD_V1 488
#define SC_CARD_V2 496
#define SC_CARD_V3 504
#define SC_CARD_V4 512
#define SC_CARD_V5 520
#define SC_CARD_V6 528
#define SC_CARD_V7 536
#define SC_CARD_V8 552
#define SC_COUNTS 28  // uint32 counts at the start of SrCount
_Static_assert(offsetof(SrCount, blockCounters) == 19 * 4 && offsetof(SrCount, purifies) == 20 * 4 && offsetof(SrCount, repeats) == 21 * 4 && offsetof(SrCount, gapClosers) == 22 * 4 && offsetof(SrCount, juggles) == 23 * 4 && offsetof(SrCount, lastSecDodges) == 24 * 4 && offsetof(SrCount, perfectEvades) == 25 * 4 && offsetof(SrCount, apLongestMs) == 26 * 4 && offsetof(SrCount, apTotalMs) == 27 * 4 && offsetof(SrCount, earned) == SC_COUNTS * 4 &&
               SM_PC_BLOCKCTR == SM_PC_N - 9 && SM_PC_PURIFY == SM_PC_N - 8 && SM_PC_JUMP == SM_PC_N - 7 && SM_PC_GAP == SM_PC_N - 6 && SM_PC_JUGGLE == SM_PC_N - 5 && SM_PC_LASTSEC == SM_PC_N - 4 && SM_PC_EVADE == SM_PC_N - 3 && SM_PC_AP == SM_PC_N - 2 && SM_PC_VERS == SM_PC_N - 1,
               "ScCardOld assumes counts appended at the end of SrCount and new sources just before SM_PC_VERS");
_Static_assert(sizeof(SrResult) == SC_CARD_V8 + 8, "SrResult grew again: add its size to ScCardOld");  // V8 + 2 counts + 1 earned (Arts Proficiency, 2026-12-07), 4 of them in the old end padding
// nCnt = the old card's counts, nPc = its earned[] sources (the first nPc - 1 in this build's order, then SM_PC_VERS).
static inline void ScCardOld(const uint8_t* old, size_t oldSize, SrResult* c, int nCnt, int nPc) {
    const size_t on = offsetof(SrResult, n), nOld = (size_t)nCnt * 4 + (size_t)nPc * 4 + SM_PL_N * 4, nNew = sizeof(SrCount);
    uint8_t* o = (uint8_t*)c; memset(c, 0, sizeof *c);
    memcpy(o, old, on);                                                  // grade .. holdTop
    memcpy(o + on, old + on, (size_t)nCnt * 4);                          // the counts (newer ones = 0)
    memcpy(&c->n.earned[0], old + on + nCnt * 4, (size_t)(nPc - 1) * 4); // earned in the same order (newer sources = 0)
    memcpy(&c->n.earned[SM_PC_VERS], old + on + nCnt * 4 + (nPc - 1) * 4, 4);
    memcpy(&c->n.lost[0], old + on + nCnt * 4 + nPc * 4, SM_PL_N * 4);
    const size_t tail = oldSize - on - nOld; memcpy(o + on + nNew, old + on + nOld, tail < sizeof *c - on - nNew ? tail : sizeof *c - on - nNew);  // comboBest .. note
}
static inline void ScCardV1(const uint8_t* old, SrResult* c) { ScCardOld(old, SC_CARD_V1, c, 19, SM_PC_N - 8); }
static inline void ScCardV2(const uint8_t* old, SrResult* c) { ScCardOld(old, SC_CARD_V2, c, 20, SM_PC_N - 7); }
static inline void ScCardV3(const uint8_t* old, SrResult* c) { ScCardOld(old, SC_CARD_V3, c, 21, SM_PC_N - 6); }
static inline void ScCardV4(const uint8_t* old, SrResult* c) { ScCardOld(old, SC_CARD_V4, c, 22, SM_PC_N - 6); }
static inline void ScCardV5(const uint8_t* old, SrResult* c) { ScCardOld(old, SC_CARD_V5, c, 22, SM_PC_N - 5); }
static inline void ScCardV6(const uint8_t* old, SrResult* c) { ScCardOld(old, SC_CARD_V6, c, 23, SM_PC_N - 4); }  // human 2026-12-04
static inline void ScCardV7(const uint8_t* old, SrResult* c) { ScCardOld(old, SC_CARD_V7, c, 24, SM_PC_N - 3); }  // human 2026-12-04: Last-Second Dodges / Perfect Evades
static inline void ScCardV8(const uint8_t* old, SrResult* c) { ScCardOld(old, SC_CARD_V8, c, 26, SM_PC_N - 1); }  // human 2026-12-07: Arts Proficiency rows / points
typedef struct { char key[SC_KEY]; char name[SC_NAME]; ScRec r[SC_KEEP]; int n; } ScBoss;
typedef struct { ScBoss b[SC_BOSSES]; int n; } ScTable;

// Key of a fight from its boss character ids (0 = unknown, skipped). Returns 0 when no id is known (nothing to keep).
static inline int ScKeyOf(const uint32_t* chr, int n, char* key, int cap) {
    uint32_t v[16]; int k = 0;
    for (int i = 0; i < n && k < 16; ++i) {
        if (!chr[i]) continue;
        int dup = 0; for (int j = 0; j < k; ++j) dup |= v[j] == chr[i];
        if (!dup) v[k++] = chr[i];
    }
    if (!k || cap < 4) { if (cap > 0) key[0] = 0; return 0; }
    for (int i = 1; i < k; ++i) for (int j = i; j > 0 && v[j - 1] > v[j]; --j) { const uint32_t t = v[j]; v[j] = v[j - 1]; v[j - 1] = t; }
    int o = snprintf(key, (size_t)cap, "c:");
    for (int i = 0; i < k && o < cap; ++i) o += snprintf(key + o, (size_t)(cap - o), i ? "+%X" : "%X", v[i]);
    return 1;
}
static inline int ScFind(const ScTable* t, const char* key) { for (int i = 0; i < t->n; ++i) if (!strcmp(t->b[i].key, key)) return i; return -1; }
static inline int ScNameCmp(const char* a, const char* b) {
    for (;; ++a, ++b) {
        int x = (unsigned char)*a, y = (unsigned char)*b;
        if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y || !x) return x - y;
    }
}
static inline void ScCopy(char* d, int cap, const char* s) { int i = 0; for (; s && s[i] && i < cap - 1; ++i) d[i] = s[i] == '\t' || s[i] == '\n' || s[i] == '\r' ? ' ' : s[i]; d[i] = 0; }
// The boss entry for key (made, in name order, if new). -1 = the table is full.
static inline int ScEntry(ScTable* t, const char* key, const char* name) {
    int i = ScFind(t, key);
    if (i >= 0) { if (name && name[0]) ScCopy(t->b[i].name, SC_NAME, name); return i; }
    if (t->n >= SC_BOSSES) return -1;
    int at = 0; while (at < t->n && ScNameCmp(t->b[at].name, name ? name : "") <= 0) ++at;
    memmove(&t->b[at + 1], &t->b[at], sizeof t->b[0] * (size_t)(t->n - at));
    memset(&t->b[at], 0, sizeof t->b[0]); ScCopy(t->b[at].key, SC_KEY, key); ScCopy(t->b[at].name, SC_NAME, name ? name : "");
    t->n++; return at;
}
// Add a score. Returns its place 1..SC_KEEP, or 0 when it is not in the boss's top SC_KEEP (nothing changed). A tie keeps the older score first.
static inline int ScInsert(ScTable* t, const char* key, const char* name, const ScRec* r) {
    const int i = ScEntry(t, key, name); if (i < 0) return 0;
    ScBoss* b = &t->b[i];
    int at = 0; while (at < b->n && b->r[at].score >= r->score) ++at;
    if (at >= SC_KEEP) { if (!b->n) { memmove(&t->b[i], &t->b[i + 1], sizeof t->b[0] * (size_t)(t->n - i - 1)); t->n--; } return 0; }
    const int move = (b->n < SC_KEEP ? b->n : SC_KEEP - 1) - at;
    if (move > 0) memmove(&b->r[at + 1], &b->r[at], sizeof b->r[0] * (size_t)move);
    b->r[at] = *r; if (b->n < SC_KEEP) b->n++;
    return at + 1;
}
// Delete score j of boss i (j < 0 = all of that boss's scores; the boss leaves the list when it has none). Returns 1 when something went.
static inline int ScDelete(ScTable* t, int i, int j) {
    if (i < 0 || i >= t->n) return 0;
    ScBoss* b = &t->b[i];
    if (j >= 0) { if (j >= b->n) return 0; memmove(&b->r[j], &b->r[j + 1], sizeof b->r[0] * (size_t)(b->n - j - 1)); b->n--; }
    else b->n = 0;
    if (!b->n) { memmove(&t->b[i], &t->b[i + 1], sizeof t->b[0] * (size_t)(t->n - i - 1)); t->n--; }
    return 1;
}
// One file line -> table (bad lines are skipped). Returns 1 when the line held a score.
static inline int ScParseLine(ScTable* t, const char* line) {
    if (!line || !line[0] || line[0] == '#') return 0;
    static char buf[SC_LINE];
    { int i = 0; for (; line[i] && line[i] != '\n' && line[i] != '\r' && i < (int)sizeof buf - 1; ++i) buf[i] = line[i]; buf[i] = 0; }
    char* f[9]; int n = 0; char* p = buf;
    while (n < 9) { f[n++] = p; char* tab = strchr(p, '\t'); if (!tab) break; *tab = 0; p = tab + 1; }
    if (n < 8 || strncmp(f[0], "c:", 2) || !f[0][2]) return 0;
    ScRec r; memset(&r, 0, sizeof r);
    r.score = (float)atof(f[2]); r.grade = atoi(f[3]); r.ms = atof(f[4]); r.hits = (uint32_t)strtoul(f[5], 0, 10);
    if (!(r.score >= 0.f && r.score <= 7.01f) || r.grade < 0 || r.grade > 6) return 0;
    ScCopy(r.ver, (int)sizeof r.ver, f[6]); ScCopy(r.date, (int)sizeof r.date, f[7]);
    if (n >= 9 && f[8][0] == 'R') {  // the card: R<size>:<hex>, this build's SrResult or a 1.8.48 .. 1.8.51 one (SC_CARD_V1)
        char* c = strchr(f[8], ':'); const unsigned long sz = strtoul(f[8] + 1, 0, 10);
        if (c && (sz == sizeof r.card || sz == SC_CARD_V1 || sz == SC_CARD_V2 || sz == SC_CARD_V3 || sz == SC_CARD_V4 || sz == SC_CARD_V5 || sz == SC_CARD_V6 || sz == SC_CARD_V7 || sz == SC_CARD_V8) && strlen(c + 1) == 2 * sz) {
            static uint8_t raw[sizeof(SrResult)]; int ok = 1;
            for (size_t i = 0; i < sz && ok; ++i) { unsigned v = 0; ok = sscanf(c + 1 + 2 * i, "%2x", &v) == 1; raw[i] = (uint8_t)v; }
            if (ok) { if (sz == sizeof r.card) memcpy(&r.card, raw, sizeof r.card); else if (sz == SC_CARD_V8) ScCardV8(raw, &r.card); else if (sz == SC_CARD_V7) ScCardV7(raw, &r.card); else if (sz == SC_CARD_V6) ScCardV6(raw, &r.card); else if (sz == SC_CARD_V5) ScCardV5(raw, &r.card); else if (sz == SC_CARD_V4) ScCardV4(raw, &r.card); else if (sz == SC_CARD_V3) ScCardV3(raw, &r.card); else if (sz == SC_CARD_V2) ScCardV2(raw, &r.card); else ScCardV1(raw, &r.card); }
            r.hasCard = ok; r.card.name[sizeof r.card.name - 1] = 0; r.card.note[0] = 0;
            if (!ok) memset(&r.card, 0, sizeof r.card);
        }
    }
    return ScInsert(t, f[0], f[1], &r) > 0;
}
static inline int ScFmtLine(char* o, int cap, const ScBoss* b, const ScRec* r) {
    int k = snprintf(o, (size_t)cap, "%s\t%s\t%.2f\t%d\t%.0f\t%u\t%s\t%s", b->key, b->name, r->score, r->grade, r->ms, r->hits, r->ver[0] ? r->ver : "?", r->date[0] ? r->date : "?");
    if (r->hasCard && k + 16 + 2 * (int)sizeof r->card < cap) {
        k += snprintf(o + k, (size_t)(cap - k), "\tR%u:", (unsigned)sizeof r->card);
        const uint8_t* p = (const uint8_t*)&r->card;
        for (size_t i = 0; i < sizeof r->card; ++i) k += snprintf(o + k, (size_t)(cap - k), "%02x", p[i]);
    }
    if (k < cap - 1) { o[k++] = '\n'; o[k] = 0; }
    return k;
}
#endif

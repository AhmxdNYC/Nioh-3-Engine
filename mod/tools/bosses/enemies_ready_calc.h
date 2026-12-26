// enemies_ready_calc.h - regular enemies, pure logic (no game access): when an enemy is told that the player is here (N3_EF_KNOWS), and which
// characters are held loaded for whom (enemy_preload). Game side: enemies_ready.h. Tests: tests/enemies_calc_test.c.
// The idea and the game calls are Hennadiy1's (PR #359, mod/enemyai/ai/reactions.h RxWake and enemy_preload).
#pragma once
#include "enemies_calc.h"

// ---- N3_EF_KNOWS: asked at every tick until it knows, because the player is not in its target list in its first frames
#define EN_KNOW_MS 10000u    // not known by then: given up, it notices the player by itself
#define EN_KNOW_CM 4000.0f   // farther away it is not told
enum { EN_KNOW_ASK = 0, EN_KNOW_YES = 1, EN_KNOW_NO = -1 };
// 1 = tell it now, 0 = nothing to do. dist2 = squared distance to the player on the ground
static inline int EnTellNow(EnSlot* s, float dist2, uint64_t now) {
    if (!(s->flags & N3_EF_KNOWS) || s->state != N3_BS_ALIVE || s->knows != EN_KNOW_ASK) return 0;
    if (now - s->tAlive > EN_KNOW_MS) { s->knows = EN_KNOW_NO; return 0; }
    return dist2 <= EN_KNOW_CM * EN_KNOW_CM;
}

// One that knew can lose the player again (he walked off, or stood behind something) and then only idles: looked after for as long as it lives.
#define EN_KNOW_LOOK_MS 1000u
static inline int EnAskAgain(EnSlot* s, float dist2, uint64_t now) {  // 1 = look now whether it still knows
    if (!(s->flags & N3_EF_KNOWS) || s->state != N3_BS_ALIVE || s->knows != EN_KNOW_YES || now - s->tAsk < EN_KNOW_LOOK_MS) return 0;
    s->tAsk = now;
    return dist2 <= EN_KNOW_CM * EN_KNOW_CM;
}
static inline int EnSayAgain(int n) { return n <= 3 || n % 20 == 0; }  // for the log

// ---- enemy_preload: one list per owner, one resource ref per character for all lists together. The enemies' own refs are separate, so a
// living enemy keeps its resources when a list goes, and a list keeps its own when an enemy goes
#define EP_OWNERS 4
#define EP_HELD (EP_OWNERS * N3_EN_PRELOAD)
typedef struct { char tag[16]; uint32_t chr[N3_EN_PRELOAD]; int n; } EpList;
typedef struct { EpList l[EP_OWNERS]; struct { uint32_t chr; int ready; } h[EP_HELD]; } EpTable;
static inline EpList* EpFind(EpTable* t, const char* tag) {
    for (int i = 0; i < EP_OWNERS; ++i) if (t->l[i].n && !strncmp(t->l[i].tag, tag, sizeof t->l[i].tag - 1)) return &t->l[i];
    return 0;
}
// The owner's new list in place of the old one. 1 = taken, 0 = bad list, or as many owners as fit hold one
static inline int EpSet(EpTable* t, const char* tag, const uint32_t* chr, int n) {
    if (!tag || !tag[0] || n < 0 || n > N3_EN_PRELOAD || (n && !chr)) return 0;
    for (int i = 0; i < n; ++i) if (!chr[i]) return 0;
    EpList* l = EpFind(t, tag);
    if (!n) { if (l) memset(l, 0, sizeof *l); return 1; }
    for (int i = 0; i < EP_OWNERS && !l; ++i) if (!t->l[i].n) l = &t->l[i];
    if (!l) return 0;
    memset(l, 0, sizeof *l); strncpy(l->tag, tag, sizeof l->tag - 1); l->n = n;
    memcpy(l->chr, chr, sizeof *chr * (size_t)n);
    return 1;
}
static inline int EpHeldAt(const EpTable* t, uint32_t chr) { for (int i = 0; i < EP_HELD; ++i) if (t->h[i].chr == chr) return i; return -1; }
static inline int EpWanted(const EpTable* t, uint32_t chr) {
    for (int i = 0; i < EP_OWNERS; ++i) for (int k = 0; k < t->l[i].n; ++k) if (t->l[i].chr[k] == chr) return 1;
    return 0;
}
// What the tick does next, until 0: 1 = give *chr back, 2 = load *chr. The table already counts it as done
static inline int EpNext(EpTable* t, uint32_t* chr) {
    for (int i = 0; i < EP_HELD; ++i) if (t->h[i].chr && !EpWanted(t, t->h[i].chr)) { *chr = t->h[i].chr; t->h[i].chr = 0; t->h[i].ready = 0; return 1; }
    for (int i = 0; i < EP_OWNERS; ++i) for (int k = 0; k < t->l[i].n; ++k) {
        const uint32_t c = t->l[i].chr[k];
        if (EpHeldAt(t, c) >= 0) continue;
        const int at = EpHeldAt(t, 0);
        if (at < 0) return 0;  // cannot be: as many places as wishes
        t->h[at].chr = *chr = c; t->h[at].ready = 0;
        return 2;
    }
    return 0;
}
static inline int EpReady(EpTable* t, const char* tag) {  // how many of the owner's list are loaded
    const EpList* l = tag ? EpFind(t, tag) : 0; int n = 0;
    for (int k = 0; l && k < l->n; ++k) { const int at = EpHeldAt(t, l->chr[k]); n += at >= 0 && t->h[at].ready; }
    return n;
}

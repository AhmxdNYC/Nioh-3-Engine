// frames_calc.h - pure rules of the Frames tool (no game access; tests: tools/frames/tests/frames_calc_test.c).
//  1. Boss letters: the "bosses" service lists bosses by slot id; the probe keeps them in fixed letters A..Z (fp[0..25]). A boss keeps
//     its letter while it is listed; a letter frees when its boss leaves the list; a new boss takes the first free letter.
//  2. Needs: one entry per user owner; the tool's want = OR of every entry.
//  3. Feeds: run lower order first; equal orders in add order; a removed feed never runs again (its slot is not reused).
#ifndef N3_FRAMES_CALC_H
#define N3_FRAMES_CALC_H
#include <stdint.h>
#include <string.h>

#define FR_LETTERS 26

// ---- 1. letters ----
typedef struct { int32_t id[FR_LETTERS]; } FrLetters;  // bosses-service slot id per letter, 0 = free
static inline void FrLettersReset(FrLetters* m) { memset(m, 0, sizeof *m); }
// ids: the listed bosses (slot ids > 0, any order, duplicates ignored). out[k] = the letter of ids[k] (-1 = no letter left).
// Returns the number of letters in use after the step.
static inline int FrLettersStep(FrLetters* m, const int32_t* ids, int n, int* out) {
    for (int l = 0; l < FR_LETTERS; ++l) {
        if (!m->id[l]) continue;
        int seen = 0;
        for (int k = 0; k < n && !seen; ++k) seen = ids[k] == m->id[l];
        if (!seen) m->id[l] = 0;
    }
    for (int k = 0; k < n; ++k) {
        int l = -1;
        if (ids[k] > 0) for (int j = 0; j < FR_LETTERS && l < 0; ++j) if (m->id[j] == ids[k]) l = j;
        if (l < 0 && ids[k] > 0) for (int j = 0; j < FR_LETTERS && l < 0; ++j) if (!m->id[j]) { m->id[j] = ids[k]; l = j; }
        if (out) out[k] = l;
    }
    int used = 0;
    for (int l = 0; l < FR_LETTERS; ++l) used += m->id[l] != 0;
    return used;
}

// ---- 2. needs ----
#define FR_NEEDS 16
typedef struct { char owner[16]; uint32_t flags; } FrNeed;
typedef struct { FrNeed e[FR_NEEDS]; } FrNeeds;
// Sets owner's flags (0 removes it). Returns 1, or 0 when the table is full / bad args.
static inline int FrNeedSet(FrNeeds* t, const char* owner, uint32_t flags) {
    if (!owner || !owner[0]) return 0;
    int at = -1, freeAt = -1;
    for (int i = 0; i < FR_NEEDS; ++i) {
        if (t->e[i].owner[0] && !strncmp(t->e[i].owner, owner, sizeof t->e[i].owner - 1)) at = i;
        else if (!t->e[i].owner[0] && freeAt < 0) freeAt = i;
    }
    if (at < 0) {
        if (!flags) return 1;
        if (freeAt < 0) return 0;
        at = freeAt;
        strncpy(t->e[at].owner, owner, sizeof t->e[at].owner - 1);
        t->e[at].owner[sizeof t->e[at].owner - 1] = 0;
    }
    t->e[at].flags = flags;
    if (!flags) t->e[at].owner[0] = 0;
    return 1;
}
static inline uint32_t FrNeedAll(const FrNeeds* t) {
    uint32_t f = 0;
    for (int i = 0; i < FR_NEEDS; ++i) if (t->e[i].owner[0]) f |= t->e[i].flags;
    return f;
}

// ---- 3. feeds ----
#define FR_FEEDS 24
typedef struct { int order, used, removed; } FrFeedSlot;
typedef struct { FrFeedSlot s[FR_FEEDS]; int n; } FrFeeds;
// Adds one; returns the handle (index + 1), 0 = full.
static inline int FrFeedAdd(FrFeeds* t, int order) {
    if (t->n >= FR_FEEDS) return 0;
    t->s[t->n].order = order; t->s[t->n].used = 1; t->s[t->n].removed = 0;
    return ++t->n;
}
static inline void FrFeedRemove(FrFeeds* t, int handle) { if (handle > 0 && handle <= t->n) t->s[handle - 1].removed = 1; }
// The run order: out[] = handles (index + 1) of the live feeds, lower order first, ties in add order. Returns the count.
static inline int FrFeedOrder(const FrFeeds* t, int* out) {
    int n = 0;
    for (int i = 0; i < t->n; ++i) {
        if (!t->s[i].used || t->s[i].removed) continue;
        int j = n++;
        while (j > 0 && t->s[out[j - 1] - 1].order > t->s[i].order) { out[j] = out[j - 1]; --j; }
        out[j] = i + 1;
    }
    return n;
}
#endif

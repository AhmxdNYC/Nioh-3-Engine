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

// Letters whose actor is not in the game's actor table (live, nl) any more are emptied: its memory may be freed or reused.
static inline void FrDropGone(uint64_t* act, uint32_t* chr, int n, const uint64_t* live, int nl) {
    for (int i = 0; i < n; ++i) {
        int in = 0;
        for (int k = 0; act[i] && k < nl && !in; ++k) in = live[k] == act[i];
        if (!in) { act[i] = 0; chr[i] = 0; }
    }
}

// ---- 2. needs ----
#define FR_NEEDS 16
typedef struct { char owner[16]; uint32_t flags; } FrNeed;
typedef struct { FrNeed e[FR_NEEDS]; } FrNeeds;  // who wants what tracked; a second table says who holds the fight (N3FR_CLOCK_*)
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
// A removed feed's place is used again (Combo Trials and Attack Names add one each time they start), its handle never is: handle = n-th add * FR_FEEDS
// + place + 1, so an old handle removes nobody else's feed.
typedef struct { int order, handle; } FrFeedSlot;  // handle 0 = free
typedef struct { FrFeedSlot s[FR_FEEDS]; int adds; } FrFeeds;
static inline int FrFeedPlace(int handle) { return (handle - 1) % FR_FEEDS; }
// Adds one; returns the handle, 0 = full.
static inline int FrFeedAdd(FrFeeds* t, int order) {
    for (int i = 0; i < FR_FEEDS; ++i) {
        if (t->s[i].handle) continue;
        t->s[i].order = order;
        return t->s[i].handle = t->adds++ * FR_FEEDS + i + 1;
    }
    return 0;
}
static inline void FrFeedRemove(FrFeeds* t, int handle) { if (handle > 0 && t->s[FrFeedPlace(handle)].handle == handle) t->s[FrFeedPlace(handle)].handle = 0; }
// The run order: out[] = handles of the live feeds, lower order first, ties in add order. Returns the count.
static inline int FrFeedOrder(const FrFeeds* t, int* out) {
    int n = 0;
    for (int i = 0; i < FR_FEEDS; ++i) {
        const FrFeedSlot a = t->s[i];
        if (!a.handle) continue;
        int j = n++;
        for (; j > 0; --j) {
            const FrFeedSlot b = t->s[FrFeedPlace(out[j - 1])];
            if (b.order < a.order || (b.order == a.order && b.handle < a.handle)) break;
            out[j] = out[j - 1];
        }
        out[j] = a.handle;
    }
    return n;
}
#endif

// enemies_group_calc.h - groups of regular enemies, pure logic (no game access): the count that says "this group is cleared", the places they
// stand on, and the game's spawn request without an owner (read from the code of CreateDynamic). Game side: enemies_game.h. Tests:
// tests/enemies_calc_test.c.
#pragma once
#include <math.h>
#include "enemies_calc.h"

// ---- the count
#define EG_MAX 16
#define EG_SETTLE_MS 1000u  // cleared only once nothing waited or lived for this long
typedef struct { char tag[16]; uint32_t group; int asked, dead, gone, failed, seen, cut, told; uint64_t tIdle, tUsed; } EnGroup;  // cut = a load took some; told = "cleared" was logged
typedef struct { EnGroup g[EG_MAX]; } EnGroups;
static inline int EgSame(const EnGroup* g, const char* tag, uint32_t group) { return g->group && g->group == group && !strncmp(g->tag, tag, sizeof g->tag - 1); }
static inline EnGroup* EgFind(EnGroups* gs, const char* tag, uint32_t group) {
    for (int i = 0; tag && group && i < EG_MAX; ++i) if (EgSame(&gs->g[i], tag, group)) return &gs->g[i];
    return 0;
}
static inline void EgCount(const EnTable* t, const EnGroup* g, int* waiting, int* alive) {
    *waiting = *alive = 0;
    for (int i = 0; i < EN_MAX; ++i) {
        const EnSlot* s = &t->s[i];
        if (!s->id || !EgSame(g, s->tag, s->group)) continue;
        *waiting += s->state == N3_BS_LOADING; *alive += s->state == N3_BS_ALIVE;
    }
}
static inline int EgCleared(const EnGroup* g, uint64_t now) { return g->dead > 0 && !g->cut && g->tIdle && now - g->tIdle >= EG_SETTLE_MS; }
// n more enemies were queued into it. 0 = all 16 groups are busy (nothing was changed).
static inline int EgAsked(EnGroups* gs, const EnTable* t, const char* tag, uint32_t group, int n, uint64_t now) {
    EnGroup* g = EgFind(gs, tag, group); int w, a;
    if (!group) return 1;
    if (!g) {
        for (int i = 0; i < EG_MAX; ++i) {
            EnGroup* c = &gs->g[i];
            if (c->group) { EgCount(t, c, &w, &a); if (w || a) continue; }
            if (!g || !c->group || (g->group && c->tUsed < g->tUsed)) g = c;
            if (!g->group) break;
        }
        if (!g) return 0;
        memset(g, 0, sizeof *g); g->group = group; strncpy(g->tag, tag, sizeof g->tag - 1);
    } else if (EgCleared(g, now) || g->cut) {  // it was over: the same number starts anew
        g->asked = g->dead = g->gone = g->failed = g->seen = g->cut = g->told = 0;
    }
    g->asked += n; g->tIdle = 0; g->tUsed = now;
    return 1;
}
// Once per tick, after the enemies' own states: what happened to each since the last time.
static inline void EgTally(EnGroups* gs, EnTable* t, uint64_t now) {
    for (int i = 0; i < EN_MAX; ++i) {
        EnSlot* s = &t->s[i];
        if (!s->id || s->told == s->state) continue;
        EnGroup* g = EgFind(gs, s->tag, s->group);
        const int was = s->told; s->told = s->state;
        if (!g) continue;
        if (was == N3_BS_LOADING && s->actor) ++g->seen;
        if (s->state == N3_BS_DEAD) ++g->dead;
        else if (s->state == N3_BS_ALIVE && was == N3_BS_DEAD) --g->dead;  // it got up again
        else if (s->state == N3_BS_FAILED) ++g->failed;
        else if (s->state == N3_BS_GONE && was != N3_BS_DEAD) ++g->gone;
        if (s->why == N3_EW_LOAD && was != N3_BS_DEAD) g->cut = 1;
    }
    for (int i = 0; i < EG_MAX; ++i) {
        EnGroup* g = &gs->g[i]; int w, a;
        if (!g->group) continue;
        EgCount(t, g, &w, &a);
        if (w || a) g->tIdle = 0; else if (!g->tIdle) g->tIdle = now;
    }
}
static inline void EgInfoFill(const EnGroup* g, const EnTable* t, uint64_t now, N3EnemyGroup* out) {
    N3EnemyGroup v; const uint32_t sz = out->size && out->size < sizeof v ? out->size : (uint32_t)sizeof v; int w, a;
    EgCount(t, g, &w, &a);
    memset(&v, 0, sizeof v);
    v.size = sz; v.asked = g->asked; v.waiting = w; v.alive = a; v.dead = g->dead; v.gone = g->gone; v.failed = g->failed; v.seen = g->seen;
    v.cleared = EgCleared(g, now); v.interrupted = g->cut;
    memcpy(out, &v, sz);
}

// ---- the places: rows of five in an arc in front of the player (heading in degrees, 0 = +z as the game's), every one facing him
#define EG_GAP_CM 260.0f
static inline void EgPlace(int k, int n, const float* me, float heading, float dist, float* pos, float* yaw) {
    const int row = k / 5, inRow = n - row * 5 < 5 ? n - row * 5 : 5, col = k % 5;
    const float d = dist + (float)row * EG_GAP_CM, a = heading * 0.01745329252f + ((float)col - (float)(inRow - 1) * 0.5f) * (EG_GAP_CM / d);
    pos[0] = me[0] + sinf(a) * d; pos[1] = me[1]; pos[2] = me[2] + cosf(a) * d; pos[3] = 1.0f;
    *yaw = a * 57.29577951f + 180.0f;
}

// ---- the request without an owner
// CreateDynamic 1C0C5E0 fills a request on its stack and queues it; its owner gives only the number and the team. The two calls and the places
// in the request are read from its own code, so they are right on any game version its pattern is found on:
//   lea rcx,[rsp+60]; call INIT; mov ecx,..; mov [rsp+60],r14d (character) .. mov [rsp+64],eax (number) .. movdqa [rsp+70],xmm0 (place) ..
//   mov [rbp-40],ecx (team, +60); lea rcx,[rsp+60]; movaps x2 (matrix, +20 .. +5F); mov [rbp-30],r12d (+70); mov byte [rbp-2A],1 (+76); mov [rbp+..],eax; call QUEUE
#define ER_SIZE 0x180     // more than any version's (0x150 / 0x160)
#define ER_CHR 0x00
#define ER_NUMBER 0x04
#define ER_POS 0x10
#define ER_MATRIX 0x20
#define ER_TEAM 0x60
#define ER_DYNAMIC 0x76   // -> actor+ABA6: the game's own clean-up of summoned characters looks at it
typedef struct { int init, queue; } ErSites;  // offsets of the two E8 calls
static inline int ErParse(const uint8_t* b, int n, ErSites* out) {
    static const uint8_t lea[5] = {0x48, 0x8D, 0x4C, 0x24, 0x60}, chr[5] = {0x44, 0x89, 0x74, 0x24, 0x60}, num[4] = {0x89, 0x44, 0x24, 0x64}, at[6] = {0x66, 0x0F, 0x7F, 0x44, 0x24, 0x70};
    int init = 0, number = 0, place = 0;
    out->init = out->queue = 0;
    for (int i = 0; i + 36 < n; ++i) {
        const uint8_t* p = b + i;
        if (!init) { if (!memcmp(p, lea, 5) && p[5] == 0xE8 && p[10] == 0x8B && !memcmp(p + 12, chr, 5)) init = i + 5; continue; }
        if (!memcmp(p, num, 4)) number = 1;
        if (!memcmp(p, at, 6)) place = 1;
        if (p[0] != 0x89 || p[1] != 0x4D || memcmp(p + 3, lea, 5) || p[8] != 0x0F || p[9] != 0x29 || p[10] != 0x45 || p[12] != 0x0F || p[13] != 0x29 || p[14] != 0x4D) continue;
        if (p[16] != 0x44 || p[17] != 0x89 || p[18] != 0x65 || p[20] != 0xC6 || p[21] != 0x45 || p[23] != 1 || p[24] != 0x89 || p[25] != 0x45 || p[27] != 0xE8) return 0;
        const int team = (int8_t)p[2];
#define ER_AT(k) ((int8_t)p[k] - team + ER_TEAM)
        if (!number || !place || ER_AT(11) != 0x40 || ER_AT(15) != 0x50 || ER_AT(19) != 0x70 || ER_AT(22) != ER_DYNAMIC || ER_AT(26) < 0x80 || ER_AT(26) >= 0x140) return 0;
#undef ER_AT
        out->init = init; out->queue = i + 27;
        return 1;
    }
    return 0;
}
// the game's own yaw matrix (5ECE50), radians
static inline void ErMatrix(float yaw, float* m) {
    const float c = cosf(yaw), s = sinf(yaw);
    memset(m, 0, 16 * sizeof *m); m[0] = c; m[2] = -s; m[5] = 1; m[8] = s; m[10] = c; m[15] = 1;
}
// Numbers of ours: 8999 down to 8000 and round again. The game gives its own from 5000 up. used(n) = an actor or a placement has it.
#define ER_NUM_HI 8999u
#define ER_NUM_LO 8000u
static inline uint32_t ErNumber(uint32_t last, int (*used)(uint32_t, void*), void* ctx) {
    uint32_t n = last;
    for (int i = 0; i < 1000; ++i) { n = n <= ER_NUM_LO || n > ER_NUM_HI ? ER_NUM_HI : n - 1; if (!used(n, ctx)) return n; }
    return 0;
}

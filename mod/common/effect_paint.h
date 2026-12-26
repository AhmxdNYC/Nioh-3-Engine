// effect_paint.h - our colour on ONE running effect of the game: the pieces for a single particle group, and the whole walk for a mod that wants
// one colour on everything the effect draws (the Return object: tools/trips/trips_gate_color.h). Combat Colors has a walk of its own, with a log and
// several painters (ap_fx_game.h), on the same pieces. What an effect is made of: effect_source.h, ap_fx_game.h.
// Everything written here lies in the effect's own block, a copy the game makes when it starts the effect. No other effect changes with it.
// No links and no lookups: the caller brings the game's addresses. Reads the game's memory: call it inside __try.
#ifndef N3_EFFECT_PAINT_H
#define N3_EFFECT_PAINT_H
#include "effect_source.h"
#include "effect_tint.h"
enum { EFX_TYPES = 22 };
// types: 3BE3CD8 (v2.02), per particle type, 0x170 apart, the function that gives the place of its colour bytes. 0x28 before it the table starts.
static inline uint8_t* EfxRel(uint8_t* base, uint32_t i) { uint8_t* s = base + *(const int32_t*)base + 4u * i; return s + *(const int32_t*)s; }
static inline int EfxIsList(const uint8_t* g) { const int32_t t = *(const int32_t*)(g + 4); return t == 3 || t == 8; }
static inline int EfxTint(const uint8_t* types, uint32_t c, uint8_t* group, uint8_t* particle) {  // 1 = the particle has a colour and it is ours now
    const uint32_t type = *(const uint32_t*)(group + 4);
    if (type >= EFX_TYPES) return 0;
    uint8_t* (*const at)(uint8_t*, uint8_t*) = *(uint8_t* (*const*)(uint8_t*, uint8_t*))(types + type * 0x170u);
    uint8_t* px = at ? at(group, particle) : 0;
    if (px) ApFxBytes(c, px);
    float* f[3];
    for (int i = 0; i < 3; ++i) { const int32_t o = *(const int32_t*)(group + 0xB0 + 4 * i); f[i] = o > 0 ? (float*)(particle + o) : 0; }
    ApFxFloats(c, f[0], f[1], f[2]);
    return px || f[0] || f[1] || f[2];
}
// A drawn group outside of a list, moved by the CPU: the type's own function (slot 0, 7A868) looks at group+0x180 and switches the group's last
// step to one with a call. 1 = our painter is called for its particles now (paint 0: it could be). ours: a painter of ours is in it already.
static inline int EfxLoose(const uint8_t* types, uint8_t* g, void* paint, int ours, const ApSrcBlock* b) {
    static const uint8_t head[4] = {0xF6, 0x41, 0x08, 0x10};
    const uint32_t type = *(const uint32_t*)(g + 4); if (type >= EFX_TYPES || !ApSrcAt(b, g, 0x210)) return 0;
    const uint8_t* const fn = *(const uint8_t* const*)(types - 0x28 + type * 0x170u);  // the table starts 0x28 before the colour getters
    const int32_t rel = *(const int32_t*)(g + 0x204); uint8_t* const step = rel ? ApSrcAt(b, g + rel + 0x204, 16) : 0;
    if (!fn || memcmp(fn, head, sizeof head) || !(g[8] & 0x10) || !step) return 0;
    if (!*(void* const*)(types + type * 0x170u)) return 0;
    if (ours) return 1;
    if (*(void**)(g + 0x180)) return 0;  // the game's own call of another kind
    if (!paint) return 1;
    uint64_t was, now; memcpy(&was, step + 8, 8);
    *(void* volatile*)(g + 0x180) = paint; ((void (*)(uint8_t*))fn)(g);
    memcpy(&now, step + 8, 8); if (now != was) return 1;
    *(void* volatile*)(g + 0x180) = 0; return 0;
}

// ---- one colour on the whole effect
typedef struct { const uint8_t* types; void* fade; void* paint; uint32_t c; } Efx;  // fade: the game's D14A0; paint(group, particle) has to call it, then EfxTint
static inline void EfxGroup(const Efx* x, uint8_t* g, int loose, const ApSrcBlock* b, ApSrc* s) {
    const uint32_t type = *(const uint32_t*)(g + 4); void* const has = *(void**)(g + 0x180); const int each = !loose && (has == x->fade || has == x->paint);
    if (each) *(void* volatile*)(g + 0x180) = x->paint;
    if (type >= EFX_TYPES || EfxIsList(g)) return;
    ++s->groups;
    if (ApSrcIsGpu(g) || type == 10 || type == 11) {
        uint32_t was = 0;
        if (!ApSrcCard(x->c, g, b, &was)) { ApSrcMiss(s, type); return; }
        if (!s->card && !s->light) s->was = was;
        if (type == 10) ++s->light; else ++s->card;
    } else if (each ? *(void* const*)(x->types + type * 0x170u) != 0 : loose && EfxLoose(x->types, g, x->paint, has == x->paint, b)) ++s->each;
    else ApSrcMiss(s, type);
}
static inline void EfxGroups(const Efx* x, uint8_t* list, int depth, const ApSrcBlock* b, ApSrc* s) {  // the walk of 4C9DE8
    const uint32_t n = *(const uint32_t*)(list + 0x220);
    for (uint32_t i = 0; i < n && i < 256; ++i) {
        uint8_t* const g = EfxRel(list + 0x230, i); EfxGroup(x, g, 0, b, s);
        if (depth < 8 && EfxIsList(g)) EfxGroups(x, g, depth + 1, b, s);
    }
}
// rec: the effect's record as 4CB2D4 gets it, after that function has run. s: what was found (each + card + light = parts in our colour).
static inline void EfxWalk(const Efx* x, const uint8_t* rec, ApSrc* s) {  // the walk of 4CB2D4
    const uint8_t* p = *(uint8_t* const*)rec; if (!p || !(p = *(uint8_t* const*)(p + 0x28)) || !(p = *(uint8_t* const*)(p + 0xA0))) return;
    const uint32_t parts = *(const uint32_t*)(p + 0xC8);
    for (uint32_t i = 0; i < parts && i < 64; ++i) {
        uint8_t* const* items = *(uint8_t** const*)(p + 0x148 + 0xF0u * i); const uint32_t n = *(const uint32_t*)(p + 0x150 + 0xF0u * i);
        for (uint32_t j = 0; j < n && j < 256; ++j) {
            if (*(const int32_t*)(items[j] + 0x80) != 1) continue;  // a model part, not particles
            uint8_t* const set = *(uint8_t**)(items[j] + 0x90); const uint32_t m = *(const uint32_t*)(set + 0x10); const int card = s->card + s->light;
            const ApSrcBlock b = {set, set + *(const uint32_t*)set};  // its first word = its size
            for (uint32_t k = 0; k < m && k < 256; ++k) {
                uint8_t* const g = EfxRel(set + 0x20, k);
                if (EfxIsList(g)) EfxGroups(x, g, 0, &b, s); else EfxGroup(x, g, 1, &b, s);
            }
            if (s->card + s->light > card) ApSrcFactories(&b);
        }
    }
}
#endif

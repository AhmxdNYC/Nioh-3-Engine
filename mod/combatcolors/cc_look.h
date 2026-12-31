// cc_look.h - how long an effect lasts, how big its parts are and how wide a slash is: written into the effect's own block, once, as it starts.
// Pure memory work, no game functions (tests/cc_look_test.c). The block and the ApSrc helpers: common/effect_source.h. What is in the block (read in the game's
// code and compute shaders, 3.00.02, and counted over its 5990 effect files):
//   size      a new particle is a copy of its group's sample particle (group+14), times the factors of the factory. The size is in the fields 33 .. 35
//             of the group's field map (group+20, 4 bytes each: where in the particle, -1 = it has none). Every curve that changes the size later
//             multiplies a copy of the created size, none writes a size of its own. So the sample is the one place. A light has its radius there.
//             Lists (type 3 / 8) are left out: their size is a factor for the parts inside, which would grow twice.
//   duration  the factory writes the life of each new particle (factory+44): a number, a number around another one, or one of these times a field of
//             the particle the list belongs to. Fade, colour and size run over age / life, so a longer life is the same picture, slower.
//             About 1 of 100 curves runs over seconds instead: that part stops changing at the game's own time.
//   ribbon    (types 4 .. 6, the band of a slash): width at sample +8C (type 4: field 33). It shows the last (points - 1) x step seconds of the way of the
//             blade: points = u16 at group+232, step = group+234. We make the step longer, so the band stays longer with as many points as
//             before. Its life is the time the blade draws it and stays the game's, also that of a list with a ribbon in it.
// How many particles there are at once: a group of the graphics card has a fixed number (group+C; a new one takes the place of the oldest), the ones the
// CPU moves come in pages of that size, and the game goes on without the particle when there is no page. We change neither number.
// The block is the copy of this one effect, no other effect and no file has our numbers. A hit does not read it: the hit boxes are rows of the move
// (docs/engineer/PLAY-AS-BOSS.md), chosen by the action and not by the effect.
#ifndef N3_CC_LOOK_H
#define N3_CC_LOOK_H
#include "../common/effect_source.h"
enum { CCLK_LASTS = 300, CCLK_SIZE_LO = 50, CCLK_SIZE_HI = 300, CCLK_FACTORIES = 512, CCLK_SEEN = 64, CCLK_LONG = 16, CCLK_LONG_MS = 600 };
typedef struct { int life, size, thick; } CcLook;  // percent; 100 = the game's own
typedef struct { uint8_t *set, *at; float now; } CcLookSeen;  // a block we changed: the first number of it, as we left it
typedef struct { const ApSrcBlock* b; CcLook k; uint8_t* done[CCLK_FACTORIES]; int n; uint8_t* at; float now; int life, size, band; } CcLookRun;

static int CcLookAny(const CcLook* k) { return k->life != 100 || k->size != 100 || k->thick != 100; }
static int CcLookIsList(const uint8_t* g) { const int t = ApSrcI(g + 4); return t == 3 || t == 8; }
static int CcLookIsBand(const uint8_t* g) { const int t = ApSrcI(g + 4); return t >= 4 && t <= 6; }
static int CcLookMul(CcLookRun* r, uint8_t* p, float by, float most) {  // 1 = done; a number that makes no sense stays
    if (!ApSrcAt(r->b, p, 4)) return 0;
    const float v = ApSrcF(p); if (!(v > 0.f && v < most) || by == 1.f) return 0;
    ApSrcSetF(p, v * by); if (!r->at) { r->at = p; r->now = ApSrcF(p); }
    return 1;
}
static uint8_t* CcLookItem(const ApSrcBlock* b, uint8_t* count, uint8_t* table, uint32_t i, uint32_t size) {  // entry i of a list of the block, 0 = no more
    const uint32_t n = ApSrcAt(b, count, 4) ? (uint32_t)ApSrcI(count) : 0; if (i >= n || n > 256) return 0;
    uint8_t* const list = ApSrcRel(b, table, 4 * n); return list ? ApSrcRel(b, list + 4 * i, size) : 0;
}
static int CcLookHasBand(const ApSrcBlock* b, uint8_t* g, int depth) {
    if (CcLookIsBand(g)) return 1;
    if (!CcLookIsList(g) || depth > 8) return 0;
    for (uint32_t i = 0; i < 256; ++i) { uint8_t* const c = CcLookItem(b, g + 0x220, g + 0x230, i, 0x240); if (c && CcLookHasBand(b, c, depth + 1)) return 1; }
    return 0;
}
// The life in a factory: kind, then its numbers. 0 = a number, 2 = a number and how far around it, 13 = times (1 = a field, which one, then the other factor).
// parent = where the particle around it has its life; follows = that life is already ours. 1 = this life is as long as we want it.
static int CcLookLife(CcLookRun* r, uint8_t* e, int parent, int follows, int depth) {
    if (!ApSrcAt(r->b, e, 16) || depth > 3) return 0;
    const float by = (float)r->k.life / 100.f; const int kind = ApSrcI(e);
    if (kind == 0) return CcLookMul(r, e + 4, by, 60.f);  // a minute and more: a part that stays until it is ended
    if (kind == 2) { if (!CcLookMul(r, e + 4, by, 60.f)) return 0; CcLookMul(r, e + 8, by, 60.f); return 1; }
    if (kind == 1) return follows && ApSrcI(e + 4) == parent;
    if (kind != 13 || ApSrcI(e + 4) != 1) return 0;
    return follows && ApSrcI(e + 8) == parent ? 1 : CcLookLife(r, e + 12, parent, follows, depth + 1);
}
static void CcLookFactories(CcLookRun* r, uint8_t* count, uint8_t* table, int parent, int follows, int depth) {
    for (uint32_t i = 0; i < 256; ++i) {
        uint8_t* const q = CcLookItem(r->b, count, table, i, 0x50); if (!q) { if (ApSrcAt(r->b, count, 4) && i < (uint32_t)ApSrcI(count)) continue; return; }
        int k = 0; while (k < r->n && r->done[k] != q) ++k;
        if (k < r->n || r->n == CCLK_FACTORIES) continue;
        r->done[r->n++] = q;
        uint8_t* const g = ApSrcRel(r->b, q + 0x20, 0x240); if (!g) continue;
        int ours = 0;
        if (!CcLookHasBand(r->b, g, 0)) { uint8_t* const e = ApSrcRel(r->b, q + 0x44, 0x1C); ours = e ? CcLookLife(r, e + 0xC, parent, follows, 0) : 0; r->life += ours; }
        if (CcLookIsList(g) && depth < 8) CcLookFactories(r, g + 0x21C, g + 0x22C, ApSrcI(g + 0x20 + 4 * 4), ours, depth + 1);
    }
}
static void CcLookGroup(CcLookRun* r, uint8_t* g, int depth) {
    if (CcLookIsList(g)) {
        for (uint32_t i = 0; i < 256 && depth < 8; ++i) { uint8_t* const c = CcLookItem(r->b, g + 0x220, g + 0x230, i, 0x240); if (c) CcLookGroup(r, c, depth + 1); else if (i >= (uint32_t)ApSrcI(g + 0x220)) break; }
        return;
    }
    uint8_t* const sample = ApSrcRel(r->b, g + 0x14, 0x40); if (!sample) return;
    const int band = CcLookIsBand(g), type = ApSrcI(g + 4);
    if (band && r->k.life != 100) {
        const float by = (float)r->k.life / 100.f; const uint32_t points = (uint32_t)ApSrcI(g + 0x230) >> 16;
        if (points > 1 && CcLookMul(r, g + 0x234, by, 60.f / (float)points)) { ++r->life; CcLookMul(r, g + 0x238, 1.f / by, 1e6f); }
    }
    const int pct = band ? r->k.thick : r->k.size; int was[3], n = 0; if (pct == 100) return;
    for (int f = 33; f < 36; ++f) {
        const int at = ApSrcI(g + 0x20 + 4 * f); int twice = 0;
        if (at <= 0 || at >= 0x1000 || (type == 6 && f != 34)) continue;  // type 6: 34 is the width
        for (int i = 0; i < n; ++i) twice |= was[i] == at;
        if (!twice && CcLookMul(r, sample + at, (float)pct / 100.f, 1e6f)) { was[n++] = at; if (band) ++r->band; else ++r->size; }
    }
}
// The game can set up a running effect once more (3.00.02: 10DA3F8 does it for the parts it starts again), with the block as it is or a fresh one.
static int CcLookDone(CcLookSeen* seen, const ApSrcBlock* b) {
    for (int i = 0; i < CCLK_SEEN; ++i) if (seen[i].set == b->lo && ApSrcAt(b, seen[i].at, 4) && ApSrcF(seen[i].at) == seen[i].now) return 1;
    return 0;
}
static int CcLookBlock(const CcLook* k, const ApSrcBlock* b, CcLookSeen* seen, uint32_t* next, CcLookRun* r) {  // 1 = something of it is ours now
    if (!CcLookAny(k) || !ApSrcAt(b, b->lo, 0x40) || CcLookDone(seen, b)) return 0;
    r->b = b; r->k = *k; r->n = 0; r->at = 0; r->now = 0.f; r->life = r->size = r->band = 0;
    if (k->life != 100) CcLookFactories(r, b->lo + 0xC, b->lo + 0x1C, 0, 0, 0);
    for (uint32_t i = 0; i < 256; ++i) { uint8_t* const g = CcLookItem(b, b->lo + 0x10, b->lo + 0x20, i, 0x240); if (g) CcLookGroup(r, g, 0); else if (i >= (uint32_t)ApSrcI(b->lo + 0x10)) break; }
    if (!r->at) return 0;
    CcLookSeen* const s = &seen[(*next)++ % CCLK_SEEN]; s->set = b->lo; s->at = r->at; s->now = r->now;
    return 1;
}
// At most CCLK_LONG longer effects at once, then the next ones are as long as the game's. until = the caller's, when each of them is over.
static int CcLookRoom(uint32_t* until, int pct, uint32_t now) {
    if (pct <= 100) return 1;
    for (int i = 0; i < CCLK_LONG; ++i) if (!until[i] || (int32_t)(now - until[i]) >= 0) { until[i] = (now + (uint32_t)(CCLK_LONG_MS * pct / 100)) | 1u; return 1; }
    return 0;
}
// After image: the game makes a copy every `every` seconds and takes it away after life + every. At most 12 stand at once, or as many as the game's own life gives.
static float CcLookCopies(float life, float every, int pct) {
    const float want = life * (float)pct / 100.f; if (pct == 100 || !(life > 0.f && life < 60.f)) return life;
    const float most = every > 0.f ? 12.f * every : want;
    return want <= life || want <= most ? want : most > life ? most : life;
}
#endif

// effect_source.h - where the parts of an effect get their colour, and our colour put there. Used by Combat Colors (ap_fx_game.h) and, through
// effect_paint.h, by the Trips tool for the Return object.
// An effect is a tree of particle groups. Three kinds are drawn, each takes its colour from another place (read in the game's code and in its
// compute shaders, 3.00.02):
//   per particle  the CPU moves it: colour bytes at particle+0x30, the place where the game's own recolour (D14A0) puts a colour. The game's own per-particle call at group+0x180
//                 runs last, so a painter there has the last word. The game sets that call only for groups inside a list (type 3 / 8); for a
//                 group outside of one we set it ourselves, through the type's own function (type table, slot 0: it switches the last step
//                 of the group to "with a call").
//   graphics card (group+8 bit 0x200, types 0 / 1 / 2 / 7): never touches particle bytes on the CPU. The whole block with all groups is copied to
//                 the graphics card every frame (9384C -> 93A2C) and is the EffectObjectBuffer of the shaders. The create shaders (3F77210,
//                 3F8E6C0, 3FA0000) write particle colour = the group's sample particle +0x30 (B, G, R, A) x a factor per channel from the block's factories; the update
//                 shaders (412FFF0, 41111D0, 4185810) write single channels anew from curves (kinds 7 and 8, target 48 B / 49 G / 50 R / 51 A).
//                 The vertex shaders read those bytes, nothing else writes them. So sample, factors and colour curves are what we change.
//   light         (type 10): a point light for each particle of another group. Create 3F9C4F0, update 40F55A0, read by the light shader
//                 3F71360: three floats R, G, B at 48 / 52 / 56, the same three sources. A curve of kind 3 is multiplied with a copy of the
//                 created colour (create step 15), so it follows the sample.
// Checked with the game's own files of the pulse effects (found by their groups, equal to the live ones byte by byte): 10500 = 2 card groups of
// sparks, the flash (card) and its light, 5 groups by the CPU; 10510 = the same and 17 by the CPU; 10490 = flash, light, 9 by the CPU; 10530 =
// 10 card groups. All colour sits in the samples there, all factors are 1.
// The block is the effect's own copy (item+0x90, copied from the file's data when the effect is made), so nothing else changes its look.
// Alpha stays everywhere: how the parts fade is the game's. Pure memory work, no game functions (combatcolors/tests/ap_fx_source_test.c).
#ifndef N3_AP_FX_SOURCE_H
#define N3_AP_FX_SOURCE_H
#include <stdint.h>
#include <string.h>
enum { APSRC_GPU = 0x200, APSRC_OPS = 64 };
typedef struct { uint16_t groups, each, card, light, missed; uint32_t missTypes, was; } ApSrc;  // was = the game's own colour, first card group
typedef struct { uint8_t *lo, *hi; } ApSrcBlock;  // the effect's block: nothing outside of it is read or written

static uint8_t* ApSrcAt(const ApSrcBlock* b, uint8_t* p, uint32_t n) { return p && p >= b->lo && p < b->hi && (size_t)(b->hi - p) >= n ? p : 0; }
static int32_t ApSrcI(const uint8_t* p) { int32_t v; memcpy(&v, p, 4); return v; }
static float ApSrcF(const uint8_t* p) { float v; memcpy(&v, p, 4); return v; }
static void ApSrcSetI(uint8_t* p, int32_t v) { memcpy(p, &v, 4); }
static void ApSrcSetF(uint8_t* p, float v) { memcpy(p, &v, 4); }
static uint8_t* ApSrcRel(const ApSrcBlock* b, uint8_t* slot, uint32_t n) {  // a field that holds the distance to its target, 0 = none
    if (!ApSrcAt(b, slot, 4) || !ApSrcI(slot)) return 0;
    return ApSrcAt(b, slot + ApSrcI(slot), n);
}
static int ApSrcIsGpu(const uint8_t* g) { return (ApSrcI(g + 8) & APSRC_GPU) != 0; }

// The factories make the new particles: a factor per channel at +92 R, +96 G, +100 B (kind at +12: 0 = the number at +16, 2 = random around it, 13 =
// taken from the source when +16 is 1, else 1). Ours keep their brightness and lose their hue.
static void ApSrcFactories(const ApSrcBlock* b) {
    uint8_t* const set = b->lo; if (!ApSrcAt(b, set, 0x40)) return;
    const uint32_t n = (uint32_t)ApSrcI(set + 0xC); if (!n || n > APSRC_OPS) return;
    uint8_t* const list = ApSrcRel(b, set + 0x1C, 4 * n); if (!list) return;
    for (uint32_t i = 0; i < n; ++i) {
        uint8_t* const fac = ApSrcRel(b, list + 4 * i, 0x6C); uint8_t* ch[3]; float top = 0.f; int have = 1, plain = 1, grey = 1;
        for (int k = 0; k < 3 && have; ++k) {
            if (!fac || !(ch[k] = ApSrcRel(b, fac + 92 + 4 * k, 0x20))) { have = 0; break; }
            const int kind = ApSrcI(ch[k] + 12); const float v = ApSrcF(ch[k] + 16);
            if (kind == 0 || kind == 2) { if (v > top) top = v; if (kind == 2 || v != ApSrcF(ch[0] + 16)) grey = 0; }
            else { plain = 0; if (kind == 13 && ApSrcI(ch[k] + 16) == 1) grey = 0; }
        }
        if (!have || (grey && (plain || (ApSrcI(ch[0] + 12) == ApSrcI(ch[1] + 12) && ApSrcI(ch[0] + 12) == ApSrcI(ch[2] + 12))))) continue;  // no hue in it
        if (!plain || !(top < 1e6f)) top = 1.f;
        for (int k = 0; k < 3; ++k) { ApSrcSetF(ch[k] + 16, top); ApSrcSetI(ch[k] + 12, 0); }
    }
}
// 1 = the light's field `copy` holds what its channel (48 + 4 * ch) was created with.
static int ApSrcCopied(const ApSrcBlock* b, uint8_t* g, int copy, int ch) {
    uint8_t* const list = ApSrcRel(b, g + 0x1C, 4); const uint32_t n = list ? (uint32_t)ApSrcI(list) : 0;
    if (!n || n > APSRC_OPS || !ApSrcAt(b, list, 4 + 4 * n)) return 0;
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t v = (uint32_t)ApSrcI(list + 4 + 4 * i), to = v >> 16;   // field map at +0x20: colour R G B = 36 .. 38, their copies 51 .. 53
        if ((v & 0xFFFF) == 15 && to == 51u + (uint32_t)ch) return ApSrcI(g + 0x20 + 4 * to) == copy && ApSrcI(g + 0x20 + 4 * (36 + ch)) == 48 + 4 * ch;
    }
    return 0;
}
// One group of the graphics card. c = 0: only look. 1 = every source of its colour is known (and ours now, with c), 0 = not; then nothing is changed.
static int ApSrcCard(uint32_t c, uint8_t* g, const ApSrcBlock* b, uint32_t* was) {
    const int type = ApSrcAt(b, g, 0x240) ? ApSrcI(g + 4) : -1, light = type == 10;
    if (!light && type != 0 && type != 1 && type != 2 && type != 7) return 0;
    uint8_t* const sample = ApSrcRel(b, g + 0x14, 0x40); if (!sample) return 0;
    // the three channels as R, G, B from here on
    static const uint8_t kByte[3] = {2, 1, 0};
    float base[3], top = 0.f; uint8_t *op[3] = {0, 0, 0}; int many = 0, n = 0;
    for (int i = 0; i < 3; ++i) {
        base[i] = light ? ApSrcF(sample + 0x30 + 4 * i) : (float)sample[0x30 + kByte[i]] / 255.f;
        if (!(base[i] >= 0.f && base[i] < 1e6f)) base[i] = 0.f;
        if (base[i] > top) top = base[i];
    }
    // the curves that write the colour while the particle lives
    const uint32_t nAt = light ? 0x204 : 0x208, count = (uint32_t)ApSrcI(g + nAt), src = light ? 4 : 20, field = light ? 16 : 32, shape = light ? 36 : 52, par = light ? 48 : 64;
    if (count > APSRC_OPS) return 0;
    uint8_t* const list = count ? ApSrcRel(b, g + nAt + 4, 4 * count) : 0; if (count && !list) return 0;
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t* const o = ApSrcRel(b, list + 4 * i, 12); if (!o) return 0;
        const int kind = ApSrcI(o + 4), to = ApSrcI(o + 8), curve = light ? (kind >= 0 && kind <= 3) || (kind >= 9 && kind <= 12) || kind == 29 : kind == 7 || kind == 8;
        int ch = light ? (to == 48 ? 0 : to == 52 ? 1 : to == 56 ? 2 : -1) : (to >= 48 && to <= 50 ? 50 - to : -1);
        if (ch < 0 || (!light && !curve)) continue;  // no colour (for the card's sprites only 7 and 8 write bytes)
        if (!curve || !ApSrcAt(b, o, par + 16)) return 0;
        if (op[ch]) many = 1;
        op[ch] = o; ++n;
    }
    // three straight curves over the same time: their brightness goes on, in our colour. Anything else becomes our colour at full brightness.
    int straight = n == 3 && !many, follow = straight && light;
    for (int i = 0; i < 3 && follow; ++i)
        follow = ApSrcI(op[i] + 4) == 3 && ApSrcAt(b, op[i], par + 32) && ApSrcI(op[i] + shape) == ApSrcI(op[0] + shape) && !memcmp(op[i] + par, op[0] + par, 32) && ApSrcCopied(b, g, ApSrcI(op[i] + 24), i);
    for (int i = 0; i < 3 && straight; ++i)
        straight = ApSrcI(op[i] + shape) == 0 && ApSrcI(op[i] + src) == 0 && ApSrcI(op[i] + field) == ApSrcI(op[0] + field) && !memcmp(op[i] + par, op[0] + par, 8);
    float from = 0.f, to = 0.f;
    if (straight) for (int i = 0; i < 3; ++i) {
        const float z = ApSrcF(op[i] + par + 8), w = ApSrcF(op[i] + par + 12);
        if (z > from) from = z;
        if (z + w > to) to = z + w;
    }
    if (was) *was = (uint32_t)((base[0] > 1.f ? 1.f : base[0]) * 255.f + .5f) << 16 | (uint32_t)((base[1] > 1.f ? 1.f : base[1]) * 255.f + .5f) << 8 | (uint32_t)((base[2] > 1.f ? 1.f : base[2]) * 255.f + .5f);
    if (!c) return 1;
    const float lim = (float)(c >> 24 & 127) / 100.f, tint[3] = {(float)(c >> 16 & 255) / 255.f, (float)(c >> 8 & 255) / 255.f, (float)(c & 255) / 255.f};
    const int cap = !light || lim < 1.f;  // a light may be brighter than 1, unless the player set a limit
    if (n && !straight && !follow && !(light && top > 0.f)) top = 1.f;
    if (cap && top > lim) top = lim;
    if (cap && from > lim) from = lim;
    if (cap && to > lim) to = lim;
    for (int i = 0; i < 3; ++i) {
        const float v = tint[i] * top;
        if (light) ApSrcSetF(sample + 0x30 + 4 * i, v); else sample[0x30 + kByte[i]] = (uint8_t)(v * 255.f + .5f);
    }
    for (uint32_t i = 0; i < count && !follow; ++i) {
        uint8_t* const o = ApSrcRel(b, list + 4 * i, 12); int ch = -1; const int t = ApSrcI(o + 8), kind = ApSrcI(o + 4);
        if (light) ch = t == 48 ? 0 : t == 52 ? 1 : t == 56 ? 2 : -1; else if ((kind == 7 || kind == 8) && t >= 48 && t <= 50) ch = 50 - t;
        if (ch < 0) continue;
        if (straight) { ApSrcSetF(o + par + 8, tint[ch] * from); ApSrcSetF(o + par + 12, tint[ch] * (to - from)); continue; }
        // the straight curve x * b + a -> 0 .. 1 -> * w + z, with a = b = w = 0 always z
        ApSrcSetF(o + par, 0.f); ApSrcSetF(o + par + 4, 0.f); ApSrcSetF(o + par + 8, tint[ch] * top); ApSrcSetF(o + par + 12, 0.f);
        ApSrcSetI(o + shape, 0); ApSrcSetI(o + src, 0);
    }
    return 1;
}
static void ApSrcMiss(ApSrc* s, uint32_t type) { ++s->missed; s->missTypes |= 1u << (type & 31); }
#endif

// trips_gate_calc.h - who has the Return object (trips_abi.h version 14). Pure: tests/trips_gate_test.c.
// A mod holds it while its fight's end is up and repeats that; one that is switched off stops and lets go by itself. The first holder has it,
// a later one takes over when the first is gone.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "../../shared/abi/trips_abi.h"
#include "../../common/color_calc.h"

enum { TG_HOLDERS = 6, TG_HOLD_MS = 3000, TG_USED_MS = 3000, TG_REOPEN_MS = 1500, TG_END_SHOW_MS = 4000 };
#define TG_NEAR_U 600.0f        // a box that opens this near the object is the object's
#define TG_OTHER_ARENA_U 3000.0f

#define TG_BLUE "7FD4FF"  // the glow of an object that we placed (trips_gate_color.h)
// "RRGGBB", with # or 0x in front if you like -> a colour word (color_calc.h). 0, black, empty or anything else = 0, the game's own colour
static inline uint32_t TgColorWord(const char* s) {
    uint32_t v = 0, top = 0; int n = 0;
    while (*s == ' ' || *s == '\t') ++s;
    if (*s == '#') ++s; else if (s[0] == '0' && (s[1] | 32) == 'x') s += 2;
    for (; n < 7; ++s, ++n) {
        const int c = *s | 32, d = *s >= '0' && *s <= '9' ? *s - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0) break;
        v = v << 4 | (uint32_t)d;
    }
    if (n != 6 || (*s && *s != ' ' && *s != '\t' && *s != ';')) return 0;
    for (int i = 0; i < 24; i += 8) if ((v >> i & 255) > top) top = v >> i & 255;
    if (!top) return 0;
    uint32_t w = COLOR_ON | ((top * 100 + 127) / 255 ? (top * 100 + 127) / 255 : 1) << 24;
    for (int i = 0; i < 24; i += 8) w |= ((v >> i & 255) * 255 + top / 2) / top << i;
    return w;
}
// The colour for a part that takes light away from the scene (it is drawn by subtraction): what has to go so that the picked colour stays. The screen
// adds and subtracts light, not the numbers of a colour, so this counts in light (number ^ 2.2). A grey pick takes all three alike.
static inline uint32_t TgTakeAway(uint32_t word) {
    float d[3], top = 0.f; uint32_t w = word & 0xFF000000u;
    for (int i = 0; i < 3; ++i) { d[i] = 1.f - powf((float)(word >> (8 * i) & 255) / 255.f, 2.2f); if (d[i] > top) top = d[i]; }
    for (int i = 0; i < 3; ++i) w |= (top > 0.001f ? (uint32_t)(powf(d[i] / top, 1.f / 2.2f) * 255.f + .5f) : 255u) << (8 * i);
    return word ? w : 0;
}
// Pictures with a colour of their own (a rainbow, a golden glow, brown moths): times our colour they are green or brown. Such a part gets a grey picture
// of the same effect. The numbers are places in the effect's own list of pictures and mean something only in an effect that is built as we know it, so
// uses has to fit: bit n = a part of it draws picture n. What has a fifth picture of its own (0x2F) gets one that has it too (0x1E, wisps of smoke).
typedef struct { uint32_t id; uint64_t uses; struct { uint8_t from, to; } swap[3]; } TgPics;
#define TG_PIC(n) (1ull << (n))
static const TgPics k_tgPics = {65952, TG_PIC(0) | TG_PIC(5) | TG_PIC(9) | TG_PIC(0xD) | TG_PIC(0x11) | TG_PIC(0x15) | TG_PIC(0x19) | TG_PIC(0x1E) | TG_PIC(0x23) | TG_PIC(0x27) | TG_PIC(0x2B) | TG_PIC(0x2F),
    {{0x15, 9}, {5, 9}, {0x2F, 0x1E}}};
static inline int TgGrey(uint32_t pic) {  // the grey picture for that one, -1 = it is grey
    for (int i = 0; i < 3; ++i) if (k_tgPics.swap[i].from == pic) return k_tgPics.swap[i].to;
    return -1;
}
typedef struct { N3GateReq r; uint32_t at, seq, used; } TgHolder;  // at: the last call, 0 = free; used: when the player used it, 0 = no
typedef struct { TgHolder h[TG_HOLDERS]; uint32_t seq; } TgHolders;

static inline uint32_t TgStamp(uint32_t now) { return now ? now : 1; }
static inline int TgLive(const TgHolder* h, uint32_t now) { return h->at && now - h->at < TG_HOLD_MS; }
static inline int TgFind(const TgHolders* t, const char* owner) {
    if (!owner || !*owner) return -1;
    for (int i = 0; i < TG_HOLDERS; ++i) if (t->h[i].at && !strncmp(t->h[i].r.owner, owner, sizeof t->h[i].r.owner - 1)) return i;
    return -1;
}
// the first live holder with that flag, -1 = nobody
static inline int TgFirst(const TgHolders* t, uint32_t now, uint32_t flag) {
    int b = -1;
    for (int i = 0; i < TG_HOLDERS; ++i)
        if (TgLive(&t->h[i], now) && (t->h[i].r.flags & flag) && (b < 0 || (int32_t)(t->h[i].seq - t->h[b].seq) < 0)) b = i;
    return b;
}
// 1 = this owner has what it asks for; 0 = a bad request, or another mod has it (this one waits its turn)
static inline int TgHold(TgHolders* t, const N3GateReq* r, uint32_t now) {
    if (!r || r->size < sizeof *r || !r->owner[0] || !(r->flags & (N3GATE_F_OBJECT | N3GATE_F_MISSION))) return 0;
    int i = TgFind(t, r->owner);
    // a hold that lapsed, or that wants the other thing now, queues again
    const int fresh = i < 0 || !TgLive(&t->h[i], now) || ((t->h[i].r.flags ^ r->flags) & (N3GATE_F_OBJECT | N3GATE_F_MISSION));
    for (int k = 0; i < 0 && k < TG_HOLDERS; ++k) if (!TgLive(&t->h[k], now)) i = k;
    if (i < 0) return 0;
    TgHolder* h = &t->h[i];
    if (fresh) { h->seq = ++t->seq; h->used = 0; }
    h->r = *r; h->r.owner[sizeof h->r.owner - 1] = 0; h->r.page[sizeof h->r.page - 1] = 0;
    h->at = TgStamp(now);
    return TgFirst(t, now, r->flags & (N3GATE_F_OBJECT | N3GATE_F_MISSION)) == i;
}
static inline int TgDrop(TgHolders* t, const char* owner) {
    const int i = TgFind(t, owner);
    if (i < 0) return 0;
    memset(&t->h[i], 0, sizeof t->h[i]);
    return 1;
}
static inline void TgUsedSet(TgHolders* t, const char* owner, int on, uint32_t now) { const int i = TgFind(t, owner); if (i >= 0) t->h[i].used = on ? TgStamp(now) : 0; }
static inline int TgUsedTake(TgHolders* t, const char* owner, uint32_t now) {
    const int i = TgFind(t, owner);
    if (i < 0 || !t->h[i].used) return 0;
    const int ok = now - t->h[i].used < TG_USED_MS;
    t->h[i].used = 0;
    return ok;
}
// ---- may it be in the world? Not while an enemy is, and only a moment after the last one is gone
#define TG_FOE_U 3000.0f        // an enemy this near the object is in its arena
#define TG_FOE_UP 800.0f
enum { TG_CLEAR_MS = 2500, TG_DYING_MS = 8000, TG_AGAIN_MS = 20000 };
typedef struct { uint32_t tLook, tFoe, tAgain; int gap; } TgFoe;  // tFoe: the last look with an enemy; tAgain: Fight again was asked for, its enemy is not there yet; 0 = no
typedef struct { int live, dying, fight, again; } TgFoeIn;        // live: enemies (-1 = the list cannot be read); dying: bodies; fight: a fight is known to run (its boss
                                                                  // may be hidden or between two forms); again: Fight again was pressed
static inline int TgFoeStep(TgFoe* f, const TgFoeIn* in, uint32_t now) {  // 1 = it may stand
    const int foe = in->live > 0 || in->fight;  // an unreadable list alone never hides it: nobody is stuck
    if (!f->tLook || now - f->tLook > 1000) f->tFoe = TgStamp(now);  // nobody looked for a while: from now on
    f->tLook = TgStamp(now);
    if (in->again) { f->tAgain = TgStamp(now); f->gap = 0; }
    if (foe) { f->tFoe = TgStamp(now); if (f->gap) f->tAgain = 0; return 0; }
    f->gap = 1;
    if (f->tAgain && now - f->tAgain < TG_AGAIN_MS) return 0;
    f->tAgain = 0;
    return now - f->tFoe >= (in->dying ? TG_DYING_MS : TG_CLEAR_MS);
}
static inline float TgFlat(const float* a, const float* b) { const float x = a[0] - b[0], z = a[2] - b[2]; return sqrtf(x * x + z * z); }

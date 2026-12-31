// seen.h - what each enemy has seen you do (user 2026-12-31 09:57: "There should not be a shared memory"). Until then there was one memory for everybody: a group you had just met knew the art you had used on the last one. Now every enemy
// has his own: he remembers a use of a martial art, or a weapon attack, only if he was within ObserveCm ([ReadPunish]) and knew about you when it began. Who asks: area_tick.h, readpunish.h, spin_punish.h, axe_loop.h.
// An art and its variants (II, Fire ..) are one key where they clear a group or have an answer of their own; one use of it is all its acts, and its time is the END of it. Gone with him, at a load, and with the overhaul off.
// Moves that are not the game's own (user 2026-12-31 11:15; put into the player's move table by another mod, if one is there): SeAdded. Each act is a key, an ordinary martial art, whatever they are: read after three uses. Told by the act's
// number alone, so without such a mod nothing here ever happens. An art that clears a group and never gets to its first hit was not used: SeDrop, the seven seconds do not start anew.
// Pure part: tests/ai/seen_test.c. In the game: seen_tick.h.
#pragma once
#include <stdint.h>
#include <string.h>
#include "deflect_read.h"
#include "area_punish.h"
enum { SE_N = 48, SE_H = 12, SE_SPIN = 0x30000, SE_TORNADO, SE_MAD, SE_WINDMILL, SE_ADDED = 254 /* GcAct.area of such a move */, SE_GAP = 50 /* ms without a sign of the art before it is over */ };
typedef struct { uint64_t c, last; uint32_t h, rd; int w; struct { uint32_t key, use; uint64_t t; } e[SE_H]; DrHist hit; } SeMan;   // rd: the attack he has read (readpunish.h); hit: weapon attacks
static uint32_t SeOwn(uint32_t skill) { switch (skill & 0xFFFFu) { case 0xAC06: return SE_SPIN; case 0xDD8A: return SE_TORNADO; case 0xCE12: case 0x809B: case 0xD789: return SE_MAD; case 0x9EDC: case 0xD72B: case 0x1A2B: return SE_WINDMILL; } return 0; }
// the numbers of the game's own acts above the weapons' last one (64B1), from all its move files; between them there are none. 6590 to 6A18 are three enemies only
static int SeAdded(uint32_t act) { static const uint16_t own[][2] = {{0x6D60, 0x6E00}, {0x7139, 0x719F}, {0x733B, 0x733F}, {0x752F, 0x767C}, {0x7724, 0x7789}, {0x77EC, 0x77EE}, {0x7918, 0x7DD1}};
    if (act < 0x64B2 || act > 0x7EFF) return 0; for (int i = 0; i < (int)(sizeof own / sizeof own[0]); ++i) if (act >= own[i][0] && act <= own[i][1]) return 0; return 1; }
static uint32_t SeKey(const GcAct* a) { return a->area == SE_ADDED ? 0x40000u | a->act : a->area == GC_OWN ? SeOwn(a->skill) : a->area ? 0x20000u | a->area : 0x10000u | a->skill; }
// his page. A pointer alone is not him: the game gives the place to somebody else, with another handle. make: a new one if he has none, in place of whoever was seen longest ago
static SeMan* SeOf(SeMan* m, uint64_t c, uint32_t h, uint64_t now, int make) {
    int old = 0; for (int i = 0; i < SE_N; ++i) { if (m[i].c == c && m[i].h == h) { if (make) m[i].last = now; return &m[i]; } if (m[i].c == c || (m[old].c != c && m[i].last < m[old].last)) old = i; }
    if (!make || !c) return 0; memset(&m[old], 0, sizeof m[old]); m[old].c = c; m[old].h = h; m[old].last = now; return &m[old]; }
static void SeNote(SeMan* m, uint32_t key, uint32_t use, uint64_t now) { const int i = m->w++ % SE_H; m->e[i].key = key; m->e[i].use = use; m->e[i].t = now; }
static int SeSaw(const SeMan* m, uint32_t use) { for (int i = 0; m && i < SE_H; ++i) if (m->e[i].use == use && m->e[i].t) return 1; return 0; }   // this very use, from its beginning
// how often he has seen it before this use, within win ms
static int SeCount(const SeMan* m, uint32_t key, uint32_t use, uint64_t now, int win) { int n = 0; for (int i = 0; m && i < SE_H; ++i) n += m->e[i].t && m->e[i].key == key && m->e[i].use != use && now - m->e[i].t < (uint64_t)win; return n; }
static void SeEnd(SeMan* m, uint32_t use, uint64_t now) { for (int k = 0; k < SE_N; ++k) for (int i = 0; i < SE_H; ++i) if (m[k].e[i].t && m[k].e[i].use == use) m[k].e[i].t = now; }
static void SeDrop(SeMan* m, uint32_t use) { for (int k = 0; k < SE_N; ++k) for (int i = 0; i < SE_H; ++i) if (m[k].e[i].use == use) m[k].e[i].t = 0; }   // it was no use after all
// is this act the beginning of a use? The first act again, from its start = the next one; any other act that starts anew is a loop
typedef struct { uint32_t key, act0, act, use; float was; int on, crowd, out; float first; uint64_t t0, seen; } SeUse;   // out: its first hit has come
static int SeNext(SeUse* u, uint32_t key, uint32_t act, float fr, uint64_t now) {
    const int back = act == u->act && fr + 5.0f < u->was, neu = !u->on || key != u->key || (act == u->act0 && (back || act != u->act));
    if (neu) { u->on = 1; u->key = key; u->act0 = act; ++u->use; u->t0 = now; u->crowd = 0; u->out = 0; } if (neu || act != u->act || back) u->first = fr; u->act = act; u->was = fr; u->seen = now; return neu; }
static void SeHit(SeUse* u, const GcAct* a, float fr) { if (a->first != GC_NOHIT && GcFrame(a, u->first, fr) >= (float)a->first) u->out = 1; }
static int SeStopped(const SeUse* u) { return !u->out && (u->key >> 16) == 2; }

// base_sections.h - [Pursuit] BaseSection: an enemy base wakes one section at a time (user 2026-12-30 22:59: "the entire base of 21 aggros as soon as we enter. This is a bit silly. Only the closest 6 or so"; 23:22: "2" = section by section).
// Nothing in the game or in the mod ever alarmed a whole base: every noise of a fight reaches the next ones, and with ours in it a yard has twice as many ears. So now the first who notices you and those nearest to him are a section, at most
// one of our human bosses in it, and they come one after the other. The others of the base are not called: they do not hear the fight (base_tick.h) unless you are right beside them. Their eyes are their own all the time (user 2026-12-31 08:02:
// "if the player runs further into base where he crossed vision cones, the others should still aggro as expected"): whoever sees you or is hit joins, whatever the number. Is one man left, or does nobody know about you any more, the section
// is over, everybody hears again, and the next section is the one round whoever has noticed you then.
// Pure part: tests/ai/base_sections_test.c. Nobody who has noticed you is ever held back or made to forget you.
#pragma once
#include <stdint.h>
#include <math.h>
#define SN_N 64
#define SN_NEAR 2200.0f     // cm: as far from the first one a man of his section may stand
#define SN_HIGH 450.0f      // another floor is another section
#define SN_WAKE 2500.0f     // this near to you a man of the section is told about you
#define SN_BESIDE 1000.0f   // this near to you everybody hears you, called or not (5 m until 2027-01-01; a fight within 10 m wakes him at once: pursuit.h PqBeside)
typedef struct { uint32_t h; float x, y, z, d; uint8_t aware, boss; } SnMan;   // one living enemy of the base; d: cm to you
typedef struct { uint32_t m[SN_N], no[SN_N]; int n, size, formed; uint64_t t0, last, quiet, thin; } SnState;   // m: the section; no: whom the game did not take
static int SnIn(const SnState* s, uint32_t h) { for (int i = 0; i < s->n; ++i) if (s->m[i] == h) return 1; return 0; }
static void SnEnd(SnState* s) { s->n = s->size = 0; s->quiet = s->thin = 0; }
static void SnPut(SnState* s, uint32_t h) { if (s->n < SN_N && !SnIn(s, h)) s->m[s->n++] = h; }
// a new section round e[f]: he and the nearest to him, up to most in all. Whoever has noticed you already belongs to it whatever the number
static void SnForm(SnState* s, const SnMan* e, int n, int f, int most, uint64_t now) {
    SnEnd(s); s->t0 = s->last = now; SnPut(s, e[f].h); int boss = e[f].boss; for (int i = 0; i < n; ++i) if (e[i].aware && i != f) { SnPut(s, e[i].h); boss |= e[i].boss; }
    while (s->n < most) { int b = -1; float bd = SN_NEAR; for (int i = 0; i < n; ++i) { if (SnIn(s, e[i].h) || (e[i].boss && boss) || fabsf(e[i].y - e[f].y) > SN_HIGH) continue; const float d = hypotf(e[i].x - e[f].x, e[i].z - e[f].z); if (d < bd) { bd = d; b = i; } } if (b < 0) break; SnPut(s, e[b].h); boss |= e[b].boss; }
    s->size = s->n; ++s->formed; }
enum { SN_NONE = 0, SN_NEW = 1, SN_THIN = 2, SN_QUIET = 3 };   // what happened: a section began; it is over: one man left, nobody knows about you
static int SnStep(SnState* s, const SnMan* e, int n, int most, uint64_t now) {
    if (s->n) { int live = 0, know = 0, rest = 0; for (int i = 0; i < n; ++i) { if (e[i].aware) SnPut(s, e[i].h); if (SnIn(s, e[i].h)) { ++live; know += e[i].aware; } else ++rest; }
        if (know) s->quiet = 0; else if (!s->quiet) s->quiet = now; if (live > (s->size > 2) || !rest) s->thin = 0; else if (!s->thin) s->thin = now;   // one or two at a gate are a section too: until both are dead
        if (s->quiet && now - s->quiet > 6000) { SnEnd(s); return SN_QUIET; } if (s->thin && now - s->thin > 1500) { SnEnd(s); return SN_THIN; } return SN_NONE; }
    int f = -1; for (int i = 0; i < n; ++i) if (e[i].aware && (f < 0 || e[i].d < e[f].d)) f = i; if (f < 0) return SN_NONE; SnForm(s, e, n, f, most, now); return SN_NEW; }
// who of the section is told about you now, as long as fewer than most know about you (those who saw you themselves count): the nearest to you who does not know yet, a boss after the men, one every 0.8 s, the first after a second. -1 = nobody
static int SnNext(const SnState* s, const SnMan* e, int n, int most, uint64_t now) {
    if (!s->n || now - s->t0 < 1000 || now - s->last < 800) return -1; int b = -1, know = 0; for (int i = 0; i < n; ++i) know += e[i].aware; if (!know || know >= most) return -1;   // nobody knows any more: nobody is called either
    for (int i = 0; i < n; ++i) { if (e[i].aware || e[i].d > SN_WAKE || !SnIn(s, e[i].h)) continue; int no = 0; for (int k = 0; k < SN_N; ++k) no |= s->no[k] == e[i].h; if (no) continue; if (b < 0 || e[i].boss < e[b].boss || (e[i].boss == e[b].boss && e[i].d < e[b].d)) b = i; } return b; }
static int SnPost(const SnState* s, uint32_t h, int aware, float d) { return s->n && !aware && !SnIn(s, h) && d > SN_BESIDE; }   // he stays at his post: he does not hear the fight
static float SnFirst(const SnState* s, const SnMan* e, int n) { for (int i = 0; i < n; ++i) if (s->n && e[i].h == s->m[0]) return e[i].d; return 0; }
static void SnRefused(SnState* s, uint32_t h) { s->no[h % SN_N] = h; }

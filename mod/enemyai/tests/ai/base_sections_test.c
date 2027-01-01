// base_sections_test.c - a base comes one section at a time (ai/base_sections.h): who belongs to it, who is told when, when it is over; never is somebody who knows about you asleep. The base is the one of 21 in the Warring States (area 22093):
// eleven of the game's, ten of ours beside them, two of those bosses.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../ai/base_sections.h"
static int fails;
#define CK(c) do { if (!(c)) { if (++fails < 20) printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static const float nat[11][3] = {{276255, 10859, 227758}, {275737, 10853, 228172}, {276214, 10856, 228899}, {274572, 10855, 228019}, {274097, 10850, 229858}, {273992, 10842, 228724}, {276774, 10892, 229617}, {276084, 11500, 229801}, {275219, 10872, 229771}, {277426, 10835, 226234}, {278040, 10859, 227301}};
static SnMan E_[SN_N]; static int N_; static float you[3];
static void Base(unsigned seed) { srand(seed); N_ = 0; memset(E_, 0, sizeof E_); for (int i = 0; i < 21; ++i) { SnMan* q = &E_[N_++]; const float* p = nat[i < 11 ? i : rand() % 11]; q->h = 1000 + (uint32_t)i; q->x = p[0]; q->y = p[1]; q->z = p[2]; if (i >= 11) { q->x += (float)(rand() % 1600 - 800); q->z += (float)(rand() % 1600 - 800); q->boss = i >= 19; } } }
static void At(float x, float y, float z) { you[0] = x; you[1] = y; you[2] = z; for (int i = 0; i < N_; ++i) E_[i].d = hypotf(E_[i].x - x, E_[i].z - z); }
static int Idx(uint32_t h) { for (int i = 0; i < N_; ++i) if (E_[i].h == h) return i; return -1; }
static void Kill(uint32_t h) { const int i = Idx(h); if (i >= 0) E_[i] = E_[--N_]; }
int main(void) {
    int most = 0, secs = 0, alone = 0, first = 0; for (unsigned seed = 1; seed <= 300; ++seed) {
        SnState s; memset(&s, 0, sizeof s); Base(seed); At(278643, 10347, 223334); uint64_t t = 100000; for (int i = 0; i < 20; ++i, t += 250) CK(SnStep(&s, E_, N_, 6, t) == SN_NONE && !s.n && SnNext(&s, E_, N_, 6, t) < 0);   // nobody knows: nothing happens, everybody has his senses
        At(275632, 10848, 226113); int f = 0; for (int i = 1; i < N_; ++i) if (E_[i].d < E_[f].d) f = i; E_[f].aware = 1; CK(SnStep(&s, E_, N_, 6, t) == SN_NEW && SnIn(&s, E_[f].h)); int boss = 0; for (int i = 0; i < N_; ++i) boss += SnIn(&s, E_[i].h) && E_[i].boss; CK(s.n >= 1 && s.n <= 6 && boss <= 1); first += s.n;
        for (int i = 0; i < N_; ++i) if (SnIn(&s, E_[i].h)) for (int k = 0; k < N_; ++k) if (!SnIn(&s, E_[k].h) && !E_[k].boss && fabsf(E_[k].y - E_[f].y) <= SN_HIGH && !E_[i].boss) CK(hypotf(E_[k].x - E_[f].x, E_[k].z - E_[f].z) >= hypotf(E_[i].x - E_[f].x, E_[i].z - E_[f].z));   // the nearest to the first one
        // the whole base: they are told one after the other, you kill one every 5 s
        uint64_t told = 0, kill = t + 5000; int guard = 0; while (N_ && ++guard < 4000) { t += 250; const int r = SnStep(&s, E_, N_, 6, t); secs += r == SN_NEW; int know = 0; for (int i = 0; i < N_; ++i) { know += E_[i].aware; if (E_[i].aware) CK(!SnPost(&s, E_[i].h, 1, E_[i].d)); else if (s.n) CK(SnPost(&s, E_[i].h, 0, E_[i].d) == (!SnIn(&s, E_[i].h) && E_[i].d > SN_BESIDE)); } CK(know <= 7); if (know > most) most = know;
            const int w = SnNext(&s, E_, N_, 6, t); if (w >= 0) { CK(!E_[w].aware && E_[w].d <= SN_WAKE && (!told || t - told >= 750) && SnIn(&s, E_[w].h)); E_[w].aware = 1; s.last = told = t; }
            if (!s.n && !know) { int b = 0; for (int i = 1; i < N_; ++i) if (E_[i].d < E_[b].d) b = i; At(E_[b].x + 300, E_[b].y, E_[b].z); E_[b].aware = 1; ++alone; }   // the next one notices you when you walk on
            if (t >= kill) { int b = -1; for (int i = 0; i < N_; ++i) if (E_[i].aware && (b < 0 || E_[i].d < E_[b].d)) b = i; if (b >= 0) { Kill(E_[b].h); kill = t + 5000; for (int i = 0; i < N_; ++i) E_[i].d = hypotf(E_[i].x - you[0], E_[i].z - you[2]); } } }
        CK(!N_); }
    // somebody of the others is hit: he alone comes with them. The last man left: the section is over, and he brings the next one. Nobody knows any more: over, too
    { SnState s; memset(&s, 0, sizeof s); Base(7); At(275632, 10848, 226113); E_[0].aware = 1; CK(SnStep(&s, E_, N_, 6, 1000) == SN_NEW); const int n0 = s.n; CK(n0 == 6); int o = -1; for (int i = 0; i < N_; ++i) if (!SnIn(&s, E_[i].h)) o = i; CK(o >= 0 && SnPost(&s, E_[o].h, 0, 1100) && !SnPost(&s, E_[o].h, 0, 900)); E_[o].aware = 1; CK(SnStep(&s, E_, N_, 6, 1250) == SN_NONE && s.n == n0 + 1 && !SnPost(&s, E_[o].h, 1, 900));
      uint32_t m[SN_N]; const int k = s.n; memcpy(m, s.m, sizeof m); for (int i = 1; i < k; ++i) Kill(m[i]); CK(SnStep(&s, E_, N_, 6, 1500) == SN_NONE && s.n); CK(SnStep(&s, E_, N_, 6, 3100) == SN_THIN && !s.n); CK(Idx(m[0]) >= 0); CK(SnStep(&s, E_, N_, 6, 3350) == SN_NEW && s.formed == 2 && SnIn(&s, m[0]));
      for (int i = 0; i < N_; ++i) E_[i].aware = 0; CK(SnStep(&s, E_, N_, 6, 4000) == SN_NONE && s.n); CK(SnStep(&s, E_, N_, 6, 9000) == SN_NONE); CK(SnStep(&s, E_, N_, 6, 10100) == SN_QUIET && !s.n); }
    // the game does not take somebody (a mount): asked once, the turn goes on
    { SnState s; memset(&s, 0, sizeof s); Base(3); At(275632, 10848, 226113); E_[0].aware = 1; SnStep(&s, E_, N_, 6, 1000); const int a = SnNext(&s, E_, N_, 6, 2500); CK(a >= 0); if (a >= 0) { SnRefused(&s, E_[a].h); const int b = SnNext(&s, E_, N_, 6, 2500); CK(b != a); } }
    // you run on into the base, into the sight of eight others: all of them join, whatever the number, nobody of them is held back, and nobody else is called on top of them
    { SnState s; memset(&s, 0, sizeof s); Base(11); At(275632, 10848, 226113); E_[0].aware = 1; CK(SnStep(&s, E_, N_, 6, 1000) == SN_NEW); int k = 0; for (int i = 0; i < N_ && k < 8; ++i) if (!SnIn(&s, E_[i].h)) { E_[i].aware = 1; ++k; } CK(k == 8 && SnStep(&s, E_, N_, 6, 1250) == SN_NONE && s.n == 14); for (int i = 0; i < N_; ++i) if (E_[i].aware) CK(SnIn(&s, E_[i].h) && !SnPost(&s, E_[i].h, 1, 2000));
      CK(SnNext(&s, E_, N_, 6, 9000) < 0); for (int i = N_ - 1; i > 0; --i) if (E_[i].aware) Kill(E_[i].h); CK(SnNext(&s, E_, N_, 6, 9000) >= 0); E_[0].aware = 0; CK(SnNext(&s, E_, N_, 6, 9000) < 0); }   /* they lost you: nobody is sent after you */
    printf("base_sections_test: 300 bases of 21, at most %d know about you at once, %.1f sections a base, the first one %.1f men, %d failed\n", most, secs / 300.0 + 1, first / 300.0, fails); return fails != 0; }

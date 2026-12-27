// ledge.h - [Ledge]: enemies get over ledges (user 2026-12-24: "Even a small ledge can cause an ai to bug out and look like they're just stuck for a bit or pace back and forth").
// What the game does (walk function 15B540, FINDINGS "How enemies walk"): both of you on the walkable map = he follows its path, often a long way round a step he could jump. One of you off it (a
// ledge, a rock) = he walks straight at you, into the step. Only after a whole second against it he presses jump, and then not again for four seconds. Whenever you or he cross the edge of the map
// the two change over, so he turns round: the pacing. Nearly every enemy has a jump (94 of 97 move files).
// Here: somebody who wants to come to you and gets nowhere gets the ground between you looked at. A step he can jump and nothing else in the way: straight to you with the game's own walk, and the
// game's own jump button at the edge. Anything else (a wall, a hole, a cliff): the game's way stays.
// Pure part: tests/ai/ledge_test.c. Game side: ledge_tick.h.
#pragma once
#include <stdint.h>
#include <math.h>
#define LD_CELL 50.0f    // cm between two looks at the ground
#define LD_LIP 38.0f     // more than this from one look to the next is a step, not a slope (35 degrees = 35 cm)
#define LD_UP 200.0f     // he jumps up this much, and down that much
#define LD_DOWN 320.0f
#define LD_CELLS 28      // 14 m
enum { LD_FLAT = 0, LD_STEP_UP = 1, LD_STEP_DOWN = 2, LD_BAD = 3, LD_LOW = 4 };   // LOW: level ground, but something knee-high in the way (a rail, a fallen beam)
enum { LD_H = 26 };      // places he was at, one every 100 ms
typedef struct { float x[LD_H], y[LD_H], z[LD_H]; int n; } LdTrail;
// h[0] his ground, h[n] yours, ok = there is ground and room. edge = cm from him to the first step, size = its height (down: negative)
static int LdLine(const float* h, const uint8_t* ok, int n, float* edge, float* size) {
    int kind = LD_FLAT, steps = 0; if (n < 1 || n > LD_CELLS || !ok[0]) return LD_BAD;
    for (int i = 1; i <= n; ++i) { if (!ok[i]) return LD_BAD; const float d = h[i] - h[i - 1]; if (d > LD_UP || d < -LD_DOWN) return LD_BAD; if (fabsf(d) <= LD_LIP) continue;
        if (++steps > 3) return LD_BAD; if (kind == LD_FLAT) { kind = d > 0 ? LD_STEP_UP : LD_STEP_DOWN; *edge = (float)(i - 1) * LD_CELL; *size = d; } }
    return kind; }
// over it? up = how much higher he is than at the start
static int LdOver(int kind, float edge, float size, float gone, float up) { return kind == LD_LOW ? gone > edge + 90.0f : gone > edge && (kind == LD_STEP_UP ? up > size - 45.0f : up < size + 45.0f); }
static void LdPut(LdTrail* t, float x, float y, float z) { const int k = t->n++ % LD_H; t->x[k] = x; t->y[k] = y; t->z[k] = z; if (t->n >= 1000 * LD_H) t->n = LD_H + t->n % LD_H; }
static int LdAt(const LdTrail* t, int ago) { return ago < t->n && ago < LD_H ? (t->n - 1 - ago) % LD_H : -1; }
// asked = for so many looks in a row he has wanted to walk. Does he get anywhere? 1 = he stands (0.8 s), 2 = he paces (2.4 s: 2.5 m walked, 0.9 m away from where he was, no nearer to you), 3 = you stand higher or
// lower (dy) and he has come no nearer for 0.6 s
static int LdStuck(const LdTrail* t, int asked, float px, float pz, float dy) {
    const int a = LdAt(t, 0), b = LdAt(t, 8), c = LdAt(t, 24); if (a < 0) return 0;
    if (asked >= 8 && b >= 0 && hypotf(t->x[a] - t->x[b], t->z[a] - t->z[b]) < 45.0f) { float w = 0; for (int i = 0; i < 8; ++i) { const int p = LdAt(t, i), q = LdAt(t, i + 1); w += hypotf(t->x[p] - t->x[q], t->z[p] - t->z[q]); } if (w < 160.0f) return 1; }
    if (asked >= 24 && c >= 0) { float w = 0; for (int i = 0; i < 24; ++i) { const int p = LdAt(t, i), q = LdAt(t, i + 1); w += hypotf(t->x[p] - t->x[q], t->z[p] - t->z[q]); }
        if (w >= 250.0f && hypotf(t->x[a] - t->x[c], t->z[a] - t->z[c]) < 90.0f && hypotf(t->x[a] - px, t->z[a] - pz) > hypotf(t->x[c] - px, t->z[c] - pz) - 60.0f) return 2; }
    const int e = LdAt(t, 6); if (asked >= 7 && e >= 0 && fabsf(dy) >= 45.0f && hypotf(t->x[a] - px, t->z[a] - pz) > hypotf(t->x[e] - px, t->z[e] - pz) - 40.0f) return 3;
    return 0; }
// time to press jump? gone = cm walked since the start, touch = frames he has pushed against something
static int LdJump(int kind, float edge, float gone, int touch, int sinceJump) {
    if (sinceJump < 900) return 0; if (kind == LD_STEP_UP || kind == LD_LOW) return touch >= 4 || gone >= edge - 60.0f; return kind == LD_STEP_DOWN && gone >= edge - 50.0f; }

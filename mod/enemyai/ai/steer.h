// steer.h - [Flank]: nobody stands and waits (user 2026-12-23). Every enemy without an attack slot has a job: FLANK (run round you, attack from the side or the back), CUT OFF
// (get in front of you when you run) or PRESS (walk you down from the front). The spots lie apart, so one sweep never catches all of them, and nobody walks through you.
// How: the enemies move with the game's own legs. The game's move routine MoveToTarget 15B540(brain, where, speed, ..) takes a numbered position of the brain as its target; the
// hook hands it a point of ours instead of you. Its own path search, its own running and walking, no forced act, nothing sped up. Before this (until 2026-12-23) one forced
// side-step every 2 s did the work: 505 steps in a row of the 21 Dec logs brought the enemies 5 degrees (median) closer to their spot.
// Pure part: tests/ai/steer_test.c. Geometry helpers: flank.h. Game facts: docs in FINDINGS "movement".
#pragma once
#include <stdint.h>
#include <math.h>

enum { ST_N = 40, ST_SPOTS = 18 };
enum { ST_J_NONE = 0, ST_J_PRESS = 1, ST_J_FLANK = 2, ST_J_CUT = 3 };
enum { ST_C_NATIVE = 0, ST_C_QUICK = 1, ST_C_FRONT = 2 };   // shooters, casters, support, magnets move as they like; quick ones flank first; the rest presses first
typedef struct { uint64_t c; float a; int d; uint8_t cls, able, slot; int8_t spot; uint8_t job, nar, row, blk; float na; int nr; } StE;   // nar, row, blk, na, nr: lane.h   // in: bearing around you, distance, class, may be steered, holds an attack slot, his spot so far; out: spot, job
typedef struct { float rel; int ring; uint8_t job; } StSpot;
// spots by bearing from your front (deg): 0-4 the front, 5-9 the flanks and the back, 10-17 the second row
static const StSpot kStSpot[ST_SPOTS] = {
    {0, 420, ST_J_PRESS}, {38, 420, ST_J_PRESS}, {-38, 420, ST_J_PRESS}, {68, 440, ST_J_PRESS}, {-68, 440, ST_J_PRESS},
    {105, 380, ST_J_FLANK}, {-105, 380, ST_J_FLANK}, {150, 380, ST_J_FLANK}, {-150, 380, ST_J_FLANK}, {180, 400, ST_J_FLANK},
    {85, 680, ST_J_FLANK}, {-85, 680, ST_J_FLANK}, {128, 660, ST_J_FLANK}, {-128, 660, ST_J_FLANK}, {165, 680, ST_J_FLANK}, {-165, 680, ST_J_FLANK}, {20, 700, ST_J_PRESS}, {-20, 700, ST_J_PRESS}};

static float StNorm(float a) { a = fmodf(a, 360.0f); if (a < 0) a += 360.0f; return a >= 360.0f ? 0.0f : a; }
static float StSigned(float from, float to) { float d = StNorm(to) - StNorm(from); if (d > 180.0f) d -= 360.0f; if (d < -180.0f) d += 360.0f; return d; }
static float StDiff(float a, float b) { const float d = StSigned(a, b); return d < 0 ? -d : d; }
static int StFlankers(int movers, int fighters) { return fighters < 2 || movers < 1 ? 0 : movers == 1 ? 1 : movers < 10 ? (movers + 1) / 2 : 5; }   // how many of the free ones go round you

// jobs and spots for a fight. front = where you look (deg), run = you are running away towards runDir
static void StPlan(StE* e, int n, float front, int run, float runDir) {
    int m = 0, fighters = 0; uint8_t used[ST_SPOTS] = {0}; if (n > ST_N) n = ST_N;
    for (int i = 0; i < n; ++i) { e[i].job = ST_J_NONE; ++fighters; if (e[i].able && !e[i].slot && e[i].cls != ST_C_NATIVE) ++m; else e[i].spot = e[i].slot ? e[i].spot : -1; }
    if (fighters < 2 || !m) return;
    // whoever attacks keeps the direction he comes from: his neighbours' spots are not filled as long as others are free
    int left = m, cuts = 0;
    if (run && m >= 2) {   // in front of you: the ones already nearest to your way
        const int want = m >= 6 ? 3 : m >= 4 ? 2 : 1;
        while (cuts < want) { int b = -1; float bs = 1e9f; for (int i = 0; i < n; ++i) { if (!e[i].able || e[i].slot || e[i].cls == ST_C_NATIVE || e[i].job) continue;
                const float off = StDiff(e[i].a, runDir); if (off > 110.0f) continue; const float s = off * 6.0f + (float)e[i].d * 0.5f - (e[i].cls == ST_C_QUICK ? 200.0f : 0.0f); if (s < bs) { bs = s; b = i; } }
            if (b < 0) break; e[b].job = ST_J_CUT; e[b].spot = (int8_t)(ST_SPOTS + cuts); ++cuts; --left; } }
    int fl = StFlankers(m, fighters) - cuts; if (fl < 0) fl = 0; if (fl > left) fl = left;
    // who already stands on a flank spot goes on; then the quick ones; then whoever is farthest off your front
    for (int pass = 0; pass < 2 && fl > 0; ++pass) for (;;) { if (fl <= 0) break; int b = -1; float bs = -1e9f;
        for (int i = 0; i < n; ++i) { if (!e[i].able || e[i].slot || e[i].cls == ST_C_NATIVE || e[i].job) continue; const int had = e[i].spot >= 0 && e[i].spot < ST_SPOTS && kStSpot[e[i].spot].job == ST_J_FLANK;
            if (!pass && !had) continue; const float s = (e[i].cls == ST_C_QUICK ? 200.0f : 0.0f) + StDiff(e[i].a, front) + (had ? 90.0f : 0.0f); if (s > bs) { bs = s; b = i; } }
        if (b < 0) break; e[b].job = ST_J_FLANK; --fl; }
    for (int i = 0; i < n; ++i) if (e[i].able && !e[i].slot && e[i].cls != ST_C_NATIVE && !e[i].job) e[i].job = ST_J_PRESS;
    // spots: first everybody who keeps his own, then the shortest way first; the inner row before the second
    for (int i = 0; i < n; ++i) if (e[i].job && e[i].job != ST_J_CUT) { const int s = e[i].spot; if (s >= 0 && s < ST_SPOTS && kStSpot[s].job == e[i].job && !used[s]) used[s] = 1; else e[i].spot = -1; }
    for (;;) { int b = -1, bk = -1; float bs = 1e9f;
        for (int i = 0; i < n; ++i) { if (!e[i].job || e[i].job == ST_J_CUT || e[i].spot >= 0) continue;
            for (int k = 0; k < ST_SPOTS; ++k) { if (used[k] || kStSpot[k].job != e[i].job) continue; const float world = StNorm(front + kStSpot[k].rel); float s = StDiff(e[i].a, world) + (k >= 10 ? 400.0f : 0.0f);
                for (int j = 0; j < n; ++j) if (e[j].slot && StDiff(e[j].a, world) < 25.0f) s += 120.0f;   // somebody attacks from there
                if (s < bs) { bs = s; b = i; bk = k; } } }
        if (b < 0) break; e[b].spot = (int8_t)bk; used[bk] = 1; }
    for (int i = 0; i < n; ++i) if (e[i].job && e[i].spot < 0) e[i].job = ST_J_NONE;   // more enemies than spots: they move as they like
}
// where he should be: bearing (deg, world) and distance from you
static void StGoal(const StE* e, float front, float runDir, float jitA, float jitR, float* a, float* r) {
    if (e->job == ST_J_CUT) { static const float off[3] = {0, 32, -32}; *a = StNorm(runDir + off[(e->spot - ST_SPOTS) % 3]); *r = 600; return; }
    if (e->nar) { *a = StNorm(e->na + jitA * 0.3f); *r = (float)e->nr + jitR; return; }
    *a = StNorm(front + kStSpot[(int)e->spot].rel + jitA); *r = (float)kStSpot[(int)e->spot].ring + jitR;
}
static int StArrived(float a, int d, float ga, float gr) { return StDiff(a, ga) <= 26.0f && fabsf((float)d - gr) <= 170.0f; }
// in place he does not stand: a step in, a step back, a step to the side, each clearly somewhere else than the last one
static void StLeg(float* ja, float* jr, uint32_t rnd) { const float a = 9.0f + (float)(rnd % 14); *ja = *ja > 0 || (*ja == 0 && (rnd & 0x100)) ? -a : a; const float r = (float)((rnd >> 10) % 70); *jr = *jr < 0 ? r : -60.0f - r; }
static int StLegDone(float a, int d, float ga, float gr) { return StDiff(a, ga) <= 7.0f && fabsf((float)d - gr) <= 45.0f; }
// your front: where you look, but it follows only a turn that lasts (300 ms), or everybody would run back and forth whenever you spin
static float StFront(float cur, float look, int dtMs, int* offMs) {
    if (StDiff(cur, look) <= 35.0f) { *offMs = 0; return StNorm(cur + StSigned(cur, look) * 0.1f); }
    *offMs += dtMs; if (*offMs < 300) return cur; *offMs = 0; return look;
}

// ground_fit.h - a formation is fitted to the ground before anybody of it comes (user 2026-12-26 16:45: "map the spawn points to account for elevation changes to make sure our formations don't clip").
// In the game's own placement tables half of all enemies have a neighbour within 15 m who stands more than 2 m higher or lower, so a formation worked out on a flat plan would put the guard on another terrace than
// his mage. For every place of the formation the game's own stage line test (scatter.h) tells: the height of the ground, reached on foot from ground somebody of the group stands on; no steep slope; room and headroom
// for a body of HIS size; nobody else there. Between those who belong together (a mage and his guards, the men of a wall) there must be a way without a ledge or a wall, and no more than FG_LEVEL of height.
// Does it not fit, it is turned (12 to 48 degrees to either side) and drawn closer together (80 %, 65 %); the first one that fits is taken; then the same round the places where the enemies of
// the group stand (on a terrace its middle may hang over the edge). None fits: everybody looks for a spot of his own, as before.
// All places move back together when one of them would be nearer to you than anybody may appear (popin.h), so the formation stays one. Pure logic, one place per call. Tests: tests/ai/ground_fit_test.c
#pragma once
#include "scatter.h"
#define FG_N 8
#define FG_LEVEL 130.0f
#define FG_SHIFT 1700.0f    // so far the whole of it may be moved away from you: enough for a group 37 m from where you rested; more = everybody for himself (popin.h)
#define FG_SHRINE 1200.0f   // and so far away from a shrine
#define FG_REACH 2100.0f    // nobody ends further from his group than this (elite.h EL_WITH)
#define FG_CAND 57          // 27 round the middle of the group, then 5 turns at 65 % and one smaller round up to 6 of the places where somebody of it stands
typedef struct { float rad, high; } FgBody;
typedef struct { int n, form, nno; float c0[3], no[3][3], c[3], pl[3], ang[FG_N], ring[FG_N], need, lo, hi; FgBody b[FG_N]; int lead, open;   // c0 = the middle of the group; no = where nobody may stand (a shrine: x, z, radius); need = the least distance from you; form as PlForm; lead = the guarded one
    int cand, k, known, tested; float m[2], p[FG_N][3], turn, scale, shift; int (*good)(void*, const float*); void* ctx; } FgJob;   // good: one more question about every place, 0 = none (fixed_place.h)
enum { FG_MORE = -1, FG_NONE = 0, FG_OK = 1, FG_BLIND = 2 };   // BLIND = no ground known here yet
// ground at (x, z), reached on foot from the nearest known ground or, when there is something between, from the next one
static int FgGround(ScRay ray, const float (*smp)[3], int nsmp, float lo, float hi, float x, float z, float out[3], int* known) {
    const float w[3] = {x, 0, z}; int first = -1; for (int t = 0; t < 3; ++t) { int b = -1; float bd = 2500.0f * 2500.0f; for (int i = 0; i < nsmp; ++i) { if (smp[i][1] < lo || smp[i][1] > hi) continue; const float d = ScD2(smp[i], w); if (d < bd && (first < 0 || ScD2(smp[i], smp[first]) > 300.0f * 300.0f)) { b = i; bd = d; } } if (b < 0) return 0;
        first = b; float a[3] = {smp[b][0], smp[b][1], smp[b][2]}, g; if (!ScGround(ray, a[0], a[1], a[2], &g) || fabsf(g - a[1]) > 45.0f) continue; a[1] = g; *known = 1; float gy; if (!ScTrace(ray, a, x, z, &gy) || gy < lo - 400.0f || gy > hi + 400.0f) continue; out[0] = x; out[1] = gy; out[2] = z; return 1; }
    return 0; }
static int FgTogether(ScRay ray, const float a[3], const float b[3]) { float y; return fabsf(a[1] - b[1]) <= FG_LEVEL && ScTrace(ray, a, b[0], b[2], &y) && fabsf(y - b[1]) < 40.0f; }
// the middle of the formation: that of the group, moved away from a shrine by up to FG_SHRINE, so that the group beside it has its guests all the same (2026-12-26: a whole garrison was dropped 40 m from one)
static void FgStart(FgJob* j) { j->cand = j->k = j->known = j->tested = 0; memcpy(j->c, j->c0, 12);
    for (int q = 0; q < j->nno; ++q) { const float dx = j->c[0] - j->no[q][0], dz = j->c[2] - j->no[q][1], d = sqrtf(dx * dx + dz * dz), w = j->no[q][2] + 900.0f; if (d >= w || d < 1.0f || w - d > FG_SHRINE) continue; j->c[0] = j->no[q][0] + dx / d * w; j->c[2] = j->no[q][1] + dz / d * w; } }
static int FgStep(FgJob* j, ScRay ray, const float (*smp)[3], int nsmp, const float (*busy)[3], int nbusy) {   // at most one place a call
    static const float kTurn[9] = {0, 12, -12, 24, -24, 36, -36, 48, -48}, kScale[3] = {1.0f, 0.8f, 0.65f};
    if (j->n < 1 || j->n > FG_N || !ray) return FG_NONE; float dx = j->c[0] - j->pl[0], dz = j->c[2] - j->pl[2], l = sqrtf(dx * dx + dz * dz); if (l < 1.0f) { dx = 1; dz = 0; l = 1; } const float a0 = atan2f(dx, dz);
    for (; j->cand < FG_CAND; ++j->cand, j->k = 0) {
        if (!j->k) { j->turn = kTurn[j->cand % 9]; j->scale = kScale[j->cand < 27 ? j->cand / 9 : 2]; j->shift = 0; j->m[0] = j->c[0]; j->m[1] = j->c[2];
            if (j->cand >= 27) { const int q = (j->cand - 27) / 5; static const float kT[5] = {0, 30, -30, 60, -60}; int e = -1; for (int i = 0, c = 0; i < nsmp && e < 0; ++i) { if (smp[i][1] < j->lo || smp[i][1] > j->hi || ScD2(smp[i], j->c) > 900.0f * 900.0f) continue; int same = 0; for (int k = 0; k < i && !same; ++k) same = ScD2(smp[i], smp[k]) < 150.0f * 150.0f && smp[k][1] >= j->lo && smp[k][1] <= j->hi; if (!same && c++ == q) e = i; }
                if (e < 0) { j->cand = FG_CAND; break; } j->m[0] = smp[e][0]; j->m[1] = smp[e][2]; j->turn = kT[(j->cand - 27) % 5]; } float near_ = 1e9f;
            for (int pass = 0; pass < 3; ++pass) { near_ = 1e9f; for (int i = 0; i < j->n; ++i) { const float a = a0 + (j->ang[i] + j->turn) * 0.0174532925f, r = j->ring[i] * j->scale; j->p[i][0] = j->m[0] + dx / l * j->shift + sinf(a) * r; j->p[i][2] = j->m[1] + dz / l * j->shift + cosf(a) * r; const float d = sqrtf(ScD2(j->p[i], j->pl)); if (d < near_) near_ = d; }
                if (near_ >= j->need) break; j->shift += j->need - near_ + 5.0f; }
            int off = near_ < j->need || j->shift > FG_SHIFT; for (int i = 0; i < j->n && !off; ++i) { off = ScD2(j->p[i], j->c0) > FG_REACH * FG_REACH; for (int q = 0; q < j->nno && !off; ++q) { const float x = j->p[i][0] - j->no[q][0], z = j->p[i][2] - j->no[q][1]; off = x * x + z * z < j->no[q][2] * j->no[q][2]; } } if (off) continue;
            int ok = 1; for (int i = 0; i < j->n && ok; ++i) for (int k = 0; k < i && ok; ++k) ok = ScD2(j->p[i], j->p[k]) >= SC_GAP * SC_GAP; if (!ok) continue; }   // drawn together too much
        const int i = j->k; j->tested = 1; float g[3]; int ok = FgGround(ray, smp, nsmp, j->lo, j->hi, j->p[i][0], j->p[i][2], g, &j->known) && ScGap(g, busy, nbusy, SC_GAP) && ScRoomOf(ray, g, j->b[i].rad, j->b[i].high) && !(j->open && ScUnder(ray, g)) && (!j->good || j->good(j->ctx, g));
        if (ok) { j->p[i][1] = g[1]; if (j->form == 1) { if (i == j->lead) { for (int k = 0; k < i && ok; ++k) if (j->ring[k] < j->ring[i]) ok = FgTogether(ray, j->p[k], g); } else if (j->lead >= 0 && j->lead < i && j->ring[i] < j->ring[j->lead]) ok = FgTogether(ray, g, j->p[j->lead]); }
            else if (j->form == 2 && i) { int b = 0; for (int k = 1; k < i; ++k) if (ScD2(j->p[k], g) < ScD2(j->p[b], g)) b = k; ok = FgTogether(ray, j->p[b], g); } }
        if (!ok) { if (!j->known && j->cand >= 4) return FG_BLIND; j->k = j->n; }   // on to the next one
        else if (++j->k == j->n) return FG_OK;
        if (j->k == j->n) { ++j->cand; j->k = 0; if (j->cand >= FG_CAND) break; }
        return FG_MORE; }
    return j->known || !j->tested ? FG_NONE : FG_BLIND; }   // not tested: you are too near for all of them, waiting would not help

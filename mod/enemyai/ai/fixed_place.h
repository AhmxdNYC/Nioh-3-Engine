// fixed_place.h - every added enemy has ONE place in the world, like the game's own (user 2026-12-30 11:10: "Why are spawns different at the start and reshuffled on rest? Surely they should be as static as vanilla enemies
// in our seeds"; 11:07: "An enemy facing a wall is just jarring and weird").
// Until then his place was looked for when you came near: from the ground somebody had walked on by then, away from wherever you came from. The same enemy stood 5 to 25 m from where he had stood the day before (48 of 48 of the log),
// and one whose group noticed you before the search was done rose "near you", on another floor.
// Now nothing you do counts. In: where the game itself places its enemies round there (fixed_nat_gen.h: position and heading of all 7379), who comes, and the ground. From those places the ground is followed cell by cell, only where
// a man can walk; on it the formation of the group is fitted (ground_fit.h), and who finds no room in it gets the nearest good cell. A good cell is no edge, has room for his body, and a view.
// He looks where the enemies of the game round him look and where the nearest shrine is, turned from there to the nearest side with an open view.
// Pure logic, one small step a call. Tests: tests/ai/fixed_place_test.c. The game side is fixed_tick.h.
#pragma once
#include "ground_fit.h"
#define FX_N 12              // PS_HOMES of persist.h: the adds first, then the bosses
#define FX_NAT 128
#define FX_G 33              // cells of FX_CELL round the middle of the group: 24 m to every side
#define FX_CELL 150.0f
#define FX_SEE 800.0f        // so much open view is enough
#define FX_LEAST 250.0f      // and nobody ever gets less
typedef struct { float p[3], yaw; } FxNat;   // yaw in degrees, 999 = not known
typedef struct { float c[3], lo, hi, h[FX_G][FX_G]; uint8_t on[FX_G][FX_G]; int16_t q[FX_G * FX_G]; int head, tail, at, good; } FxMap;
typedef struct {
    int n, nadd, nnat, nbusy, nno, force; uint32_t who[FX_N]; FxNat nat[FX_NAT]; float busy[256][3], no[3][3], c[3], lo, hi, shrine[2]; int hasShrine;   // in. no: x, z, radius where nobody may stand
    float ahead, ang[FX_N], ring[FX_N], rad[FX_N], high[FX_N]; int lead, form;                                                                        // in: the layout (PlAngles), ahead = where you are likely to come from (radians)
    float p[FX_N][3], yaw[FX_N], see[FX_N]; uint8_t ok[FX_N];                                                                                          // out
    FxMap m; FgJob f; ScIsle isle; float smp[(FX_G / 2 + 1) * (FX_G / 2 + 1)][3], roof[6][3]; int nsmp, nroof, st, k, pass, tries, rounds, formed; uint8_t bad[FX_G][FX_G]; ScRay ray; } FxJob;
enum { FX_MORE = -1, FX_FAIL = 0, FX_OK = 1, FX_BLIND = 2 };   // BLIND: the ground is not loaded yet
// ---- how far can he see to this side, cm. Rising ground is no wall
static float FxSee(ScRay ray, const float p[3], float a) { float d = 1200.0f; const float s = sinf(a), c = cosf(a);
    for (int k = 0; k < 2; ++k) { const float y = p[1] + (k ? 170.0f : 110.0f), A[3] = {p[0], y, p[2]}, B[3] = {p[0] + s * 1200.0f, y, p[2] + c * 1200.0f}; float h[3], n[3];
        if (ray(A, B, 1, h, n)) { if (n[1] < 0.6f) { const float e = sqrtf(ScD2(h, p)); if (e < d) d = e; } } else if (ray(B, A, 1, h, n) && n[1] < 0.6f) { const float e = sqrtf(ScD2(h, p)); if (e < d) d = e; } }   // a wall with one side only is met from behind
    return d; }
static float FxOpen(ScRay ray, const float p[3], float a) { float d = FxSee(ray, p, a); if (d < FX_LEAST) return d; for (int s = -1; s <= 1; s += 2) { const float e = FxSee(ray, p, a + (float)s * 0.21f) * 1.4f; if (e < d) d = e; } return d; }
// the heading nearest to `ahead` with an open view, at most `most` degrees from it. Returns how far he sees there; yaw in degrees
static float FxLook(ScRay ray, const float p[3], float ahead, float most, float* yaw) { float best = -1e9f, see = 0; *yaw = ahead * 57.2957795f;
    for (int i = 0; i <= 24; ++i) { const float off = (float)((i + 1) / 2) * 15.0f * (i & 1 ? 1.0f : -1.0f); if (fabsf(off) > most) break; const float d = FxOpen(ray, p, ahead + off * 0.0174532925f), sc = (d < FX_SEE ? d : FX_SEE) - fabsf(off) * 1.5f;
        if (sc > best) { best = sc; see = d; *yaw = remainderf(ahead * 57.2957795f + off, 360.0f); } if (d >= FX_SEE) break; }
    return see; }
// where you are likely to come from, seen from (x, z): the game's own enemies within 25 m were turned by hand, the near ones count more; the way to the shrine counts half as much as one of them beside him
static float FxAhead(const FxNat* nat, int n, float x, float z, float y, int hasShrine, const float shrine[2], uint32_t id) { float a = 0, b = 0, w = 0;
    for (int i = 0; i < n; ++i) { const float dx = nat[i].p[0] - x, dz = nat[i].p[2] - z, d = sqrtf(dx * dx + dz * dz); if (nat[i].yaw > 360.0f || d > 2500.0f || fabsf(nat[i].p[1] - y) > 400.0f) continue; const float k = 1.0f / (1.0f + d / 800.0f), r = nat[i].yaw * 0.0174532925f; a += sinf(r) * k; b += cosf(r) * k; w += k; }
    if (w > 1.0f) { a /= w; b /= w; } if (hasShrine) { const float dx = shrine[0] - x, dz = shrine[1] - z, d = sqrtf(dx * dx + dz * dz); if (d > 1.0f) { a += dx / d * 0.5f; b += dz / d * 0.5f; } }
    if (a * a + b * b < 0.01f) return (float)(id * 2654435761u >> 20) / 651.9f; return atan2f(a, b); }
// ---- the walkable ground
static int FxCell(const FxMap* m, float x, float z, int* r, int* c) { *c = (int)floorf((x - m->c[0]) / FX_CELL + 0.5f) + FX_G / 2; *r = (int)floorf((z - m->c[2]) / FX_CELL + 0.5f) + FX_G / 2; return *r >= 0 && *c >= 0 && *r < FX_G && *c < FX_G; }
static void FxAt(const FxMap* m, int r, int c, float p[3]) { p[0] = m->c[0] + (float)(c - FX_G / 2) * FX_CELL; p[1] = m->h[r][c]; p[2] = m->c[2] + (float)(r - FX_G / 2) * FX_CELL; }
static void FxPut(FxMap* m, int r, int c, float y) { m->on[r][c] = 1; m->h[r][c] = y; m->q[m->tail++] = (int16_t)(r * FX_G + c); }
static int FxRim(const FxMap* m, int r, int c) { int n = 0; for (int i = -1; i <= 1; ++i) for (int k = -1; k <= 1; ++k) { const int a = r + i, b = c + k; if (!i && !k) continue; n += a >= 0 && b >= 0 && a < FX_G && b < FX_G && m->on[a][b] && fabsf(m->h[a][b] - m->h[r][c]) < 110.0f; } return n; }   // of the 8 cells round it, how many can be walked on
static int FxFlood(FxMap* m, ScRay ray) {   // one cell; 0 = done
    static const int8_t D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}}; if (m->head == m->tail) return 0; const int q = m->q[m->head++], r = q / FX_G, c = q % FX_G; float a[3]; FxAt(m, r, c, a);
    for (int d = 0; d < 4; ++d) { const int r2 = r + D[d][0], c2 = c + D[d][1]; float g; if (r2 < 0 || c2 < 0 || r2 >= FX_G || c2 >= FX_G || m->on[r2][c2]) continue; const float x = a[0] + (float)D[d][1] * FX_CELL, z = a[2] + (float)D[d][0] * FX_CELL;
        if (!ScGround(ray, x, a[1], z, &g) || fabsf(g - a[1]) > SC_STEP * 1.5f || g < m->lo - 300.0f || g > m->hi + 300.0f) continue;
        if (!ScClear(ray, a[0], a[1] + 80.0f, a[2], x, g + 80.0f, z) || !ScClear(ray, a[0], a[1] + 150.0f, a[2], x, g + 150.0f, z)) continue; FxPut(m, r2, c2, g); }
    return 1; }
// ---- a spot: 1 = he can stand there and has a view of `see` cm somewhere towards you
static int FxSpot(FxJob* j, const float p[3], int rim, float see) { int r, c; if (!FxCell(&j->m, p[0], p[2], &r, &c) || !j->m.on[r][c] || fabsf(j->m.h[r][c] - p[1]) > 110.0f || FxRim(&j->m, r, c) < rim) return 0;
    for (int i = 0; i < j->nroof; ++i) if (ScD2(p, j->roof[i]) < 1000.0f * 1000.0f && fabsf(p[1] - j->roof[i][1]) < 250.0f) return 0;
    float y; const float ah = FxAhead(j->nat, j->nnat, p[0], p[2], p[1], j->hasShrine, j->shrine, 1); return FxLook(j->ray, p, ah, 75.0f, &y) >= see; }
static int FxFormOk(void* ctx, const float p[3]) { return FxSpot((FxJob*)ctx, p, 7, 500.0f); }
static int FxFree(const FxJob* j, const float p[3], int k) {   // the cheap questions: not at a shrine, with the group, apart from everybody
    for (int i = 0; i < j->nno; ++i) { const float x = p[0] - j->no[i][0], z = p[2] - j->no[i][1]; if (x * x + z * z < j->no[i][2] * j->no[i][2]) return 0; }
    if (ScD2(p, j->c) > FG_REACH * FG_REACH || !ScGap(p, (const float (*)[3])j->busy, j->nbusy, SC_GAP)) return 0; for (int i = 0; i < j->n; ++i) if (i != k && j->ok[i] && ScD2(p, j->p[i]) < SC_GAP * SC_GAP) return 0; return 1; }
static void FxStart(FxJob* j, ScRay ray) {   // everything marked "in" is set, the rest is anything
    j->ray = ray; memset(j->ok, 0, sizeof j->ok); memset(j->yaw, 0, sizeof j->yaw); memset(j->see, 0, sizeof j->see); memset(&j->m, 0, sizeof j->m); memset(&j->f, 0, sizeof j->f); memset(j->bad, 0, sizeof j->bad); j->nsmp = j->nroof = j->st = j->k = j->pass = j->tries = j->rounds = j->formed = 0;
    memcpy(j->m.c, j->c, 12); j->m.lo = j->lo; j->m.hi = j->hi;
    for (int i = 1; i < j->nnat; ++i) { const FxNat v = j->nat[i]; const float d = fabsf(v.p[1] - j->c[1]); int k = i; while (k > 0 && fabsf(j->nat[k - 1].p[1] - j->c[1]) > d) { j->nat[k] = j->nat[k - 1]; --k; } j->nat[k] = v; } }   // those on the group's own floor first
static int FxStep(FxJob* j) {
    FxMap* m = &j->m; ScRay ray = j->ray; if (!ray || j->n < 1 || !j->nnat) return FX_FAIL;
    switch (j->st) {
    case 0: {   // the places of the game's own: is there ground under them?
        if (m->at < j->nnat) { const FxNat* a = &j->nat[m->at++]; int r, c; float g, y, q[3], w[3]; if (a->p[1] < j->lo || a->p[1] > j->hi) return FX_MORE; ++j->tries; if (!ScGround(ray, a->p[0], a->p[1], a->p[2], &g)) return FX_MORE; ++m->good; if (!FxCell(m, a->p[0], a->p[2], &r, &c) || m->on[r][c]) return FX_MORE;
            q[0] = a->p[0]; q[1] = g; q[2] = a->p[2]; FxAt(m, r, c, w); if (ScTrace(ray, q, w[0], w[2], &y)) FxPut(m, r, c, y); return FX_MORE; }
        if (!j->tries) return FX_FAIL; if (!m->good || (!j->force && m->good * 2 < j->tries)) return j->force ? FX_FAIL : FX_BLIND; if (!m->tail) return FX_FAIL; j->tries = 0; j->st = 1; return FX_MORE; }
    case 1: if (FxFlood(m, ray)) return FX_MORE;
        for (int r = 0; r < FX_G; r += 2) for (int c = 0; c < FX_G; c += 2) if (m->on[r][c]) FxAt(m, r, c, j->smp[j->nsmp++]);
        j->st = 2; if (j->nadd < 1 || j->nadd > FG_N || j->nsmp < 3) { j->st = 3; return FX_MORE; }
        { FgJob* f = &j->f; f->n = j->nadd; f->form = j->form; f->lead = j->lead; f->nno = j->nno; memcpy(f->no, j->no, sizeof f->no); memcpy(f->c0, j->c, 12); f->pl[0] = j->c[0] + sinf(j->ahead) * 6000.0f; f->pl[1] = j->c[1]; f->pl[2] = j->c[2] + cosf(j->ahead) * 6000.0f; f->need = 0; f->lo = j->lo; f->hi = j->hi; f->good = FxFormOk; f->ctx = j;
          for (int i = 0; i < f->n; ++i) { f->ang[i] = j->ang[i]; f->ring[i] = j->ring[i]; f->b[i].rad = j->rad[i]; f->b[i].high = j->high[i]; } FgStart(f); } return FX_MORE;
    case 2: { const int r = FgStep(&j->f, ray, (const float (*)[3])j->smp, j->nsmp, (const float (*)[3])j->busy, j->nbusy); if (r == FG_MORE) return FX_MORE; if (r == FG_OK) { j->formed = 1; for (int i = 0; i < j->nadd; ++i) { memcpy(j->p[i], j->f.p[i], 12); j->ok[i] = 1; } } j->st = 3; j->k = 0; return FX_MORE; }
    case 3: {   // everybody without a place: the best cell round the spot his role wants. Three rounds, each less picky
        while (j->k < j->n && j->ok[j->k]) { ++j->k; j->pass = j->tries = 0; memset(j->bad, 0, sizeof j->bad); } if (j->k >= j->n) { j->st = 4; j->k = 0; return FX_MORE; }
        static const int kRim[3] = {8, 7, 5}; static const float kSee[3] = {600.0f, 400.0f, FX_LEAST}; const int k = j->k; const float a = j->ahead + 3.14159265f + j->ang[k] * 0.0174532925f, wx = j->c[0] + sinf(a) * j->ring[k], wz = j->c[2] + cosf(a) * j->ring[k]; int br = -1, bc = 0; float bd = 1e30f;
        for (int r = 0; r < FX_G; ++r) for (int c = 0; c < FX_G; ++c) { if (!m->on[r][c] || j->bad[r][c]) continue; float p[3]; FxAt(m, r, c, p); const float d = sqrtf((p[0] - wx) * (p[0] - wx) + (p[2] - wz) * (p[2] - wz)) + fabsf(p[1] - j->c[1]); if (d >= bd || !FxFree(j, p, k)) continue; bd = d; br = r; bc = c; }
        if (br >= 0 && j->tries < 40) { ++j->tries; j->bad[br][bc] = 1; float p[3]; FxAt(m, br, bc, p); if (FxSpot(j, p, kRim[j->pass], kSee[j->pass]) && ScRoomOf(ray, p, j->rad[k], j->high[k])) { memcpy(j->p[k], p, 12); j->ok[k] = 1; } return FX_MORE; }
        j->tries = 0; memset(j->bad, 0, sizeof j->bad); if (++j->pass >= 3) { j->pass = 0; ++j->k; } return FX_MORE; }
    case 4:   // is it a roof?
        if (j->isle.on) { const int r = ScIsleStep(&j->isle, ray, 6); if (r < 0) return FX_MORE; if (r == 1 && j->nroof < 6) { memcpy(j->roof[j->nroof++], j->p[j->k], 12); j->ok[j->k] = 2; } ++j->k; return FX_MORE; }
        while (j->k < j->n && !j->ok[j->k]) ++j->k; if (j->k < j->n) { ScIsleStart(&j->isle, j->p[j->k]); return FX_MORE; }
        { int again = 0; for (int i = 0; i < j->n; ++i) if (j->ok[i] == 2) { j->ok[i] = 0; again = 1; } j->k = 0; if (again && ++j->rounds < 4) { j->st = 3; j->pass = j->tries = 0; memset(j->bad, 0, sizeof j->bad); return FX_MORE; } } j->st = 5; return FX_MORE;
    default: { while (j->k < j->n && !j->ok[j->k]) ++j->k; if (j->k < j->n) { const int k = j->k++; const float ah = FxAhead(j->nat, j->nnat, j->p[k][0], j->p[k][2], j->p[k][1], j->hasShrine, j->shrine, 1); j->see[k] = FxLook(ray, j->p[k], ah, 180.0f, &j->yaw[k]); return FX_MORE; }
        for (int i = 0; i < j->n; ++i) if (j->ok[i]) return FX_OK; return FX_FAIL; } } }

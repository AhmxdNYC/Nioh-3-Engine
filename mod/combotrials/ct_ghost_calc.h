// ct_ghost_calc.h - the ghost: how the player's body and weapons were held at each moment of a trial, and the file that keeps it (pure; tests/ct_ghost_test.cpp).
// A pose is what the game's own animation leaves behind: for every bone its turn and place against its parent. It is kept for the body only; every piece of
// clothing has the same joint numbers, so the game's own way (176940) gives it to whatever is worn when the ghost is shown. Weapons have poses of their own.
// Layouts and sums as read in the game's code: turns are plain quaternions x y z w, a child = parent's turn * (parent's size * place) + parent's place.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "ct_trial_calc.h"

#define CG_BONES 600        // more than this in one skeleton: not kept
#define CG_JOINTS 1024
#define CG_TRACKS 24        // the body, what he has in his hands during the trial and what hangs on his back and hips, each from the moment it is first there
#define CG_GEAR 64          // slot of such a piece: this + its place among the models he wears
#define CG_ACTS 512         // actions kept with it, for a body of its own (ct_double.h)
#define CG_STEP_MS 30.0     // one pose at most this often; in between the ghost's bones are turned smoothly
#define CG_MS_MAX 90000
#define CG_BYTES_MAX (24u * 1024 * 1024)
#define CG_UNIT .02f        // of a bone's place, in the game's units (1 = 1 cm); up to 655 of them
#define CG_GAP_MS 200       // no pose for longer than this: the ghost stands still there, it does not glide

typedef struct { float scale[3]; int32_t parent; float q[4], p[4]; } CgLocal;  // the game's, 0x30 bytes
typedef struct { float p[3], q[4], s[3]; } CgXf;
typedef struct { int16_t q[4], p[3]; } CgBone;
typedef struct { int n, joints, slot; int16_t map[CG_JOINTS]; int16_t parent[CG_BONES]; float scale[CG_BONES][3]; } CgTrack;  // map: joint number -> bone, -1 = none; slot: 0 = the body, else 1 + the weapon's place in his list
typedef struct { int32_t ms; uint32_t act; } CgAct;  // from this time on he did this action (the game's number of it)
typedef struct {
    CgTrack t[CG_TRACKS]; int tracks;
    CgAct a[CG_ACTS]; int acts;
    int frames; uint32_t frameBytes, cap; uint8_t* data;  // frame = int32 ms, then per track: uint32 there, CgXf, CgBone[n]
    int full; uint32_t key;                               // key = the trial it belongs to
} CgClip;

// ---- sums
static inline void CgQMul(const float* a, const float* b, float* o) {
    const float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], y = a[3] * b[1] + a[1] * b[3] + a[2] * b[0] - a[0] * b[2];
    const float z = a[3] * b[2] + a[2] * b[3] + a[0] * b[1] - a[1] * b[0], w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    o[0] = x; o[1] = y; o[2] = z; o[3] = w;
}
static inline void CgTurn(const float* q, const float* v, float* o) {
    const float tx = 2 * (q[1] * v[2] - q[2] * v[1]), ty = 2 * (q[2] * v[0] - q[0] * v[2]), tz = 2 * (q[0] * v[1] - q[1] * v[0]);
    const float x = v[0] + q[3] * tx + q[1] * tz - q[2] * ty, y = v[1] + q[3] * ty + q[2] * tx - q[0] * tz, z = v[2] + q[3] * tz + q[0] * ty - q[1] * tx;
    o[0] = x; o[1] = y; o[2] = z;
}
static inline void CgUnder(const CgXf* a, const CgXf* b, CgXf* o) {  // b, seen from a -> in the world
    CgXf r; float v[3];
    for (int i = 0; i < 3; ++i) { v[i] = a->s[i] * b->p[i]; r.s[i] = a->s[i] * b->s[i]; }
    CgTurn(a->q, v, r.p);
    for (int i = 0; i < 3; ++i) r.p[i] += a->p[i];
    CgQMul(a->q, b->q, r.q);
    *o = r;
}
static inline float CgYaw(const float* q) { static const float z[3] = {0, 0, 1}; float o[3]; CgTurn(q, z, o); return atan2f(o[0], o[2]); }  // where it faces, seen from above
typedef struct { float from[3], to[3], yaw; } CgMove;                 // the recorded start, where it shall be, and turned by how much
static inline void CgMoved(const CgMove* m, CgXf* x) {
    const float q[4] = {0, sinf(m->yaw / 2), 0, cosf(m->yaw / 2)};
    float v[3] = {x->p[0] - m->from[0], x->p[1] - m->from[1], x->p[2] - m->from[2]};
    CgTurn(q, v, x->p);
    for (int i = 0; i < 3; ++i) x->p[i] += m->to[i];
    CgQMul(q, x->q, x->q);
}
static inline int CgXfOk(const CgXf* x) {
    for (int i = 0; i < 3; ++i) if (!(fabsf(x->p[i]) < 1e7f) || !(fabsf(x->s[i]) < 100)) return 0;
    const float n = x->q[0] * x->q[0] + x->q[1] * x->q[1] + x->q[2] * x->q[2] + x->q[3] * x->q[3];
    return n > .8f && n < 1.2f;
}
static inline void CgMix(const float* a, const float* b, float u, float* o) {  // the short way round
    const float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3], k = d < 0 ? -u : u;
    float n = 0;
    for (int i = 0; i < 4; ++i) { o[i] = a[i] * (1 - u) + b[i] * k; n += o[i] * o[i]; }
    n = n > 1e-9f ? 1 / sqrtf(n) : 0;
    for (int i = 0; i < 4; ++i) o[i] *= n;
    if (n == 0) o[3] = 1;
}

// ---- keeping poses
static inline uint32_t CgKey(const CtTrial* t) {  // the buttons and times: a new title is still the same trial
    uint32_t h = 2166136261u;
#define CG_MIX(v) do { const uint32_t x_ = (uint32_t)(v); for (int b_ = 0; b_ < 32; b_ += 8) h = (h ^ (x_ >> b_ & 255)) * 16777619u; } while (0)
    CG_MIX(t->n);
    for (int i = 0; i < t->n; ++i) {
        const CtStep* s = &t->s[i];
        CG_MIX(s->act); CG_MIX(s->wait); CG_MIX(s->delay); CG_MIX(s->press.nin);
        for (int k = 0; k < s->press.nin; ++k) CG_MIX(s->press.in[k]);
    }
#undef CG_MIX
    return h;
}
static inline uint32_t CgTrackBytes(int n) { return 4 + (uint32_t)sizeof(CgXf) + ((uint32_t)n * (uint32_t)sizeof(CgBone) + 3 & ~3u); }
static inline uint32_t CgFrameBytes(const CgClip* c) { uint32_t b = 4; for (int i = 0; i < c->tracks; ++i) b += CgTrackBytes(c->t[i].n); return b; }
static inline uint8_t* CgFrame(const CgClip* c, int i) { return c->data + (size_t)i * c->frameBytes; }
static inline uint8_t* CgPart(const CgClip* c, uint8_t* f, int track) { f += 4; for (int i = 0; i < track; ++i) f += CgTrackBytes(c->t[i].n); return f; }
static inline int CgTime(const CgClip* c, int i) { int32_t t; memcpy(&t, CgFrame(c, i), 4); return t; }
static inline int CgTrackOf(CgTrack* t, const int16_t* map, int joints, const CgLocal* pose, int n) {  // 0 = this skeleton cannot be kept
    if (n < 1 || n > CG_BONES || joints < 1 || joints > CG_JOINTS) return 0;
    t->n = n; t->joints = joints;
    for (int i = 0; i < joints; ++i) { if (map[i] >= n) return 0; t->map[i] = map[i] < 0 ? -1 : map[i]; }
    for (int i = 0; i < n; ++i) {
        if (pose[i].parent >= i || pose[i].parent < -1) return 0;  // parents come first, as the game needs it itself
        t->parent[i] = (int16_t)pose[i].parent;
        for (int k = 0; k < 3; ++k) t->scale[i][k] = pose[i].scale[k];
    }
    return 1;
}
static inline int CgSame(const CgTrack* t, const int16_t* map, int joints, int n) {
    if (t->n != n || t->joints != joints) return 0;
    for (int i = 0; i < joints; ++i) if (t->map[i] != (map[i] < 0 ? -1 : map[i])) return 0;
    return 1;
}
static inline int16_t CgShort(float v, float unit, int* bad) { const float x = v / unit; if (!(x > -32767.f && x < 32767.f)) { *bad = 1; return 0; } return (int16_t)(x < 0 ? x - .5f : x + .5f); }
static inline int CgPut(uint8_t* part, const CgXf* at, const CgLocal* pose, int n) {  // 1 = kept
    CgBone* b = (CgBone*)(part + 4 + sizeof(CgXf));
    int bad = !CgXfOk(at);
    const uint32_t there = 1;
    for (int i = 0; i < n && !bad; ++i) {
        for (int k = 0; k < 4; ++k) b[i].q[k] = CgShort(pose[i].q[k], 1 / 32760.f, &bad);
        for (int k = 0; k < 3; ++k) b[i].p[k] = CgShort(pose[i].p[k], CG_UNIT, &bad);
    }
    if (bad) return 0;
    memcpy(part + 4, at, sizeof *at); memcpy(part, &there, 4);
    return 1;
}
static inline int CgNext(CgClip* c, int ms) {  // room for a pose at this time; -1 = there is none
    if (c->frames && ms <= CgTime(c, c->frames - 1)) return -1;
    if ((size_t)(c->frames + 1) * c->frameBytes > c->cap || (c->frames && ms - CgTime(c, 0) > CG_MS_MAX)) { c->full = 1; return -1; }
    uint8_t* f = CgFrame(c, c->frames);
    memset(f, 0, c->frameBytes); const int32_t t = ms; memcpy(f, &t, 4);
    return c->frames++;
}
static inline void CgCut(CgClip* c, int from, int to, int zero) {  // keeps the poses of from .. to, times counted from zero
    int n = 0;
    for (int i = 0; i < c->frames; ++i) {
        const int32_t ms = CgTime(c, i), t = ms - zero;
        uint32_t body; memcpy(&body, CgFrame(c, i) + 4, 4);
        if (ms < from || ms > to || !body) continue;
        memmove(CgFrame(c, n), CgFrame(c, i), c->frameBytes); memcpy(CgFrame(c, n++), &t, 4);
    }
    c->frames = n;
    // the actions of that time, and first the one he was in when it began
    n = 0;
    for (int i = 0; i < c->acts; ++i) {
        CgAct a = c->a[i];
        if (a.ms > to) break;
        if (a.ms <= from) { a.ms = from; n = 0; }
        a.ms -= zero; c->a[n++] = a;
    }
    c->acts = n;
}
static inline int CgActAdd(CgClip* c, int ms, uint32_t act) {  // 1 = kept
    if (c->acts >= CG_ACTS || (c->acts && ms < c->a[c->acts - 1].ms)) return 0;
    c->a[c->acts].ms = ms; c->a[c->acts++].act = act;
    return 1;
}
static inline int CgActsDue(const CgClip* c, double ms) { int n = 0; while (n < c->acts && c->a[n].ms <= ms) ++n; return n; }  // how many of them have begun by then

// ---- showing them
typedef struct { CgXf at; float q[CG_BONES][4], p[CG_BONES][3]; } CgPose;
// One more thing to keep, from now on: in the poses before it was not there. 0 = no room, or this skeleton cannot be kept
static inline int CgAdd(CgClip* c, int slot, const int16_t* map, int joints, const CgLocal* pose, int n) {
    if (c->tracks >= CG_TRACKS || !CgTrackOf(&c->t[c->tracks], map, joints, pose, n)) return 0;
    const uint32_t was = c->frameBytes, now = (c->tracks ? was : 4) + CgTrackBytes(n);
    if ((size_t)(c->frames + 1) * now > c->cap) return 0;
    for (int i = c->frames; i-- > 0;) { memmove(c->data + (size_t)i * now, c->data + (size_t)i * was, was); memset(c->data + (size_t)i * now + was, 0, now - was); }  // from the end: none is overwritten
    c->t[c->tracks++].slot = slot; c->frameBytes = now;
    return 1;
}
static inline int CgAt(const CgClip* c, int track, double ms, CgPose* o) {  // 0 = it was not there at that time (a weapon put away)
    int a = 0, b = c->frames - 1;
    if (track >= c->tracks || !c->frames) return 0;
    while (a < b) { const int m = (a + b + 1) / 2; if (CgTime(c, m) <= ms) a = m; else b = m - 1; }
    b = a + 1 < c->frames ? a + 1 : a;
    const int ta = CgTime(c, a), tb = CgTime(c, b);
    const uint8_t *fa = CgPart(c, CgFrame(c, a), track), *fb = CgPart(c, CgFrame(c, b), track);
    uint32_t ia, ib; memcpy(&ia, fa, 4); memcpy(&ib, fb, 4);
    if (!ia) return 0;
    const float u = !ib || tb <= ta || tb - ta > CG_GAP_MS || ms <= ta ? 0 : ms >= tb ? 1 : (float)((ms - ta) / (tb - ta));
    CgXf xa, xb; memcpy(&xa, fa + 4, sizeof xa); memcpy(&xb, fb + 4, sizeof xb);
    for (int i = 0; i < 3; ++i) { o->at.p[i] = xa.p[i] + (xb.p[i] - xa.p[i]) * u; o->at.s[i] = xa.s[i]; }
    CgMix(xa.q, xb.q, u, o->at.q);
    const CgBone *ba = (const CgBone*)(fa + 4 + sizeof(CgXf)), *bb = (const CgBone*)(fb + 4 + sizeof(CgXf));
    for (int i = 0; i < c->t[track].n; ++i) {
        float qa[4], qb[4];
        for (int k = 0; k < 4; ++k) { qa[k] = ba[i].q[k] / 32760.f; qb[k] = bb[i].q[k] / 32760.f; }
        CgMix(qa, qb, u, o->q[i]);
        for (int k = 0; k < 3; ++k) o->p[i][k] = (ba[i].p[k] + (bb[i].p[k] - ba[i].p[k]) * u) * CG_UNIT;
    }
    return 1;
}
static inline void CgBoneOut(const CgTrack* t, const CgPose* o, int from, CgLocal* to) {
    for (int k = 0; k < 3; ++k) { to->scale[k] = t->scale[from][k]; to->p[k] = o->p[from][k]; }
    for (int k = 0; k < 4; ++k) to->q[k] = o->q[from][k];
}
// The pose into a skeleton with a map of its own, joint by joint; what only that one has stays as it is. Returns the parent of the first bone taken (that is
// where a piece of clothing is attached), -1 = the top, CG_ALONE = it has none of these joints: the body does not carry it. from: 0, or 1 = without joint 0,
// the root: a piece of clothing keeps its own (176940 begins at joint 1, too). pose null = only asked.
#define CG_ALONE -2
static inline int CgSpread(const CgTrack* t, const CgPose* o, const int16_t* map, int joints, CgLocal* pose, int n, int from) {
    int first = CG_ALONE;
    for (int j = from; j < joints && j < t->joints; ++j) {
        const int a = t->map[j], b = map[j];
        if (a < 0 || b < 0 || b >= n) continue;
        if (pose) CgBoneOut(t, o, a, &pose[b]);
        if (j && first == CG_ALONE) first = t->parent[a];
    }
    return first;
}
static inline void CgWorld(const CgTrack* t, const CgPose* o, int bone, CgXf* w) {  // where that bone is
    int up[CG_BONES], n = 0;
    for (int b = bone; b >= 0 && n < CG_BONES; b = t->parent[b]) up[n++] = b;
    *w = o->at;
    while (n--) { CgXf l; const int b = up[n]; for (int k = 0; k < 3; ++k) { l.p[k] = o->p[b][k]; l.s[k] = t->scale[b][k]; } memcpy(l.q, o->q[b], sizeof l.q); CgUnder(w, &l, w); }
}

static inline int CgPoseOf(CgTrack* t, CgPose* o, const CgXf* at, const int16_t* map, int joints, const CgLocal* pose, int n) {  // a skeleton as it is now
    if (!CgXfOk(at) || !CgTrackOf(t, map, joints, pose, n)) return 0;
    o->at = *at;
    for (int i = 0; i < n; ++i) { memcpy(o->q[i], pose[i].q, sizeof o->q[i]); memcpy(o->p[i], pose[i].p, sizeof o->p[i]); }
    return 1;
}
// Is this piece where the body carries it? The distance, or below 0: it is not carried by the body, it is placed in another way (or not at all). Such a piece has no part in the ghost.
#define CG_NEAR 30.f
static inline float CgOff3(const CgXf* a, const CgXf* b) { float d = 0; for (int i = 0; i < 3; ++i) { const float x = fabsf(a->p[i] - b->p[i]); if (x > d) d = x; } return d; }
static inline float CgGap(const CgTrack* t, const CgPose* body, const int16_t* map, int joints, int n, const CgXf* is) {
    CgXf w; const int up = CgSpread(t, body, map, joints, 0, n, 1);
    if (up == CG_ALONE || !CgXfOk(is)) return -1;
    if (up < 0) w = body->at; else CgWorld(t, body, up, &w);
    return CgOff3(is, &w);
}
// A small thing with bones of its own, close to him but not where the clothes sit: a sheath, a weapon on his back, a charm at the hip. Its first joint numbers are the ones of
// the body's root by chance, and the game hangs it on a bone in another way: neither the body's pose nor CgGap says anything about it. Its own place and pose are kept.
#define CG_HANGS 300.f
#define CG_HANGS_BONES 128
static inline int CgHangs(const CgXf* body, const CgXf* is, int n, float gap) { return n <= CG_HANGS_BONES && !(gap >= 0 && gap <= CG_NEAR) && CgXfOk(is) && fabsf(is->p[0]) + fabsf(is->p[1]) + fabsf(is->p[2]) > 1 && CgOff3(is, body) < CG_HANGS; }  // at 0 0 0: nobody places it

#define CG_VERSION 3  // of the file, on its own: a trial's format does not change with it. 2 is read, too: it has no actions. Another number = no ghost here, the trial itself is played as ever
// ---- the file: "CTGHOST" and the version as one digit, key, tracks, frames, bytes of a frame, the tracks, the number of actions and the actions, the poses, a check sum. Nobody's name is in it. Read as strictly as a trial.
typedef struct { char magic[8]; uint32_t key, tracks, frames, frameBytes; } CgHead;
static inline uint32_t CgSum(const uint8_t* p, size_t n) { uint32_t h = 2166136261u; for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u; return h; }
static inline size_t CgFileBytes(const CgClip* c) { size_t b = sizeof(CgHead) + 4 + 4 + (size_t)c->acts * sizeof(CgAct); for (int i = 0; i < c->tracks; ++i) b += 12 + (size_t)c->t[i].joints * 2 + (size_t)c->t[i].n * 14; return b + (size_t)c->frames * c->frameBytes; }
static inline size_t CgWrite(const CgClip* c, uint8_t* out) {  // out has CgFileBytes
    CgHead h; uint8_t* w = out;
    memcpy(h.magic, "CTGHOST", 7); h.magic[7] = '0' + CG_VERSION; h.key = c->key; h.tracks = (uint32_t)c->tracks; h.frames = (uint32_t)c->frames; h.frameBytes = c->frameBytes;
    memcpy(w, &h, sizeof h); w += sizeof h;
    for (int i = 0; i < c->tracks; ++i) {
        const CgTrack* t = &c->t[i]; const int32_t n[3] = {t->n, t->joints, t->slot};
        memcpy(w, n, 12); w += 12; memcpy(w, t->map, (size_t)t->joints * 2); w += t->joints * 2; memcpy(w, t->parent, (size_t)t->n * 2); w += t->n * 2; memcpy(w, t->scale, (size_t)t->n * 12); w += t->n * 12;
    }
    const uint32_t na = (uint32_t)c->acts; memcpy(w, &na, 4); w += 4; memcpy(w, c->a, na * sizeof(CgAct)); w += na * sizeof(CgAct);
    memcpy(w, c->data, (size_t)c->frames * c->frameBytes); w += (size_t)c->frames * c->frameBytes;
    const uint32_t s = CgSum(out, (size_t)(w - out)); memcpy(w, &s, 4);
    return (size_t)(w - out) + 4;
}
static inline int CgRead(CgClip* c, const uint8_t* f, size_t n) {  // into c->data, which has c->cap bytes. 0 = no good ghost
    CgHead h; uint32_t s; const uint8_t *r = f, *end;
    c->tracks = c->frames = c->full = c->acts = 0;
    if (n < sizeof h + 4) return 0;
    end = f + n - 4;
    memcpy(&h, f, sizeof h); memcpy(&s, end, 4); r += sizeof h;
    if (memcmp(h.magic, "CTGHOST", 7) || (h.magic[7] != '0' + CG_VERSION && h.magic[7] != '2') || n > CG_BYTES_MAX || s != CgSum(f, n - 4) || h.tracks < 1 || h.tracks > CG_TRACKS || h.frames < 2 || h.frames > CG_MS_MAX) return 0;
    for (uint32_t i = 0; i < h.tracks; ++i) {
        CgTrack* t = &c->t[i]; int32_t k[3];
        if (end - r < 12) return 0;
        memcpy(k, r, 12); r += 12;
        if (k[0] < 1 || k[0] > CG_BONES || k[1] < 1 || k[1] > CG_JOINTS || end - r < (ptrdiff_t)k[0] * 14 + k[1] * 2) return 0;
        if (i ? k[2] < 1 || k[2] > 2 * CG_GEAR : k[2] != 0) return 0;
        t->n = k[0]; t->joints = k[1]; t->slot = k[2];
        memcpy(t->map, r, (size_t)k[1] * 2); r += k[1] * 2; memcpy(t->parent, r, (size_t)k[0] * 2); r += k[0] * 2; memcpy(t->scale, r, (size_t)k[0] * 12); r += k[0] * 12;
        for (int j = 0; j < t->joints; ++j) if (t->map[j] >= t->n || t->map[j] < -1) return 0;
        for (int b = 0; b < t->n; ++b) { if (t->parent[b] >= b || t->parent[b] < -1) return 0; for (int a = 0; a < 3; ++a) if (!(fabsf(t->scale[b][a]) < 100)) return 0; }
    }
    uint32_t na = 0;
    if (h.magic[7] != '2') {
        if (end - r < 4) return 0;
        memcpy(&na, r, 4); r += 4;
        if (na > CG_ACTS || (size_t)(end - r) < na * sizeof(CgAct)) return 0;
        memcpy(c->a, r, na * sizeof(CgAct)); r += na * sizeof(CgAct);
        for (uint32_t i = 0; i < na; ++i) if (c->a[i].ms < -5000 || c->a[i].ms > CG_MS_MAX + 5000 || (i && c->a[i].ms < c->a[i - 1].ms)) return 0;
    }
    c->tracks = (int)h.tracks; c->frameBytes = CgFrameBytes(c); c->key = h.key;
    const size_t all = (size_t)h.frames * c->frameBytes;
    if (h.frameBytes != c->frameBytes || (size_t)(end - r) != all || all > c->cap) { c->tracks = 0; return 0; }
    memcpy(c->data, r, all); c->frames = (int)h.frames;
    for (int i = 0; i < c->frames; ++i) {
        const int t = CgTime(c, i); int bad = t < -5000 || t > CG_MS_MAX + 5000 || (i && t <= CgTime(c, i - 1));
        for (int k = 0; k < c->tracks && !bad; ++k) { const uint8_t* p = CgPart(c, CgFrame(c, i), k); uint32_t is; CgXf x; memcpy(&is, p, 4); memcpy(&x, p + 4, sizeof x); bad = is > 1 || (is && !CgXfOk(&x)) || (!k && !is); }
        if (bad) { c->frames = c->tracks = 0; return 0; }
    }
    c->acts = (int)na;
    return 1;
}

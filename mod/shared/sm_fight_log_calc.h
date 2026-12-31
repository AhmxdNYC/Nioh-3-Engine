// sm_fight_log_calc.h - the ring behind the Style Meter's fight_log (shared/abi/stylemeter_abi.h). Pure C: no game access, no Win32, no lock
// (the Style Meter glue holds its own lock around push / copy). Tests: shared/tests/sm_fight_log_test.c (stylemeter/build.bat).
#pragma once
#include <string.h>
#include "abi/stylemeter_abi.h"

typedef struct SmFightRing {
    N3SmFight f[N3SMFIGHTLOG_MAX];
    uint32_t lastSeq;  // seq of the newest fight (0 = none)
} SmFightRing;

// one finished fight; returns its seq. grade is clamped to 0 .. 6, the score to 0 .. 7, the name cut to fit. The points / time at each
// rank are added by SmFightPushPts (the newest fight).
static inline uint32_t SmFightPush(SmFightRing* r, int grade, float score, double ms, uint32_t hits, const char* name) {
    const uint32_t seq = ++r->lastSeq;
    N3SmFight* x = &r->f[seq % N3SMFIGHTLOG_MAX];
    memset(x, 0, sizeof *x);
    x->seq = seq;
    x->grade = grade < 0 ? 0 : grade > 6 ? 6 : grade;
    x->score = !(score >= 0.f) ? 0.f : score > 7.f ? 7.f : score;
    x->ms = !(ms > 0.0) ? 0u : ms > 4.0e9 ? 4000000000u : (uint32_t)(ms + 0.5);
    x->hits = hits;
    if (name) { size_t k = strlen(name); if (k > sizeof x->name - 1) k = sizeof x->name - 1; memcpy(x->name, name, k); x->name[k] = 0; }
    return x->seq;
}
static inline uint32_t SmFightMs(double ms) { return !(ms > 0.0) ? 0u : ms > 4.0e9 ? 4000000000u : (uint32_t)(ms + 0.5); }
// the newest fight's points, hit penalty, time average and time at each rank (pctAt = % of the fight at each rank, as on the card)
static inline void SmFightPushPts(SmFightRing* r, float pts, float penalty, float rawAvg, const float* pctAt, double ms) {
    if (!r->lastSeq) return;
    N3SmFight* x = &r->f[r->lastSeq % N3SMFIGHTLOG_MAX];
    x->pts = pts == pts ? pts : 0.f;
    x->penalty = penalty > 0.f ? penalty : 0.f;
    x->rawAvg = rawAvg > 0.f ? (rawAvg > 7.f ? 7.f : rawAvg) : 0.f;
    for (int i = 0; i < 7; ++i) x->atRankMs[i] = pctAt && pctAt[i] > 0.f ? SmFightMs(ms * (double)pctAt[i] / 100.0) : 0u;
}
// copies the fights with seq > afterSeq (oldest first, at most N3SMFIGHTLOG_MAX: older ones have left the ring) into out->f, sets
// out->lastSeq / out->n. The caller fills the state fields (on, rating, ...).
static inline int SmFightCopy(const SmFightRing* r, uint32_t afterSeq, N3SmFightLog* out) {
    out->lastSeq = r->lastSeq; out->n = 0;
    if (afterSeq >= r->lastSeq) return 0;
    uint32_t from = afterSeq + 1;
    if (r->lastSeq - afterSeq > N3SMFIGHTLOG_MAX) from = r->lastSeq - N3SMFIGHTLOG_MAX + 1;
    for (uint32_t s = from; s <= r->lastSeq; ++s) out->f[out->n++] = r->f[s % N3SMFIGHTLOG_MAX];
    return out->n;
}

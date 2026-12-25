// combat_mind_calc.h - the service "runmind" (shared/abi/runmind_abi.h): what a run wants of its enemies' minds, and who can play them. Pure: tests/combat_mind_test.c.
#pragma once
#include <string.h>
#include "../../shared/abi/runmind_abi.h"
typedef struct { N3RunMind m; char owner[16], who[16]; uint64_t wantAt, hereAt; int here; } MnState;   // wantAt 0 = no wish
static int MnFresh(uint64_t at, uint64_t now) { return at && (now < at || now - at < N3_RUNMIND_LEASE_MS); }
static int MnOk(const N3RunMind* m) { return m->attackers >= 1 && m->attackersBig >= m->attackers && m->attackersBig <= 8 && m->ratePct >= 50 && m->ratePct <= 200; }
static int MnWant(MnState* s, const char* owner, const N3RunMind* m, uint64_t now) {
    if (!owner || !owner[0]) return 0;
    if (MnFresh(s->wantAt, now) && strncmp(s->owner, owner, sizeof s->owner - 1)) return 0;
    if (!m) { s->wantAt = 0; return 1; }
    if (m->size < sizeof *m || !MnOk(m)) return 0;
    s->m = *m; s->m.size = sizeof s->m; memset(s->owner, 0, sizeof s->owner); strncpy(s->owner, owner, sizeof s->owner - 1); s->wantAt = now ? now : 1; return 1;
}
static int MnGet(const MnState* s, N3RunMind* out, uint64_t now) {
    if (!out || out->size < 8 || !MnFresh(s->wantAt, now)) return 0;
    const uint32_t z = out->size < sizeof *out ? out->size : (uint32_t)sizeof *out; memcpy(out, &s->m, z); out->size = z; return 1;
}
static int MnHere(MnState* s, const char* owner, int state, uint64_t now) {
    if (!owner || !owner[0] || state < N3RM_CANNOT || state > N3RM_RUNS) return 0;
    memset(s->who, 0, sizeof s->who); strncpy(s->who, owner, sizeof s->who - 1); s->here = state; s->hereAt = now ? now : 1; return 1;
}
static int MnNow(const MnState* s, uint64_t now) { return s->here == N3RM_CANNOT ? N3RM_CANNOT : MnFresh(s->hereAt, now) ? s->here : N3RM_NONE; }

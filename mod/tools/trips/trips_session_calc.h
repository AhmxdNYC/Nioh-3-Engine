// trips_session_calc.h - who says that a mode is on (service "session"). Pure: tests/trips_session_test.c.
#pragma once
#include <stdint.h>
#include <string.h>
#include "../../shared/abi/session_abi.h"
#define SS_N 12
typedef struct { struct { char owner[16]; uint32_t until; } h[SS_N]; uint32_t clock; } SsState;   // clock: running time in ms, 0 at the start
// At most 100 ms a frame: a load or a pause stops the modes and the readers alike, so it must not end a lease either
static void SsStep(SsState* s, uint32_t dt) { s->clock += dt > 100 ? 100 : dt; }
static int SsLive(const SsState* s, int i) { return s->h[i].owner[0] && (int32_t)(s->h[i].until - s->clock) > 0; }
static int SsHold(SsState* s, const char* owner, int on) {
    int at = -1; if (!owner || !owner[0]) return 0;
    for (int i = 0; i < SS_N; ++i) if (!strncmp(s->h[i].owner, owner, sizeof s->h[i].owner - 1)) at = i;
    if (!on) { if (at >= 0) memset(&s->h[at], 0, sizeof s->h[at]); return 1; }
    for (int i = 0; i < SS_N && at < 0; ++i) if (!SsLive(s, i)) at = i;
    if (at < 0) return 0;
    memset(&s->h[at], 0, sizeof s->h[at]); strncpy(s->h[at].owner, owner, sizeof s->h[at].owner - 1); s->h[at].until = s->clock + N3_SESSION_LEASE_MS; return 1;
}
static int SsAny(const SsState* s) { for (int i = 0; i < SS_N; ++i) if (SsLive(s, i)) return 1; return 0; }
static int SsAnswer(int mode, int trip, int run) { return (mode ? N3SESSION_MODE : 0) | (trip ? N3SESSION_TRIP : 0) | (run ? N3SESSION_RUN : 0); }

// player_read_calc.h - pure rules over the player's Ki window, Ki pulse and i-frame flag bits (no game access). T-static tool:
// compiled into the Frame Meter and the Style Meter (each reads the player itself through common/player_read.h; no meter hosts the other).
// Moved verbatim from frame_meter/frame_meter.h (tests: Nioh3Training/tests/frame_meter_test.c includes it through frame_meter.h).
#ifndef N3_PLAYER_READ_CALC_H
#define N3_PLAYER_READ_CALC_H
// KiTick K+0x74 counts down from about 30. Closed at 0 and below, and a stuck high timer is not the window.
static inline int FmKiWindowOpen(float kt74) { return kt74 == kt74 && kt74 > 0.05f && kt74 <= 31.f; }
// #36095: the game's perfect flag is on while this same timer is in (0, 4]. Same floor as the open window.
static inline int FmKiPerfect(float kt74) { return kt74 == kt74 && kt74 > 0.05f && kt74 <= 4.f; }
// Cyan is the press, not the timer. A swing with no R1 still counts through 4 (#36404).
static inline int FmKiPressPerfect(int open, int r1Edge, float kt74) { return open && r1Edge && FmKiPerfect(kt74); }

// v2 (pc/ki-pulse-success). The old rule (frame_meter.h) matched log #2231 (probe-1332 t+290906): action 0x6248 -> 0x6249, motion
// 4100 -> 4110, Ki 1019.5 -> 921.1. Ki went DOWN by 98: that is the second hit of the combo, not a pulse, so the old check
// only lit on a second attack press. A pulse gives Ki back. In the vpad misses (#2301) the window K+0x74 counts down from
// about 30 to 0 and the pool K+0x5C drains into Ki by at most about 3.5 Ki per sample (~10 ms) near the end; Ki never
// jumps. Landed = while the window still had time left (previous K+0x74 above 3), either Ki jumps up by at least 15 and
// by at least 60 % of the pool in one sample, or the window closes early (K+0x74 <= 0) with Ki going up.
// Ki going down in the same sample (a new attack) is never a land. Unproven in game: no real pulse is logged yet.
typedef struct { int have; float t74, pool, ki; } FmPulseWatch;
static inline int FmKiPulseLanded2(float pt74, float t74, float ppool, float pki, float ki) {
    float rise;
    if (!(pt74 == pt74 && t74 == t74 && ppool == ppool && pki == pki && ki == ki)) return 0;
    if (pt74 <= 3.f || pt74 > 31.f) return 0;
    rise = ki - pki;
    if (rise <= 0.f) return 0;
    if (rise >= 15.f && rise >= 0.6f * ppool) return 1;
    return t74 <= 0.05f && rise >= 5.f;
}
static inline int FmKiPulseStep2(FmPulseWatch* w, float t74, float pool, float ki) {
    int hit = w->have && FmKiPulseLanded2(w->t74, t74, w->pool, w->ki, ki);
    w->have = 1; w->t74 = t74; w->pool = pool; w->ki = ki;
    return hit;
}
// #36086 idle refill: the window is already closed and the after-time is 0, so a Ki rise to the cap is not a press.
// 0 = not a press, 1 = full window, 2 = perfect (previous timer <= 4).
static inline int FmKiPulseGrade(float pt74, float t74, float pki, float ki, float slop, float pt7c) {
    if (!(pt74 == pt74 && t74 == t74 && pki == pki && ki == ki)) return 0;
    if (pt74 < 0.f || pt74 > 31.f) return 0;
    if (t74 > -0.5f || t74 < -1.5f) return 0;
    if (ki - pki < (pt74 > 0.f ? 1.f : 8.f)) return 0;
    if (pt74 <= 0.f && !(pt7c > 0.f)) return 0;
    return pt74 <= 4.f + slop ? 2 : 1;
}

enum { FMF_NODMG = 1, FMF_EAA = 2, FMF_GUARD = 4, FMF_EA7 = 8 };  // human #37361: special-move flags on the I-FR row
#endif

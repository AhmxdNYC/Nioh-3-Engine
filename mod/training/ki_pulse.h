// human 2026-12-15 (overnight "training tools" brainstorm): Ki Pulse timing trainer. Pure logic, no game reads; the game glue is
// ki_pulse_game.h, the panel ki_pulse_draw.h, the offline test tests/ki_pulse_test.c.
// Why: the Ki Pulse (R1 after an attack, recovers Ki; perfect = in the last part of the window) is the Nioh mechanic players say they
// never master (PC Gamer 2026: "I still can't master one of Nioh's simplest mechanics"), and the in-game cue is a short particle flash.
// Signals (frame meter, proven live #36095 / #36086, notes in frame_meter.h): the window timer K+0x74 (K = [actor+0x3A0]+0x98) counts
// down from about 31 to 0 while the window is open; the game's perfect flag is on while it is in (0, 4]. A pulse sets it to about -1
// with Ki going up; the previous sample's timer is where the press landed (<= 4 + 1 slop = perfect, FmKiPulseGrade).
// Read only: nothing is written to the game and no input is touched.
#ifndef KI_PULSE_TRAINER_H
#define KI_PULSE_TRAINER_H
#include <stdint.h>
#include <stdio.h>
#define KPT_OPEN_MAX 31.f      // the window timer's start value (FmKiWindowOpen: (0.05, 31])
#define KPT_PERFECT_MAX 4.f    // the game's perfect part (FmKiPerfect)
#define KPT_SLOP 1.f           // FmKiPulseGrade slop (one sample)
#define KPT_HIST 10
enum { KPT_EV_NONE = 0, KPT_EV_OPEN, KPT_EV_PERFECT, KPT_EV_EARLY, KPT_EV_EXPIRED };
enum { KPT_G_NONE = 0, KPT_G_EARLY = 1, KPT_G_PERFECT = 2, KPT_G_MISSED = 3 };
typedef struct { float t74; int grade; float earlyMs; } KptShot;   // where a pulse landed (timer left), its grade, ms before the perfect part
typedef struct {
    int have; float pT74, pKi, pT7c; double pT;    // previous sample
    int open; double t0;                           // the window is open (since t0, game ms)
    float rate;                                    // timer units per game ms (measured while the window runs down; 0 = not yet)
    float liveT74;                                 // the timer now (-1 when closed): the panel's moving line
    int windows, pulses, perfects, early, missed, streak, bestStreak;
    KptShot last; KptShot hist[KPT_HIST]; int nh;     // newest first
} KptTrain;
static inline void KptReset(KptTrain* k) {
    k->have = 0; k->pT74 = k->pKi = k->pT7c = 0; k->pT = 0; k->open = 0; k->t0 = 0; k->rate = 0; k->liveT74 = -1;
    k->windows = k->pulses = k->perfects = k->early = k->missed = k->streak = k->bestStreak = 0;
    k->last.t74 = -1; k->last.grade = KPT_G_NONE; k->last.earlyMs = 0; k->nh = 0;
}
static inline int KptOpenT(float t) { return t == t && t > 0.05f && t <= KPT_OPEN_MAX; }
// the game's own grade of a press (copy of FmKiPulseGrade): 0 none, 1 full window, 2 perfect
static inline int KptGrade(float pt74, float t74, float pki, float ki, float pt7c) {
    if (!(pt74 == pt74 && t74 == t74 && pki == pki && ki == ki)) return 0;
    if (pt74 < 0.f || pt74 > KPT_OPEN_MAX) return 0;
    if (t74 > -0.5f || t74 < -1.5f) return 0;
    if (ki - pki < (pt74 > 0.f ? 1.f : 8.f)) return 0;
    if (pt74 <= 0.f && !(pt7c > 0.f)) return 0;
    return pt74 <= KPT_PERFECT_MAX + KPT_SLOP ? 2 : 1;
}
// ms between a timer value and the start of the perfect part (0 when inside it); the measured rate, else 60 units / s
static inline float KptEarlyMs(const KptTrain* k, float t74) {
    const float over = t74 - KPT_PERFECT_MAX - KPT_SLOP;
    if (over <= 0.f) return 0.f;
    return over / (k->rate > 0.f ? k->rate : 0.06f);
}
static inline void KptPush(KptTrain* k, KptShot s) {
    for (int i = KPT_HIST - 1; i > 0; --i) k->hist[i] = k->hist[i - 1];
    k->hist[0] = s; if (k->nh < KPT_HIST) k->nh++;
    k->last = s;
}
// One sample (game ms, the window timer, Ki, the after-time K+0x7C). Returns KPT_EV_*.
static inline int KptStep(KptTrain* k, double t, float t74, float ki, float t7c) {
    int ev = KPT_EV_NONE;
    const int open = KptOpenT(t74);
    if (k->have) {
        const int g = KptGrade(k->pT74, t74, k->pKi, ki, k->pT7c);
        if (g) {  // a pulse
            KptShot s; s.t74 = k->pT74 < 0.f ? 0.f : k->pT74; s.grade = g == 2 ? KPT_G_PERFECT : KPT_G_EARLY; s.earlyMs = g == 2 ? 0.f : KptEarlyMs(k, k->pT74);
            KptPush(k, s); k->pulses++;
            if (g == 2) { k->perfects++; k->streak++; if (k->streak > k->bestStreak) k->bestStreak = k->streak; ev = KPT_EV_PERFECT; }
            else { k->early++; k->streak = 0; ev = KPT_EV_EARLY; }
            k->open = 0;
        } else if (k->open && !open) {
            // ran down to the end with no pulse = missed; cut off mid-window (another attack, a dodge, a hit taken) = not a try
            if (k->pT74 <= 2.f) { KptShot s; s.t74 = 0.f; s.grade = KPT_G_MISSED; s.earlyMs = 0.f; KptPush(k, s); k->missed++; ev = KPT_EV_EXPIRED; }
            else k->windows--;
            k->open = 0;
        }
        // the countdown speed, from consecutive open samples (hitstop pauses it: only falling samples count)
        if (open && KptOpenT(k->pT74) && t74 < k->pT74 && t > k->pT) {
            const float r = (float)((k->pT74 - t74) / (t - k->pT));
            if (r > 0.005f && r < 0.5f) k->rate = k->rate > 0.f ? k->rate * 0.8f + r * 0.2f : r;
        }
    }
    if (open && !k->open && (!k->have || !KptOpenT(k->pT74) || t74 > k->pT74 + 2.f)) {  // a new window
        k->open = 1; k->t0 = t; k->windows++; if (ev == KPT_EV_NONE) ev = KPT_EV_OPEN;
    }
    k->liveT74 = open ? t74 : -1.f;
    k->have = 1; k->pT74 = t74; k->pKi = ki; k->pT7c = t7c; k->pT = t;
    return ev;
}
// 0..1 along the bar for a timer value: the window runs left (31 left) to right (0 = the end); the perfect part is the right end
static inline float KptPos(float t74) { if (t74 > KPT_OPEN_MAX) t74 = KPT_OPEN_MAX; if (t74 < 0.f) t74 = 0.f; return (KPT_OPEN_MAX - t74) / KPT_OPEN_MAX; }
#define KPT_LINES 5
static inline void KptLines(const KptTrain* k, char l[KPT_LINES][64]) {
    const int pct = k->pulses ? (int)(100.0 * k->perfects / k->pulses + 0.5) : 0;
    snprintf(l[0], 64, "Ki Pulse   perfect %d/%d (%d%%)   streak %d (best %d)", k->perfects, k->pulses, pct, k->streak, k->bestStreak);
    snprintf(l[1], 64, "now");
    if (k->last.grade == KPT_G_PERFECT) snprintf(l[2], 64, "last: PERFECT");
    else if (k->last.grade == KPT_G_EARLY) snprintf(l[2], 64, "last: early by %.0f ms", k->last.earlyMs);
    else if (k->last.grade == KPT_G_MISSED) snprintf(l[2], 64, "last: no pulse (window ran out)");
    else snprintf(l[2], 64, "Ki Pulse as the line reaches the green");
    snprintf(l[3], 64, "last %d", k->nh);
    snprintf(l[4], 64, "early %d   missed %d   windows %d", k->early, k->missed, k->windows);
}
#endif

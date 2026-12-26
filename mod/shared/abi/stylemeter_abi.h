// stylemeter_abi.h - "stylemeter" service: Style Meter's recent fight results and its grading rules, for other mods (Boss Rush's end
// card: bossrush/bossrush_style.h). C and C++. No code that runs.
//
//     const N3StyleMeterSvc* s = (const N3StyleMeterSvc*)N3SvcGet(core, N3_STYLEMETER_SVC, 1);
//
// No service = Style Meter off or not installed: the caller shows no style line. The log lives in the Style Meter DLL itself, so it is
// the same with Training on or off (the Combat / Frames tools feed it; the scoring and the results are the DLL's).
// The structs are plain C, fixed size, no pointers. Grow N3SmFightLog only by appending fields and raising N3SMFIGHTLOG_VERSION; the
// caller sets size = sizeof its struct. A new service field bumps N3_STYLEMETER_SVC_VERSION (N3_SVC_HAS before use).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "n3svc.h"

#define N3_STYLEMETER_SVC "stylemeter"
#define N3_STYLEMETER_SVC_VERSION 4u  // 2: rank, 3: rank_rgb, 4: result_hold

#define N3SMFIGHTLOG_VERSION 1
#define N3SMFIGHTLOG_MAX 128      // fights kept (a Boss Rush has at most 96 bosses)

typedef struct N3SmFight {
    uint32_t seq;      // 1, 2, 3 ... in the order the fights ended (this session)
    int32_t grade;     // 0 = D .. 6 = SSS (the result card's grade)
    float score;       // the card's grade score 0 .. 7 (grade = floor(score))
    uint32_t ms;       // fight length, game ms
    uint32_t hits;     // hits taken
    char name[48];     // the boss name(s) on the card ("" = not known)
    float pts;         // the card's final points: all earned - all lost (page 2's total; may be < 0)
    float penalty;     // the hit penalty the card took off its grade score (hits x ResultHitPenalty)
    float rawAvg;      // the meter's time average (rank + gauge) over the fight, before the penalty (ResultHoldPct 0 grades by it)
    uint32_t atRankMs[7];  // game ms the meter spent at each rank D .. SSS during the fight (sums to ms)
} N3SmFight;

typedef struct N3SmFightLog {
    uint32_t size, version;   // in: size = sizeof the caller's struct; out: version = N3SMFIGHTLOG_VERSION
    int32_t on;               // the Style Meter is on now (the Mods page switch)
    int32_t rating;           // it rates boss fights now (it is on), with its own card switched off too
    int32_t fightOn;          // a boss fight is being rated now (its result comes when it ends)
    int32_t endDelayMs;       // [StyleMeter] ResultEndDelayMs: the wait after the last boss death before the result
    uint32_t lastSeq;         // the newest fight's seq (0 = none yet this session)
    int32_t n;                // fights in f[] (seq > afterSeq, oldest first)
    N3SmFight f[N3SMFIGHTLOG_MAX];
} N3SmFightLog;

// fills out with the fights whose seq > afterSeq; returns out->n, or -1 when out is null / too small
typedef int (*N3SmFightLogFn)(uint32_t afterSeq, N3SmFightLog* out);

// Grade a whole Boss Rush run with the Style Meter's own rules (style_result.h SrGradeTime, its current [StyleMeter] Result* settings):
// the grade score from the time at each rank (ResultHoldPct / ResultHoldPctMid / ResultHoldPctSSS shares), minus a hit penalty, the hit
// cap, the S-time rule (ResultSMinSec). The caller sums the fights (bossrush/bossrush_style_calc.h StyleGradeIn).
typedef struct N3SmRunGradeIn {
    double atRankMs[7];  // game ms at each rank D .. SSS, all fights together
    double ms;           // their total
    double area;         // sum of (time average x ms): the average the ResultHoldPct 0 rule grades by
    float penalty;       // grade score taken off for hits (the caller's rule)
    uint32_t capHits;    // hits the hit cap looks at (the caller's rule)
} N3SmRunGradeIn;
typedef struct N3SmRunGradeOut {
    int32_t grade;       // 0 = D .. 6 = SSS
    float score;         // grade score 0 .. 7 (grade = floor(score))
} N3SmRunGradeOut;
// returns 1 graded, 0 bad args
typedef int (*N3SmGradeRunFn)(const N3SmRunGradeIn* in, N3SmRunGradeOut* out);

typedef struct N3StyleMeterSvc {
    N3SvcHeader hdr;                                                      // N3_SVC_HDR(N3StyleMeterSvc, N3_STYLEMETER_SVC_VERSION)
    int (*fight_log)(uint32_t afterSeq, N3SmFightLog* out);               // N3SmFightLogFn, any thread
    int (*grade_run)(const N3SmRunGradeIn* in, N3SmRunGradeOut* out);     // N3SmGradeRunFn, any thread
    int (*rank)(void);  // v2: the live rank now, 0 = D .. 6 = SSS; -1 = no rank (the meter is off or idle). Any thread, a plain read
    uint32_t (*rank_rgb)(int rank);  // version 3: 0xRRGGBB the meter shows this rank (0 = D .. 6 = SSS) in now, with its own colour setting; 0 = no such rank
    void (*result_hold)(int on);  // version 4: 1 = keep the meter's own result cards back, repeated while a run or its end card is up (ends 1.5 s after the last call); 0 = now. Any thread
    // ---- append new fields below, bump N3_STYLEMETER_SVC_VERSION ----
} N3StyleMeterSvc;
N3_SVC_ASSERT_HDR(N3StyleMeterSvc);

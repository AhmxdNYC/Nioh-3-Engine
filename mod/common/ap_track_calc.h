// ap_track_calc.h - human 2026-12-07: Arts Proficiency (AP) tracker, pure logic (no game access; common/tests/ap_track_test.c).
// Game side: common/ap_tracker.h (one tracker per DLL that needs it: the style meter host and the Arts Proficiency panel, batch F).
// What the game does (found 2026-12-06/07 with a damage probe, confirmed by the human in blind tests):
//  - AP is a status object on the player: 357818(char, 0x36D8) != 0 exactly while AP runs. It appears with the first AP move (a full
//    meter alone does nothing) and goes away when AP drains out; strong attacks, martial arts, evade / sheathe cancels and deflects keep it.
//  - object +0x10 (float) = frames since this AP chain started, 60 a second of game time (stops in pauses).
//  - object +0xA0 (int)   = distinct martial arts used in the chain; the hidden level = that + 1, at most 6 (each level adds 0.1 to the
//    hit's AP value: 0.3395 .. 0.8395; the damage code adds it to the hit's damage bonus total).
// Run = boss run: longest chain / total AP time restart on a death, a load (no player / loading) and a boss fight start.
// Points (human 2026-12-07, "for every 10 seconds extended while in AP, a 1.5 % points multiplier"; chosen: live per chain, whole chain
// counts): every point gained while AP runs is scaled by 1 + 1.5 % x full 10 s of the CURRENT chain; back to x1 when the chain ends.
#pragma once
#include <stdint.h>
#define AP_LEVELS 6
#define AP_STEP_MS 10000      // [ArtsProficiency] StepSec 10: chain time per multiplier step
#define AP_STEP_PCT10 15      // [ArtsProficiency] StepPct 1.5: % per step, in tenths
typedef struct {
    int active;               // AP running now
    int level;                // 1..6 while active, 0 otherwise
    double chainMs;           // the current chain's length (game time), 0 when not active
    double runBaseMs;         // chain time already there at the last run reset (a chain running through a reset counts from there)
    double longestMs, totalMs; // this run
    uint32_t chains;          // chains started this run
} ApTrack;
static inline void ApReset(ApTrack* a) { a->active = 0; a->level = 0; a->chainMs = 0; a->runBaseMs = 0; a->longestMs = 0; a->totalMs = 0; a->chains = 0; }
// New run (death / load / boss fight start): the totals restart; a chain that is running keeps going but only counts from now.
static inline void ApRunReset(ApTrack* a) { a->runBaseMs = a->active ? a->chainMs : 0; a->longestMs = 0; a->totalMs = 0; a->chains = a->active ? 1 : 0; }
// One sample. present = the AP object exists, frames = its +0x10, mas = its +0xA0. Returns 1 when a chain started, -1 when one ended.
static inline int ApStep(ApTrack* a, int present, float frames, int mas) {
    if (!present) {
        if (!a->active) return 0;
        a->active = 0; a->level = 0; a->chainMs = 0; a->runBaseMs = 0;
        return -1;
    }
    double ms = frames == frames && frames > 0.f && frames < 1e8f ? (double)frames * 1000.0 / 60.0 : 0.0;
    int r = 0;
    if (!a->active || ms + 500.0 < a->chainMs) {  // a new chain (or the game restarted the object's clock)
        a->active = 1; a->chainMs = 0; a->runBaseMs = 0; a->chains++; r = 1;
    }
    const double d = ms - a->chainMs;
    if (d > 0 && d < 2000.0) a->totalMs += d;  // a jump (stall) is not counted twice
    a->chainMs = ms;
    const double run = ms - a->runBaseMs;
    if (run > a->longestMs) a->longestMs = run;
    int lv = mas + 1; if (lv < 1) lv = 1; if (lv > AP_LEVELS) lv = AP_LEVELS;
    a->level = lv;
    return r;
}
// Points multiplier in tenths of a % for the current chain (0 when AP is off): 15 per full stepMs.
static inline int ApPct10(const ApTrack* a, int stepMs, int stepPct10) {
    if (!a->active || stepMs <= 0 || stepPct10 <= 0) return 0;
    return (int)(a->chainMs / (double)stepMs) * stepPct10;
}
// Batch F: the Arts Proficiency panel runs without the style meter, so it sees a boss fight start itself: the game's boss HP bar
// going from no boss to a boss (*prev = last count, starts 0). Returns 1 on that edge.
static inline int ApBossBarEdge(int* prev, int bossesNow) {
    const int edge = *prev <= 0 && bossesNow > 0;
    *prev = bossesNow > 0 ? bossesNow : 0;
    return edge;
}
// The info panel's lines ([ArtsProficiency] Info 1): title, level pips, current chain, longest / total this run, points multiplier.
#include <stdio.h>
#define AP_LINES 6
static inline void ApLines(const ApTrack* a, int pct10, char out[AP_LINES][48]) {
    char pip[AP_LEVELS + 1]; for (int i = 0; i < AP_LEVELS; ++i) pip[i] = i < a->level ? '#' : '-'; pip[AP_LEVELS] = 0;
    snprintf(out[0], 48, "Arts Proficiency %s", a->active ? "ON" : "off");
    snprintf(out[1], 48, "Level   [%s] %d / %d", pip, a->level, AP_LEVELS);
    snprintf(out[2], 48, "Uptime  %.1f s", a->active ? a->chainMs / 1000.0 : 0.0);
    snprintf(out[3], 48, "Longest %.1f s", a->longestMs / 1000.0);
    snprintf(out[4], 48, "Total   %.1f s", a->totalMs / 1000.0);
    snprintf(out[5], 48, "Points  x%.3f", 1.0 + pct10 / 1000.0);
}

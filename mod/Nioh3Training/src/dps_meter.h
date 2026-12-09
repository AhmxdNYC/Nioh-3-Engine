// human 2026-12-08: DPS meter, pure logic (no game access; tests/dps_meter_test.c). Game side: dps_meter_game.h.
// Input: every HP hit the PLAYER lands on an enemy or boss, with the same number the game shows on screen (the hit's final damage,
// found 2026-12-07 with the damage probe), and a game clock in ms (stops while the game is paused).
// A fight ("encounter") starts with the first hit. Its time runs from the first hit to the LAST hit, so walking around after the
// last hit never lowers the DPS. The fight ends after IdleMs with no hit (or a death / load); the panel keeps its numbers until the
// next hit starts a new fight.
//   DPS       = total damage / (last hit - first hit), at least 1 s (one hit alone is not divided by ~0 s)
//   Last 5 s  = damage in the last WinMs of game time / WinMs (falls to 0 when you stop hitting)
//   Peak 5 s  = the best "Last 5 s" this fight
//   KDPS      = Ki damage dealt / the same fight time (Ki damage = the amount the game's own Ki damage call takes from the target;
//               a guarded hit that only takes Ki also starts / extends the fight)
#pragma once
#include <stdint.h>
#include <stdio.h>
#define DPS_RING 256          // recent hits kept for the rolling window
#define DPS_IDLE_MS 15000     // [DpsMeter] IdleSec 15: no hit for this long ends the fight
#define DPS_WIN_MS 5000       // [DpsMeter] WindowSec 5: the rolling "Last 5 s" window
#define DPS_MIN_SPAN_MS 1000.0
typedef struct { double t; int dmg; } DpsHitRec;
typedef struct {
    int active;               // a fight with hits is running (0 = none yet, or ended: numbers frozen)
    int any;                  // there are numbers to show (a fight ran)
    double firstMs, lastMs;   // game clock of the first / last hit
    int64_t total;
    uint32_t hits, fights;
    int maxHit, lastHit;
    double peakWin;           // best rolling-window damage (sum, not per second)
    double ki;                // Ki damage dealt this fight
    DpsHitRec ring[DPS_RING]; uint32_t head;  // ring[(head - 1) % N] = newest
} DpsMeter;
static inline void DpsInit(DpsMeter* d) { *d = (DpsMeter){0}; }
// Sum of the damage of the hits in (now - winMs, now].
static inline double DpsWinSum(const DpsMeter* d, double now, int winMs) {
    double s = 0; const uint32_t n = d->head < DPS_RING ? d->head : DPS_RING;
    for (uint32_t i = 0; i < n; ++i) {
        const DpsHitRec* r = &d->ring[(d->head - 1 - i) % DPS_RING];
        if (r->t <= now - winMs) break;
        if (r->t <= now) s += r->dmg;
    }
    return s;
}
static inline double DpsSpanMs(const DpsMeter* d) { return d->any ? d->lastMs - d->firstMs : 0.0; }
// Starts a new fight if none is running. Returns 1 when it did.
static inline int DpsStart(DpsMeter* d, double now) {
    if (d->active) return 0;
    const uint32_t fights = d->fights + 1;
    DpsInit(d); d->fights = fights; d->active = 1; d->any = 1; d->firstMs = d->lastMs = now;
    return 1;
}
// One hit the player landed. Returns 1 when it started a new fight.
static inline int DpsHit(DpsMeter* d, double now, int dmg, int winMs) {
    if (dmg <= 0) return 0;
    const int r = DpsStart(d, now);
    d->lastMs = now; d->total += dmg; d->hits++; d->lastHit = dmg; if (dmg > d->maxHit) d->maxHit = dmg;
    d->ring[d->head % DPS_RING] = (DpsHitRec){now, dmg}; d->head++;
    const double w = DpsWinSum(d, now, winMs); if (w > d->peakWin) d->peakWin = w;
    return r;
}
// Ki damage of one player hit (same fight clock). Returns 1 when it started a new fight.
static inline int DpsKi(DpsMeter* d, double now, float ki) {
    if (!(ki > 0.f) || ki > 1e6f) return 0;
    const int r = DpsStart(d, now);
    if (now > d->lastMs) d->lastMs = now;
    d->ki += ki;
    return r;
}
static inline double DpsKiValue(const DpsMeter* d) {
    if (!d->any || d->ki <= 0) return 0.0;
    double s = DpsSpanMs(d); if (s < DPS_MIN_SPAN_MS) s = DPS_MIN_SPAN_MS;
    return d->ki * 1000.0 / s;
}
// Per tick: ends the fight after idleMs without a hit. Returns 1 when it ended now.
static inline int DpsIdle(DpsMeter* d, double now, int idleMs) {
    if (!d->active || now - d->lastMs < idleMs) return 0;
    d->active = 0; return 1;
}
// Death / load: the fight ends (numbers stay on the panel).
static inline int DpsEnd(DpsMeter* d) { if (!d->active) return 0; d->active = 0; return 1; }
static inline double DpsValue(const DpsMeter* d) {
    if (!d->any || d->total <= 0) return 0.0;
    double s = DpsSpanMs(d); if (s < DPS_MIN_SPAN_MS) s = DPS_MIN_SPAN_MS;
    return (double)d->total * 1000.0 / s;
}
static inline void DpsGroup(uint64_t v, char* out, size_t n) {  // 1234567 -> "1,234,567"
    char t[32]; int k = snprintf(t, sizeof t, "%llu", (unsigned long long)v), o = 0;
    for (int i = 0; i < k && o + 1 < (int)n; ++i) { if (i && (k - i) % 3 == 0 && o + 2 < (int)n) out[o++] = ','; out[o++] = t[i]; }
    out[o < (int)n ? o : (int)n - 1] = 0;
}
// The panel's lines. now = game clock (for the rolling window; a finished fight shows 0 there).
#define DPS_LINES 10
static inline void DpsLines(const DpsMeter* d, double now, int winMs, char out[DPS_LINES][48]) {
    char a[32];
    DpsGroup((uint64_t)(DpsValue(d) + 0.5), a, sizeof a);
    snprintf(out[0], 48, "DPS      %s%s", a, d->any && !d->active ? "  (last fight)" : "");
    DpsGroup((uint64_t)(d->total > 0 ? d->total : 0), a, sizeof a); snprintf(out[1], 48, "Damage   %s", a);
    DpsGroup((uint64_t)(DpsKiValue(d) + 0.5), a, sizeof a); snprintf(out[2], 48, "KDPS     %s", a);
    DpsGroup((uint64_t)(d->ki + 0.5), a, sizeof a); snprintf(out[3], 48, "Ki dmg   %s", a);
    snprintf(out[4], 48, "Time     %.1f s", DpsSpanMs(d) / 1000.0);
    DpsGroup(d->hits, a, sizeof a); snprintf(out[5], 48, "Hits     %s", a);
    DpsGroup((uint64_t)d->maxHit, a, sizeof a); snprintf(out[6], 48, "Biggest  %s", a);
    DpsGroup((uint64_t)d->lastHit, a, sizeof a); snprintf(out[7], 48, "Last hit %s", a);
    const int ws = winMs / 1000 > 0 ? winMs / 1000 : 1;
    const double cur = d->active && winMs > 0 ? DpsWinSum(d, now, winMs) * 1000.0 / winMs : 0.0;
    DpsGroup((uint64_t)(cur + 0.5), a, sizeof a); snprintf(out[8], 48, "Last %d s %s", ws, a);
    DpsGroup((uint64_t)(winMs > 0 ? d->peakWin * 1000.0 / winMs + 0.5 : 0), a, sizeof a); snprintf(out[9], 48, "Peak %d s %s", ws, a);
}

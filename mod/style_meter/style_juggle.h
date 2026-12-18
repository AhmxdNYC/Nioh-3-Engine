// human 2026-12-04: Juggle Combo! A HUMAN boss (automatic binding: a composed CP_HUMAN_* boss, FmHumanBoss) is in the air and the player
// hits it at least JuggleHits times (2) with at least JuggleMoves different moves (2, act ids) during that one airtime: "Juggle Combo!".
// From that hit until the boss lands, the player's moves score JugglePct % (120) on their own points (like Gap Closer!; the extra is
// booked to 'Juggle Combos' on page 2). Yokai bosses never juggle.
//   airborne  the boss's feet (actor+0x114 y, cm) rose JuggleMinCm (60) above the ground it stood on, faster than a slope
//             (SM_JUG_SLOPE_CM_S); the ground follows the feet while the boss walks down / slowly up.
//   landed    the feet are back within JuggleMinCm / 2 of that ground, or barely moving (SM_JUG_STILL_*) for a while (a ledge), or
//             SM_JUG_MAX_AIR_MS in the air (a fall / a lift that is not a launch).
// Pure (no game access); tests/style_juggle_test.c. Glue: style_meter_game.h (per boss slot, every tick).
#ifndef STYLE_JUGGLE_H
#define STYLE_JUGGLE_H
#include <stdint.h>

#define SM_JUG_MIN_CM 60          // [StyleMeter] JuggleMinCm: feet this far above the boss's ground = in the air
#define SM_JUG_HITS 2             // [StyleMeter] JuggleHits: player hits in one airtime to start the Juggle Combo!
#define SM_JUG_MOVES 2            // [StyleMeter] JuggleMoves: ... with at least this many different moves
#define SM_JUG_PCT 120            // [StyleMeter] JugglePct: the juggling moves' own points at this % (100 = no bonus; 0 = Juggle Combo! off)
#define SM_JUG_SLOPE_CM_S 150.f   // standing: the ground follows feet rising slower than this (a launch is far faster)
#define SM_JUG_STILL_CM_S 20.f    // in the air, vertical speed under this ...
#define SM_JUG_STILL_MS 250.0     // ... for this long = it landed on something (the apex of a launch is far shorter)
#define SM_JUG_MAX_AIR_MS 5000.0
#define SM_JUG_ACTS 8

typedef struct { int pct, minCm, hits, moves; } SmJugCfg;
typedef struct {
    int groundOk, air, started, hits, nActs;
    float ground, lastY, peak; double tAir, stillMs;
    uint32_t acts[SM_JUG_ACTS];
} SmJug;
enum { SM_JUG_NONE = 0, SM_JUG_START = 1, SM_JUG_AIR = 2, SM_JUG_LAND = 3 };

static inline void SmJugCfgDefaults(SmJugCfg* c) { c->pct = SM_JUG_PCT; c->minCm = SM_JUG_MIN_CM; c->hits = SM_JUG_HITS; c->moves = SM_JUG_MOVES; }
static inline void SmJugCfgClamp(SmJugCfg* c) {
    if (c->pct < 0) c->pct = 0; if (c->pct > 500) c->pct = 500;
    if (c->minCm < 10) c->minCm = 10; if (c->minCm > 1000) c->minCm = 1000;
    if (c->hits < 1) c->hits = 1; if (c->hits > 20) c->hits = 20;
    if (c->moves < 1) c->moves = 1; if (c->moves > SM_JUG_ACTS) c->moves = SM_JUG_ACTS;
}
static inline void SmJugReset(SmJug* j) {
    j->groundOk = j->air = j->started = j->hits = j->nActs = 0; j->ground = j->lastY = j->peak = 0.f; j->tAir = j->stillMs = 0.0;
    for (int i = 0; i < SM_JUG_ACTS; ++i) j->acts[i] = 0;
}
static inline void SmJugLand(SmJug* j, float y) { j->air = j->started = j->hits = j->nActs = 0; j->ground = y; j->stillMs = 0.0; }
// One tick of one boss slot. valid = a live boss in the slot with a readable feet height y; hit = the player landed a hit on it this tick
// with move act (0 = none). Returns SM_JUG_START on the hit that starts the Juggle Combo!, SM_JUG_AIR when it took off, SM_JUG_LAND when it
// landed, else SM_JUG_NONE. Only a human boss counts hits (human = 0: the airtime is still tracked, for the log).
static inline int SmJugStep(SmJug* j, const SmJugCfg* c, double t, double dt, int valid, int human, float y, int hit, uint32_t act) {
    if (!valid) { SmJugReset(j); return SM_JUG_NONE; }
    if (!j->groundOk) { j->groundOk = 1; j->ground = j->lastY = y; return SM_JUG_NONE; }
    const double sec = dt > 0 ? dt / 1000.0 : 0.0; const float vy = sec > 0 ? (float)((y - j->lastY) / sec) : 0.f;
    int r = SM_JUG_NONE;
    if (!j->air) {
        if (y < j->ground) j->ground = y;
        else if (y - j->ground > (float)c->minCm) {
            if (vy >= SM_JUG_SLOPE_CM_S || sec == 0.0) { j->air = 1; j->tAir = t; j->peak = y; j->stillMs = 0.0; j->hits = j->nActs = j->started = 0; r = SM_JUG_AIR; }
            else j->ground = y;  // walked up something
        } else if (sec > 0 && vy < SM_JUG_SLOPE_CM_S) j->ground = y;
    } else {
        if (y > j->peak) j->peak = y;
        j->stillMs = (vy < SM_JUG_STILL_CM_S && vy > -SM_JUG_STILL_CM_S) ? j->stillMs + dt : 0.0;
        if (y - j->ground <= (float)c->minCm * 0.5f || j->stillMs >= SM_JUG_STILL_MS || t - j->tAir > SM_JUG_MAX_AIR_MS) { SmJugLand(j, y); r = SM_JUG_LAND; }
    }
    j->lastY = y;
    if (j->air && hit && human && c->pct > 0) {
        j->hits++;
        int seen = 0; for (int i = 0; i < j->nActs; ++i) seen |= j->acts[i] == act;
        if (!seen && act && j->nActs < SM_JUG_ACTS) j->acts[j->nActs++] = act;
        if (!j->started && j->hits >= c->hits && j->nActs >= c->moves) { j->started = 1; r = SM_JUG_START; }
    }
    return r;
}
// The % for this tick's player gains on this boss: JugglePct while its Juggle Combo! runs (it is still in the air), else 100.
static inline int SmJugPct(const SmJug* j, const SmJugCfg* c) { return j->air && j->started && c->pct > 100 ? c->pct : 100; }
#endif

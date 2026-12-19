// rush_abi.h - Boss Rush modifiers, the Boss Rematch -> Nioh3Training ABI (C and C++). Exports (by name, an older module = stock):
//   Nioh3Training_RushSet(const N3RushCfg*) -> 1 kept / 0 off (NULL, on = 0, wrong size or version)
//   Nioh3Training_RushInfo(int* pct, int* kind) -> 1 while live (the boss speed % now, N3R_* event)
// The timer itself: training/rush_speed.h (pure) / training/rush_speed_game.h (hooks).
// Boss Rematch fills an N3RushCfg per boss of a rush run and hands it to Nioh3Training_RushSet; Training keeps it for
// N3RUSH_LEASE_MS (Boss Rematch re-sends it every second while the run is on, so a stuck or unloaded Boss Rematch, a crash of the
// run, the title screen or a load all end the override on their own). NULL / on = 0 ends it at once.
// Speed model (no action reads): a "check" runs a random 1.5 .. 3.5 s after the previous check or the previous event ended. Each check
// starts an event with chancePct (+ enrageAddPct while the lowest live rush boss is under enrageHpPct HP); the event kind is picked by
// weight (faster / slower / overdrive / tempo shift) and lasts a random time inside its range; no check runs during an event. With no
// event the boss plays at basePct (the difficulty's base speed + the run's momentum). Every speed is clamped to 50 .. 170 %. Applied by Training's existing
// ComputeMotionSpeed hook to the rush bosses only (Training's boss slots), so it takes effect at each motion start / layer refresh.
#ifndef N3_RUSH_ABI_H
#define N3_RUSH_ABI_H
#include <stdint.h>

#define N3RUSH_VERSION 1
#define N3RUSH_LEASE_MS 3000
#define N3RUSH_SPEED_MIN 50
#define N3RUSH_SPEED_MAX 170
#define N3RUSH_CHECK_MIN_MS 1500
#define N3RUSH_CHECK_MAX_MS 3500

enum { N3R_NONE = 0, N3R_FAST = 1, N3R_SLOW = 2, N3R_OD = 3, N3R_TEMPO = 4 };

typedef struct N3RushCfg {
    int size, version, on;
    int basePct;                                    // speed between events (momentum), 100 = stock
    int chancePct;                                  // chance per check that an event starts, 0..100
    int enrageHpPct, enrageAddPct;                  // below this boss HP % the chance gets + enrageAddPct (0 = off)
    int fastW, fastPct, fastMinMs, fastMaxMs;       // weight, speed, duration range
    int slowW, slowPct, slowMinMs, slowMaxMs;
    int odW, odPct, odMinMs, odMaxMs, odCoolMs;     // overdrive: a long fast stretch, then no overdrive for odCoolMs
    int tempoW, tempoSlowPct, tempoSlowMs, tempoFastPct, tempoFastMs;  // tempo shift: a slow dip, then a fast burst
    int hpPct;                                      // boss "health": the player's HP damage to a rush boss x 100 / hpPct
    int dmgPct;                                     // the rush boss's HP damage to the player x dmgPct / 100
    int recoveryPct;                                // move cancelling: EnemyAI decide frame (AttackRecoveryPct) while the rush runs, 100 = stock
    uint32_t seed;
    // appended (still version 1: Training takes size >= its own): the move-cancel lockout on top of recoveryPct
    int cancelChancePct;                            // chance per boss attack that the early decide frame applies (100 = every attack)
    int cancelCdMs;                                 // after an early one, that boss keeps the stock decide frame this long (0 = none)
} N3RushCfg;

static inline int N3RushClampI(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int N3RushClampSpeed(int v) { return N3RushClampI(v, N3RUSH_SPEED_MIN, N3RUSH_SPEED_MAX); }
// Every field into its safe range (what Training keeps). 0 = not a usable config (wrong size / version / off).
static inline int N3RushSanitize(N3RushCfg* c) {
    if (!c || c->size < (int)sizeof(N3RushCfg) || c->version != N3RUSH_VERSION || !c->on) return 0;
    c->basePct = N3RushClampSpeed(c->basePct);
    c->chancePct = N3RushClampI(c->chancePct, 0, 100);
    c->enrageHpPct = N3RushClampI(c->enrageHpPct, 0, 100);
    c->enrageAddPct = N3RushClampI(c->enrageAddPct, 0, 100);
    c->fastW = N3RushClampI(c->fastW, 0, 1000); c->slowW = N3RushClampI(c->slowW, 0, 1000);
    c->odW = N3RushClampI(c->odW, 0, 1000); c->tempoW = N3RushClampI(c->tempoW, 0, 1000);
    c->fastPct = N3RushClampSpeed(c->fastPct); c->slowPct = N3RushClampSpeed(c->slowPct); c->odPct = N3RushClampSpeed(c->odPct);
    c->tempoSlowPct = N3RushClampSpeed(c->tempoSlowPct); c->tempoFastPct = N3RushClampSpeed(c->tempoFastPct);
    c->fastMinMs = N3RushClampI(c->fastMinMs, 100, 30000); c->fastMaxMs = N3RushClampI(c->fastMaxMs, c->fastMinMs, 30000);
    c->slowMinMs = N3RushClampI(c->slowMinMs, 100, 30000); c->slowMaxMs = N3RushClampI(c->slowMaxMs, c->slowMinMs, 30000);
    c->odMinMs = N3RushClampI(c->odMinMs, 100, 30000); c->odMaxMs = N3RushClampI(c->odMaxMs, c->odMinMs, 30000);
    c->odCoolMs = N3RushClampI(c->odCoolMs, 0, 120000);
    c->tempoSlowMs = N3RushClampI(c->tempoSlowMs, 50, 5000); c->tempoFastMs = N3RushClampI(c->tempoFastMs, 50, 5000);
    c->hpPct = N3RushClampI(c->hpPct, 100, 200);    // boss max HP = base-game x this (test11: real max HP, never below the base game)
    c->dmgPct = N3RushClampI(c->dmgPct, 50, 300);
    c->recoveryPct = N3RushClampI(c->recoveryPct, 10, 100);
    c->cancelChancePct = N3RushClampI(c->cancelChancePct, 0, 100);
    c->cancelCdMs = N3RushClampI(c->cancelCdMs, 0, 30000);
    return 1;
}
static inline const char* N3RushKindName(int k) {
    return k == N3R_FAST ? "faster" : k == N3R_SLOW ? "slower" : k == N3R_OD ? "overdrive" : k == N3R_TEMPO ? "tempo shift" : "normal";
}
#endif

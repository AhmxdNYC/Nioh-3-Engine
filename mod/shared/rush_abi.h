// rush_abi.h - Boss Rush modifiers: the pure helpers over N3RushCfg (C and C++). The config itself and the service that takes it:
// abi/combat_abi.h (Combat tool, N3CombatApi.mods_set / mods_info; Training's old Nioh3Training_RushSet / RushInfo forward there
// for one release). The timer: tools/combat/rush_speed.h (pure) / tools/combat/combat_rush.h (game glue).
// Boss Rush fills an N3RushCfg per boss of a rush run and hands it to the Combat tool, which keeps it for
// N3RUSH_LEASE_MS (Boss Rematch re-sends it every second while the run is on, so a stuck or unloaded Boss Rematch, a crash of the
// run, the title screen or a load all end the override on their own). NULL / on = 0 ends it at once.
// Speed model: waves of pressure on the boss's own attacks, one speed per attack, then an opening (tools/combat/rush_beat.h; there a weight of 0 takes that speed
// out and chancePct says how short the openings are). A boss whose attacks cannot be read gets timed phases: a "check" runs a random 1.5 .. 3.5 s after the previous check or the previous event ended. Each check
// starts an event with chancePct (+ enrageAddPct while the lowest live rush boss is under enrageHpPct HP); the event kind is picked by
// weight (faster / slower / overdrive / tempo shift) and lasts a random time inside its range; no check runs during an event. With no
// event the boss plays at basePct (the difficulty's base speed + the run's momentum). Every speed is clamped to 40 .. 200 %. Applied by the Combat tool's
// ComputeMotionSpeed hook to the rush bosses only (the bosses on the boss HUD plus the users' target lists), so it takes effect at each motion start / layer refresh.
#ifndef N3_RUSH_ABI_H
#define N3_RUSH_ABI_H
#include <stdint.h>
#include "abi/combat_abi.h"

// N3RushCfg, the N3RUSH_* limits and the N3R_* event kinds: abi/combat_abi.h (the Combat tool service)

static inline int N3RushClampI(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int N3RushClampSpeed(int v) { return N3RushClampI(v, N3RUSH_SPEED_MIN, N3RUSH_SPEED_MAX); }
// gapOften .. cancelInside are kept as value + 1, 0 = not set: then `own` counts (100 for the ones in % of the difficulty's own).
static inline int N3RushFeel(int field, int own) { return field > 0 ? field - 1 : own; }
static inline int N3RushFeelClamp(int field, int lo, int hi) { return field <= 0 ? 0 : N3RushClampI(field - 1, lo, hi) + 1; }
// Every field into its safe range (what the Combat tool keeps). 0 = not a usable config (wrong size / version / off).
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
    c->hpPct = N3RushClampI(c->hpPct, 50, 200);     // the boss's effective HP = base-game x this; under 100 the player's hits do more
    c->dmgPct = N3RushClampI(c->dmgPct, 50, 300);
    c->recoveryPct = N3RushClampI(c->recoveryPct, 10, 100);
    c->cancelChancePct = N3RushClampI(c->cancelChancePct, 0, 100);
    c->cancelCdMs = N3RushClampI(c->cancelCdMs, 0, 30000);
    c->kiPct = c->kiPct <= 0 ? 100 : N3RushClampI(c->kiPct, 100, 400);  // never below the base game; 0 = not set
    c->gapOften = N3RushFeelClamp(c->gapOften, 0, 300); c->gapLen = N3RushFeelClamp(c->gapLen, 50, 300); c->sectionLen = N3RushFeelClamp(c->sectionLen, 25, 300);
    c->attackPace = N3RushFeelClamp(c->attackPace, 50, 300); c->cancelTwice = N3RushFeelClamp(c->cancelTwice, 0, 100); c->cancelInside = N3RushFeelClamp(c->cancelInside, 0, 100);
    return 1;
}
static inline const char* N3RushKindName(int k) {
    return k == N3R_FAST ? "faster" : k == N3R_SLOW ? "slower" : k == N3R_OD ? "overdrive" : k == N3R_TEMPO ? "tempo shift" : "normal";
}
#endif

// Boss Rush modifiers (Boss Rematch -> Training ABI + the pure timer logic). C and C++ (Training is C, Boss Rematch is C++).
// Boss Rematch fills an N3RushCfg per boss of a rush run and hands it to Nioh3Training_RushSet; Training keeps it for
// N3RUSH_LEASE_MS (Boss Rematch re-sends it every second while the run is on, so a stuck or unloaded Boss Rematch, a crash of the
// run, the title screen or a load all end the override on their own). NULL / on = 0 ends it at once.
// Speed model (no action reads): a "check" runs a random 1.5 .. 3.5 s after the previous check or the previous event ended. Each check
// starts an event with chancePct (+ enrageAddPct while the lowest live rush boss is under enrageHpPct HP); the event kind is picked by
// weight (faster / slower / overdrive / tempo shift) and lasts a random time inside its range; no check runs during an event. With no
// event the boss plays at basePct (100, or the run's momentum). Every speed is clamped to 50 .. 150 %. Applied by Training's existing
// ComputeMotionSpeed hook to the rush bosses only (Training's boss slots), so it takes effect at each motion start / layer refresh.
#ifndef N3_RUSH_MODS_H
#define N3_RUSH_MODS_H
#include <stdint.h>

#define N3RUSH_VERSION 1
#define N3RUSH_LEASE_MS 3000
#define N3RUSH_SPEED_MIN 50
#define N3RUSH_SPEED_MAX 150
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
} N3RushCfg;

typedef struct N3RushState {
    int kind, pct;
    uint64_t next, until, tempoAt, odCoolUntil;     // next check, event end, tempo fast part start, overdrive cooldown end
    uint32_t rng;
    int inited;
} N3RushState;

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
    c->hpPct = N3RushClampI(c->hpPct, 100, 200);    // never less health than stock, never tanky
    c->dmgPct = N3RushClampI(c->dmgPct, 50, 300);
    c->recoveryPct = N3RushClampI(c->recoveryPct, 10, 100);
    return 1;
}
// True when the config changes nothing about speed (the hook is then not needed).
static inline int N3RushSpeedStock(const N3RushCfg* c) {
    return c->basePct == 100 && (c->chancePct == 0 && (c->enrageHpPct == 0 || c->enrageAddPct == 0));
}
static inline uint32_t N3RushRand(N3RushState* s) {  // xorshift32
    uint32_t x = s->rng ? s->rng : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return s->rng = x;
}
static inline int N3RushRange(N3RushState* s, int lo, int hi) { return hi <= lo ? lo : lo + (int)(N3RushRand(s) % (uint32_t)(hi - lo + 1)); }
static inline void N3RushReset(N3RushState* s, uint32_t seed) {
    s->kind = N3R_NONE; s->pct = 100; s->next = s->until = s->tempoAt = s->odCoolUntil = 0; s->rng = seed ? seed : 0x9E3779B9u; s->inited = 0;
}
// Chance of the next check (enrage included). hpPct < 0 = boss HP unknown (no enrage).
static inline int N3RushChance(const N3RushCfg* c, int hpPct) {
    int ch = c->chancePct;
    if (c->enrageHpPct > 0 && c->enrageAddPct > 0 && hpPct >= 0 && hpPct < c->enrageHpPct) ch += c->enrageAddPct;
    return N3RushClampI(ch, 0, 100);
}
// Event kind for a roll r in [0, total weight); overdrive skipped while it cools down. N3R_NONE when every weight is 0.
static inline int N3RushPick(const N3RushCfg* c, uint32_t r, int odReady) {
    const int w[4] = {c->fastW, c->slowW, odReady ? c->odW : 0, c->tempoW};
    int total = 0;
    for (int i = 0; i < 4; ++i) total += w[i];
    if (total <= 0) return N3R_NONE;
    int x = (int)(r % (uint32_t)total);
    for (int i = 0; i < 4; ++i) { if (x < w[i]) return i + 1; x -= w[i]; }
    return N3R_NONE;
}
// Speed of an event (relative to normal speed), then scaled by basePct and clamped.
static inline int N3RushScaled(const N3RushCfg* c, int evPct) { return N3RushClampSpeed((int)((long long)c->basePct * evPct / 100)); }
// One step (game thread, ~20 Hz). Returns the boss speed % to apply now. c must be sanitized; hpPct = lowest live rush boss HP % or -1.
static inline int N3RushStep(const N3RushCfg* c, N3RushState* s, uint64_t now, int hpPct) {
    if (!s->inited) { s->inited = 1; s->kind = N3R_NONE; s->next = now + (uint64_t)N3RushRange(s, N3RUSH_CHECK_MIN_MS, N3RUSH_CHECK_MAX_MS); }
    if (s->kind != N3R_NONE && now >= s->until) {  // the event is over: normal speed, the next check after a fresh gap
        if (s->kind == N3R_OD) s->odCoolUntil = now + (uint64_t)c->odCoolMs;
        s->kind = N3R_NONE;
        s->next = now + (uint64_t)N3RushRange(s, N3RUSH_CHECK_MIN_MS, N3RUSH_CHECK_MAX_MS);
    }
    if (s->kind == N3R_NONE && now >= s->next) {
        s->next = now + (uint64_t)N3RushRange(s, N3RUSH_CHECK_MIN_MS, N3RUSH_CHECK_MAX_MS);
        if ((int)(N3RushRand(s) % 100u) < N3RushChance(c, hpPct)) {
            const int k = N3RushPick(c, N3RushRand(s), now >= s->odCoolUntil);
            int ms = 0;
            if (k == N3R_FAST) ms = N3RushRange(s, c->fastMinMs, c->fastMaxMs);
            else if (k == N3R_SLOW) ms = N3RushRange(s, c->slowMinMs, c->slowMaxMs);
            else if (k == N3R_OD) ms = N3RushRange(s, c->odMinMs, c->odMaxMs);
            else if (k == N3R_TEMPO) { ms = c->tempoSlowMs + c->tempoFastMs; s->tempoAt = now + (uint64_t)c->tempoSlowMs; }
            if (k != N3R_NONE) { s->kind = k; s->until = now + (uint64_t)ms; }
        }
    }
    int ev = 100;
    if (s->kind == N3R_FAST) ev = c->fastPct;
    else if (s->kind == N3R_SLOW) ev = c->slowPct;
    else if (s->kind == N3R_OD) ev = c->odPct;
    else if (s->kind == N3R_TEMPO) ev = now < s->tempoAt ? c->tempoSlowPct : c->tempoFastPct;
    return s->pct = N3RushScaled(c, ev);
}
static inline const char* N3RushKindName(int k) {
    return k == N3R_FAST ? "faster" : k == N3R_SLOW ? "slower" : k == N3R_OD ? "overdrive" : k == N3R_TEMPO ? "tempo shift" : "normal";
}
// Damage scales (Training's HP damage hook). Player -> rush boss: x 100 / hpPct (health), rush boss -> player: x dmgPct / 100.
static inline int N3RushDmgToBossPct(const N3RushCfg* c) { return (int)(10000 / (c->hpPct > 0 ? c->hpPct : 100)); }
#endif

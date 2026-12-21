// jumpscare_calc.h - Jumpscare's pure logic: settings, the jittered roll timer, the roll, the safe-state gate, the area epoch, the
// ring placement around the player, the random boss picks and the wave state machine. No game access, no Windows calls:
// tests/jumpscare_calc_test.c runs all of it offline. Game glue: jumpscare_game.h.
//
// The wave: every MinIntervalSec..MaxIntervalSec of SAFE gameplay one roll at ChancePct. A hit (or the debug key) waits until gameplay
// has been safe for SettleMs, requests Count bosses' resources, waits for them (LoadTimeoutMs), shows the sting for StingMs, then
// spawns them in a ring around the player. They are removed when the player dies, the area changes or loads, the player walks
// LeaveMeters away, DespawnSec runs out, or every one of them is dead or gone. Unsafe states never start a wave.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define JS_MAX 16          // bosses per wave (Count is clamped to 1..JS_MAX)
#define JS_ROSTER_MAX 512

// ---- settings ([Jumpscare] in Nioh3Jumpscare.ini) ----
typedef struct {
    int enabled;        // the Mods page entry ([Mods] Jumpscare in Nioh3Engine.ini, live): 0 = the mod does nothing at all
    int chancePct;      // ChancePct       chance of one roll, 0..100 (default 3)
    int minSec, maxSec; // MinIntervalSec / MaxIntervalSec: seconds of safe gameplay between rolls (default 180 / 360)
    int count;          // Count           bosses per wave (default 10)
    int despawnSec;     // DespawnSec      the wave is removed after this long (default 180)
    int ringM;          // RingMeters      ring radius around the player (default 6)
    int leaveM;         // LeaveMeters     walking this far from the ring removes the wave (default 60)
    int settleMs;       // SettleMs        safe gameplay needed before a wave starts (default 3000)
    int loadTimeoutMs;  // LoadTimeoutMs   wait for the bosses' resources at most this long (default 20000)
    int sting;          // Sting           1 = a short screen flash + one line of text before the bosses appear (default 1)
    int stingMs;        // StingMs         how long the sting runs before the spawn (default 700)
    int debugKey;       // DebugKey        virtual-key code that starts a wave now (0 = off, default)
} JsCfg;

// ---- on/off: the Mods page is the only switch (audit M20 / B11) ----
// modsKey = [Mods] Jumpscare in Nioh3Engine.ini (-1 = absent). Absent = on, as the loader reads it. Polled every second, so turning
// the entry off on the Mods page stops the mod at once (a running wave is removed) and turning it back on works in the same session.
static int JsModsOn(int modsKey) { return modsKey != 0; }
// One-time move of the old in-mod switch ([Jumpscare] Enabled, default 0) onto the Mods page ([Jumpscare] OnOffMoved = 1 once done).
// It keeps what the player had: the mod only ran with Enabled = 1, so anything else (0 or never set) turns the Mods page entry off.
// 1 = write [Mods] Jumpscare = 0.
static int JsOnOffMoveWritesOff(int moved, int enabledKey) { return !moved && enabledKey != 1; }

static int JsClampI(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void JsCfgDefaults(JsCfg* c) {
    memset(c, 0, sizeof *c);
    c->enabled = 0; c->chancePct = 3; c->minSec = 180; c->maxSec = 360; c->count = 10; c->despawnSec = 180; c->ringM = 6; c->leaveM = 60;
    c->settleMs = 3000; c->loadTimeoutMs = 20000; c->sting = 1; c->stingMs = 700; c->debugKey = 0;
}
static void JsCfgSanitize(JsCfg* c) {
    c->enabled = c->enabled != 0;
    c->chancePct = JsClampI(c->chancePct, 0, 100);
    c->minSec = JsClampI(c->minSec, 10, 86400); c->maxSec = JsClampI(c->maxSec, 10, 86400);
    if (c->maxSec < c->minSec) { int t = c->minSec; c->minSec = c->maxSec; c->maxSec = t; }
    c->count = JsClampI(c->count, 1, JS_MAX);
    c->despawnSec = JsClampI(c->despawnSec, 10, 3600);
    c->ringM = JsClampI(c->ringM, 3, 30);
    c->leaveM = JsClampI(c->leaveM, 20, 1000);
    if (c->leaveM < c->ringM * 2) c->leaveM = c->ringM * 2;
    c->settleMs = JsClampI(c->settleMs, 0, 60000);
    c->loadTimeoutMs = JsClampI(c->loadTimeoutMs, 2000, 120000);
    c->sting = c->sting != 0;
    c->stingMs = JsClampI(c->stingMs, 0, 5000);
    c->debugKey = JsClampI(c->debugKey, 0, 255);
}

// ---- random (xorshift32; never 0) ----
static uint32_t JsRand(uint32_t* s) {
    uint32_t x = *s ? *s : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}
static uint32_t JsRange(uint32_t* s, uint32_t lo, uint32_t hi) { return hi <= lo ? lo : lo + JsRand(s) % (hi - lo + 1u); }
// When the next roll is due: now + a random gap of MinIntervalSec..MaxIntervalSec (ms resolution, so the timer is jittered).
static uint64_t JsNextRollAt(uint64_t now, const JsCfg* c, uint32_t* rng) {
    return now + JsRange(rng, (uint32_t)c->minSec * 1000u, (uint32_t)c->maxSec * 1000u);
}
// One roll: 1 with chancePct % probability (0 = never, 100 = always).
static int JsRollHit(uint32_t* rng, int chancePct) {
    if (chancePct <= 0) return 0;
    if (chancePct >= 100) return 1;
    return (int)(JsRand(rng) % 10000u) < chancePct * 100;
}

// ---- the safe-state gate: a wave only starts (and the sting / spawn only run) while this says OK ----
enum { JS_G_OK = 0, JS_G_TITLE, JS_G_LOADING, JS_G_STAGE, JS_G_NOPLAYER, JS_G_DEAD, JS_G_PAUSED, JS_G_CUTSCENE, JS_G_MENU, JS_G_ONLINE,
       JS_G_FADE, JS_G_N };
typedef struct {
    int gameMain;      // [0x4759910] != 0 (0 = title / no game loaded)
    int gsOk;          // GameState() readable
    int gs2, gs3, gs4; // GameState()[2] load cover, [3] / [4] paused
    uint32_t seq;      // SeqState(): 1..15 = the mission-load sequencer is running
    int stage;         // StageState(): 5 = the stage is fully set up
    int player;        // PlayerChar() != 0
    int playerDead;    // the player's HP state says dead (hp+0x48 == 1) or HP 0
    int eventScene;    // DA7C0 event scene (cutscene) running; 1 also when that check is not available (fail closed)
    int menu;          // EngineFix game-menu gate (bit 0) or the mod menu (bit 1)
    int online;        // 1 online / co-op, 0 offline, -1 unknown (fail closed)
    int fadeAlpha;     // the overlay's fade to black (EngineFix FadeAlpha; -1 = not drawing)
} JsGateIn;
static int JsGate(const JsGateIn* g) {
    if (!g->gameMain) return JS_G_TITLE;
    if (!g->gsOk || g->gs2) return JS_G_LOADING;
    if (g->seq >= 1 && g->seq <= 15) return JS_G_LOADING;
    if (g->stage != 5) return JS_G_STAGE;
    if (!g->player) return JS_G_NOPLAYER;
    if (g->playerDead) return JS_G_DEAD;
    if (g->gs3 || g->gs4) return JS_G_PAUSED;
    if (g->eventScene) return JS_G_CUTSCENE;
    if (g->menu) return JS_G_MENU;
    if (g->online != 0) return JS_G_ONLINE;
    if (g->fadeAlpha > 24) return JS_G_FADE;
    return JS_G_OK;
}
static const char* JsGateName(int w) {
    static const char* const n[JS_G_N] = {"gameplay", "title screen", "loading", "stage not ready", "no player", "player dead", "paused",
                                          "cutscene", "menu open", "online / co-op", "screen fade"};
    return w >= 0 && w < JS_G_N ? n[w] : "?";
}

// ---- area epoch: advances on a load-cover rising edge, a return to the title and a world change ----
typedef struct { int seen, lastGs2, lastGm, world; uint32_t epoch; } JsEpoch;
static uint32_t JsEpochStep(JsEpoch* e, int gameMain, int gs2, int world) {
    if (!e->seen) { e->seen = 1; e->lastGs2 = gs2 != 0; e->lastGm = gameMain != 0; e->world = world; return e->epoch; }
    int bump = 0;
    if (gs2 && !e->lastGs2) bump = 1;
    if (!gameMain && e->lastGm) bump = 1;
    if (gameMain && world >= 0 && e->world >= 0 && world != e->world) bump = 1;
    e->lastGs2 = gs2 != 0; e->lastGm = gameMain != 0;
    if (world >= 0) e->world = world;
    if (bump) ++e->epoch;
    return e->epoch;
}

// ---- ring placement (positions in game units = cm; x / z horizontal, y up) ----
// Candidate k of n on a ring around c, starting at a0Deg. attempt 0 = the ring itself, 1 = 0.7 x radius half a slot over,
// 2 = 1.35 x radius, 3 = 0.5 x radius (a tighter spot when walls are close).
static void JsRingPoint(const float* c, float a0Deg, int n, int k, int attempt, float rCm, float* out) {
    static const float kR[4] = {1.0f, 0.7f, 1.35f, 0.5f}, kShift[4] = {0.0f, 0.5f, 0.25f, 0.75f};
    const int a = attempt < 0 ? 0 : attempt > 3 ? 3 : attempt;
    const float slot = 360.0f / (float)(n > 0 ? n : 1);
    const float deg = a0Deg + slot * ((float)k + kShift[a]);
    const float rad = deg * 0.01745329252f, r = rCm * kR[a];
    out[0] = c[0] + sinf(rad) * r; out[1] = c[1]; out[2] = c[2] + cosf(rad) * r;
}
#define JS_RING_ATTEMPTS 4
// Yaw (degrees) for an actor at `from` to face `to`: the game's forward is (sin yaw, cos yaw) on (x, z) (Training FwdVec, live).
static float JsFaceYaw(const float* from, const float* to) {
    const float fx = to[0] - from[0], fz = to[2] - from[2];
    if (fx * fx + fz * fz < 1e-6f) return 0.0f;
    return atan2f(fx, fz) * 57.2957795f;
}
// What the world rays said about one candidate. ray < 0 = the world ray is not available on this build / no collision world.
typedef struct {
    int wallRay;        // player chest -> candidate chest: 1 = hit (a wall between), 0 = clear, -1 = n/a
    int groundRay;      // above the candidate straight down: 1 = hit, 0 = nothing (a drop / void), -1 = n/a
    float groundY;      // hit height when groundRay == 1
} JsProbe;
enum { JS_P_OK = 0, JS_P_NORAY, JS_P_WALL, JS_P_NOGROUND, JS_P_STEP };
#define JS_MAX_STEP_CM 350.0f   // floor more than 3.5 m above / below the player = a ledge, a roof or a pit: not this spot
// Final spot for a candidate; JS_P_OK / JS_P_NORAY = use *out, anything else = try the next candidate.
static int JsPlace(const float* center, const float* cand, const JsProbe* pr, float* out) {
    out[0] = cand[0]; out[1] = center[1]; out[2] = cand[2];
    if (pr->wallRay < 0 || pr->groundRay < 0) return JS_P_NORAY;  // no ray on this build: the player's height (Training's fan fallback)
    if (pr->wallRay == 1) return JS_P_WALL;
    if (pr->groundRay != 1) return JS_P_NOGROUND;
    if (fabsf(pr->groundY - center[1]) > JS_MAX_STEP_CM) return JS_P_STEP;
    out[1] = pr->groundY;
    return JS_P_OK;
}
static const char* JsPlaceName(int r) {
    static const char* const n[] = {"ground", "no ray (player height)", "wall in between", "no ground", "ledge / pit"};
    return r >= 0 && r <= JS_P_STEP ? n[r] : "?";
}

// ---- the boss roster and the picks ----
// "123, 0x45 | 9" -> ids (decimal or 0x hex; any non-digit separates). Returns the count (max `max`).
static int JsParseIds(const char* s, uint32_t* out, int max) {
    int n = 0;
    while (s && *s && n < max) {
        if ((*s >= '0' && *s <= '9')) { char* e; unsigned long v = strtoul(s, &e, 0); if (e == s) { ++s; continue; } if (v) out[n++] = (uint32_t)v; s = e; }
        else ++s;
    }
    return n;
}
// Adds chr to the roster unless it is 0, already there, or excluded. 1 = added.
static int JsRosterAdd(uint32_t* roster, int* n, int max, uint32_t chr, const uint32_t* excl, int nexcl) {
    if (!chr || *n >= max) return 0;
    for (int i = 0; i < nexcl; ++i) if (excl[i] == chr) return 0;
    for (int i = 0; i < *n; ++i) if (roster[i] == chr) return 0;
    roster[(*n)++] = chr;
    return 1;
}
// count distinct random bosses from the roster (all of them when the roster is smaller). Returns how many were picked.
static int JsPick(const uint32_t* roster, int nr, int count, uint32_t* rng, uint32_t* out) {
    uint32_t tmp[JS_ROSTER_MAX];
    if (nr > JS_ROSTER_MAX) nr = JS_ROSTER_MAX;
    if (nr <= 0 || count <= 0) return 0;
    memcpy(tmp, roster, (size_t)nr * sizeof tmp[0]);
    const int k = count < nr ? count : nr;
    for (int i = 0; i < k; ++i) {  // partial Fisher-Yates
        const int j = i + (int)(JsRand(rng) % (uint32_t)(nr - i));
        const uint32_t t = tmp[i]; tmp[i] = tmp[j]; tmp[j] = t;
        out[i] = tmp[i];
    }
    return k;
}

// ---- the wave ----
enum { JS_IDLE = 0, JS_PENDING, JS_LOADING, JS_STING, JS_ACTIVE, JS_CLEANUP };
enum { JS_A_NONE = 0, JS_A_ROLL_MISS, JS_A_ROLL_HIT, JS_A_FORCE, JS_A_LOAD, JS_A_STING, JS_A_SPAWN, JS_A_CLEANUP, JS_A_DONE, JS_A_ABORT,
       JS_A_GIVEUP };
enum { JS_WHY_NONE = 0, JS_WHY_DEAD, JS_WHY_AREA, JS_WHY_TITLE, JS_WHY_LEFT, JS_WHY_TIMEOUT, JS_WHY_CLEARED, JS_WHY_DISABLED };
#define JS_CLEARED_GRACE_MS 3000u  // spawned actors enter the table 15-22 ms after CreateDynamic; never call a fresh wave "cleared"
typedef struct {
    int state, why;
    uint32_t rng, spawnEpoch;
    uint64_t nextRoll, tSafe, tLoad, tSting, tSpawn;
    int rolls, hits;
} JsWave;
typedef struct {
    uint64_t now;         // ms
    int enabled, force;   // force = the debug key was pressed
    int gate;             // JsGate()
    uint32_t epoch;       // JsEpochStep()
    int allReady, anyReady;  // LOADING: every picked boss's resources loaded / at least one
    int tracked, alive;   // ACTIVE: bosses we spawned / of those, in the actor table and not dead
    int playerDead;
    int farAway;          // the player is LeaveMeters from where the wave appeared
    int cleanDone;        // CLEANUP: every boss is gone and the resources are released
} JsIn;
static void JsWaveInit(JsWave* w, uint32_t seed) { memset(w, 0, sizeof *w); w->rng = seed ? seed : 0x9E3779B9u; }
static const char* JsWhyName(int w) {
    static const char* const n[] = {"", "player died", "area changed / loaded", "back to the title", "player left the area", "timeout",
                                    "all bosses dead or gone", "mod turned off"};
    return w >= 0 && w <= JS_WHY_DISABLED ? n[w] : "?";
}
static const char* JsStateName(int s) {
    static const char* const n[] = {"idle", "pending", "loading", "sting", "active", "cleanup"};
    return s >= 0 && s <= JS_CLEANUP ? n[s] : "?";
}
static int JsWaveStep(JsWave* w, const JsCfg* c, const JsIn* in) {
    const uint64_t now = in->now;
    if (!in->enabled) {
        switch (w->state) {
        case JS_IDLE: w->nextRoll = 0; return JS_A_NONE;  // re-enabling starts a fresh interval
        case JS_PENDING: case JS_LOADING: case JS_STING: w->state = JS_IDLE; w->nextRoll = 0; return JS_A_ABORT;
        case JS_ACTIVE: w->state = JS_CLEANUP; w->why = JS_WHY_DISABLED; return JS_A_CLEANUP;
        default: break;  // CLEANUP finishes below
        }
    }
    switch (w->state) {
    case JS_IDLE:
        if (!w->nextRoll) w->nextRoll = JsNextRollAt(now, c, &w->rng);
        if (in->force) { w->state = JS_PENDING; w->tSafe = 0; return JS_A_FORCE; }
        if (in->gate != JS_G_OK || now < w->nextRoll) return JS_A_NONE;  // a due roll waits for safe gameplay
        w->nextRoll = JsNextRollAt(now, c, &w->rng);
        ++w->rolls;
        if (JsRollHit(&w->rng, c->chancePct)) { ++w->hits; w->state = JS_PENDING; w->tSafe = 0; return JS_A_ROLL_HIT; }
        return JS_A_ROLL_MISS;
    case JS_PENDING:
        if (in->gate == JS_G_TITLE) { w->state = JS_IDLE; return JS_A_ABORT; }
        if (in->gate != JS_G_OK) { w->tSafe = 0; return JS_A_NONE; }
        if (!w->tSafe) w->tSafe = now ? now : 1;
        if (now - w->tSafe < (uint64_t)c->settleMs) return JS_A_NONE;
        w->state = JS_LOADING; w->tLoad = now;
        return JS_A_LOAD;
    case JS_LOADING: {
        if (in->gate == JS_G_TITLE) { w->state = JS_IDLE; return JS_A_ABORT; }
        const int late = now - w->tLoad >= (uint64_t)c->loadTimeoutMs;
        if (late && !in->anyReady) { w->state = JS_IDLE; return JS_A_GIVEUP; }
        if ((in->allReady || late) && in->gate == JS_G_OK) { w->state = JS_STING; w->tSting = now; return JS_A_STING; }
        return JS_A_NONE; }
    case JS_STING:
        if (in->gate == JS_G_TITLE) { w->state = JS_IDLE; return JS_A_ABORT; }
        if (in->gate != JS_G_OK) { w->state = JS_LOADING; return JS_A_NONE; }  // sting again once it is safe
        if (now - w->tSting < (uint64_t)(c->sting ? c->stingMs : 0)) return JS_A_NONE;
        w->state = JS_ACTIVE; w->tSpawn = now; w->spawnEpoch = in->epoch; w->why = JS_WHY_NONE;
        return JS_A_SPAWN;
    case JS_ACTIVE: {
        int why = JS_WHY_NONE;
        if (in->playerDead || in->gate == JS_G_DEAD) why = JS_WHY_DEAD;
        else if (in->epoch != w->spawnEpoch) why = JS_WHY_AREA;
        else if (in->gate == JS_G_TITLE) why = JS_WHY_TITLE;
        else if (in->gate == JS_G_LOADING) why = JS_WHY_AREA;
        else if (in->farAway) why = JS_WHY_LEFT;
        else if (now - w->tSpawn >= (uint64_t)c->despawnSec * 1000u) why = JS_WHY_TIMEOUT;
        else if ((!in->tracked || !in->alive) && now - w->tSpawn >= JS_CLEARED_GRACE_MS) why = JS_WHY_CLEARED;
        if (!why) return JS_A_NONE;
        w->state = JS_CLEANUP; w->why = why;
        return JS_A_CLEANUP; }
    case JS_CLEANUP:
        if (!in->cleanDone) return JS_A_NONE;
        w->state = JS_IDLE; w->nextRoll = JsNextRollAt(now, c, &w->rng);
        return JS_A_DONE;
    }
    return JS_A_NONE;
}

// human 2026-11-28: jumps on the style meter. Pure bookkeeping, no game access (tests/style_jump_test.c); game glue in style_meter_game.h.
//   airborne    the player's feet (actor+0x110 y, cm) are JumpMinCm above the ground they stood on. No jump action ids are known yet, so the
//               test is the height itself (a roll / dodge stays under it); the glue logs every takeoff's act and peak (STYLE JUMP) to learn them.
//   grace       a takeoff with a boss within JumpNearCm (FarDrainCm by default: the meter's near / far rule) holds the drain JumpGraceMs,
//               once per airtime (a new takeoff needs a landing first).
//   Jump Dodge! a boss hit window that was open while the player was in the air (any part of it), a boss within JumpNearCm during it, and
//               no damage taken through it. An i-frame Dodge! of such a window is paid as the Jump Dodge! instead (never both).
//               Limit (no hitbox geometry is read): a swing that would have missed anyway still counts if the player was airborne and close.
//   air bonus   after a Jump Dodge! while still in the air: the first move used in the air (the move already started in the air when the
//               dodge was paid, else the next one) scores JumpAirBonusPct % on all its points (every hit, its martial art / ninjutsu /
//               guardian spirit / soul core bonus). A move that scores nothing is replaced by the next one used in the air; after the
//               landing no new move can take it. The bonus ends when that move ends. A Jump Dodge! paid after the landing still gives
//               it to a move that started in the air and is still playing (2026-12-05).
// Airtime that starts within the hurt gate (a knock-up by the boss) gets no grace and no Jump Dodge!.
// human 2026-11-29 (DoP 00:39:52: a dodge 25155 around the boss lifted the feet 65 cm and paid Jump Dodge!): a takeoff needs the player's
// current action to be a jump action ([StyleMeter] JumpActs; the glue passes jumpAct). Logs 11-28/29: every real jump (16) was
// B -> 25459 -> 25463 (or 25406 -> 25407) -> 1128 in the air (peak 200-300 cm); the other "takeoffs" (dodges / attacks, 40-140 cm)
// were never a jump act. A rise during any other action is the ground moving (slope, step, the move's own hop).
// human 2026-11-29 (single jumps 12:24-12:26: 25459 -> 25463 -> landing 25451 with NO takeoff; the feet height actor+0x114 does not
// rise in a plain jump, and in a double jump it steps up ~2 m at once at 25467 and then stays flat, so the 'still' rule landed it after
// 150 ms): a jump action is the takeoff by itself (no height needed), and the player stays in the air while the action is a jump action;
// height / still landing only once the jump actions are over. A second jump in the same airtime (JumpAgainActs, default 25467) gives a
// new JumpGraceMs drain pause near a boss.
#pragma once
#include <stdint.h>
#define SM_JUMP_MIN_CM 40        // [StyleMeter] JumpMinCm: feet this far above the ground = in the air
#define SM_JUMP_GRACE_MS 500     // [StyleMeter] JumpGraceMs: drain pause at a takeoff near a boss (0 = off)
#define SM_JUMP_PTS 45           // [StyleMeter] JumpDodgePts (human 2026-11-28: same as Dodge!)
#define SM_JUMP_X2_PCT 200       // [StyleMeter] JumpAirBonusPct: the first air move after a Jump Dodge! scores this % (100 = no bonus)
#define SM_JUMP_SLOPE_CM_S 150.f // standing: the ground follows the feet while they move up slower than this (slopes / stairs); a jump rises far faster
#define SM_JUMP_STILL_CM_S 20.f  // in the air, vertical speed under this ...
#define SM_JUMP_STILL_MS 150.0   // ... for this long = landed on a ledge / lower floor (the apex is far shorter)
#define SM_JUMP_MAX_AIR_MS 5000.0  // longer than this = not a jump (a fall / a cutscene): landed
#define SM_LOOP_JUMP 0xFFFFFF05u // loop / variety pseudo id of a Jump Dodge! (SM_LOOP_* / SM_VAR_* use 01..04)
typedef struct { int on, minCm, graceMs, x2Pct, nearCm; float pts; } SmJumpCfg;
typedef struct {
    int air, groundOk, hurtAir; float ground, peak, lastY; double tAir, stillMs, holdUntil;
    int win, winAir, winHit, winNear;           // the boss hit window being watched
    int armed; uint64_t lastAirUse, cand; int candPaid;  // air bonus: armed by a Jump Dodge! in the air / candidate move / it scored
    uint64_t prevUse;
    uint32_t prevJumpAct;                         // the jump action id last tick (0 = none)
    uint32_t takeoffs, jumpDodges, x2Moves;
} SmJump;
typedef struct { int takeoff, landed, hold, dodge, isNear; float peakCm; double airMs; } SmJumpOut;
static inline void SmJumpCfgDefaults(SmJumpCfg* c) { c->on = 1; c->minCm = SM_JUMP_MIN_CM; c->graceMs = SM_JUMP_GRACE_MS; c->x2Pct = SM_JUMP_X2_PCT; c->nearCm = 500; c->pts = (float)SM_JUMP_PTS; }
static inline void SmJumpCfgClamp(SmJumpCfg* c) {
    if (c->minCm < 10) c->minCm = 10; if (c->minCm > 500) c->minCm = 500;
    if (c->graceMs < 0) c->graceMs = 0; if (c->graceMs > 5000) c->graceMs = 5000;
    if (c->x2Pct < 100) c->x2Pct = 100; if (c->x2Pct > 1000) c->x2Pct = 1000;
    if (c->nearCm < 0) c->nearCm = 0; if (c->pts < 0.f) c->pts = 0.f;
}
static inline void SmJumpReset(SmJump* j) { const uint32_t a = j->takeoffs, b = j->jumpDodges, x = j->x2Moves; *j = (SmJump){0}; j->takeoffs = a; j->jumpDodges = b; j->x2Moves = x; j->holdUntil = -1e18; }
static inline int SmJumpNear(const SmJumpCfg* c, float distCm) { return distCm >= 0.f && distCm <= (float)c->nearCm; }
// human 2026-11-30: the nearest boss is high above the player (its feet, actor+0x114, more than highCm over the ground the player stands or
// jumped from: higher than a double jump reaches): the meter does not drain at all until it comes back down to that height.
// Probe 2026-11-30 (Takeda 0x4E5D-0x4E88 leaps): actor+0x114 is the body root, it rose 619-631 cm and is steady at rest (+-1 cm, right
// over +0x110 / +0x118); the copies one pointer away ([+0x10]+0x18 / +0xD8) are bones / colliders (meters of noise at rest), not used.
#define SM_BOSS_HIGH_CM 300  // [StyleMeter] BossHighPauseCm (0 = off); double jumps peak at 216-301 cm in the logs
static inline int SmBossHigh(const SmJump* j, int highCm, int bossYOk, float bossY) { return highCm > 0 && bossYOk && j->groundOk && bossY - j->ground > (float)highCm; }
// Once per tick. yOk / y = the player's feet height; distCm = nearest boss (horizontal, -1 unknown); hurt = inside the hurt gate now;
// win = a boss hit window is open; took = the player lost HP this tick; use = the current move's use key (0 = none).
// jumpAct = the current action is a jump action (JumpActs), its id (or 1); again = it is a second jump (JumpAgainActs).
static inline void SmJumpAirUse(SmJump* j, uint64_t use, const SmJumpOut* o) {
    if (use != j->prevUse) {
        if (j->air && use && !o->takeoff) j->lastAirUse = use;  // the move that starts the jump is not an air move
        if (j->cand && use != j->cand) {  // the candidate ended
            const int again = !j->candPaid && j->air && j->armed && use;  // it scored nothing: the next air move takes the bonus
            j->cand = again ? use : 0; j->candPaid = 0;
            if (!j->cand) j->armed = 0;
        } else if (!j->cand && j->armed && j->air && use) j->cand = use;
        j->prevUse = use;
    }
}
static inline void SmJumpWin(SmJump* j, int win, int took, int hurt, int isNear, SmJumpOut* o) {
    // the boss hit window
    const int airNow = j->air && !j->hurtAir;
    if (win) {
        if (!j->win) { j->win = 1; j->winAir = 0; j->winHit = 0; j->winNear = 0; }
        if (airNow) j->winAir = 1;
        if (isNear) j->winNear = 1;
        if (took) j->winHit = 1;
    } else if (j->win) {
        if (took) j->winHit = 1;
        o->dodge = j->winAir && j->winNear && !j->winHit && !hurt;
        j->win = 0;
    }
}
static inline void SmJumpStepEx(SmJump* j, const SmJumpCfg* c, double t, double dt, int yOk, float y, float distCm, int hurt, int dead, int win, int took, uint64_t use, uint32_t jumpAct, int again, SmJumpOut* o) {
    *o = (SmJumpOut){0};
    const int isNear = SmJumpNear(c, distCm); o->isNear = isNear;
    if (!c->on || !yOk || dead) {
        if (j->air) o->landed = 1;
        j->air = 0; j->armed = 0; j->groundOk = yOk && !dead; if (j->groundOk) { j->ground = y; j->lastY = y; }
        j->win = 0; j->holdUntil = -1e18; j->prevUse = use; j->prevJumpAct = jumpAct; return;
    }
    if (!j->groundOk) { j->groundOk = 1; j->ground = j->lastY = y; }
    if (!j->air) {
        if (y - j->ground > (float)c->minCm && !jumpAct) j->ground = y;  // not a jump: the ground rose under the player
        else if (y - j->ground > (float)c->minCm || jumpAct) {
            j->air = 1; j->tAir = t; j->peak = y; j->stillMs = 0; j->hurtAir = hurt; j->armed = 0; j->takeoffs++; o->takeoff = 1;
            if (!hurt && isNear && c->graceMs > 0) j->holdUntil = t + (double)c->graceMs;
        } else if (y < j->ground) j->ground = y;
        else if (!jumpAct && dt > 0 && (y - j->lastY) / (float)(dt / 1000.0) < SM_JUMP_SLOPE_CM_S) j->ground = y;
    } else {
        if (y > j->peak) j->peak = y;
        const float v = dt > 0 ? (y - j->lastY) / (float)(dt / 1000.0) : 0.f;
        j->stillMs = (v < SM_JUMP_STILL_CM_S && v > -SM_JUMP_STILL_CM_S) ? j->stillMs + dt : 0;
        const double airMs = t - j->tAir;
        if (jumpAct && again && jumpAct != j->prevJumpAct && !j->hurtAir && isNear && c->graceMs > 0) j->holdUntil = t + (double)c->graceMs;  // second jump
        if ((!jumpAct && (y - j->ground <= (float)c->minCm * 0.5f || j->stillMs >= SM_JUMP_STILL_MS)) || airMs > SM_JUMP_MAX_AIR_MS) {
            o->landed = 1; o->peakCm = j->peak - j->ground; o->airMs = airMs;
            j->air = 0; j->ground = y; j->armed = 0;  // the grace runs its full JumpGraceMs even after a short hop
        }
    }
    j->lastY = y; j->prevJumpAct = jumpAct;
    // the move used in the air (the air bonus candidate)
    SmJumpAirUse(j, use, o);
    o->hold = t < j->holdUntil;
    SmJumpWin(j, win, took, hurt, isNear, o);
}
static inline void SmJumpStep(SmJump* j, const SmJumpCfg* c, double t, double dt, int yOk, float y, float distCm, int hurt, int dead, int win, int took, uint64_t use, int jumpAct, SmJumpOut* o) {
    SmJumpStepEx(j, c, t, dt, yOk, y, distCm, hurt, dead, win, took, use, (uint32_t)jumpAct, 0, o);
}
// The glue paid a Jump Dodge! this tick: in the air, arm the air bonus (the move already started in the air is the candidate).
// human 2026-12-05 (18:58:43: jump, air martial art 25602 started in the air, the window closed 200 ms after the landing): a move that
// started in the air and is still playing takes the bonus even when the Jump Dodge! is paid after the landing (no new move after it).
static inline void SmJumpArm(SmJump* j, uint64_t use) {
    j->jumpDodges++;
    if (j->air && j->hurtAir) return;
    if (j->air) { j->armed = 1; j->candPaid = 0; j->cand = use && use == j->lastAirUse ? use : 0; return; }
    if (use && use == j->lastAirUse) { j->armed = 1; j->candPaid = 0; j->cand = use; }
}
// Percent the current move's points are scored at (100 = none). The glue marks a scored tick with SmJumpPaid.
static inline int SmJumpX2Pct(const SmJump* j, const SmJumpCfg* c, uint64_t use) { return c->on && j->cand && use == j->cand ? c->x2Pct : 100; }
static inline void SmJumpPaid(SmJump* j) { if (!j->candPaid) { j->candPaid = 1; j->x2Moves++; } j->armed = 0; }

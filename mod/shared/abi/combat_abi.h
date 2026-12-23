// combat_abi.h - the Combat tool's service (Nioh3Combat.dll, mod/tools/combat; spec tools/README-tools.md, plan 3.3). C and C++.
// One owner for the fight hooks of the game: HP damage 329890, Ki damage 329E9D, the attacker getter 325F40, ComputeMotionSpeed
// 134E68 and the boss Ki bar draw (Ki row call 1D220C1, UiQuadBuild 1CD7CD). Every site is found by byte pattern (Grva) on any game
// version and claimed in Core's hook ledger; a site not found leaves its caps bit clear ("not on this game version").
// Users: Training (Practice damage / speed / Ki, can't die, no-finisher, gold Ki bar), the meters (observe), Boss Rush (modifiers).
// Absorbs the old Boss Rush ABI (N3RushCfg, was shared/rush_abi.h; the pure helpers stay there). Types only, no code that runs.
//
// Hit pipeline (game thread). N3CB_JUDGE (v4, an HP stage, its own cap) comes first: right before the game decides whether the hit kills. That
// decision picks the victim's reaction (stagger or death fall) and reads the RAW damage, so a floor set in N3CB_ADJUST saves the HP but not
// the fall. A JUDGE callback may lower h->dmg (raw == scaled == dmg here, pct 100) and may raise the victim's current HP itself; the game, and
// every later stage's raw, then go on with that damage. HP damage (one N3CbHpHit per hit, stages in this order, callbacks by order, lower first):
//   N3CB_PRE     read only, raw damage
//   N3CB_SCALE   set h->pct (100 = untouched); Combat then applies the Boss Rush rule (a rush hit takes the rush %, no stacking)
//                and h->scaled = h->dmg = raw x pct / 100 (a real hit never rounds to 0, heals untouched)
//   N3CB_ADJUST  change h->dmg (floors, can't die, ...)
//   N3CB_OBSERVE read only, the final damage, right before the game applies it (meters)
// Ki damage (one N3CbKiHit per hit): N3CB_PRE (raw), N3CB_SCALE / N3CB_ADJUST (change h->amt), the game's KiDamage, then
//   N3CB_OBSERVE with before / after / result and N3CB_HIT_KI_TAKEN when the Ki really moved.
// A callback's gate (optional) is read per call: 0 = skipped (pass the user's Core mod flag, so a mod turned off stops at once).
// Hooks go in lazily: hooks_want(caps, why) (and a Boss Rush config that needs them). Detours pass straight through with no user.
#ifndef N3_COMBAT_ABI_H
#define N3_COMBAT_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_COMBAT_SVC "combat"
#define N3_COMBAT_VERSION 4

// ---- caps: what resolved on this game version ----
#define N3CB_CAP_HP 0x01u        // HP damage 329890
#define N3CB_CAP_KI 0x02u        // Ki damage 329E9D
#define N3CB_CAP_ATTACKER 0x04u  // attacker getter 325F40
#define N3CB_CAP_SPEED 0x08u     // ComputeMotionSpeed 134E68
#define N3CB_CAP_KIBAR 0x10u     // boss Ki bar tint (1D220C1 + 1CD7CD + element getter 1CEA08)
#define N3CB_CAP_DECIDE 0x20u    // the decide-frame hook (48008D / 4800D4 / 4801CC + 480105 / 4801C2) is in (Combat owns it, v2)
#define N3CB_CAP_PENDING 0x80000000u  // hooks_want only: the game code is not decrypted yet, the caps go in later. Not a refusal: ask again
#define N3CB_CAP_JUDGE 0x80u     // the lethal decision before the HP damage (v4)
#define N3CB_CAP_RELEVEL 0x40u   // the game's re-level functions (Boss Rush real level)

// ---- stages ----
#define N3CB_PRE 0
#define N3CB_SCALE 1
#define N3CB_ADJUST 2
#define N3CB_OBSERVE 3
#define N3CB_JUDGE 4  // HP only (v4): before the game's own lethal decision

// ---- hit flags ----
#define N3CB_HIT_ATK_PLAYER 0x01u    // the attacker is the player
#define N3CB_HIT_VIC_PLAYER 0x02u    // the victim is the player
#define N3CB_HIT_SOUL_SUMMON 0x04u   // set by a SCALE user: a soul-core summon's hit (the rush leaves it alone)
#define N3CB_HIT_SOUL_FORM 0x08u     // set by a SCALE user: a soul-core transformation's hit
#define N3CB_HIT_RUSH_TO_BOSS 0x10u  // set by Combat: the player's hit on a Boss Rush boss
#define N3CB_HIT_RUSH_BY_BOSS 0x20u  // set by Combat: a Boss Rush boss's hit on the player
#define N3CB_HIT_KI_TAKEN 0x40u      // Ki OBSERVE: the hit really took Ki (after != before)

typedef struct N3CbHpHit {
    uint32_t size;      // sizeof(N3CbHpHit) of the Combat build
    uint32_t stage;     // N3CB_*
    uint64_t hp;        // the victim's HP object (status + 0x38)
    uint64_t hit;       // the hit object (0 = none)
    uint64_t attacker;  // 325F40(hit); 0 = unknown / no getter on this version
    uint64_t player;    // the player actor now (0 = none)
    int32_t raw;        // the damage the game computed
    int32_t pct;        // SCALE: the multiplier so far (100 = none)
    int32_t scaled;     // after SCALE (raw x pct)
    int32_t dmg;        // the damage now (ADJUST writes it; OBSERVE sees the final value)
    uint32_t keep;      // hit+0x28D keep-alive byte the game passes
    uint32_t flags;     // N3CB_HIT_*
} N3CbHpHit;

typedef struct N3CbKiHit {
    uint32_t size, stage;
    uint64_t K;         // the victim's Ki block (status + 0x98)
    uint64_t hit;
    uint64_t attacker;
    uint64_t player;
    float raw;          // the amount the game computed
    float amt;          // the amount now (SCALE / ADJUST write it)
    float before;       // Ki (K+0x14) before the call (OBSERVE)
    float after;        // Ki after the call (OBSERVE)
    uint32_t result;    // KiDamage's return byte (OBSERVE)
    uint32_t flags;     // N3CB_HIT_*
} N3CbKiHit;

// ---- Boss Rush modifiers (unchanged layout of the old shared/rush_abi.h; Training's old exports forward here) ----
#define N3RUSH_VERSION 1
#define N3RUSH_LEASE_MS 3000
#define N3RUSH_SPEED_MIN 50
#define N3RUSH_SPEED_MAX 170
#define N3RUSH_CHECK_MIN_MS 1500
#define N3RUSH_CHECK_MAX_MS 3500
#define N3R_NONE 0
#define N3R_FAST 1
#define N3R_SLOW 2
#define N3R_OD 3
#define N3R_TEMPO 4
typedef struct N3RushCfg {
    int size, version, on;
    int basePct;                                    // speed between events (momentum), 100 = stock
    int chancePct;                                  // chance per check that an event starts, 0..100
    int enrageHpPct, enrageAddPct;                  // below this boss HP % the chance gets + enrageAddPct (0 = off)
    int fastW, fastPct, fastMinMs, fastMaxMs;       // weight, speed, duration range
    int slowW, slowPct, slowMinMs, slowMaxMs;
    int odW, odPct, odMinMs, odMaxMs, odCoolMs;     // overdrive: a long fast stretch, then no overdrive for odCoolMs
    int tempoW, tempoSlowPct, tempoSlowMs, tempoFastPct, tempoFastMs;  // tempo shift: a slow dip, then a fast burst
    int hpPct;                                      // boss "health": the boss's effective HP = base-game x hpPct (real level, else compensation)
    int dmgPct;                                     // the rush boss's HP damage to the player x dmgPct / 100
    int recoveryPct;                                // move cancelling: decide frame (AttackRecoveryPct) while the rush runs, 100 = stock
    uint32_t seed;
    // appended (still version 1: Combat takes size >= its own): the move-cancel lockout on top of recoveryPct
    int cancelChancePct;                            // chance per boss attack that the early decide frame applies (100 = every attack)
    int cancelCdMs;                                 // after an early one, that boss keeps the stock decide frame this long (0 = none)
} N3RushCfg;

// ---- callbacks ----
typedef void (*N3CbHpFn)(void* ctx, N3CbHpHit* h);
typedef void (*N3CbKiFn)(void* ctx, N3CbKiHit* h);
// motion speed: the % for this actor (100 = untouched). Combat picks: a Boss Rush boss while the rush is live takes the rush speed,
// else the first user answer != 100 (by order).
typedef int (*N3CbSpeedFn)(void* ctx, uint64_t actor, int isPlayer);
// extra fight bosses the modifiers apply to (on top of the bosses on the native boss HUD); chrs may be 0 (read from the actor)
typedef int (*N3CbTargetsFn)(void* ctx, uint64_t* actors, uint32_t* chrs, int max);
// boss Ki bar: want() before each UI walk (N3CB_WALK_WANT | N3CB_WALK_GOLD), quad() for each quad of the walk, 1 = painted it
// (later painters skip that quad). Combat's Boss Rush colours paint at order 200; walkFlags carries N3CB_WALK_RUSH_OWNS.
#define N3CB_WALK_WANT 0x1u
#define N3CB_WALK_GOLD 0x2u       // the Ki-break gold owns the bar this frame (the rush colour stands down)
#define N3CB_WALK_RUSH_OWNS 0x4u  // a Boss Rush fight owns the bar's colour (other learners stand down)
typedef uint32_t (*N3CbWalkFn)(void* ctx);
typedef int (*N3CbQuadFn)(void* ctx, uint8_t* quad, uint64_t element, uint32_t walkFlags);

// one boss for the decide frame's boss scope (v2)
typedef struct N3CbBoss {
    uint64_t actor;
    uint32_t chr;
    uint32_t reserved;
    char name[48];
} N3CbBoss;
typedef struct N3CombatApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3CombatApi, N3_COMBAT_VERSION)
    uint32_t caps;    // N3CB_CAP_* resolved so far (hooks resolve lazily: read caps_now)
    uint32_t reserved;
    uint32_t (*caps_now)(void);
    // install the hooks for these caps now (game thread or any; idempotent). Returns the caps that are in,
    // plus N3CB_CAP_PENDING while it is too early to tell. why: one log line.
    uint32_t (*hooks_want)(uint32_t caps, const char* why);
    // hit / speed users: handle > 0, 0 = refused (bad stage, table full)
    int (*hp_add)(int stage, int order, N3CbHpFn fn, void* ctx, volatile long* gate, const char* owner);
    int (*ki_add)(int stage, int order, N3CbKiFn fn, void* ctx, volatile long* gate, const char* owner);
    int (*speed_add)(int order, N3CbSpeedFn fn, void* ctx, volatile long* gate, const char* owner);
    int (*targets_add)(N3CbTargetsFn fn, void* ctx, volatile long* gate, const char* owner);
    int (*kibar_add)(int order, N3CbWalkFn want, N3CbQuadFn quad, void* ctx, volatile long* gate, const char* owner);
    void (*remove)(int handle);
    uint64_t (*attacker)(uint64_t hit);  // 325F40(hit); 0 = none / not on this version
    // Boss Rush modifiers: the whole config on a lease (N3RUSH_LEASE_MS; refresh every second). NULL / on = 0 = off at once.
    // 1 = kept, 0 = off / refused (bad size or version, or another owner holds a live lease: one run at a time).
    int (*mods_set)(const char* owner, const N3RushCfg* cfg);
    int (*mods_info)(int* pct, int* kind);  // 1 while live: the boss speed % now and its event (N3R_*)
    int (*kibar_tint)(const char* owner, int on);  // Boss Rush speed-event Ki bar colours: -1 = ask, 0 / 1 = set. Returns the value now.
    int (*move_cancel_state)(void);  // 1 = the decide-frame hook is in or can go in on this game version, 0 = its sites differ (v2: never -1)
    // boss Ki bar helpers for kibar users (render thread)
    uint32_t (*ki_row_seen)(void);  // GetTickCount of the last boss Ki row draw (0 = never)
    int (*ki_fill_is)(const uint8_t* quad);  // the quad is a boss Ki fill quad
    int (*ki_strip_is)(const uint8_t* quad, float v);  // a boss-bar quad on the atlas strip starting at v
    int (*ki_fill_tint)(uint8_t* quad, uint8_t r, uint8_t g, uint8_t b);  // a Ki fill quad: white strip + tint; 1 = painted
    void (*quad_paint)(uint8_t* quad, uint8_t r, uint8_t g, uint8_t b);  // tint every vertex at its own brightness
    int (*ki_strips_set)(const float* v, int n, int uv);  // the Ki fill strips (n < 0 keeps), white-strip sampling (uv < 0 keeps); returns n
    // ---- v2: the boss decide frame ("may decide again" row+0xEA, AttackRecoveryPct / Boss Rush move cancelling), one hook in Combat ----
    // pct = the user's base % (10..400, 100 = stock: not installed unless a rush armed it); scopeAll 1 = every AI, 0 = bosses only.
    // Returns 1 when the hook is in. A Boss Rush run sets its own % live on top and puts this base back after.
    int (*decide_install)(int pct, int scopeAll, const char* owner);
    // the owner's boss list for the decide frame's boss scope (replaces that owner's previous list; n 0 clears it). Combat also counts
    // its own fight targets (boss HP bar rows, target providers). Returns n kept.
    int (*decide_bosses)(const char* owner, const N3CbBoss* list, int n);
    long (*decide_state)(void);  // 0 not installed, 1 in, -1 the sites differ on this game version
    // ---- v3: the boss list (one source for every boss-scoped feature: the decide frame here, Enemy AI's [BossAI] knobs) ----
    // The bosses of the fight now: every live boss the Bosses tool tracks (native boss HUD rows, summoned and registered bosses, e.g.
    // Training's), with catalogue names, plus this tool's own fight targets. Up to max rows; returns the count. Any thread. The list is
    // refreshed on the game thread every 250 ms while a user asks for it (the first call starts it; empty until then).
    int (*boss_list)(N3CbBoss* out, int max);
} N3CombatApi;
N3_SVC_ASSERT_HDR(N3CombatApi);
#endif

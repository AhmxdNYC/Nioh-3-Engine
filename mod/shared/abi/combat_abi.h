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
#include <stddef.h>
#include <stdint.h>
#include "n3svc.h"

#define N3_COMBAT_SVC "combat"
#define N3_COMBAT_VERSION 10  // 5: N3RushCfg.kiPct; 6: the endless run (run_plan .. run_rule); 7: fight_round; 8: run_attackers; 9: human_boss, ki_floor; 10: N3RushCfg.gapOften .. cancelInside

#define N3CTX_FIGHT_ROUND "combat.round"  // v7: written by fight_round

// ---- caps: what resolved on this game version ----
#define N3CB_CAP_HP 0x01u        // HP damage 329890
#define N3CB_CAP_KI 0x02u        // Ki damage 329E9D
#define N3CB_CAP_ATTACKER 0x04u  // attacker getter 325F40
#define N3CB_CAP_SPEED 0x08u     // ComputeMotionSpeed 134E68
#define N3CB_CAP_KIBAR 0x10u     // boss Ki bar tint (1D220C1 + 1CD7CD + element getter 1CEA08)
#define N3CB_CAP_DECIDE 0x20u    // the decide-frame hook (48008D / 4800D4 / 4801CC + 480105 / 4801C2) is in (Combat owns it, v2)
#define N3CB_CAP_PENDING 0x80000000u  // hooks_want only: the game code is not decrypted yet, the caps go in later. Not a refusal: ask again
#define N3CB_CAP_JUDGE 0x80u     // the lethal decision before the HP damage (v4)
#define N3CB_CAP_HUDWALK 0x100u  // with KIBAR: this Combat build knows N3CB_WALK_HUD
#define N3CB_CAP_RELEVEL 0x40u   // the game's re-level functions (Boss Rush real level)
#define N3CB_CAP_RUN 0x200u      // v6: enemies can be given a level (run_set)
#define N3CB_CAP_FEEL 0x400u     // this Combat build reads N3RushCfg.gapOften .. cancelInside (always in caps_now then)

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
#define N3CB_HIT_NO_SCORE 0x80u      // set by a user (HP before OBSERVE, Ki in PRE before order 100): the fight is not a fair one now, a score skips the hit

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
#define N3RUSH_SPEED_MIN 40   /* a held wind-up */
#define N3RUSH_SPEED_MAX 200  /* the snap into a hit */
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
    // appended (a caller without it: 100)
    int kiPct;                                      // the boss's Ki: its pool counts as base-game x this (what a hit takes is divided) and it comes back that much faster
    // appended (caps N3CB_CAP_FEEL): the player's own hand on the rhythm. Each is value + 1; 0 = not set = as the difficulty has it (also every caller without them): read them
    // with N3RushFeel(field, own). They may change in the middle of a fight and count from the next gap, section, wait or attack on.
    int gapOften;                                   // how often a gap comes, % of the difficulty's own (chance and clock together): 0 = never, 200 = twice as often. 0 .. 300
    int gapLen;                                     // how long a gap is, % of its own length, 50 .. 300 (never into the next blow's hit frames)
    int sectionLen;                                 // how long one speed holds, % of its own time, 25 .. 300
    int attackPace;                                 // how soon he attacks again, %: his waits and openings between two attacks x 100 / this (50 = twice as long, 200 = half). 50 .. 300
    int cancelTwice;                                // chance that a second cancel may follow at once, 0 .. 100 %; never a third
    int cancelInside;                               // chance per attack that he may cancel in the middle of it or of his own string, 0 .. 100 %; 0 = never there
} N3RushCfg;
#define N3RUSH_CFG_MIN_SIZE ((int)offsetof(N3RushCfg, kiPct))  // the size before kiPct; what a caller's config is short of stays 0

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
// want() may also answer N3CB_WALK_HUD (caps N3CB_CAP_HUDWALK): "give me the quads of every UI walk, also without a boss Ki bar" (a painter of
// player HUD parts). For such a painter `element` is the game's draw list entry instead: +10 = the element, +18 = its quad writer, which knows
// the UI node. Alone it wakes no other painter: those get quads on boss Ki bar walks only, as before.
#define N3CB_WALK_HUD 0x8u
typedef uint32_t (*N3CbWalkFn)(void* ctx);
typedef int (*N3CbQuadFn)(void* ctx, uint8_t* quad, uint64_t element, uint32_t walkFlags);

// ---- v6: the endless run (Roguelike): one level per room, elite rules, difficulty that keeps growing ----
// run_plan says what a room is (pure: the same question always gets the same answer). The caller spawns the enemies ("summon" service) and tells Combat
// their handles with run_set; Combat gives them the level and plays the rules. Found gear uses the same plan.level.
#define N3RK_NORMAL 0
#define N3RK_ELITE 1
#define N3RK_BOSS 2
// elite rules (N3RunPlan.rules, N3RunFoe.rules)
#define N3ER_PARTNER 0x01u   // two; when one falls the other gets faster (foe.mate = the other's handle)
#define N3ER_SECOND 0x02u    // at half health: Ki full again, fast for 8 s, once
#define N3ER_TWICE 0x04u     // attacks once more right after an attack
#define N3ER_LEADER 0x08u    // the others of the room are faster while it lives, slow once it fell
#define N3ER_RECKLESS 0x10u  // deals and takes half as much again
#define N3ER_COUNT 5         // the rules run_plan hands out
// asked for by the caller only, never in a plan. An older Combat has no name for it: run_rule(N3ER_RISES, 0) is "" then
#define N3ER_RISES 0x20u     // below 35 % health: not dead within 5 s = it gets up cursed, health and Ki full, faster and harder, once
#define N3RN_FOES 24
#define N3RUN_LEASE_MS 3000
typedef struct N3RunAsk {
    uint32_t size;
    int32_t loop, room, rooms;  // loop from 1; room from 0 of `rooms` in this loop
    int32_t kind;               // N3RK_*
    int32_t elite;              // elites met in this run so far
    int32_t tier;               // 0..3 (Default .. Nightmare)
    int32_t start;              // level of the first room; 0 = the tool's own
    uint32_t seed;              // the run code
} N3RunAsk;
typedef struct N3RunPlan {
    uint32_t size;             // caller sets sizeof(N3RunPlan); only what fits is filled
    int32_t level;             // enemies, boss and found gear
    int32_t speedPct, dmgPct;  // of the room's enemies (a boss: dmgPct is for N3RushCfg.dmgPct)
    int32_t groups, groupSize, alive, nextAt;  // groups of so many, at most `alive` at once, the next group when `nextAt` are left
    int32_t heavyPct;          // share of heavy and ranged ones
    int32_t elites;            // elite room: how many (2 = partners); a leader's followers are groups x groupSize
    int32_t ruled;             // how many carry `rules`
    uint32_t rules;            // N3ER_*
    int32_t bossTier;          // 0..3: the Boss Rush tier whose rhythm the boss of this loop gets
} N3RunPlan;
typedef struct N3RunFoe {
    uint32_t handle, chr;  // the actor's handle (N3EnemyInfo.handle); chr 0 = not known
    int32_t kind;          // N3RK_*
    uint32_t rules, mate;  // N3ER_*; mate = its partner's handle
} N3RunFoe;
typedef struct N3RunRoom {
    uint32_t size;
    int32_t level, speedPct, dmgPct;
    int32_t n;
    N3RunFoe foe[N3RN_FOES];
} N3RunRoom;
#define N3RS_WAIT 0     // not in the world yet, or just appeared
#define N3RS_SET 1      // has its level
#define N3RS_REFUSED 2  // the level did not take: it fights at the level the place gave it
#define N3RS_DEAD 3
typedef struct N3RunFoeInfo {
    uint32_t size;
    int32_t state, level;  // N3RS_*; its level now
    int32_t hpPct;
    uint32_t rules, now;   // its rules; those at work this moment
} N3RunFoeInfo;
typedef struct N3RunInfo {
    uint32_t size;
    int32_t live, level, foes, set, refused;
    int32_t kills[3];      // per N3RK_*, since the run began
    int32_t avgMs[3];      // first hit to death, pauses left out
} N3RunInfo;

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
    // ---- v6: the endless run (check N3_SVC_HAS(api, N3CombatApi, run_rule)). Any thread. ----
    int (*run_plan)(const N3RunAsk* ask, N3RunPlan* out);  // 1 = filled, 0 = bad question
    // The room's enemies now, the whole list, on a lease (N3RUN_LEASE_MS; send it every second and at once after a spawn). NULL = over.
    // 1 = taken, 0 = bad list, not on this game version, or another owner's run is live.
    int (*run_set)(const char* owner, const N3RunRoom* room);
    int (*run_foe)(uint32_t handle, N3RunFoeInfo* out);  // 1 = known
    int (*run_info)(N3RunInfo* out);                     // 1 while live
    const char* (*run_rule)(uint32_t rule, int text);    // one N3ER_*: its name, text 1 = what it does; "" = none
    // ---- v7 (check N3_SVC_HAS(api, N3CombatApi, fight_round)). Any thread. The same fight starts again in place: the tool counts it in Core's ctx key
    // N3CTX_FIGHT_ROUND, and whoever measures a fight begins it anew (shared/fight_round.h). Returns the count.
    int (*fight_round)(const char* owner, const char* why);
    // ---- v8 (check N3_SVC_HAS(api, N3CombatApi, run_attackers)). Any thread. How many enemies of this owner's run list may attack the player at the same time, 1 .. 8;
    // 0 = as the game has it (one after the other). None starts while the player is being hit (2.5 s at most) or within 0.3 s of another one. A boss never waits. Valid while the
    // list's lease lives and until a load: send it after each run_set. 1 = it works, 0 = no list of this owner, or not on this game version.
    int (*run_attackers)(const char* owner, int n);
    // ---- v9 (check N3_SVC_HAS(api, N3CombatApi, ki_floor)). Any thread. What a mod knows or changed about an enemy, for whoever measures the fight.
    // Nobody said anything = 0 / the game's own floor.
    int (*human_boss_set)(uint64_t actor, int on);  // this actor is a human boss (a composed one). Take it back when he is gone. 1 = kept
    int (*human_boss)(uint64_t actor);
    // the Ki floors other than the game's: ki = the enemy's Ki struct (state + 0x98). The whole list each time, n 0 = none. Returns how many are kept
    int (*ki_floors_set)(const uint64_t* ki, const float* floor, int n);
    float (*ki_floor)(uint64_t ki, float stock);    // the floor the game uses for this enemy; stock when nobody changed it
} N3CombatApi;
N3_SVC_ASSERT_HDR(N3CombatApi);
#endif

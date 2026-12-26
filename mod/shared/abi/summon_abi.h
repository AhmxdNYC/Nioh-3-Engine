// summon_abi.h - "summon" service v2 (Nioh3Bosses.dll, tools/bosses): spawn a catalogued boss where the player is (no mission
// load) and remove it again. Spec: tools/README-tools.md. Plan: C:\nioh3-audit\tools-plan.md S1 / S11 / S12 (batch A2).
// Built on common/boss_spawn.h (resources, owner pick, team fix, delete, fade). The spawned boss is a slot of the "bosses" service
// (bosses_abi.h): its state, death and HP bar go through that table. Types only; no code that runs.
// Owners in use: the tool never picks a CreateDynamic owner placement whose dynamic actor is alive (any mod's: Training,
// BossInsert, Jumpscare) nor one of its own live slots' owners.
#ifndef N3_SUMMON_ABI_H
#define N3_SUMMON_ABI_H
#include "n3svc.h"

#define N3_SUMMON_SVC "summon"
#define N3_SUMMON_VERSION 2  // v2: regular enemies (enemy_queue .. enemy_is)

#define N3_SUMMON_CAP_SPAWN 0x1u  // every spawn / delete address found on this game version
#define N3_SUMMON_CAP_FADE 0x2u   // Character::FadeOut 2BC5DC found (else a dead boss is deleted after the delay without fading)
#define N3_SUMMON_CAP_CATALOG 0x4u  // the boss table (Nioh3Bosses.tsv) loaded: can() / chr_of() know missions

#define N3_SUMMON_CAP_ENEMY 0x8u    // v2: enemy_queue works on this game version (the same addresses as SPAWN)

#define N3_SUMMON_CAP_SHARE 0x10u   // several regular enemies fit on one living placement (EN_SLOT_* in tools/bosses/enemies_calc.h): one living
                                    // placement anywhere in the area is enough for a whole fight. Without it: one enemy per living placement

// spawn flags
#define N3_SP_AT 0x1u         // pos / yaw given; else `dist` cm in front of the camera, facing the player
#define N3_SP_BAR 0x2u        // show its HP bar (bosses bar_show) once it is in the world
#define N3_SP_AUTOCLEAN 0x4u  // after death: fade (3 s), delete (6 s later), resources released; else it stays until despawn
#define N3_SP_NOTEAMFIX 0x8u  // owner = player: do not put the boss on the enemy team (default: team fix on)
#define N3_SP_BY_CHR 0x10u    // id is a character id (else a catalogue mission id, then a character id)

typedef struct N3SpawnReq {
    uint32_t size;      // sizeof(N3SpawnReq)
    uint32_t id;        // mission id (catalogue) or character id (N3_SP_BY_CHR)
    uint32_t flags;     // N3_SP_*
    float pos[4];       // x y z (game units) with N3_SP_AT
    float yaw;          // degrees, with N3_SP_AT
    float dist;         // cm in front of the camera without N3_SP_AT (0 = 600)
    char owner[16];     // the requesting mod's tag ("BossRush"); despawn_owner removes every slot with it
} N3SpawnReq;

// ---- v2: regular enemies ----
// A regular enemy is not a boss: no slot in the "bosses" service (so it is in no boss list, HP bar or boss event), no catalogue, no
// fade. The tool keeps one queue for every user: enemies are built one after another, each on an owner placement nobody uses; when all
// living ones have one, on another slot of the one with the fewest (N3_SUMMON_CAP_SHARE). The tool holds their resources until the last actor that needs them is gone.
#define N3_EN_GROUP_MAX 16     // enemies in one enemy_queue call
#define N3_EN_PRELOAD 8        // characters one enemy_preload list holds
#define N3_EN_FALL_CM 600.0f   // N3_EF_FLOOR: this far below the asked height = it fell through the floor
// request flags
#define N3_EF_FLOOR 0x1u       // watch it for 3 s: under the floor = deleted (after 0.6 s), state FAILED, why N3_EW_FELL; no place at all (height 0) for 2 s: the same, with y = 0
// N3EnemyInfo.why
#define N3_EW_NONE 0
#define N3_EW_RESOURCES 1      // its resources did not load in time (e.g. a DLC enemy without the DLC)
#define N3_EW_NO_OWNER 2       // no free owner placement here
#define N3_EW_REFUSED 3        // the game refused CreateDynamic
#define N3_EW_NOT_SEEN 4       // created, but no actor appeared
#define N3_EW_FELL 5           // N3_EF_FLOOR: fell through the floor and was deleted (y = its height then; 0 = the game never put it anywhere)
#define N3_EW_CANCELLED 6      // taken out of the queue (enemy_cancel, or a load before it was built)

typedef struct N3EnemyReq {
    uint32_t size;      // sizeof(N3EnemyReq)
    uint32_t chr;       // character id
    uint32_t flags;     // N3_EF_*
    uint32_t group;     // the caller's own number for enemies that belong together (0 = none); enemy_cancel takes it
    float pos[4];       // x y z (game units)
    float yaw;          // degrees
    char owner[16];     // the requesting mod's tag ("EnemyAI")
} N3EnemyReq;

typedef struct N3EnemyInfo {
    uint32_t size;      // caller sets sizeof(N3EnemyInfo); the provider fills only what fits
    int32_t id;
    int32_t state;      // N3_BS_* (bosses_abi.h): LOADING (queued or being built), ALIVE, DEAD, GONE, FAILED
    int32_t why;        // N3_EW_* once FAILED
    uint32_t chr, group;
    uint32_t handle;    // actor handle (+4), known as soon as the game has taken the request; 0 before
    uint32_t owner_placement;
    uint64_t actor;     // live actor pointer; valid only on the game thread / until the next tick
    float y;            // its height when it was last seen
    char owner[16];
} N3EnemyInfo;

typedef struct N3SummonApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3SummonApi, N3_SUMMON_VERSION)
    uint32_t caps;    // N3_SUMMON_CAP_*
    // Character id of a catalogue mission (one boss) or of a character id the table knows; 0 = not summonable.
    uint32_t (*chr_of)(uint32_t id, uint32_t flags);
    // 1 = this boss can be summoned now as far as the tool knows (caps, catalogue, DLC owned); 0 + why (may be NULL).
    int (*can)(uint32_t id, uint32_t flags, char* why, int cap);
    // Queue a spawn (game thread). Returns the bosses slot id (> 0; N3_BS_LOADING until it stands in the world), 0 = refused.
    int (*spawn)(const N3SpawnReq* req);
    // Remove one slot: alive -> native delete now; dead -> fade, delete after 6 s. fade = 1 fades an alive boss out first.
    int (*despawn)(int slot, int fade);
    // Remove every slot spawned with this owner tag. Returns how many were queued.
    int (*despawn_owner)(const char* owner, int fade);
    // The last refusal / failure text (for the caller's toast / log). Returns its length.
    int (*last_why)(char* out, int cap);
    // ---- v2 (append only; check N3_SVC_HAS(api, N3SummonApi, enemy_is) before use). Any thread. ----
    // Queue n (1..N3_EN_GROUP_MAX) enemies, all or none. ids (may be NULL) gets their ids (> 0, never reused in a session).
    // Returns n, 0 = refused (last_why).
    int (*enemy_queue)(const N3EnemyReq* reqs, int n, int* ids);
    // One enemy. 1 = found. A finished one (GONE / FAILED) stays known for at least 10 s.
    int (*enemy_info)(int id, N3EnemyInfo* out);
    // Take this owner's enemies that are not built yet out of the queue (group 0 = all of them). Returns how many.
    int (*enemy_cancel)(const char* owner, uint32_t group);
    // Delete one enemy now (alive or dead). 1 = queued.
    int (*enemy_remove)(int id);
    // 1 = the actor with this handle was made by enemy_queue (any owner) and is still tracked.
    int (*enemy_is)(uint32_t handle);
    // Characters to hold ready (at most N3_EN_PRELOAD, one list for everybody; n 0 = none): their resources load now, so an enemy_queue later stands in the
    // world at once instead of up to 2 s later. The list before it is given back. Returns how many of the wanted ones are loaded already.
    int (*enemy_preload)(const uint32_t* chr, int n);
} N3SummonApi;
N3_SVC_ASSERT_HDR(N3SummonApi);

#endif

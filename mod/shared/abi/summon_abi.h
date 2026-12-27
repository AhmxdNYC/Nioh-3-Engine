// summon_abi.h - "summon" service v4 (Nioh3Bosses.dll, tools/bosses): spawn a catalogued boss where the player is (no mission
// load) and remove it again. Spec: tools/README-tools.md. Plan: C:\nioh3-audit\tools-plan.md S1 / S11 / S12 (batch A2).
// Built on common/boss_spawn.h (resources, owner pick, team fix, delete, fade). The spawned boss is a slot of the "bosses" service
// (bosses_abi.h): its state, death and HP bar go through that table. Types only; no code that runs.
// Owners in use: the tool never picks a CreateDynamic owner placement whose dynamic actor is alive (any mod's: Training,
// BossInsert, Jumpscare) nor one of its own live slots' owners.
#ifndef N3_SUMMON_ABI_H
#define N3_SUMMON_ABI_H
#include "n3svc.h"

#define N3_SUMMON_SVC "summon"
#define N3_SUMMON_VERSION 4  // v4: N3_EF_KNOWS, enemy_preload; v2: regular enemies (enemy_queue .. enemy_is); v3: groups and the Picture Scroll's waves (enemy_group .. wave_info)

#define N3_SUMMON_CAP_SPAWN 0x1u  // every spawn / delete address found on this game version
#define N3_SUMMON_CAP_FADE 0x2u   // Character::FadeOut 2BC5DC found (else a dead boss is deleted after the delay without fading)
#define N3_SUMMON_CAP_CATALOG 0x4u  // the boss table (Nioh3Bosses.tsv) loaded: can() / chr_of() know missions

#define N3_SUMMON_CAP_ENEMY 0x8u    // v2: enemy_queue works on this game version (the same addresses as SPAWN)

#define N3_SUMMON_CAP_MANY 0x10u    // v4: an enemy needs no placement of the game (built without an owner): a whole fight fits anywhere
#define N3_SUMMON_CAP_KNOWS 0x20u   // v4: N3_EF_KNOWS works on this game version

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
// fade (v3: unless asked for, N3_EF_CLEAN). The tool keeps one queue for every user: enemies are built one after another, each on an
// owner placement nobody uses (v3: with none free, without an owner, under a number of its own), and the tool holds their resources until
// the last actor that needs them is gone.
#define N3_EN_GROUP_MAX 16     // enemies in one enemy_queue call
#define N3_EN_PRELOAD 8        // v4: characters one enemy_preload list holds
#define N3_EN_FALL_CM 600.0f   // N3_EF_FLOOR: this far below the asked height = it fell through the floor
// request flags
#define N3_EF_FLOOR 0x1u       // watch it for 3 s: under the floor = deleted (after 0.6 s), state FAILED, why N3_EW_FELL; no place at all (height 0) for 2 s: the same, with y = 0
#define N3_EF_CLEAN 0x2u       // v3: once dead: faded out 3 s later, deleted 6 s after that, its owner and resources free again
#define N3_EF_KNOWS 0x4u       // v4: it knows the player is here from its first moment, as in the game's own ambushes (within 40 m; asked for up to 10 s), and is told again when it loses him
// N3EnemyInfo.why
#define N3_EW_NONE 0
#define N3_EW_RESOURCES 1      // its resources did not load in time (e.g. a DLC enemy without the DLC)
#define N3_EW_NO_OWNER 2       // no free owner placement here
#define N3_EW_REFUSED 3        // the game refused CreateDynamic
#define N3_EW_NOT_SEEN 4       // created, but no actor appeared
#define N3_EW_FELL 5           // N3_EF_FLOOR: fell through the floor and was deleted (y = its height then; 0 = the game never put it anywhere)
#define N3_EW_LOAD 7           // v3: a loading screen took it (state GONE)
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

// ---- v3: a group (every enemy queued with the same owner tag and group number, group > 0) ----
typedef struct N3EnemyGroup {
    uint32_t size;      // caller sets sizeof(N3EnemyGroup); the provider fills only what fits
    int32_t asked;      // enemies queued into it
    int32_t waiting;    // not in the world yet
    int32_t alive;
    int32_t dead;       // died (their bodies may be gone by now)
    int32_t gone;       // left the world without dying: removed, or taken by a load
    int32_t failed;     // never stood, or fell through the floor
    int32_t seen;       // stood in the world at some time
    int32_t cleared;    // 1 = nothing waits or lives any more, at least one of them died, for one second. A load never clears a group
    int32_t interrupted;  // 1 = a loading screen took some of them
} N3EnemyGroup;

// ---- v3: the Picture Scroll's own waves ----
// A scroll's script asks for its wave battle once and waits until it is won. wave_repeat keeps "won" from the script after a win and has the
// game ask for the same waves again, `times` times.
#define N3_WV_OFF 0        // no repeat asked for
#define N3_WV_READY 1      // armed: the next win is followed by the same waves again
#define N3_WV_GAP 2        // won; the next round starts after gap_ms
#define N3_WV_ASKED 3      // asked for again, not seen to run yet
#define N3_WV_LAST 4       // every round is used: the next win is the script's
#define N3_WV_REFUSED 5    // the game did not start them again; the win went on to the script
#define N3_WV_NONE (-1)    // not on this game version
typedef struct N3WaveInfo {
    uint32_t size;      // caller sets sizeof(N3WaveInfo)
    int32_t state;      // N3_WV_*
    int32_t left;       // repeats still to come
    int32_t rounds;     // rounds won since wave_repeat was called
    int32_t running;    // 1 = a scroll's wave battle runs now
    int32_t members, woken, dead;  // of the running one
} N3WaveInfo;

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
    // ---- v3 (append only; check N3_SVC_HAS(api, N3SummonApi, wave_info) before use). Any thread. ----
    // The counts of one group. 1 = known. An idle group is forgotten when 16 newer ones came; asking for enemies in a cleared group starts it anew.
    int (*enemy_group)(const char* owner, uint32_t group, N3EnemyGroup* out);
    // Take a whole group out (group 0 = everything of this owner): waiting ones are cancelled, living and dead ones deleted. Returns how many.
    int (*enemy_group_remove)(const char* owner, uint32_t group);
    // Repeat a Picture Scroll's waves `times` times (0 = off), each gap_ms (0 = 5000) after the win before. May be asked for before the scroll
    // starts. 1 = taken, 0 = not on this game version (last_why). A load after the first win ends it.
    int (*wave_repeat)(int times, uint32_t gap_ms);
    int (*wave_info)(N3WaveInfo* out);
    // ---- v4 (append only; check N3_SVC_HAS(api, N3SummonApi, enemy_preload) before use). Any thread. ----
    // Characters to hold loaded for this owner (at most N3_EN_PRELOAD), so that an enemy_queue later needs no waiting. The list takes the place
    // of the owner's last one; what is in both stays loaded. n 0 = give all back: do that when the fight is over. Returns how many of the list
    // are loaded (ask again; 0 right after a new list), -1 = refused (last_why).
    int (*enemy_preload)(const char* owner, const uint32_t* chr, int n);
} N3SummonApi;
N3_SVC_ASSERT_HDR(N3SummonApi);

#endif

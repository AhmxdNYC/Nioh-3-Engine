// summon_abi.h - "summon" service v1 (Nioh3Bosses.dll, tools/bosses): spawn a catalogued boss where the player is (no mission
// load) and remove it again. Spec: tools/README-tools.md. Plan: C:\nioh3-audit\tools-plan.md S1 / S11 / S12 (batch A2).
// Built on common/boss_spawn.h (resources, owner pick, team fix, delete, fade). The spawned boss is a slot of the "bosses" service
// (bosses_abi.h): its state, death and HP bar go through that table. Types only; no code that runs.
// Owners in use: the tool never picks a CreateDynamic owner placement whose dynamic actor is alive (any mod's: Training,
// BossInsert, Jumpscare) nor one of its own live slots' owners.
#ifndef N3_SUMMON_ABI_H
#define N3_SUMMON_ABI_H
#include "n3svc.h"

#define N3_SUMMON_SVC "summon"
#define N3_SUMMON_VERSION 1

#define N3_SUMMON_CAP_SPAWN 0x1u  // every spawn / delete address found on this game version
#define N3_SUMMON_CAP_FADE 0x2u   // Character::FadeOut 2BC5DC found (else a dead boss is deleted after the delay without fading)
#define N3_SUMMON_CAP_CATALOG 0x4u  // the boss table (Nioh3Bosses.tsv) loaded: can() / chr_of() know missions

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
} N3SummonApi;
N3_SVC_ASSERT_HDR(N3SummonApi);

#endif

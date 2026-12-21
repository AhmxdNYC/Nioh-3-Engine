// boss_spawn.h - shared boss spawn / despawn building blocks. Moved out of Training (training_spawn.h, training_actors.h,
// training_boss_mode.h, training_session.h) so Nioh3Jumpscare.dll spawns and removes bosses with the same code Training uses.
// Same bodies as before: Training's compiled behaviour does not change.
// Needs B, Grva / GrFn / GrRd64 (common/gamerva.h, common/mod_base.h), Rd64, Log, Actors / PlayerChar (common/game_readers.h).
// RE notes: docs/engineer/PLAY-AS-BOSS.md section 2 (CreateDynamic, Load::Character, delete, fade, owner/team).
#pragma once
#include <stdint.h>

// ---- character resources: object manager [0x45B9E60], entry key 0x3_00000000 | chr; entry+0x2C8 != 0 = loaded (live) ----
static uint64_t ResEntry(uint32_t id) {
    uint64_t key = ((uint64_t (*)(uint64_t, uint32_t))GrFn(0x134314))(0, id);
    uint64_t rm = 0; if (!GrRd64(Grva(0x45B9E60), &rm) || !rm) return 0;
    return ((uint64_t (*)(uint64_t, uint64_t))GrFn(0x133440))(rm, key);
}
static __attribute__((noinline, unused)) int ResReady(uint32_t chr) {
    uint64_t e = ResEntry(chr); int r = 0;
    if (!e) return 0;
    __try { r = *(volatile uint8_t*)(e + 0x2c8) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { r = 0; }
    return r;
}
// Load::Character 3F9E58(chr, 2, 0) takes one resource ref; 1C1DF80(chr, 0) = 3F9900(chr, 2, 0) is its exact inverse (bridge 5158):
// one release per request the caller made, never for a ref someone else took.
static void ResRequest(uint32_t chr) { ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x3F9E58))(chr, 2, 0); }
static __attribute__((unused)) void ResRelease(uint32_t chr) { ((void (*)(uint32_t, uint32_t))GrFn(0x1C1DF80))(chr, 0); }

// Camera yaw in degrees: camera 20A914(0), yaw getter 356018 (radians). 0 = no camera. Moved from Training (training_actors.h CamYawDeg)
// so the Bosses tool spawns "in front of the camera" the same way.
static __attribute__((unused)) float N3CamYawDeg(void) {
    void* cam = ((void* (*)(int))GrFn(0x20A914))(0);
    if (!cam) return 0.0f;
    return ((float (*)(void*))GrFn(0x356018))(cam) * 57.2957764f;
}
// ---- actor table: the ground truth for "is this pointer still a live actor" (PLAY-AS-BOSS 2.1, live) ----
static __attribute__((unused)) int ActorInTable(uint64_t x) { uint64_t cur[1024]; int n = Actors(cur, 1024); for (int i = 0; i < n; ++i) if (cur[i] == x) return 1; return 0; }
// Character::GetHpRate parts: [[actor+0x3A0]+0x58] / [+0x50]
static __attribute__((noinline, unused)) int ActorHp(uint64_t a, uint64_t* cur, uint64_t* max) {
    uint64_t h = 0; *cur = *max = 0; if (!a) return 0;
    __try { if (!Rd64(a + 0x3A0, &h) || !h) return 0; return Rd64(h + 0x58, cur) && Rd64(h + 0x50, max); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// dead = hp+0x48 == 1 (death applied) or HP 0 (#6711)
static __attribute__((noinline)) int ActorDeadNow(uint64_t a, int* dead, uint64_t* cur, uint64_t* mx) {
    uint64_t h = 0; *dead = 0; *cur = 1; *mx = 0;
    __try { if (Rd64(a + 0x3A0, &h) && h) { *dead = *(int*)(h + 0x48) == 1; Rd64(h + 0x58, cur); Rd64(h + 0x50, mx); } } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return *dead || (*mx && *cur == 0);
}
// Native delete 2BF7E8(actor), the tail of Character::Delete (live: removed every boss tested). The caller has checked the actor is
// still in the table with the same handle, and never deletes a boss that died moments ago (GH #108: fade first, delete later).
static void ActorDelete(uint64_t a) { ((void (*)(uint64_t))GrFn(0x2BF7E8))(a); }
// Character::FadeOut: c = [actor+0x20]; 2BC5DC(c+0x240, 0.0f target, frames). Does not free the actor.
// 1 = fade started (*comp = c), 0 = no fade component at +0x20, -1 = the call faulted.
static __attribute__((noinline, unused)) int ActorFadeStart(uint64_t a, float frames, uint64_t* comp) {
    uint64_t c = 0; if (comp) *comp = 0;
    if (!Rd64(a + 0x20, &c) || !c) return 0;
    if (comp) *comp = c;
    __try { ((void (*)(uint64_t, float, float))GrFn(0x2BC5DC))(c + 0x240, 0.0f, frames); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return 1;
}

// ---- CreateDynamic 1C0C5E0(chr, float pos[4], yawDeg, 0, ownerPlacementId, 0) -> handle (slot << 28) | owner (live) ----
typedef uint32_t (*DynFn)(uint32_t, const float*, float, uint32_t, uint32_t, uint32_t);
// bridge 4878: team of a CreateDynamic boss. CreateDynamic builds the spawn request (683FE4 init, 683F74 enqueue) and copies the OWNER actor's
// team id [[owner+0xB0]+0x10] into request+0x60 (the team every AI target check compares: same team = never a target, e.g. A23192.., 20CA86, 3273C2).
// Owner = player (no live registered actor in the area, handle 0x50000001) puts the boss on the PLAYER's team: it idles and never attacks.
// Fix: while our CreateDynamic runs with owner = player, the player's team field holds the enemy team (read back from a live enemy, else ini EnemyTeam / default);
// the request is filled synchronously inside the call, then the player's team is restored.
#define DEFAULT_ENEMY_TEAM 1
static int32_t* TeamPtr(uint64_t actor) { uint64_t c = 0; if (!actor || !Rd64(actor + 0xB0, &c) || !c) return 0; return (int32_t*)(c + 0x10); }
static __attribute__((noinline)) int ActorTeam(uint64_t actor) { int32_t* p = TeamPtr(actor); int v = -999; if (p) { __try { v = *p; } __except (EXCEPTION_EXECUTE_HANDLER) { v = -999; } } return v; }
// iniTeam >= 0: that team ("ini EnemyTeam"); else the most common non-player team among live actors; else DEFAULT_ENEMY_TEAM.
static int EnemyTeamOf(int iniTeam, const char** src) {
    if (iniTeam >= 0) { *src = "ini EnemyTeam"; return iniTeam; }
    uint64_t me = PlayerChar(), cur[1024]; int n = Actors(cur, 1024), pt = ActorTeam(me), cnt[16] = {0}, best = -1;
    for (int i = 0; i < n; ++i) { if (cur[i] == me) continue; int t = ActorTeam(cur[i]); if (t >= 0 && t < 16 && t != pt) cnt[t]++; }
    for (int t = 0; t < 16; ++t) if (cnt[t] && (best < 0 || cnt[t] > cnt[best])) best = t;
    if (best >= 0) { *src = "live actors"; return best; }
    *src = "default"; return DEFAULT_ENEMY_TEAM;
}
// teamfix: [Summon] TeamFix (Training) - only matters for owner == 1 (the player). iniTeam: [Summon] EnemyTeam (-1 = find it).
static uint32_t CreateBossTeam(uint32_t chr, const float* p, float yaw, uint32_t owner, const char* tag, int teamfix, int iniTeam) {
    uint64_t me = PlayerChar(); int32_t* tp = (owner == 1 && teamfix) ? TeamPtr(me) : 0; int old = 0, et = -1; const char* src = "";
    if (tp) { old = *tp; et = EnemyTeamOf(iniTeam, &src); if (et == old) { Log("%s TEAM: enemy team %d (%s) equals the player's, no override", tag, et, src); tp = 0; } }
    if (tp) *tp = et;
    uint32_t r = ((DynFn)GrFn(0x1C0C5E0))(chr, p, yaw, 0, owner, 0);
    if (tp) { *tp = old; Log("%s TEAM: owner = player, boss created on enemy team %d (%s) instead of the player's team %d (player team restored)", tag, et, src, old); }
    return r;
}
// Dynamic actor handle of an owner placement (#153920 live: owner 60223 -> 0x1000EB3F). CreateDynamic keys its actor by the OWNER: a
// second call with an owner whose dynamic actor is still alive returns the same handle and spawns nothing.
#define DYN_HANDLE(owner) (0x10000000u | (uint32_t)(owner))
// Owner of a dynamic spawn: a registered placement ([[0x45B9E40]]+0x48 = sorted {id, wrapper*} rows) with a live actor that is not the
// player; enemy records (wrapper+0x18) first, then any live registered actor (bridge 4506: those also give the boss hostile AI); 1 = the
// player (CreateBossTeam's team fix keeps the boss hostile). skip(id, ctx) != 0 leaves a candidate out (the caller's reserved owners).
typedef int (*OwnerSkipFn)(uint32_t id, void* ctx);
static uint32_t PickOwnerWith(OwnerSkipFn skip, void* ctx) {
    uint64_t cm = 0, c0 = 0; GrRd64(Grva(0x45B9E40), &cm); if (!cm) return 1; Rd64(cm, &c0); if (!c0) return 1;
    uint64_t* reg = *(uint64_t**)(c0 + 0x48); uint64_t arr = reg[0], cnt = reg[1], me = PlayerChar(), any = 0;
    for (uint64_t i = 0; i < cnt; ++i) {
        uint32_t id = *(uint32_t*)(arr + i * 16); uint64_t w = *(uint64_t*)(arr + i * 16 + 8), live = 0, rec = 0;
        if (id <= 1 || id >= 0x10000000 || !w) continue;
        Rd64(w, &live); Rd64(w + 0x18, &rec);
        if (!live || live == me) continue;
        if (skip && skip(id, ctx)) continue;
        if (rec) return id;
        if (!any) any = id;  // bridge 4506: a live non-enemy registered actor (id 9528 in Rajomon) also gives the boss hostile AI; a dead/unspawned placement is refused (CreateDynamic -> 0)
    }
    return any ? (uint32_t)any : 1;
}

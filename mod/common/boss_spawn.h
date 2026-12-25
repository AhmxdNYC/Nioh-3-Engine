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
// Teams seen live: 0 = the player and his companions, 1 = enemies, 2 = neutrals. A spawn must not end up on the player's team, a neutral
// one, or one that cannot be read.
#define NEUTRAL_TEAM 2
static int TeamHostile(int team, int playerTeam) { return team >= 0 && team != playerTeam && team != NEUTRAL_TEAM; }
// iniTeam >= 0: that team ("ini EnemyTeam"); else the most common hostile team among live actors; else DEFAULT_ENEMY_TEAM.
static int EnemyTeamOf(int iniTeam, const char** src) {
    if (iniTeam >= 0) { *src = "ini EnemyTeam"; return iniTeam; }
    uint64_t me = PlayerChar(), cur[1024]; int n = Actors(cur, 1024), pt = ActorTeam(me), cnt[16] = {0}, best = -1;
    for (int i = 0; i < n; ++i) { if (cur[i] == me) continue; int t = ActorTeam(cur[i]); if (t < 16 && TeamHostile(t, pt)) cnt[t]++; }
    for (int t = 0; t < 16; ++t) if (cnt[t] && (best < 0 || cnt[t] > cnt[best])) best = t;
    if (best >= 0) { *src = "live actors"; return best; }
    *src = "default"; return DEFAULT_ENEMY_TEAM;
}
// The live actor of a registered placement ([[0x45B9E40]]+0x48 = sorted {id, wrapper*} rows); 0 = none.
static uint64_t OwnerActor(uint32_t id) {
    uint64_t cm = 0, c0 = 0, reg = 0, arr = 0, cnt = 0, w = 0, live = 0, k = 0;
    if (!GrRd64(Grva(0x45B9E40), &cm) || !cm || !Rd64(cm, &c0) || !c0 || !Rd64(c0 + 0x48, &reg) || !reg || !Rd64(reg, &arr) || !Rd64(reg + 8, &cnt)) return 0;
    for (uint64_t i = 0; i < cnt; ++i) if (Rd64(arr + i * 16, &k) && (uint32_t)k == id) return Rd64(arr + i * 16 + 8, &w) && w && Rd64(w, &live) ? live : 0;
    return 0;
}
// teamfix: [Summon] TeamFix (Training). iniTeam: [Summon] EnemyTeam (-1 = find it). The owner is the player (1) or a placement: a friendly
// or neutral one (a companion, a villager) would put the boss on its side, so its team field is lent the enemy team for the call as well.
static uint32_t CreateBossTeam(uint32_t chr, const float* p, float yaw, uint32_t owner, const char* tag, int teamfix, int iniTeam) {
    const uint64_t me = PlayerChar(); int32_t* tp = !teamfix ? 0 : TeamPtr(owner == 1 ? me : OwnerActor(owner)); int old = 0, et = -1; const char* src = "";
    if (tp && owner != 1 && TeamHostile(ActorTeam(OwnerActor(owner)), ActorTeam(me))) tp = 0;
    if (tp) { old = *tp; et = EnemyTeamOf(iniTeam, &src); if (et == old) { Log("%s TEAM: enemy team %d (%s) equals the owner's, no override", tag, et, src); tp = 0; } }
    if (tp) *tp = et;
    uint32_t r = ((DynFn)GrFn(0x1C0C5E0))(chr, p, yaw, 0, owner, 0);
    if (tp) { *tp = old; Log("%s TEAM: owner %u is on team %d, boss created on enemy team %d (%s) instead (owner's team restored)", tag, owner, old, et, src); }
    return r;
}
// ---- Several enemies on one owner (user 2026-12-23: every fight complete, also where nearly everybody is dead) ----
// The game itself hangs up to 15 actors on one placement (a summoner and what he calls): handle = slot << 28 | placement id. How many it
// allows stands in the owner's character row: +386 slots made with the level, +388 the last slot CreateDynamic may give out; both 0 for most
// characters, and then every call gets slot 1. The slot is chosen in 1E34BF4 (build 6B223E95): the first one from [+386] + 1 whose bit in the
// owner wrapper's +108 is clear. So for the length of our call every bit but the wanted one is set and the limit is 15; both are put back
// right after it, and the game's own bookkeeping (summoner scripts, session sync) never sees our slots. Game thread only.
// The two functions are found through the calls inside CreateDynamic and compared byte for byte: another build = no sharing, one each as before.
static struct { int st; uint64_t (*tab)(void); uint64_t (*row)(uint64_t tab, uint32_t chr); } g_dynShare;   // st 0 = not looked yet, 1 = ok, -1 = no
static uint64_t DynCallee(uint64_t at) { return *(const uint8_t*)at == 0xE8 ? at + 5 + (int64_t)*(const int32_t*)(at + 1) : 0; }
static int DynSame(uint64_t at, const char* hex) {   // "8B 57 ?? .."
    const uint8_t* p = (const uint8_t*)at;
    for (; *hex; ++p) { while (*hex == ' ') ++hex; if (!*hex) break; if (*hex == '?') { hex += 2; continue; }
        const int h = (hex[0] <= '9' ? hex[0] - '0' : hex[0] - 'A' + 10) << 4 | (hex[1] <= '9' ? hex[1] - '0' : hex[1] - 'A' + 10); if (*p != h) return 0; hex += 2; }
    return 1;
}
static __attribute__((noinline, unused)) int DynShareOk(void) {
    if (g_dynShare.st) return g_dynShare.st > 0;
    g_dynShare.st = -1;
    __try {
        const uint64_t c = (uint64_t)GrFn(0x1C0C5E0); if (!c || !DynSame(c + 0xBD, "8B CE 44 89 74 24 60 E8")) return 0;
        const uint64_t h = DynCallee(c + 0xC4);   // the handle
        if (!h || !DynSame(h, "40 53 48 83 EC 20 8B D9 F7 C1 00 00 00 F0 75 22 8B D1 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 85 C0 74 0F 48 8B C8 E8 ?? ?? ?? ?? C1 E0 1C 0B C3")) return 0;
        const uint64_t s = DynCallee(h + 0x26);   // the slot
        if (!s || !DynSame(s, "48 89 5C 24 08 57 48 83 EC 20 48 8B F9 BB 01 00 00 00 E8 ?? ?? ?? ?? 8B 57 28 48 8B C8 E8 ?? ?? ?? ?? 48 85 C0 74 52 0F B7 98 86 03 00 00 0F B7 90 88 03 00 00 FF C3 FF C2 B8 10 00 00 00 3B D0 0F 47 D0 3B DA 73 32")
            || !DynSame(s + 0x57, "8B 84 87 08 01 00 00 0F A3 C8 73 04 FF C3 EB DC 41 B0 01 48 8D 8F 08 01 00 00")) return 0;
        g_dynShare.tab = (uint64_t (*)(void))DynCallee(s + 0x12); g_dynShare.row = (uint64_t (*)(uint64_t, uint32_t))DynCallee(s + 0x1D);
        g_dynShare.st = 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_dynShare.st = -1; }
    return g_dynShare.st > 0;
}
// the owner's wrapper and character row; *native = how many slots of him the game uses itself (0 for most). 0 = unknown
static __attribute__((noinline)) int DynOwner(uint32_t owner, uint64_t* wrap, uint64_t* row, int* native) {
    uint64_t cm = 0, c0 = 0, reg = 0, arr = 0, cnt = 0, w = 0; if (!DynShareOk()) return 0;
    if (!GrRd64(Grva(0x45B9E40), &cm) || !cm || !Rd64(cm, &c0) || !c0 || !Rd64(c0 + 0x48, &reg) || !reg || !Rd64(reg, &arr) || !Rd64(reg + 8, &cnt)) return 0;
    __try {
        uint64_t lo = 0, hi = cnt; while (lo < hi) { const uint64_t m = (lo + hi) / 2; if (*(const uint32_t*)(arr + m * 16) < owner) lo = m + 1; else hi = m; }
        if (lo >= cnt || *(const uint32_t*)(arr + lo * 16) != owner || !(w = *(const uint64_t*)(arr + lo * 16 + 8))) return 0;
        const uint64_t t = g_dynShare.tab(), r = t ? g_dynShare.row(t, *(const uint32_t*)(w + 0x28)) : 0; if (!r) return 0;
        *wrap = w; *row = r; *native = *(const uint16_t*)(r + 0x386) + *(const uint16_t*)(r + 0x388);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
// CreateBossTeam on a slot of our choice (above the owner's native ones, nobody on it: the caller checks). 0 = refused
static __attribute__((unused)) uint32_t CreateBossTeamOn(uint32_t chr, const float* p, float yaw, uint32_t owner, int slot, const char* tag, int teamfix, int iniTeam) {
    uint64_t w = 0, r = 0; int nat = 0; if (slot < 1 || slot > 15 || !DynOwner(owner, &w, &r, &nat) || slot <= nat) return 0;
    volatile uint32_t* bits = (volatile uint32_t*)(w + 0x108); volatile uint16_t* last = (volatile uint16_t*)(r + 0x388); uint32_t b0 = 0; uint16_t l0 = 0;
    __try { b0 = *bits; l0 = *last; *last = 15; *bits = ~(1u << slot); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }   // the row goes first: if it cannot be written nothing has changed
    const uint32_t h = CreateBossTeam(chr, p, yaw, owner, tag, teamfix, iniTeam);
    *bits = b0; *last = l0;
    if (h && h != ((uint32_t)slot << 28 | owner)) Log("%s SLOT: asked for slot %d of owner %u, got 0x%X", tag, slot, owner, h);
    return h;
}
// after the spawn: an enemy of ours that still is not on a hostile team is moved to one. 1 = moved.
static __attribute__((unused)) int TeamEnforce(uint64_t actor, const char* tag, uint32_t handle, int iniTeam) {
    int32_t* tp = TeamPtr(actor); const char* src = ""; if (!tp) return 0;
    const int pt = ActorTeam(PlayerChar()), t = *tp; if (pt < 0 || TeamHostile(t, pt)) return 0;
    const int et = EnemyTeamOf(iniTeam, &src); if (et == t) return 0;
    *tp = et; Log("%s TEAM: 0x%X stood on team %d (player %d), moved to enemy team %d (%s)", tag, handle, t, pt, et, src); return 1;
}
// Dynamic actor handle of an owner placement (#153920 live: owner 60223 -> 0x1000EB3F). CreateDynamic keys its actor by the OWNER: a
// second call with an owner whose dynamic actor is still alive returns the same handle and spawns nothing.
#define DYN_HANDLE(owner) (0x10000000u | (uint32_t)(owner))
// Owner of a dynamic spawn: a registered placement ([[0x45B9E40]]+0x48 = sorted {id, wrapper*} rows) with a live actor that is not the
// player; enemy records (wrapper+0x18) first, then any live registered actor (bridge 4506: those also give the boss hostile AI), then one
// that is not on a hostile team (a companion, a villager: CreateBossTeam lends it the enemy team); 1 = the
// player (CreateBossTeam's team fix keeps the boss hostile). skip(id, ctx) != 0 leaves a candidate out (the caller's reserved owners).
typedef int (*OwnerSkipFn)(uint32_t id, void* ctx);
static uint32_t PickOwnerWith(OwnerSkipFn skip, void* ctx) {
    uint64_t cm = 0, c0 = 0; GrRd64(Grva(0x45B9E40), &cm); if (!cm) return 1; Rd64(cm, &c0); if (!c0) return 1;
    uint64_t* reg = *(uint64_t**)(c0 + 0x48); uint64_t arr = reg[0], cnt = reg[1], me = PlayerChar(), any = 0, last = 0;
    const int pt = ActorTeam(me);
    for (uint64_t i = 0; i < cnt; ++i) {
        uint32_t id = *(uint32_t*)(arr + i * 16); uint64_t w = *(uint64_t*)(arr + i * 16 + 8), live = 0, rec = 0;
        if (id <= 1 || id >= 0x10000000 || !w) continue;
        Rd64(w, &live); Rd64(w + 0x18, &rec);
        if (!live || live == me) continue;
        if (skip && skip(id, ctx)) continue;
        if (!TeamHostile(ActorTeam(live), pt)) { if (!last) last = id; continue; }
        if (rec) return id;
        if (!any) any = id;  // bridge 4506: a live non-enemy registered actor (id 9528 in Rajomon) also gives the boss hostile AI; a dead/unspawned placement is refused (CreateDynamic -> 0)
    }
    return any ? (uint32_t)any : last ? (uint32_t)last : 1;
}

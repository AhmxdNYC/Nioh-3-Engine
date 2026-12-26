// enemies_calc.h - the summon service's regular enemies, pure logic (no game access): the queue and its states, owner reservation,
// the floor check and the resource refs. Game side: enemies_game.h. ABI: shared/abi/summon_abi.h (v2). Tests: tests/enemies_calc_test.c.
#pragma once
#include <stdint.h>
#include <string.h>
#include "../../shared/abi/bosses_abi.h"
#include "../../shared/abi/summon_abi.h"

#define EN_MAX 96                 // queued + living enemies at once
#define EN_RES_TIMEOUT_MS 30000u  // Load::Character not ready by then: failed
#define EN_OWNER_WAIT_MS 3000u    // no free owner placement yet: keep trying this long
#define EN_APPEAR_MS 4000u        // handle given but no actor by then: failed
#define EN_TEAM_MS 3000u          // this long after it appeared, an enemy that is not on a hostile team is put on one
#define EN_FLOOR_MS 3000u         // N3_EF_FLOOR: watched this long
#define EN_PLACE_MS 2000u         // an actor that has no place yet (height 0) gets this long to be put where it was asked for
#define EN_SETTLE_MS 600u         // an actor under the floor is deleted this long after it appeared: at once crashed the game (2026-12-21)
#define EN_RELEASE_MS 1500u       // resources released this long after the actor is gone (the bosses' rule)
#define EN_DEAD_MS 6000u          // enemy_remove on a dead one waits this long after its death (GH #108: deleting at once crashed)
#define EN_KEEP_MS 10000u         // a finished entry stays readable this long

typedef struct {
    int id;                 // > 0, never reused; 0 = free entry
    int state, why;         // N3_BS_* / N3_EW_*
    uint32_t chr, flags, group, handle, owner;
    uint64_t actor;
    float pos[4], yaw, y;
    int reqd;               // 1 = holds one Load::Character ref
    int remove;             // enemy_remove asked
    int late;               // 1 = it had no place at first
    uint64_t tStart, tOwn, tCreated, tAlive, tDead, tEnd;  // tStart 0 = still waiting in the queue
    char tag[16];
} EnSlot;
typedef struct { EnSlot s[EN_MAX]; int nextId; } EnTable;

static inline int EnDone(const EnSlot* s) { return s->state == N3_BS_GONE || s->state == N3_BS_FAILED; }
static inline int EnLive(const EnSlot* s) { return s->id && !EnDone(s); }
static inline int EnFree(const EnSlot* s, uint64_t now) { return !s->id || (EnDone(s) && !s->reqd && now >= s->tEnd + EN_KEEP_MS); }
static inline EnSlot* EnFind(EnTable* t, int id) {
    for (int i = 0; id > 0 && i < EN_MAX; ++i) if (t->s[i].id == id) return &t->s[i];
    return 0;
}
static inline int EnReqOk(const N3EnemyReq* r) {
    if (r->size < sizeof(N3EnemyReq) || !r->chr || !r->owner[0]) return 0;
    for (int k = 0; k < 3; ++k) if (!(r->pos[k] > -1e7f && r->pos[k] < 1e7f)) return 0;  // NaN too
    return r->yaw > -1e6f && r->yaw < 1e6f;
}
// n requests, all or none. Returns n; 0 = bad request or no room.
static inline int EnQueue(EnTable* t, const N3EnemyReq* r, int n, int* ids, uint64_t now) {
    int room = 0;
    if (!r || n < 1 || n > N3_EN_GROUP_MAX) return 0;
    for (int i = 0; i < n; ++i) if (!EnReqOk(&r[i])) return 0;
    for (int i = 0; i < EN_MAX; ++i) room += EnFree(&t->s[i], now);
    if (room < n) return 0;
    for (int i = 0, k = 0; i < EN_MAX && k < n; ++i) {
        EnSlot* s = &t->s[i];
        if (!EnFree(s, now)) continue;
        memset(s, 0, sizeof *s);
        s->id = ++t->nextId; s->state = N3_BS_LOADING;
        s->chr = r[k].chr; s->flags = r[k].flags; s->group = r[k].group; s->yaw = r[k].yaw; s->y = r[k].pos[1];
        memcpy(s->pos, r[k].pos, sizeof s->pos); memcpy(s->tag, r[k].owner, sizeof s->tag); s->tag[sizeof s->tag - 1] = 0;
        if (ids) ids[k] = s->id;
        ++k;
    }
    return n;
}
static inline void EnEnd(EnSlot* s, int state, int why, uint64_t now) { s->state = state; s->why = why; s->tEnd = now; s->actor = 0; }
// The one being built, else the oldest waiting one: enemies are built one after another. 0 = nothing to build.
static inline EnSlot* EnNext(EnTable* t) {
    EnSlot* b = 0;
    for (int i = 0; i < EN_MAX; ++i) {
        EnSlot* s = &t->s[i];
        if (!s->id || s->state != N3_BS_LOADING) continue;
        if (s->tStart) return s;
        if (!b || s->id < b->id) b = s;
    }
    return b;
}
static inline int EnCancel(EnTable* t, const char* owner, uint32_t group, uint64_t now) {
    int n = 0;
    for (int i = 0; owner && i < EN_MAX; ++i) {
        EnSlot* s = &t->s[i];
        if (!s->id || s->state != N3_BS_LOADING || s->handle || strncmp(s->tag, owner, sizeof s->tag - 1) || (group && s->group != group)) continue;
        EnEnd(s, N3_BS_FAILED, N3_EW_CANCELLED, now); ++n;
    }
    return n;
}
// An owner placement stays taken while one of our enemies built on it lives (one CreateDynamic actor per owner; the actor itself appears
// only some frames after the call, so the table alone would hand the same owner out twice).
static inline int EnOwnerTaken(const EnTable* t, uint32_t owner) {
    for (int i = 0; owner && i < EN_MAX; ++i) if (EnLive(&t->s[i]) && t->s[i].owner == owner) return 1;
    return 0;
}
static inline int EnOwnerLoad(const EnTable* t, uint32_t owner) { int n = 0; for (int i = 0; owner && i < EN_MAX; ++i) n += EnLive(&t->s[i]) && t->s[i].owner == owner; return n; }
static inline int EnHandleTaken(const EnTable* t, uint32_t h) { for (int i = 0; h && i < EN_MAX; ++i) if (EnLive(&t->s[i]) && t->s[i].handle == h) return 1; return 0; }
// The slot of a further enemy on one owner (handle = slot << 28 | owner; boss_spawn.h CreateBossTeamOn). native = the slots the game uses
// itself there (summoners; 0 = most), plus one: a call that finds them all taken gets the next number. busy = bit per slot somebody stands on.
// 2..7 in turn (then 8..10), so that the handle of somebody who has just gone does not come back at once if there is another; 8..10 only when 2..7 are full (the game's own
// largest summoner has 10). 0 = no room.
#define EN_SLOT_TURN 7
#define EN_SLOT_MAX 10
static inline int EnSlotPick(int native, uint32_t busy, uint32_t turn) {
    for (int part = 0; part < 2; ++part) {
        const int lo = native + 2, a = part && lo <= EN_SLOT_TURN ? EN_SLOT_TURN + 1 : lo, n = (part ? EN_SLOT_MAX : EN_SLOT_TURN) - a + 1;
        for (int i = 0; i < n; ++i) { const int d = a + (int)((turn + (uint32_t)i) % (uint32_t)n); if (!(busy >> d & 1)) return d; }
    }
    return 0;
}
// 0x3A..0x3D: the fixed placement ids the game gives raised revenants and helpers; an enemy built on a living one's id replaces him
static inline int EnOwnerFixed(uint32_t owner) { return owner >= 0x3A && owner <= 0x3D; }
// 1 = build now, 0 = wait, -1 = give up. picked 1 = only the player is left, who may own one; share = more than one (a free slot).
static inline int EnOwnerDecide(const EnTable* t, const EnSlot* s, uint32_t picked, int playerBusy, int share, uint64_t now) {
    if (picked > 1) return 1;
    if (share && !playerBusy && EnOwnerTaken(t, 1)) return 1;  // waited once already
    if (now - s->tOwn < EN_OWNER_WAIT_MS) return 0;
    return playerBusy || (!share && EnOwnerTaken(t, 1)) ? -1 : 1;
}
// The game has the actor, but has not put it anywhere yet: its height is 0. Seen 2026-12-24 with three ninjas (claws, tonfa, cestus) made 50 m and more from the player: 21 of 29,
// of all others none of 291. That is no fall. 0 = it has its place, 1 = wait, 2 = it never got one: gone
static inline int EnPlace(const EnSlot* s, const float at[3], uint64_t now) {
    if (!(s->flags & N3_EF_FLOOR) || now - s->tAlive > EN_FLOOR_MS || at[1] > 1.0f || at[1] < -1.0f || s->pos[1] <= N3_EN_FALL_CM) return 0;
    return now - s->tAlive < EN_PLACE_MS ? 1 : 2;
}
// N3_EF_FLOOR: 0 = fine, 1 = under the floor but too fresh to delete, 2 = delete now
static inline int EnFloor(const EnSlot* s, float y, uint64_t now) {
    if (!(s->flags & N3_EF_FLOOR) || now - s->tAlive > EN_FLOOR_MS || !(y <= s->pos[1] - N3_EN_FALL_CM)) return 0;
    return now - s->tAlive < EN_SETTLE_MS ? 1 : 2;
}
static inline int EnRemoveNow(const EnSlot* s, uint64_t now) { return s->remove && (s->state != N3_BS_DEAD || now >= s->tDead + EN_DEAD_MS); }
static inline int EnRefDue(const EnSlot* s, uint64_t now, int loading) { return s->reqd && !loading && EnDone(s) && now >= s->tEnd + EN_RELEASE_MS; }
// another entry of this character still needs the resources: it takes the ref over (index), -1 = release it (as BsRefHeir)
static inline int EnRefHeir(const EnTable* t, int from) {
    for (int i = 0; i < EN_MAX; ++i) {
        const EnSlot* s = &t->s[i];
        if (i != from && EnLive(s) && !s->reqd && s->chr == t->s[from].chr && s->tStart) return i;
    }
    return -1;
}
static inline void EnInfoFill(const EnSlot* s, N3EnemyInfo* out) {
    N3EnemyInfo v; const uint32_t sz = out->size && out->size < sizeof v ? out->size : (uint32_t)sizeof v;
    memset(&v, 0, sizeof v);
    v.size = sz; v.id = s->id; v.state = s->state; v.why = s->why; v.chr = s->chr; v.group = s->group; v.handle = s->handle;
    v.owner_placement = s->owner; v.actor = s->actor; v.y = s->y; memcpy(v.owner, s->tag, sizeof v.owner);
    memcpy(out, &v, sz);
}

#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>
// TASK #153750 (boss insert, docs/dev/boss-insert-spawn.md sec 10 in universal-optimizer): put one configured boss into a
// configured mission at a fixed pose, once per mission load. Pure decision; the game reads and the CreateDynamic call are
// in Nioh3BossInsert.dll (BossInsertTick, game-thread pump).
//   Fire once per (mission id ms+0x28, start point ms+0x14, load epoch). The epoch advances on every GameState[2] rising edge
//   (death / shrine / warp / mission reload), on a ms28 / ms14 change and on return to title (GameMain 0).
//   Ready = load cover off (GameState[2..4] 0), mission-load sequencer not 1..15, stage state 5, player present, player cell
//   in the loaded set with no blocking cell (G8 area objects; #153848: no collision-mark test, arenas never set it), boss resources loaded (ResEntry+0x2C8), then SettleMs.
//   A clear never despawns: the engine's mission reset deletes its characters itself (sec 10.3). If the last inserted actor is
//   still in the actor table at the next ready point (a reload that kept it, unproven live), it is kept, not doubled.
enum { BI_NONE = 0, BI_LOAD = 1, BI_SPAWN = 2, BI_CLEAR = 3, BI_GIVEUP = 4, BI_KEEP = 5 };
enum { BI_W_OK = 0, BI_W_MISSION, BI_W_COVER, BI_W_SEQ, BI_W_STAGE, BI_W_PLAYER, BI_W_CELL, BI_W_RES, BI_W_SETTLE, BI_W_DONE };
#define BI_LOAD_TIMEOUT_MS 30000u
typedef struct {
    int gameMain;            // [0x4759910] != 0 (0 = title / no game)
    int gs2, gs3, gs4;       // GameState()[2] load cover, [3]/[4] paused
    uint32_t seq;            // SeqState u32 0x45BA21C
    int stage;               // StageState()
    int player;              // PlayerChar() != 0
    int msOk; uint32_t ms28, ms14;
    int cellOk;              // player cell loaded and no cell is blocking (G8)
    int resReady;            // ResEntry(chr)+0x2C8 != 0
    int prevAlive;           // the last inserted actor is still in the actor table
    unsigned now;            // GetTickCount
} BiIn;
typedef struct {
    int seen, lastGs2, fired, loadReq, hasActor, why;
    uint32_t lastMs28, lastMs14, epoch;
    unsigned tReady, tLoad;
} BiState;
static void BiReset(BiState* s) { uint32_t e = s->epoch + 1; BiState z = {0}; *s = z; s->epoch = e; }
// The mission BiStep may insert into: 0 (never spawns) while the mod is off, unless our boss is still there (KEEP, not SPAWN).
static uint32_t BiLiveMission(int on, int prevAlive, uint32_t mission) { return on || prevAlive ? mission : 0; }
static int BiStep(BiState* s, const BiIn* in, uint32_t mission, unsigned settleMs) {
    if (!in->gameMain) {
        int had = s->hasActor, any = s->seen || s->fired || s->loadReq;
        if (any || had) BiReset(s);
        s->why = BI_W_COVER;
        return had ? BI_CLEAR : BI_NONE;
    }
    int edge = in->gs2 && !s->lastGs2;
    s->lastGs2 = in->gs2 ? 1 : 0;
    int changed = in->msOk && s->seen && (in->ms28 != s->lastMs28 || in->ms14 != s->lastMs14);
    if (edge || changed) {
        int had = s->hasActor;
        uint32_t e = s->epoch + 1;
        s->fired = 0; s->loadReq = 0; s->hasActor = 0; s->tReady = 0; s->tLoad = 0; s->epoch = e;
        if (in->msOk) { s->lastMs28 = in->ms28; s->lastMs14 = in->ms14; s->seen = 1; }
        s->why = BI_W_COVER;
        return had ? BI_CLEAR : BI_NONE;
    }
    if (in->msOk) { s->lastMs28 = in->ms28; s->lastMs14 = in->ms14; s->seen = 1; }
    if (s->fired) { s->why = BI_W_DONE; return BI_NONE; }
    if (!mission || !in->msOk || in->ms28 != mission) { s->tReady = 0; s->why = BI_W_MISSION; return BI_NONE; }
    if (in->gs2 || in->gs3 || in->gs4) { s->tReady = 0; s->why = BI_W_COVER; return BI_NONE; }
    if (!in->resReady) {
        s->tReady = 0; s->why = BI_W_RES;
        if (!s->loadReq) { s->loadReq = 1; s->tLoad = in->now; return BI_LOAD; }
        if (in->now - s->tLoad >= BI_LOAD_TIMEOUT_MS) { s->fired = 1; return BI_GIVEUP; }
        return BI_NONE;
    }
    if (in->seq >= 1 && in->seq <= 15) { s->tReady = 0; s->why = BI_W_SEQ; return BI_NONE; }
    if (in->stage != 5) { s->tReady = 0; s->why = BI_W_STAGE; return BI_NONE; }
    if (!in->player) { s->tReady = 0; s->why = BI_W_PLAYER; return BI_NONE; }
    if (!in->cellOk) { s->tReady = 0; s->why = BI_W_CELL; return BI_NONE; }
    if (!s->tReady) s->tReady = in->now ? in->now : 1;
    if (in->now - s->tReady < settleMs) { s->why = BI_W_SETTLE; return BI_NONE; }
    s->fired = 1; s->why = BI_W_DONE;
    if (in->prevAlive) { s->hasActor = 1; return BI_KEEP; }
    return BI_SPAWN;
}
// TASK #153784: the inserted boss's HP bar, through Training's FakeGaugeRequest path (fake placement id -> copy of the owner's
// gauge wrapper with [0] = our actor; GaugeTick shows it once the actor is in the table and the screen is visible).
// [BossInsert] HpBar -1 (default) = follow the insert (on whenever an insert is armed), 0 = never, 1 = on.
// Show after BI_SPAWN (handle != 0) and BI_KEEP; hide once on BI_CLEAR or when our actor dies. Only a bar that is ours
// (bar handle == inserted handle, shown or pending) is ever hidden: a Training fight's bar is never touched.
enum { BG_NONE = 0, BG_SHOW = 1, BG_HIDE = 2 };
static int BiBarOn(int hpBar, int armed) { return armed && (hpBar < 0 || hpBar != 0); }
static int BiBarStep(int action, int barOn, uint32_t handle, int barIsOurs, int actorDead) {
    if (action == BI_SPAWN || action == BI_KEEP) return barOn && handle ? BG_SHOW : BG_NONE;
    if (action == BI_CLEAR || action == BI_GIVEUP) return barIsOurs ? BG_HIDE : BG_NONE;
    if (barIsOurs && actorDead) return BG_HIDE;
    return BG_NONE;
}
// #153920: CreateDynamic 1C0C5E0 keys its actor by the OWNER placement: handle = 0x10000000 | owner id (live: owner 60223 ->
// 0x1000EB3F, owner 4010131 -> 0x103D3093). A second call with an owner whose dynamic actor is still alive returns the same
// handle and spawns nothing. Live 23:06 (TR 9979106a): the insert took owner 60223 (PickOwner = first live enemy record),
// then the R1CBC arena fallback picked 60223 too and got the inserted actor back, still 45 m away at the shrine pose
// ('SPAWN: no new actor ... appeared', 'GAUGE actor never appeared', 'BBM actor never appeared').
// Owner rule: the insert takes an owner with no live dynamic actor (needFree), and every other PickOwner skips the
// insert's owner while its actor lives (reserved). dynAlive = ActorByHandle(BI_DYN_HANDLE(id)) != 0.
// The rule itself lives in common/boss_gauge_calc.h (N3OwnerBusy), shared with the Bosses tool and Training's fallback.
#include "../common/boss_gauge_calc.h"
#define BI_DYN_HANDLE(owner) N3_DYN_HANDLE(owner)
static int BiOwnerBusy(uint32_t id, uint32_t reserved, int needFree, int dynAlive) { return N3OwnerBusy(id, reserved, needFree, dynAlive); }
// The caller reports the CreateDynamic result (0 = refused) after BI_SPAWN.
static void BiSpawned(BiState* s, uint32_t handle) { s->hasActor = handle != 0; }
static const char* BiWhy(int w) {
    static const char* n[] = {"ok", "mission", "load cover", "sequencer", "stage", "player", "cell", "resources", "settle", "done"};
    return w >= 0 && w <= BI_W_DONE ? n[w] : "?";
}
// TASK #154096 (boss-insert arena, #153850 item 2; universal-optimizer docs/dev/boss-insert-arena.md s.9.1 / s.12.2): log-only gate
// probe. [BossInsert] GateProbe 1 (default 0 = off) logs, for every spawned gadget whose placement row lies within GateProbeRadius m
// of the insert point, the row's gadget type id (row+0x08) and its door state (gadget+0x230 -> +0x194 mode, +0x198 flags). There is
// no door type field in the code (s.12.2), so the probe lists every nearby gadget; the gate ids are the ones whose door mode moves.
// Read-only: walks the gadget registry map ([g]+0x28, MSVC std::map<u32 runtime id, Gadget*>; the placement id is in the gadget's
// own key, see BiGadgetKey / #154598) and calls the game's own lookups
// GadgetPlacementSetForId 7D4480 / GadgetPlacementRecordFind 7D41E0. Every code site is byte-checked first; any mismatch = probe off.
// Snapshots: one when the insert fires (SPAWN / KEEP), one BI_GP_SNAP2_MS later (door modes after the fight start).
#define BI_GP_MAXNODES 8192u     // map walk step cap (fail closed: a longer walk is reported as truncated)
#define BI_GP_MAXLOG 48          // nearby gadgets logged per snapshot
#define BI_GP_SNAP2_MS 15000u
// Pattern "48 8B ?? .." against bytes; 1 = match. Bad pattern text = no match (fail closed).
static int BiPatMatch(const uint8_t* p, const char* pat) {
    if (!p || !pat || !*pat) return 0;
    unsigned i = 0;
    while (*pat) {
        if (*pat == ' ') { ++pat; continue; }
        if (pat[0] == '?' && pat[1] == '?') { pat += 2; ++i; continue; }
        unsigned v = 0;
        for (int k = 0; k < 2; ++k) {
            char c = pat[k]; unsigned d;
            if (c >= '0' && c <= '9') d = (unsigned)(c - '0'); else if (c >= 'A' && c <= 'F') d = (unsigned)(c - 'A' + 10);
            else if (c >= 'a' && c <= 'f') d = (unsigned)(c - 'a' + 10); else return 0;
            v = v * 16 + d;
        }
        if (p[i] != (uint8_t)v) return 0;
        pat += 2; ++i;
    }
    return i != 0;
}
// MSVC std::map node: +0x00 left, +0x08 parent, +0x10 right, +0x19 isnil, +0x20 key u32, +0x28 value. rd = guarded read (0 = fault).
typedef int (*BiRdFn)(uint64_t addr, void* out, unsigned n);
static int BiNil(BiRdFn rd, uint64_t n, int* nil) { uint8_t b = 1; if (!n || !rd(n + 0x19, &b, 1)) return 0; *nil = b != 0; return 1; }
static int BiP(BiRdFn rd, uint64_t a, uint64_t* v) { *v = 0; return rd(a, v, 8) && *v; }
// First (leftmost) node; *out = 0 for an empty map. 0 = read fault / cap (fail closed).
static int BiMapFirst(BiRdFn rd, uint64_t head, uint64_t* out, unsigned* steps) {
    uint64_t n; int nil; *out = 0;
    if (!BiP(rd, head + 8, &n) || !BiNil(rd, n, &nil)) return 0;
    if (nil) return 1;
    for (;;) {
        uint64_t l; if (++*steps > BI_GP_MAXNODES || !BiP(rd, n, &l) || !BiNil(rd, l, &nil)) return 0;
        if (nil) break; n = l;
    }
    *out = n; return 1;
}
// In-order successor; *out = 0 at the end. 0 = read fault / cap.
static int BiMapNext(BiRdFn rd, uint64_t n, uint64_t* out, unsigned* steps) {
    uint64_t r, p; int nil; *out = 0;
    if (++*steps > BI_GP_MAXNODES || !BiP(rd, n + 0x10, &r) || !BiNil(rd, r, &nil)) return 0;
    if (!nil) {
        n = r;
        for (;;) {
            uint64_t l; if (++*steps > BI_GP_MAXNODES || !BiP(rd, n, &l) || !BiNil(rd, l, &nil)) return 0;
            if (nil) break; n = l;
        }
        *out = n; return 1;
    }
    if (!BiP(rd, n + 8, &p) || !BiNil(rd, p, &nil)) return 0;
    while (!nil) {
        uint64_t pr; if (++*steps > BI_GP_MAXNODES || !rd(p + 0x10, &pr, 8)) return 0;
        if (n != pr) break;
        n = p; if (!BiP(rd, n + 8, &p) || !BiNil(rd, p, &nil)) return 0;
    }
    *out = nil ? 0 : p; return 1;
}
// Within radius r (m, 3D) of the insert point; r <= 0 = nothing is near. Positions are game units = cm (run 9 #155125: the RETURN
// gate logs '400 cm'), so r is compared as r * 100; *dist stays in cm.
static int BiGateNear(const float* p, const float* c, float r, float* dist) {
    float dx = p[0] - c[0], dy = p[1] - c[1], dz = p[2] - c[2], d2 = dx * dx + dy * dy + dz * dz, rc = r * 100.0f;
    if (!(r > 0.0f) || !(d2 == d2)) return 0;
    if (dist) *dist = sqrtf(d2);
    return d2 <= rc * rc;
}
// Snapshot schedule. on = GateProbe armed and the byte checks passed. Returns the snapshot number to take now (1, 2) or 0.
typedef struct { int snaps; unsigned t1; } BiGp;
static int BiGpStep(BiGp* g, int on, int action, unsigned now) {
    if (!on) return 0;
    if (action == BI_SPAWN || action == BI_KEEP) { g->snaps = 1; g->t1 = now; return 1; }
    if (action == BI_CLEAR || action == BI_GIVEUP) { g->snaps = 0; return 0; }
    if (g->snaps == 1 && now - g->t1 >= BI_GP_SNAP2_MS) { g->snaps = 2; return 2; }
    return 0;
}
// TASK #154598 (run 7: 263 gadgets, 0 rows twice). Root cause: the registry map at [g]+0x28 is keyed by a runtime gadget id,
// not by the placement id, so 7D4480(mapKey) missed and fell back to the default set (9FB0E4 returns [[mgr]] on a miss: every key
// gave the same 5-row set, row 0). The object's own key is its FIRST qword, the one GadgetFindByTypeAndId 1325690 compares
// ([node-0xE0] == {u32 (type << 4) | class, u32 id}); run 7 [g] values 6A_00003C12 / E_00002632 / AF_00002622 are class 2. Only
// class 6 (placement gadgets: GadgetCreateFromRecord 7D39E8 builds the class-6 key) has a placement row, and then id = placementId.
// BiGadgetKey splits the first qword; returns 1 when it is a placement gadget (class 6, type != 0, id != 0) and *pid is its row id.
#define BI_GK_PLACEMENT 6u
static int BiGadgetKey(uint64_t k, uint32_t* type, uint32_t* cls, uint32_t* pid) {
    uint32_t lo = (uint32_t)k, hi = (uint32_t)(k >> 32);
    if (type) *type = lo >> 4;
    if (cls) *cls = lo & 0xFu;
    if (pid) *pid = hi;
    return (lo & 0xFu) == BI_GK_PLACEMENT && (lo >> 4) && hi;
}
// TASK #154815 (run 8: all 263 registry gadgets are class 2, 0 placement). Only class-2 gadgets enter the [g]+0x28 map
// (1323ED0 cmp [desc+0x40],2); its key is desc+0x5C (copied to gadget+0x2C0 at 4AD7FC), the same id DoorControlCmd posts, so
// the map key IS the door id. Class 2 has no placement row; its world position is gadget+0x120 (vec4, read at 4AD956 after
// GadgetFindByHash, written at 4ADE29 from part+0x90). The probe keeps the BI_GP_NEAREST closest map gadgets to the insert point.
#define BI_GP_NEAREST 16
typedef struct { float d2; uint32_t key; uint64_t g; } BiNear;
// Insert (d2, key, g) into list l[0..*n) kept sorted by d2 ascending, capped at cap entries. NaN / negative d2 is ignored.
static void BiNearAdd(BiNear* l, int* n, int cap, float d2, uint32_t key, uint64_t g) {
    if (!(d2 >= 0.0f) || cap <= 0) return;
    int i;
    if (*n < cap) i = (*n)++;
    else { if (l[cap - 1].d2 <= d2) return; i = cap - 1; }
    while (i > 0 && l[i - 1].d2 > d2) { l[i] = l[i - 1]; --i; }
    l[i].d2 = d2; l[i].key = key; l[i].g = g;
}
// A row found for a placement gadget is only trusted when its type (row+0x08) is the type in the gadget's key; anything else is
// the default-set fallback or a stale row (counted as a mismatch, never used for a position).
static int BiRowMatches(uint32_t keyType, int32_t rowType) { return keyType && rowType > 0 && (uint32_t)rowType == keyType; }
// TASK #154173 (boss-insert rewards, universal-optimizer docs/dev/boss-insert-rewards.md s.6 item 4): log-only reward probe.
// [BossInsert] RewardProbe 1 (default 0 = off) hooks the drop context build DropCtxBuild 54E728, the item roll DropRoll 9D92B0,
// the amrita grant AmritaGrantCompute 6251A0 and its stat call KillAmritaStat 622F3C, and logs for the inserted boss's kill: drop
// table id (ctx+0x40) and its tier, the boss bonus table (ctx+0xD0), the rolled item ids, and the amrita amount. Up to
// BI_RP_NATIVE_LOGS kills of other boss-flagged actors (actor+0x893) are logged too, as the native baseline to compare against.
#define BI_RP_NATIVE_LOGS 8
#define BI_RP_ITEM_STRIDE 0xE8u   // DropGrant 625954 walks the rolled list with add rbx,0E8h; u16 item id at +0
#define BI_RP_MAX_ITEMS 256u      // a longer (or misaligned) list is treated as a bad read (fail closed)
// Which drop tier the context table id came from: rec+0x19C + 4*tier for tier 0..6 (DropTableForTier 54CC7C). -1 = none of them
// (actor+0xAB58 override, type 0x43 table, or the 0x9CE player-side table).
static int BiRpTier(uint32_t table, const uint32_t tiers[7]) {
    for (int i = 0; i < 7; ++i) if (tiers[i] && tiers[i] == table) return i;
    return -1;
}
// Watch decision for one drop/amrita call. 1 = the inserted boss; 2 = a native boss kill inside the baseline budget: a new boss-flagged
// actor spends one (*nativeLeft) and becomes *lastNative, so its ctx, roll and amrita calls are one kill; 0 = not logged.
// *lastNative = 0 + spend 0 when the caller only asks (spend = 0, the roll hook).
static int BiRpWatch(uint64_t actor, uint64_t inserted, int bossFlag, uint64_t* lastNative, int* nativeLeft, int spend) {
    if (!actor) return 0;
    if (inserted && actor == inserted) return 1;
    if (*lastNative && actor == *lastNative) return 2;
    if (!spend || !bossFlag || *nativeLeft <= 0) return 0;
    --*nativeLeft; *lastNative = actor; return 2;
}
// Rolled item list [b, e) (stride BI_RP_ITEM_STRIDE, u16 id at +0): copies up to max ids, *total = entries. 0 = bad list / read fault.
static int BiRpItems(BiRdFn rd, uint64_t b, uint64_t e, uint16_t* ids, unsigned max, unsigned* total) {
    *total = 0;
    if (!b && !e) return 1;
    if (!b || e < b || (e - b) % BI_RP_ITEM_STRIDE || (e - b) / BI_RP_ITEM_STRIDE > BI_RP_MAX_ITEMS) return 0;
    unsigned n = (unsigned)((e - b) / BI_RP_ITEM_STRIDE);
    for (unsigned i = 0; i < n; ++i) {
        uint16_t id = 0;
        if (!rd(b + (uint64_t)i * BI_RP_ITEM_STRIDE, &id, 2)) return 0;
        if (i < max) ids[i] = id;
    }
    *total = n; return 1;
}
// TASK #154174: two boss bars at once ([BossInsert] TwoBars, default 0 = old: one bar, a new request hides the old one).
// Static map (dump): ShowBossGauge 1D115D4(id0, id1, id2) -> BossGaugeSetup 1D05824(hud, id0, id1, id2) clears the row vector
// (hud+0x3C0, row 0x60) and calls AddBossGaugeRow 1CE7C6C once per id (id 0 skipped, a FindWrapper miss / dead / 4892A8-blocked
// actor skipped, the same id twice skipped), then refuses more than 3 rows. The engine's own picker 27E364 (per frame from 3798F0)
// fills all 3 slots; Training always passed (id, 0, 0). Every show REBUILDS all rows, so both bars go in the same call.
// The insert's bar gets its own fake id range (0x7FFF2000 + n), the fight bar keeps 0x7FFF0001 + n (n <= 0xFFF): never equal.
// Rows: common/boss_gauge_calc.h (N3Bar2Id / N3GaugeIds / N3BarHideKind; fight bar first, a lone bar in slot 0).
#define BI_BAR2_ID0 N3_BAR2_ID0
static uint32_t BiBar2Id(uint32_t n) { return N3Bar2Id(n); }
static void BiGaugeIds(int mainShown, uint32_t mainId, int insShown, uint32_t insId, uint32_t out[3]) { N3GaugeIds(mainShown, mainId, insShown, insId, out); }
// Hiding one of the two bars: if the other is still up, rebuild with the other only (no native hide, no force hide: both act on
// the whole HUD and would take the other bar with them); if it was the last one, the old full hide.
static int BiBarHideKind(int hidingShown, int otherShown) { return N3BarHideKind(hidingShown, otherShown); }
// TASK #155136 (run 9 #155125: no door gadget moves in the native fight): collision-wall / arena-box probe, pure parts.
// Stage piece table (D8D90 lower_bound): holder+0x180 = base of sorted {u32 name hash, u32 pad, u64 instance} rows, +0x188 = count.
#define BI_CP_MAXROWS 1000000u
static uint64_t BiCpFind(BiRdFn rd, uint64_t base, uint64_t count, uint32_t hash) {
    if (!base || !count || count > BI_CP_MAXROWS) return 0;
    uint64_t lo = 0, n = count; uint32_t k = 0; uint64_t inst = 0;
    while (n) {
        uint64_t half = n >> 1;
        if (!rd(base + (lo + half) * 16, &k, 4)) return 0;
        if (k < hash) { lo += half + 1; n -= half + 1; } else n = half;
    }
    if (lo >= count || !rd(base + lo * 16, &k, 4) || k != hash || !rd(base + lo * 16 + 8, &inst, 8)) return 0;
    return inst;
}
// The two makers take (out, const u32* hash): 0 = unreadable or null pointer.
static int BiCpHashArg(BiRdFn rd, uint64_t p, uint32_t* hash) { *hash = 0; return p && rd(p, hash, 4); }
// Name hash the natives use (60C348(name, 0, 1)): h = sum c[i] * 31^(i+1), signed chars. For the offline name map only.
static __attribute__((unused)) uint32_t BiCpNameHash(const char* s) {
    uint32_t h = 0, m = 1;
    for (; s && *s; ++s) { m *= 31u; h += (uint32_t)(int32_t)(signed char)*s * m; }
    return h;
}
// Up to max 4-aligned offsets in buf whose 3 floats are finite and each within win of c (a world position candidate).
static int BiCpPosScan(const uint8_t* buf, unsigned len, const float* c, float win, unsigned* offs, int max) {
    int n = 0;
    for (unsigned o = 0; o + 12 <= len && n < max; o += 4) {
        float v[3]; memcpy(v, buf + o, 12);
        int ok = 1;
        for (int i = 0; i < 3 && ok; ++i) { float d = v[i] - c[i]; ok = v[i] == v[i] && d <= win && d >= -win; }
        if (ok) { offs[n++] = o; o += 8; }
    }
    return n;
}
// Seen hashes (kind 1 = enable, 2 = disable) so the snapshots re-read their state. Returns 1 when added, 0 when known or full.
#define BI_CP_SEEN 64
typedef struct { uint32_t hash; int kind; } BiCpSeenE;
static int BiCpSeenAdd(BiCpSeenE* l, int* n, uint32_t hash, int kind) {
    for (int i = 0; i < *n; ++i) if (l[i].hash == hash) { l[i].kind = kind; return 0; }
    if (*n >= BI_CP_SEEN) return 0;
    l[*n].hash = hash; l[*n].kind = kind; ++*n; return 1;
}
// TASK #155338: list full -> drop the oldest entry and append (the newest switch of a wall always counts).
static void BiWallFull(BiCpSeenE* l, int* n, uint32_t hash, int kind) {
    for (int i = 0; i < *n; ++i) if (l[i].hash == hash) { l[i].kind = kind; return; }
    if (*n <= 0) return;
    memmove(l, l + 1, (size_t)(*n - 1) * sizeof *l); l[*n - 1].hash = hash; l[*n - 1].kind = kind;
}
// Placement box record (137C1C): +0x10 centre xyz, +0x1C rotation xyz (degrees), +0x28 size xyz. 1 = all 9 finite.
static int BiCpBoxRec(BiRdFn rd, uint64_t rec, float out[9]) {
    if (!rec || !rd(rec + 0x10, out, 36)) return 0;
    for (int i = 0; i < 9; ++i) if (!(out[i] == out[i])) return 0;
    return 1;
}

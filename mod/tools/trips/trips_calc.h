// trips_calc.h - Arena Trip tool, pure decisions (no game access, no globals). Tests: tools/trips/tests/trips_calc_test.c.
// Moved here (batch C): the in-place swap's pose pick (Training FightNowPlace / FightNowFellPlace, training_fightnow.h), the arena
// control release and the travel arrival rules (Training rush_flow_calc.h RushArenaRelease / RushTravelArrive). Training's rush_flow_calc.h
// now forwards those two names here for one release. New: the trip state machine (pending / placing / settling / arrived / refused).
#pragma once
#include "../../shared/abi/trip_trace.h"  // trace phases, RushTracePhaseName, RushCoverStep (Training reads them too)
#include <math.h>
#include <stdint.h>
#include <string.h>

// ---------------------------------------------------------------- pose pick (the in-place swap's placement)
// row: the arena's player start pose p[4] (x y z yaw deg) and boss spot b[3]. bossDist: [ArenaSwap] BossDistance (units, 0 = off).
// anchor: [ArenaSwap] AnchorStartBoss. startKind: the row's kind is 'start' (the boss is far from the mission start point).
enum { TP_POSE_ROW = 0, TP_POSE_PULLED = 1, TP_POSE_ANCHORED = 2, TP_POSE_FELL_OWN = 3, TP_POSE_FELL_BROUGHT = 4 };
typedef struct { float pp[4], b[3], face; int kind; } TpPose;
#define TP_RAD2DEG 57.2957795f
static inline TpPose TpPlacePose(const float p[4], const float b[3], int bossDist, int anchor, int startKind) {
    TpPose o; memcpy(o.pp, p, sizeof o.pp); memcpy(o.b, b, sizeof o.b); o.kind = TP_POSE_ROW;
    const float dx = b[0] - p[0], dz = b[2] - p[2], d = sqrtf(dx * dx + dz * dz);
    if (anchor && bossDist > 0 && d > bossDist && startKind) {
        // a 'start' row's boss is far from the mission start point, usually on another level. Keep the boss on its own floor
        // and put the player BossDistance away from it, towards the start point, facing it.
        const float k = bossDist / d;
        o.pp[0] = b[0] - dx * k; o.pp[1] = b[1] + 50.0f; o.pp[2] = b[2] - dz * k; o.pp[3] = atan2f(dx, dz) * TP_RAD2DEG;
        o.kind = TP_POSE_ANCHORED;
    } else if (bossDist > 0 && d > bossDist) {  // an idle boss only notices the player within ~10 m: pull it in along the same line
        const float k = bossDist / d;
        o.b[0] = p[0] + dx * k; o.b[1] = p[1] + (b[1] - p[1]) * k; o.b[2] = p[2] + dz * k;
        o.kind = TP_POSE_PULLED;
    }
    o.face = o.pp[3] + 180.0f;
    return o;
}
// #71861: the row's warp target has no floor. Fight from the last safe spot; the boss keeps its own spot only within reach of it.
static inline TpPose TpFellPose(const float safe[4], const float b[3], int bossDist) {
    TpPose o; memcpy(o.pp, safe, sizeof o.pp); memcpy(o.b, b, sizeof o.b);
    const float sx = b[0] - o.pp[0], sz = b[2] - o.pp[2], sd = sqrtf(sx * sx + sz * sz);
    if (sd > 0.0f) o.pp[3] = atan2f(sx, sz) * TP_RAD2DEG;
    const int reach = bossDist > 0 && sd <= bossDist * 3.0f && fabsf(b[1] - o.pp[1]) < 300.0f;
    o.kind = TP_POSE_FELL_OWN;
    if (!reach && bossDist > 0) {
        const float yr = o.pp[3] / TP_RAD2DEG;
        o.b[0] = o.pp[0] + sinf(yr) * bossDist; o.b[1] = o.pp[1] + 20.0f; o.b[2] = o.pp[2] + cosf(yr) * bossDist;
        o.kind = TP_POSE_FELL_BROUGHT;
    }
    o.face = o.pp[3] + 180.0f;
    return o;
}

// ---------------------------------------------------------------- control release and arrival (moved from rush_flow_calc.h)
// The arena hold's control release. holding = the cross-world hold is waiting this tick: never release then. noBoss (travel without a
// boss): released once no duplicate native boss is pending. A boss: released 200 ms after its spawn.
static inline int TpArenaRelease(int noBoss, int duplicate, int holding, int spawned, uint32_t sinceSpawnMs) {
    if (holding) return 0;
    if (noBoss) return !duplicate;
    return spawned && sinceSpawnMs >= 200;
}
// What a pending travel places once the player is in the arena's world.
enum { TP_ARRIVE_NONE = 0, TP_ARRIVE_ARENA_ONLY = 1, TP_ARRIVE_WITH_BOSS = 2 };
static inline int TpTravelArrive(uint32_t travel, uint32_t travelBoss, uint32_t mission, int curWorld, int rowWorld) {
    if (!travel || travel != mission || curWorld != rowWorld) return TP_ARRIVE_NONE;
    return travelBoss ? TP_ARRIVE_WITH_BOSS : TP_ARRIVE_ARENA_ONLY;
}

// ---------------------------------------------------------------- arena hold (StartArenaEx / ArenaTick's per-tick decision)
// ready = stage state 5 + (no boss or its resources loaded) + 300 ms since the warp. Returns what the tick does now.
enum { TPH_HOLD = 0, TPH_SPAWN = 1, TPH_RELEASE = 2, TPH_TIMEOUT = 3, TPH_WAIT_OWNER = 4 };
typedef struct {
    int noBoss, spawned, released, duplicate;
    uint32_t sinceStartMs, sinceSpawnMs, ownerWaitMs, ownerWaitMax;
    int stageReady, resReady, ownerLive;
} TpHoldIn;
static inline int TpHoldStep(const TpHoldIn* in) {
    if (in->released) return TPH_HOLD;
    const int ready = in->stageReady && (in->noBoss || in->resReady) && in->sinceStartMs >= 300;
    if (!ready) return in->sinceStartMs > 30000 ? TPH_TIMEOUT : TPH_HOLD;
    if (!in->noBoss && !in->spawned) {
        if (in->duplicate) return TPH_HOLD;
        if (!in->ownerLive && in->ownerWaitMs < in->ownerWaitMax) return TPH_WAIT_OWNER;
        return TPH_SPAWN;
    }
    return TpArenaRelease(in->noBoss, in->duplicate, 0, in->spawned, in->sinceSpawnMs) ? TPH_RELEASE : TPH_HOLD;
}

// ---------------------------------------------------------------- the trip state machine
// IDLE -> PENDING (cover fading to black) -> PLACING (warp + hold + spawn) -> SETTLING (control released, cover waits for a quiet
// stage) -> ARRIVED. Any step can go REFUSED (nothing placed) or, while placing / settling, time out to ARRIVED (released anyway).
enum { TPS_IDLE = 0, TPS_PENDING = 1, TPS_PLACING = 2, TPS_SETTLING = 3, TPS_ARRIVED = 4, TPS_REFUSED = 5 };
enum { TPE_START = 0, TPE_BLACK, TPE_PLACED, TPE_PLACE_FAILED, TPE_RELEASED, TPE_SETTLED, TPE_TIMEOUT, TPE_CANCEL, TPE_NO_COVER };
static inline int TpStep(int st, int ev) {
    switch (ev) {
    case TPE_START:    return st == TPS_PENDING || st == TPS_PLACING || st == TPS_SETTLING ? st : TPS_PENDING;  // one trip at a time
    case TPE_NO_COVER: return st == TPS_PENDING ? TPS_PLACING : st;   // no overlay: place at once
    case TPE_BLACK:    return st == TPS_PENDING ? TPS_PLACING : st;
    case TPE_PLACED:   return st;                                    // placing goes on until control is released
    case TPE_PLACE_FAILED: return st == TPS_PENDING || st == TPS_PLACING ? TPS_REFUSED : st;
    case TPE_RELEASED: return st == TPS_PLACING ? TPS_SETTLING : st;
    case TPE_SETTLED:  return st == TPS_SETTLING ? TPS_ARRIVED : st;
    case TPE_TIMEOUT:  return st == TPS_PLACING || st == TPS_SETTLING ? TPS_ARRIVED : st == TPS_PENDING ? TPS_REFUSED : st;
    case TPE_CANCEL:   return st == TPS_PENDING ? TPS_REFUSED : st;
    }
    return st;
}
static inline int TpBusy(int st) { return st == TPS_PENDING || st == TPS_PLACING || st == TPS_SETTLING; }
static inline const char* TpStateName(int st) {
    static const char* const n[] = {"idle", "pending", "placing", "settling", "arrived", "refused"};
    return st >= 0 && st <= TPS_REFUSED ? n[st] : "?";
}

// ---------------------------------------------------------------- the cover's fade-in (FadeTick's settle rule)
// baseReady: player released, stage state 5, player present. areaPending: placeable loads in flight. Times in ms since the swap /
// since the base turned ready / since stable began (0 = not yet). Returns 1 = fade in now.
typedef struct { int baseReady, areaPending; uint32_t sinceSwap, sinceBase, sinceStable, stableMs, minMs, areaWaitMs, maxMs; } TpSettleIn;
enum { TPF_WAIT = 0, TPF_IN = 1, TPF_MAX = 2 };
static inline int TpSettle(const TpSettleIn* in) {
    if (in->sinceSwap > in->maxMs) return TPF_MAX;
    if (!in->baseReady) return TPF_WAIT;
    if (in->areaPending && (in->areaWaitMs == 0 || in->sinceBase < in->areaWaitMs)) return TPF_WAIT;
    if (in->sinceStable < in->stableMs || in->sinceSwap < in->minMs) return TPF_WAIT;
    return TPF_IN;
}

// ---------------------------------------------------------------- state() bits from the tool's own state
static inline int TpStateBits(int st, int homeValid, int bossDead, int returning, int refused) {
    int f = homeValid ? 0x01 : 0;
    if (bossDead) f |= 0x02;
    if (TpBusy(st)) f |= 0x08;
    if (returning) f |= 0x10;
    if (st == TPS_PENDING) f |= 0x20;
    if (st == TPS_ARRIVED) f |= 0x40;
    if (refused || st == TPS_REFUSED) f |= 0x80;
    return f;
}

// ---------------------------------------------------------------- trip trace: shared/abi/trip_trace.h (C2: Training's RUSHTRACE uses the same phases)

// ---------------------------------------------------------------- the service's state() (C1 slice 2)
// The last trip the tool started settles to ARRIVED once nothing runs (no fade pending / settling, no hold, no cross-world switch) and
// no Boss Rush travel waits for its arrival.
static inline int TpSettleState(int st, int running, int travelPending) { return TpBusy(st) && !running && !travelPending ? TPS_ARRIVED : st; }
// The bits: the host's ReturnInfo (1/2/4/8/16) when Training is attached (hostInfo >= 0), else the tool's own boss death; then running /
// returning; plus the tool's own pending / arrived / refused.
static inline int TpSvcStateBits(int st, int running, int hostInfo, int ownBossDead, int returning) {
    int f = TpStateBits(st, 0, 0, 0, 0) & (0x20 | 0x40 | 0x80);
    if (hostInfo >= 0) f |= hostInfo;
    else if (ownBossDead) f |= 0x02;
    if (running) f |= 0x08;
    if (returning) f |= 0x10;
    return f;
}

// ---------------------------------------------------------------- the travel's entry (C1 slice 2; C2: the cross-world switch is the tool's own)
// Who starts a Boss Rush travel: Training's Fight now entry when it is attached (it also stores KeepGear and runs its Fight now's cross-world
// claim); else the tool itself: the same world, or the tool's cross-world switch (xworld = [ArenaSwap] CrossWorld on and its game code found)
// when the arena is in another known world or a prewarm switch runs (xwActive: claimed by this trip). No switch: refused.
enum { TP_ENTRY_HOST = 0, TP_ENTRY_SAME_WORLD = 1, TP_ENTRY_NO_XWORLD = 2, TP_ENTRY_NO_ROW = 3, TP_ENTRY_XWORLD = 4 };
static inline int TpTravelEntryKind(int hostEntry, int haveRow, int curWorld, int rowWorld, int xworld, int xwActive) {
    if (hostEntry) return TP_ENTRY_HOST;
    if (!haveRow) return TP_ENTRY_NO_ROW;
    if (xworld && curWorld >= 0 && (curWorld != rowWorld || xwActive)) return TP_ENTRY_XWORLD;
    return curWorld == rowWorld ? TP_ENTRY_SAME_WORLD : TP_ENTRY_NO_XWORLD;
}
// Who offers "Fight again" at the Return object: the mod whose fight ended there (trips_abi.h version 11). What a press does: trips_again_calc.h.
enum { TP_AGAIN_MS = 3000 };
typedef struct { char owner[25]; uint32_t at; } TpAgain;
static inline int TpAgainLive(const TpAgain* a, uint32_t now) { return a->owner[0] && now - a->at < TP_AGAIN_MS; }
static inline int TpAgainMine(const TpAgain* a, const char* owner) { return owner && *owner && !strncmp(a->owner, owner, sizeof a->owner - 1); }
static inline int TpAgainOffer(TpAgain* a, const char* owner, int on, uint32_t now) {
    if (!owner || !*owner || (TpAgainLive(a, now) && !TpAgainMine(a, owner))) return 0;
    if (!on || !TpAgainLive(a, now)) memset(a, 0, sizeof *a);
    if (on) { strncpy(a->owner, owner, sizeof a->owner - 1); a->at = now; }
    return 1;
}
// The run ended. Its travel still under way lands without the boss (without it, the landing would be a plain Fight now with the arena's own
// boss); with no travel running there is nothing left to land.
static inline int TpEndMidTravel(uint32_t travel, int running) { return travel && running; }
// The service's arrivals counter: one per trip that went from busy (pending / placing / settling) to ARRIVED.
static inline int TpArrivedEdge(int before, int after) { return TpBusy(before) && after == TPS_ARRIVED; }

// ---------------------------------------------------------------- the native Fight now (C2)
// The mission queue: 3 slots of slotSize bytes (0x58; DLC2 0x68). A slot is free when its +4 mission id and +8 byte are both 0. -1 = full.
static inline int TpQueueFree(const uint8_t* q, size_t slotSize) {
    for (int i = 0; i < 3; ++i) {
        uint32_t m = 0; memcpy(&m, q + (size_t)i * slotSize + 4, 4);
        if (m == 0 && q[(size_t)i * slotSize + 8] == 0) return i;
    }
    return -1;
}
// Did MissionRequestById(mission, slot, start, params) queue what was asked? +4 mission id, +0xC start point (start 0 = the mission's
// default, any value), +0x14 u64 mode 2 (Boss Rematch's FightSlotOk rule, rematch_core.h).
static inline int TpQueueSlotOk(const uint8_t* slot, uint32_t mission, uint32_t start) {
    uint32_t m = 0, sp = 0; uint64_t mode = 0;
    memcpy(&m, slot + 4, 4); memcpy(&sp, slot + 0xC, 4); memcpy(&mode, slot + 0x14, 8);
    return m == mission && (start == 0 || sp == start) && mode == 2;
}
// The tool's own native entry (Training off; Training's EnterTick before its arena warp): wait for the mission load to start and end, the
// mission to be the trip's with the player in its world (ready), settle, then warp into the arena. Times in ms; tReady 0 = not ready yet.
enum { TN_WAIT = 0, TN_READY = 1, TN_SETTLING = 2, TN_WARP = 3, TN_TIMEOUT = 4 };
static inline int TpNativeStep(uint32_t now, uint32_t t0, int loading, int* sawLoad, int ready, uint32_t* tReady, uint32_t settleMs, uint32_t timeoutMs) {
    if (now - t0 > timeoutMs) return TN_TIMEOUT;
    if (loading) { *sawLoad = 1; *tReady = 0; return TN_WAIT; }
    if (!*sawLoad) return TN_WAIT;
    if (!ready) { *tReady = 0; return TN_WAIT; }
    if (!*tReady) { *tReady = now | 1; return TN_READY; }
    return now - *tReady < settleMs ? TN_SETTLING : TN_WARP;
}

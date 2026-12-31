// trips_keepgear_calc.h - which arena trip the player is on, for the Core ctx key N3CTX_TRIP_KEEPGEAR (shared/abi/trips_abi.h). Pure: no
// game access, no globals. Tests: tools/trips/tests/trips_keepgear_test.c. The rules were Training's Nioh3Training_KeepGear (site report
// #7): a trip is kept until Return, or until the player was in its world and is then in another one; never by a
// timer while in the arena. New with the move into the tool (it now also covers native missions with Training off): a trip whose own
// mission ran and is over has ended too, so a boss mission in the open world the player came from does not stay "on a trip" for good.
// A trip also ends when the player leaves it without Return (KgForeign): a real mission or lesson, the title screen, another save.
#pragma once
#include <stdint.h>
#include <string.h>
#include "../../common/gear_gate.h"  // N3_GEAR_WORLD
#include "../../shared/abi/trips_abi.h"  // N3TRIP_KEEPGEAR_*

#define KG_ARRIVE_MS 180000u  // a trip that never reached its world is dropped after this
#define KG_MISSION_MS 3000u   // the trip's mission is over once another one is read for this long (a load reads 0 for a moment)
#define KG_TITLE_MS 2000u     // no player and no load for this long = the title screen: the trip is over, whatever save comes next

// mission 0 = no trip; world -1 = unknown; sawLoad: a load ran since the start; shrine: the player starts at the mission's own shrine (KgLevel)
// native: the arena's own mission is loaded (else in place: that mission never runs); from: the mission that ran at the start (fromKnown),
// fromStrips: in a world that strips gear; leftLoad: a load the trip did not ask for; stripped: a script made a strip call
typedef struct {
    uint32_t mission; int world, arrived, sawMission, sawLoad, shrine; uint32_t t, tOther;
    uint32_t from; int fromKnown, fromStrips, native, leftLoad, stripped; uint32_t tNoPlayer;
} KgTrip;
typedef struct { KgTrip cur, prev; } KgState;  // prev: the trip before cur, back when cur is refused
// world -1 = loading; busy: a switch / return still runs; ready: the stage streamer has finished (stage state 5); noPlayer: no player character
typedef struct { uint32_t now; int world; int busy; int missionOk; uint32_t mission; int ready; int noPlayer; } KgIn;
enum { KG_NONE = 0, KG_ARRIVED, KG_LEFT_WORLD, KG_NEVER_ARRIVED, KG_LEFT_MISSION, KG_TITLE };

static inline void KgBegin(KgState* s, uint32_t mission, int world, uint32_t now, int shrine) {
    KgTrip n = {0};
    s->prev = s->cur;
    n.mission = mission; n.world = world > 0 ? world : -1; n.t = now; n.shrine = shrine != 0; n.native = 1;
    s->cur = n;
}
// what ran when the trip began: known = the mission could be read, strips = the world it runs in takes gear
static inline void KgFrom(KgState* s, int native, int known, uint32_t mission, int strips) {
    s->cur.native = native; s->cur.fromKnown = known; s->cur.from = known ? mission : 0; s->cur.fromStrips = strips;
}
// Is the player in a mission of their own, so that its scripts must run as the game wrote them? Asked at every script call (trips_guard.h),
// not only by the tick: a real lesson runs its own script from the first call. Only after a load: without one the player is still where
// the trip put them. Not sure (mission unreadable, or 0) = no: the gear stays protected.
//   the trip's mission: the player's own only if the trip was in place (it never loads that mission);
//   the mission the trip started in: a retry can name it for a moment, so only when it is a lesson itself and was loaded again;
//   any other: yes.
static inline int KgForeign(const KgTrip* k, int loading, int busy, int missionOk, uint32_t mission) {
    if (!k->mission || !missionOk || !mission || !k->fromKnown || !(k->sawLoad || loading)) return 0;
    if (mission == k->from) return k->fromStrips && (k->native ? k->sawMission && mission != k->mission : k->leftLoad || (loading && !busy));
    return mission != k->mission || !k->native;
}
// The trip begun last was refused: the player stays on the trip (or on none) they were on.
static inline void KgRefused(KgState* s) { const KgTrip none = {0}; s->cur = s->prev; s->prev = none; }
static inline void KgEnd(KgState* s) { const KgState none = {{0}, {0}}; *s = none; }
static inline int KgStripsWorld(int w, const uint8_t* worlds) { return w == N3_GEAR_WORLD || (w > 0 && w < 256 && worlds[w]); }
// 0 no trip, 1 a trip, 2 a trip into a world whose mission scripts change items / gear, 3 gear protection only. worlds: 256 flags of the
// game-data scan, known: the scan has finished (the tutorial / dojo world is known without it). A shrine start is the plain mission (0)
// once its world is known to be harmless; until then
// the gear is protected and nobody else waits (3).
static inline int KgLevel(const KgState* s, const uint8_t* worlds, int known) {
    const int w = s->cur.world;
    if (!s->cur.mission) return 0;
    if (KgStripsWorld(w, worlds)) return 2;
    if (!s->cur.shrine) return 1;
    return known && w >= 0 ? 0 : 3;
}
// What the key says: a run and the player's things put away go before the trip. run: KG_RUN_*, away: the game's reserve flag is up
enum { KG_RUN_NONE = 0, KG_RUN_HOLD, KG_RUN_OWN };  // HOLD: a run begins or ends, or it is played with another character
static inline int KgSays(int level, int run, int away) {
    return away || run == KG_RUN_HOLD ? N3TRIP_KEEPGEAR_HANDS_OFF : run == KG_RUN_OWN ? N3TRIP_KEEPGEAR_OWN_RUN : level;
}
// ---- the script guards (trips_guard.h)
enum { GD_STARTING = 0, GD_WORKS, GD_FAILED, GD_OFF };  // OFF: the player's own setting
// skip this script native? strip = it takes items / gear; stripped: this trip's script made a strip call already. A world known to strip
// (level 2) loses the kit natives from the first call: the kit can come before the strip (#65732).
static inline int KgSkips(int level, int strip, int stripped) { return level != 0 && (strip || stripped || level == 2); }
// can a mission load into this arena take the player's gear? row: the world in the tool's table, world: the caller's (0 or less = not
// known). Not known by either = yes.
static inline int KgStrips(int row, int world, const uint8_t* worlds) { return (row <= 0 && world <= 0) || KgStripsWorld(row, worlds) || KgStripsWorld(world, worlds); }
// the whole first instructions of a script binding that can move (no branch, no rip-relative), at least 5 bytes; 0 = a start we do not know
static inline int KgHeadLen(const uint8_t* b) {
    if (b[0] == 0x48 && b[1] == 0x89 && b[2] == 0x5C && b[3] == 0x24) return 5;                                  // mov [rsp+d8],rbx
    if (b[0] == 0x40 && b[1] == 0x53 && b[2] == 0x48 && b[3] == 0x81 && b[4] == 0xEC) return 9;                  // push rbx; sub rsp,d32
    if (b[0] == 0x40 && b[1] == 0x53 && b[2] == 0x48 && b[3] == 0x83 && b[4] == 0xEC) return 6;                  // push rbx; sub rsp,d8
    if (b[0] == 0x48 && b[1] == 0x8B && b[2] == 0xC4 && b[3] == 0x48 && b[4] == 0x89 && b[5] == 0x58) return 7;  // mov rax,rsp; mov [rax+d8],rbx
    return 0;
}
// modrm (at b) = [rsp/rbp + disp] with register `reg`: its length with sib and disp, 0 = not one
static inline int KgFrameArg(const uint8_t* b, int reg, int32_t* disp) {
    const int mod = b[0] >> 6, rm = b[0] & 7, sib = rm == 4;
    if (((b[0] >> 3) & 7) != reg || (sib ? b[1] != 0x24 : rm != 5)) return 0;
    if (mod == 1) { *disp = (int8_t)b[1 + sib]; return 2 + sib; }
    if (mod == 2) { memcpy(disp, b + 1 + sib, 4); return 5 + sib; }
    return 0;
}
// A script binding: mov rdx,rcx; lea rcx,[ctx]; call ctor ... movzx ebx,word [ctx+0x10C]; lea rcx,[ctx+0x110]; call fin. Found by shape:
// *ctor / *fin = the offsets of the two calls. 0 = another layout.
static inline int KgParseBinding(const uint8_t* b, int n, int* ctor, int* fin) {
    int32_t d = 0, w = 0; int k, m;
    *ctor = *fin = 0;
    for (int i = 0; i < 0x90 && i + 16 < n && !*ctor; ++i)
        if (b[i] == 0x48 && b[i + 1] == 0x8B && b[i + 2] == 0xD1 && b[i + 3] == 0x48 && b[i + 4] == 0x8D && (k = KgFrameArg(b + i + 5, 1, &d)) && b[i + 5 + k] == 0xE8) *ctor = i + 5 + k;
    for (int i = *ctor; *ctor && i + 24 < n && !*fin; ++i) {
        if (b[i] != 0x0F || b[i + 1] != 0xB7 || !(k = KgFrameArg(b + i + 2, 3, &w))) continue;
        const uint8_t* l = b + i + 2 + k;
        if (l[0] == 0x48 && l[1] == 0x8D && (m = KgFrameArg(l + 2, 1, &d)) && d == w + 4 && (l[2] & 7) == (b[i + 2] & 7) && l[2 + m] == 0xE8) *fin = i + 4 + k + m;
    }
    return *ctor && *fin;
}
// Item::ResetReserveItem: mov rcx,[g1]; call IsReserved; test ax,ax; jz; ... mov rcx,[g2]; call Restore. *i / *j = the two movs' offsets.
static inline int KgParseReset(const uint8_t* b, int n, int* i, int* j) {
    for (int a = 0; a + 40 < n; ++a) {
        if (b[a] != 0x48 || b[a + 1] != 0x8B || b[a + 2] != 0x0D || b[a + 7] != 0xE8 || b[a + 12] != 0x66 || b[a + 13] != 0x85 || b[a + 14] != 0xC0 || b[a + 15] != 0x74) continue;
        for (int c = a + 17; c + 12 < n; ++c) if (b[c] == 0x48 && b[c + 1] == 0x8B && b[c + 2] == 0x0D && b[c + 7] == 0xE8) { *i = a; *j = c; return 1; }
        return 0;
    }
    return 0;
}
static inline int KgStep(KgState* s, const KgIn* in) {
    KgTrip* k = &s->cur;
    if (!k->mission) return KG_NONE;
    if (in->busy || in->world < 0) {
        if (in->world < 0) { k->sawLoad = 1; if (!in->busy) k->leftLoad = 1; }
        k->tOther = k->tNoPlayer = 0;  // loading time never counts as "its mission is over"
        return KG_NONE;
    }
    // the title screen: no player and no load. Not while the trip's own mission is on its way or named: a slow start of it must stay protected
    if (!in->noPlayer || (k->native && (!k->sawMission || !in->missionOk || in->mission == k->mission))) k->tNoPlayer = 0;
    else if (!k->tNoPlayer) k->tNoPlayer = in->now | 1u;
    else if (in->now - k->tNoPlayer >= KG_TITLE_MS) { KgEnd(s); return KG_TITLE; }
    if (!k->fromKnown && !k->sawLoad && in->missionOk && in->mission != k->mission) { k->from = in->mission; k->fromKnown = 1; }  // not readable at the start
    // A world the table does not name is read from the game, but only after the load: the mission id can change while the old world is still
    // there. A world the table names is never replaced.
    if (k->world < 0 && k->sawLoad && in->ready && in->missionOk && in->mission == k->mission) k->world = in->world;
    // a mission of the player's own: nothing is skipped any more (KgForeign), and after a moment the trip is over
    if (KgForeign(k, 0, 0, in->missionOk, in->mission)) {
        if (k->world >= 0 && k->arrived && in->world != k->world) { KgEnd(s); return KG_LEFT_WORLD; }
        if (!k->tOther) { k->tOther = in->now | 1u; return KG_NONE; }
        if (in->now - k->tOther < KG_MISSION_MS) return KG_NONE;
        KgEnd(s);
        return KG_LEFT_MISSION;
    }
    if (k->world >= 0 && in->world != k->world) {
        if (!k->arrived && in->now - k->t <= KG_ARRIVE_MS) return KG_NONE;
        const int why = k->arrived ? KG_LEFT_WORLD : KG_NEVER_ARRIVED;
        KgEnd(s);
        return why;
    }
    int ev = KG_NONE;
    if (k->world >= 0 && !k->arrived) { k->arrived = 1; ev = KG_ARRIVED; }
    if (!in->missionOk) return ev;
    if (in->mission == k->mission) { k->sawMission = 1; k->tOther = 0; return ev; }
    if (!k->sawMission) return ev;  // an in-place trip: the arena's own mission never runs
    if (!k->tOther) { k->tOther = in->now | 1u; return ev; }
    if (in->now - k->tOther < KG_MISSION_MS) return ev;
    KgEnd(s);
    return KG_LEFT_MISSION;
}

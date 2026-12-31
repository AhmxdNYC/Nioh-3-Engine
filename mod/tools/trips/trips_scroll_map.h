// trips_scroll_map.h - Picture Scrolls, the pure part (trips_scroll_game.h): the temporary scroll map and putting it back, the arguments of the
// game's scroll draw, and the course of an empty scroll arena. MOVED from Boss Rematch (rematch_core.h MapRedirect / MapRestore, rm_scroll.cpp
// ScrollDrawArgs). Pure C, no game access. Test: tests/trips_scroll_test.c.
#pragma once
#include <stdint.h>
#include <string.h>
#include "../../common/trip_save.h"
// The scroll map: 8-byte entries {u8 key byte, pad[3], u32 record}. A key resolves to SOME byte (a draw from the key's seed); with every valid
// entry pointing at the target record, whatever byte it lands on gives the target, for the request and for every lookup during the mission.
#define TM_MAX 256
typedef struct { uint8_t* entries; int n, active, conflict; uint8_t snap[TM_MAX * 8], written[TM_MAX * 8]; } TmPatch;
typedef int (*TmCopy)(void* dst, const void* src, size_t n);  // guarded copy: 0 = failed
static inline int TmRedirect(TmPatch* mp, uint8_t* entries, int n, uint8_t emptyKey, uint32_t target, uint32_t count, TmCopy wr, TmCopy rd) {
    int first = -1;
    if (mp->active || !entries || n <= 0 || n > TM_MAX || target >= count) return 0;
    if (!rd(mp->snap, entries, (size_t)n * 8)) return 0;
    memcpy(mp->written, mp->snap, (size_t)n * 8);
    for (int i = 0; i < n; ++i) {
        if (first < 0 && mp->written[i * 8] != emptyKey) first = i;
        memcpy(mp->written + i * 8 + 4, &target, 4);
    }
    if (first < 0) return 0;
    // The game turns a key into a byte by picking a record from the key, then scanning this map for it. When nothing matches it returns the byte
    // of slot 0. Slot 0 is empty in the shipped map, so those keys got the empty byte: the lookup missed, the request lost its region and the
    // load never ended. Slot 0 now holds a real key. Empty slots carry the target too, so the scan cannot stop on one.
    if (mp->written[0] == emptyKey) mp->written[0] = mp->written[first * 8];
    mp->entries = entries; mp->n = n;
    mp->active = 1;  // recovery ownership precedes a possibly partial write
    return wr(entries, mp->written, (size_t)n * 8);
}
// 0 restored and read back, -1 nothing to restore, -2 write / readback failed, -3 foreign data, -4 unreadable. Foreign bytes latch a conflict:
// another owner's data is never overwritten.
static inline int TmRestore(TmPatch* mp, TmCopy wr, TmCopy rd) {
    uint8_t cur[TM_MAX * 8]; const size_t size = (size_t)mp->n * 8;
    if (!mp->active) return -1;
    if (mp->conflict) return -3;
    if (!rd(cur, mp->entries, size)) return -4;
    if (memcmp(cur, mp->snap, size)) {
        if (memcmp(cur, mp->written, size)) { mp->conflict = 1; return -3; }
        if (!wr(mp->entries, mp->snap, size)) return -2;
    }
    if (!rd(cur, mp->entries, size) || memcmp(cur, mp->snap, size)) return -2;
    mp->active = 0;
    return 0;
}
// The net under every way out: a redirected map whose user no longer puts it back (switched off, its trip ended some other way). 1 = put it back.
// Later than any user's own restore: 20 s out of the scroll after it ran, 240 s when it never began. A load does not count as "out".
typedef struct { uint32_t t0, tOut; int seen; } TmWatch;
static inline int TmWatchStep(TmWatch* w, uint32_t now, int scroll, int loading) {
    if (scroll) w->seen = 1;
    if (scroll || loading) { w->tOut = 0; return 0; }
    if (!w->seen) return now - w->t0 >= 240000u;
    if (!w->tOut) w->tOut = now ? now : 1u;
    return now - w->tOut >= 20000u;
}
// The draw's arguments, read from its own first bytes (no version check): 4 = (kind, table, seed, tier), it keeps dl, the table;
// 3 = (unused, seed, tier), it keeps r8b, the tier; 0 = neither, so nobody may call it. The game since 3.00.01 has 4: called with 3, the
// seed went in as the table and the tier as the seed, and the player got another scroll than the one picked.
static inline int TmDrawArgs(const uint8_t* c, size_t n) {
    for (size_t i = 0; i + 4 <= n; ++i) {
        if (c[i] == 0x40 && c[i + 1] == 0x8A && c[i + 2] == 0xF2) return 4;                       // mov sil, dl
        if (c[i] == 0x41 && c[i + 1] == 0x0F && c[i + 2] == 0xB6 && c[i + 3] == 0xF8) return 3;  // movzx edi, r8b
    }
    return 0;
}

// ---- an empty scroll arena (Training): asked -> the game saves -> the game's request -> in the scroll, put on the arena's spot twice (again after a
// death) -> out. The spot is given twice because a first warp can land before the mission takes it; then the player keeps control.
// SA_LATE: the scroll did not open in time. The request may still be in the game, so everything that protects the save stays until it is gone.
enum { SA_OFF = 0, SA_WANTED, SA_SAVING, SA_LOADING, SA_LATE, SA_IN };
enum { SE_NONE = 0, SE_SAVE, SE_GIVE_UP, SE_ENTERED, SE_WARP, SE_PLACED, SE_NEVER, SE_LEFT, SE_OVER };
enum { SL_UNKNOWN = 0, SL_TRIP = 1, SL_OTHER = 2 };  // the mission that runs
#define SA_WARPS 2
#define SA_WARP_MS 4000u
#define SA_IDLE_MS 30000u   // asked for, and nothing loads
#define SA_LOAD_MS 180000u  // it loads and loads
#define SA_GONE_MS 5000u    // SA_LATE: no request in the queue, another mission, the player in the world
#define SA_STEP_MS 1000u    // the most one tick counts: a time without ticks is no waiting
typedef struct { int st, warps, placed; uint32_t t0, tWarp, tOut, tLast, idle, load; } SaState;
// scroll: the game's flag, -1 = not readable. loading: also 1 while the game state is not readable. queued: our request is still in the queue
typedef struct { uint32_t now; int scroll, loading, paused, player, live, queued; } SaIn;
static inline void SaBegin(SaState* s, int st, uint32_t now) { s->st = st; s->t0 = s->tLast = now; s->idle = s->load = s->tOut = 0; s->warps = s->placed = 0; }
static inline int SaStep(SaState* s, const SaIn* in) {
    const uint32_t gap = in->now - s->tLast, dt = in->paused ? 0u : gap > SA_STEP_MS ? SA_STEP_MS : gap;
    s->tLast = in->now;
    switch (s->st) {
    case SA_WANTED:  // picked in a menu that may still hold the game
        if (in->now - s->t0 > 15000u) { s->st = SA_OFF; return SE_GIVE_UP; }  // also when nothing ticked for so long
        if (!in->paused) { SaBegin(s, SA_SAVING, in->now); return SE_SAVE; }
        return SE_NONE;
    case SA_LOADING: case SA_LATE:
        if (in->scroll == 1) { SaBegin(s, SA_IN, in->now); return SE_ENTERED; }  // late or not: the protection never ended
        if (s->st == SA_LATE) {
            if (in->queued || in->live != SL_OTHER || in->loading || !in->player || in->paused) { s->tOut = 0; return SE_NONE; }
            if (SaSince(&s->tOut, in->now) < SA_GONE_MS) return SE_NONE;
            s->st = SA_OFF; return SE_OVER;
        }
        // a slow load is not a stuck one: a return asked for now would run right after it and throw the player out
        if (in->loading) s->load += dt; else s->idle += dt;
        if (s->load > SA_LOAD_MS || s->idle > SA_IDLE_MS) { SaBegin(s, SA_LATE, in->now); return SE_NEVER; }
        return SE_NONE;
    case SA_IN:
        // out = another mission runs with the player in it. The flag alone says nothing while the trip's mission runs, and no player at all is
        // the title screen's rule (StStep, common/trip_save.h).
        if (in->live == SL_OTHER && in->player && !in->loading) {
            if (SaSince(&s->tOut, in->now) < (in->scroll == 1 ? 2000u : 500u)) return SE_NONE;
            s->st = SA_OFF; return SE_LEFT;
        }
        s->tOut = 0;
        if (in->loading) { s->warps = s->placed = 0; return SE_NONE; }
        if (s->placed || !in->player || in->scroll != 1 || in->live == SL_OTHER) return SE_NONE;
        if (s->warps && in->now - s->tWarp < SA_WARP_MS) return SE_NONE;
        if (s->warps >= SA_WARPS) { s->placed = 1; return SE_PLACED; }
        ++s->warps; s->tWarp = in->now;
        return SE_WARP;
    default: return SE_NONE;
    }
}

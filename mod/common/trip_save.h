// trip_save.h - a mod's trip and the player's save: was the save it asked for written, and is this the title screen. C / C++. Users: the Trips tool's
// empty scroll arenas (tools/trips/trips_scroll_game.h) and Boss Matches (bossrush/one/rm_attempt.cpp). Which saves wait meanwhile:
// resume_hold_calc.h. Each mod has its own hook on the game's save writers and its own counters. Tests: tools/trips/tests/trips_scroll_test.c,
// bossrush/tests/test_native_attempt.py.
#pragma once
#include <windows.h>
#include <stdint.h>
#include <string.h>
static inline uint32_t SaSince(uint32_t* t, uint32_t now) { if (!*t) *t = now ? now : 1u; return now - *t; }

// ---- the title screen: no player and no load. The mission id cannot tell (it keeps its last value there), and the game may not tick, so a thread of
// the mod looks too. gm: the game state is readable, -1 = not. It is not readable at the title on some machines, and
// nobody has seen it so in a load; that case waits longer, but a save that comes after 2 s of it is another one than the trip's.
#define ST_MS 2000u
#define ST_BLIND_MS 10000u
typedef struct { uint32_t tGone, tBlind; int blind; } StState;
static inline int StStep(StState* s, uint32_t now, int player, int loading, int gm, int in) {  // in: the player was in the arena. 1 = the trip is over
    if (player) { const int over = in && s->blind; memset(s, 0, sizeof *s); return over; }
    if (gm > 0) {
        s->tBlind = 0;
        if (loading) { s->tGone = 0; return 0; }
        return SaSince(&s->tGone, now) >= (in ? ST_MS : ST_BLIND_MS);
    }
    s->tGone = 0;
    const uint32_t d = SaSince(&s->tBlind, now);
    if (in && d >= ST_MS) s->blind = 1;
    return d >= ST_BLIND_MS;
}

// ---- did a save a mod asked for reach the disk? The game's writer tells: a call that began after the request and came back with success, and
// then no writer at work for a second (the backup copies follow the save).
typedef struct { int asked, tries; uint32_t t0, tAsk; long seq; } SwState;
typedef struct { uint32_t now, tLast; int busy; long begun, okSeq; } SwIn;  // tLast: a writer began or ended last; okSeq: the number of the last call that succeeded
enum { SW_WAIT = 0, SW_ASK, SW_DONE, SW_FAILED };
#define SW_QUIET_MS 1000u
#define SW_RETRY_MS 4000u
#define SW_TRIES 3
static inline int SwStep(SwState* s, const SwIn* in) {
    const int quiet = !in->busy && in->now - in->tLast >= SW_QUIET_MS && in->now - s->t0 >= SW_QUIET_MS;
    if (s->asked && in->okSeq > s->seq) return quiet ? SW_DONE : SW_WAIT;
    if (s->asked && in->now - s->tAsk < SW_RETRY_MS) return SW_WAIT;
    if (s->tries >= SW_TRIES) return in->busy ? (in->now - s->tAsk >= 30000u ? SW_FAILED : SW_WAIT) : SW_FAILED;
    if (!quiet) return in->now - s->t0 >= 30000u ? SW_FAILED : SW_WAIT;  // the writer still has an older save
    s->asked = 1; ++s->tries; s->tAsk = in->now; s->seq = in->begun;
    return SW_ASK;
}

// ---- the game's writers, as a mod's hooks on them see them (the game's save thread). A save the hold keeps back is not counted.
typedef struct { volatile LONG busy, begun, okSeq; volatile DWORD last, okAt; } SwWriters;  // at work, the main writer's calls, the last that succeeded, when
typedef uint8_t (*SwSaveFn)(void*, void*, void*, uint32_t, uint32_t*);
typedef uint8_t (*SwBackupFn)(void*, void*, void*, uint32_t);
static inline uint8_t SwSave(SwWriters* w, SwSaveFn fn, void* dir, void* name, void* buf, uint32_t size, uint32_t* err) {
    uint32_t e0 = 0; uint32_t* const e = err ? err : &e0;
    InterlockedIncrement(&w->busy); w->last = GetTickCount();
    const LONG seq = InterlockedIncrement(&w->begun); const uint8_t r = fn(dir, name, buf, size, e);
    w->last = GetTickCount();
    if (r && !*e) { w->okAt = w->last; InterlockedExchange(&w->okSeq, seq); }
    InterlockedDecrement(&w->busy);
    return r;
}
static inline uint8_t SwBackup(SwWriters* w, SwBackupFn fn, void* a, void* b, void* c, uint32_t n) {
    InterlockedIncrement(&w->busy); w->last = GetTickCount();
    const uint8_t r = fn(a, b, c, n);
    w->last = GetTickCount(); InterlockedDecrement(&w->busy);
    return r;
}
static inline SwIn SwRead(const SwWriters* w, uint32_t now) { SwIn i; i.now = now; i.tLast = w->last; i.busy = w->busy != 0; i.begun = w->begun; i.okSeq = w->okSeq; return i; }
// Written this short time ago, and nothing at work: nothing new needs saving (the next fight right after the save at home).
#define SW_FRESH_MS 20000u
static inline int SwFresh(const SwWriters* w, uint32_t now) { return w->okSeq > 0 && !w->busy && w->okSeq == w->begun && now - w->okAt < SW_FRESH_MS && now - w->last >= SW_QUIET_MS; }

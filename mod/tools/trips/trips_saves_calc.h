// trips_saves_calc.h - when the saves of a trip of ours wait and when they run again. Pure rules, no game access. The game side: trips_saves.h.
// A mode that takes the player away (or tries the same thing over and over in place) asks once: the game saves, then no save is written until the player
// is home again, then the game saves once more. What must hold: every way out ends it. Never by a timer where a save would do harm (inside another
// mission, or in an arena in another world: a save made there opens in the arena, with no mission); there the way home, the map, a mission of the
// player's own and the title screen end it.
// Tests: tests/trips_saves_test.c.
#pragma once
#include <stdint.h>
#include <string.h>

enum { SV_OFF = 0, SV_SAVING, SV_HELD, SV_HOME };       // SAVING: before the start. HELD: nothing is written. HOME: nothing waits, the save at home is still to come
enum { SV_TRIP = 1, SV_PLACE = 2 };                      // the player is taken away / he stays where he is (a trial)
enum { SVE_NONE = 0, SVE_BACK, SVE_LEFT, SVE_ENDED, SVE_NEVER, SVE_BLIND, SVE_LEASE, SVE_AWAY };
#define SV_LEFT_MS 3000u        // a mission or a place of the player's own, for this long outside of loads: a retry names another mission for a moment
#define SV_DONE_MS 1000u        // back home for this long
#define SV_ENDED_MS 60000u      // where he stands is his own mission and nothing of the run goes on: he may still walk to the Return object
#define SV_NO_FIGHT_MS 600000u  // a run that never says it is over, and has no fight all this time
#define SV_BLIND_MS 60000u      // the player is there and where he is cannot be read
#define SV_STUCK_MS 900000u     // a switch or a start that never ends is not one (the longest gives up after 5 minutes)
#define SV_LEASE_MS 5000u       // a trial asks again and again; not asked for this long = it is over
#define SV_FAR 10000.0f         // 100 m from where the trial was
#define SV_STALL_MS 250u        // more than this between two ticks was a load or a pause: not the time of the player or of a mod

typedef struct {
    int kind, run;               // SV_TRIP / SV_PLACE; run: a Boss Rush goes on (from its start to its flow_end)
    uint32_t from; int fromWorld;  // where he comes from: the running mission (0 = none), the world
    uint32_t mission; int world;   // the trip's
    int returned, ownLoad, gone; // Return put him back; a load that was not ours; he was in the trip's mission or world
    uint32_t tLast, tHome, tEnd, tFight, tBlind, tLease, tBusy;  // the last tick; the rest in ms of play
} SvHold;
typedef struct {
    uint32_t now;
    int busy, other;             // a switch, a return or a start of ours runs; another trip with its own hold does (an empty scroll arena, a Boss Match)
    int loading, paused, player;
    int missionOk; uint32_t mission; int world;
    int fight, home;             // a fight session is on; a way home is stored
    int away;                    // SV_PLACE: he is far from there, or online
} SvIn;

static inline void SvBegin(SvHold* s, int kind, uint32_t from, int fromWorld, uint32_t mission, int world, uint32_t now) {
    memset(s, 0, sizeof *s);
    s->kind = kind; s->from = from; s->fromWorld = fromWorld; s->mission = mission; s->world = world; s->tLast = now;
}
// the next trip of a run that is held already
static inline void SvNext(SvHold* s, uint32_t mission, int world) { s->mission = mission; s->world = world; s->kind = SV_TRIP; s->returned = s->ownLoad = s->gone = 0; s->tHome = s->tEnd = s->tFight = s->tBlind = 0; }

enum { SVW_HOME = 0, SVW_TRIP, SVW_WORLD, SVW_OTHER };
// Where he is. HOME = the mission he came from: an arena in his own world is there too, and a save made there opens where every save of that mission does.
// After a trip through another world the game names no mission any more, also at home.
static inline int SvWhere(const SvHold* s, uint32_t mission, int world) {
    if (mission && mission == s->mission && mission != s->from) return SVW_TRIP;
    if (world == s->fromWorld && (mission == s->from || !mission)) return SVW_HOME;
    if (!mission && world == s->world) return SVW_WORLD;
    return SVW_OTHER;
}
static inline int SvFor(uint32_t* t, uint32_t dt, uint32_t ms) { *t += dt; return *t >= ms; }

// SVE_* other than NONE = the hold is over
static inline int SvStep(SvHold* s, const SvIn* in) {
    uint32_t dt = in->now - s->tLast; if (dt > SV_STALL_MS) dt = SV_STALL_MS;
    s->tLast = in->now;
    if (!in->busy) s->tBusy = 0;
    const int busy = in->other || (in->busy && !SvFor(&s->tBusy, dt, SV_STUCK_MS));
    if (in->loading && !busy) s->ownLoad = 1;
    if (s->kind == SV_PLACE) {
        if (in->loading || busy) { if (in->loading) s->ownLoad = 1; return SVE_NONE; }
        if (!in->player) return SVE_NONE;
        if (s->ownLoad || in->away || (in->missionOk && in->mission != s->from) || in->world != s->fromWorld) return SVE_AWAY;
        return !in->paused && SvFor(&s->tLease, dt, SV_LEASE_MS) ? SVE_LEASE : SVE_NONE;
    }
    if (busy || in->loading || !in->player) { s->tHome = s->tBlind = 0; return SVE_NONE; }
    if (in->paused) return SVE_NONE;
    if (!in->missionOk || in->world < 0) return SvFor(&s->tBlind, dt, SV_BLIND_MS) ? SVE_BLIND : SVE_NONE;
    s->tBlind = 0;
    if (in->fight) s->tFight = 0;
    else if (s->run && SvFor(&s->tFight, dt, SV_NO_FIGHT_MS)) s->run = 0;
    const int on = in->fight || s->run, where = SvWhere(s, in->mission, in->world);
    if (where == SVW_OTHER) return SvFor(&s->tHome, dt, SV_LEFT_MS) ? SVE_LEFT : SVE_NONE;
    if (where == SVW_TRIP) { s->gone = 1; s->returned = 0; s->tHome = s->tEnd = 0; return SVE_NONE; }
    if (where == SVW_WORLD) {  // the map or a death took him to another place of that world, and nothing of ours goes on
        s->gone = 1; s->returned = 0; s->tEnd = 0;
        if (on) s->ownLoad = 0;
        if (!on && s->ownLoad) return SvFor(&s->tHome, dt, SV_LEFT_MS) ? SVE_LEFT : SVE_NONE;
        s->tHome = 0; return SVE_NONE;
    }
    if (s->returned) return SvFor(&s->tHome, dt, SV_DONE_MS) ? SVE_BACK : SVE_NONE;
    if (s->gone) return SvFor(&s->tHome, dt, SV_LEFT_MS) ? SVE_BACK : SVE_NONE;  // the game's own way home
    if (on) { s->tHome = s->tEnd = 0; s->ownLoad = 0; return SVE_NONE; }
    if (!in->home || s->ownLoad) return SvFor(&s->tHome, dt, SV_LEFT_MS) ? SVE_ENDED : SVE_NONE;
    s->tHome = 0;
    return SvFor(&s->tEnd, dt, SV_ENDED_MS) ? SVE_ENDED : SVE_NONE;
}
static inline const char* SvWhy(int e) {
    static const char* const n[] = {"", "the player is back", "the player left the arena", "the run is over", "the trip never began", "it cannot be read where the player is", "the trial is over", "the player left the place of the trial"};
    return e >= 0 && e < 8 ? n[e] : "?";
}
// The save thread's own look: the game's tick is where a hold ends, and a tick of ours that no longer runs must not keep the saves for good.
#define SV_DEAD_MS 120000u
static inline int SvDead(uint32_t now, uint32_t tick, int player, int loading) { return player && !loading && now - tick > SV_DEAD_MS; }

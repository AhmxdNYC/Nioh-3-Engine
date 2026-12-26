// rl_acts.h - Roguelike: the way from one room of the full run to the next arena (which one: rl_acts_calc.h). From the last wave of a room on (RlEarly), the next arena is
// loaded ahead by the Trips tool, on through the rewards and the doors; all three doors lead to it. When a door is taken, the enemies of the last room go, the player is
// put there, then the room begins. After an act's boss the next arena is on another map: nothing can be loaded ahead then (one map fits into memory), and the
// loading screen comes. An arena that does not come is no end: when the act's map does not, its rooms are on the map he is on; else the next room is where he stands. The hold on the saves stays as it is all the way (trips_abi.h
// run_move). Included by rl_driver.h before RlRoom. The worker. Tests: tests/rl_acts_run_test.h.
#pragma once
constexpr int kActTries = 2;                    // so many arenas of an act may fail; the rest of it is played where he stands
constexpr uint64_t kMoveMaxMs = 200000;         // the Trips tool gives up earlier; this is for a tool that never answers

bool RlActsCan() { return N3_SVC_HAS(g_trips, N3TripsApi, run_move_state) && g_trips->arena_ahead && g_trips->run_move && g_trips->run_move_state; }
// The arena of the room that comes. false = he stands in it already, or it cannot be had
bool RlNextPlace(N3ArenaPlace* p, int* arena) {
    RlRun& g = g_rl; RlActs& a = g.acts; const int room = g.r.room + (g.r.phase == rl::kPhGear || g.r.phase == rl::kPhFight);  // the run counts on when the find is taken or left
    const rl::Place at = rl::PlaceOf(room);
    if (at.loop != a.act) { a.act = at.loop; a.fails = 0; a.stay = false; }
    float pos[4]; int world = 0;
    memset(p, 0, sizeof *p);
    for (;; a.stay = true) {
        *arena = rl::ArenaOf(g.code, room, a.maps, g.r.can, a.stay ? a.map : -1);
        if (*arena == a.here || a.fails >= kActTries || !RlActsCan()) return false;
        if (RlPlace(rl::ArenaAt(*arena).id, pos, &world)) break;
        if (a.stay || rl::ArenaAt(*arena).map == a.map) return false;
    }
    const rl::ArenaRow& t = rl::ArenaAt(*arena);
    p->size = sizeof *p; p->world = world; memcpy(p->pos, pos, sizeof pos);
    snprintf(p->name, sizeof p->name, "%s", t.name); snprintf(p->title, sizeof p->title, "Act %d: %s", at.loop + 1, rl::MapAt(t.map).name);
    return true;
}
// Players take a door about 3 s after the last kill: too short for a whole arena. So it begins while the last wave is there and nobody else comes. The Trips
// tool brings one part after the other then, and no new one while the frames take longer. Not before an act's end: that arena is on another map.
bool RlLoadEarly();  // rl_config.h: the player's switch
bool RlEarly() {
    const RlRun& g = g_rl;
    return RlLoadEarly() && g.fighting && g.r.phase == rl::kPhFight && !rl::MoreComes(g.f) && rl::PlaceOf(g.r.room + 1).loop == g.acts.act;
}
void RlAheadTick(uint64_t now) {  // until a door is taken
    RlRun& g = g_rl; N3ArenaPlace p; int arena;
    if (g.state < kRlDoors || g.state > kRlShop || (g.state == kRlFight && !RlEarly()) || (now >= g.acts.saidAt && now - g.acts.saidAt < 1000) || !RlMayTouch()) return;
    g.acts.saidAt = now;
    if (RlNextPlace(&p, &arena) && rl::ArenaAt(arena).map == g.acts.map) g_trips->arena_ahead(RL_OWNER, &p);
}
// New run after a death. He lies where he died, and that can be the reason: burning ground of the map (seen in Futamata) hits three times a second and sets him on fire
// again right after every recovery. So first he is put where one arrives in this arena, then the game's own recovery takes every effect off him (rl_fx.h RlDieFrame).
int RlTidy(uint64_t now) {  // 0 = not yet, 1 = the run can begin, -1 = he is nowhere
    RlRun& g = g_rl; const RlActs& a = g.acts;
    if (g.tidy == 2) return g_dieGot == 2 ? 1 : now - g.tidyAt > 8000 ? -1 : 0;
    if (g.tidy == 1) {
        char why[120] = ""; const int s = g_trips->run_move_state(why, sizeof why);
        if (s == N3MOVE_GOING) return now - g.tidyAt > kMoveMaxMs ? -1 : 0;
        Log(RL_OWNER ": before the new run: %s after %llu ms %s", s == N3MOVE_THERE ? "away from where he died" : s == N3MOVE_LOST ? "he is nowhere" : "he stays where he died", (unsigned long long)(now - g.tidyAt), why);
        if (s == N3MOVE_LOST) return -1;
        AcquireSRWLockExclusive(&g_rlEyeLock); g_rlEye.me = false; g_rlEye.at = 0; ReleaseSRWLockExclusive(&g_rlEyeLock);
    } else {
        N3ArenaPlace p; float pos[4]; int world = 0; memset(&p, 0, sizeof p); g.tidyAt = now;
        if (a.here >= 0 && RlActsCan() && RlPlace(rl::ArenaAt(a.here).id, pos, &world)) {
            p.size = sizeof p; p.world = world; memcpy(p.pos, pos, sizeof pos);
            snprintf(p.name, sizeof p.name, "%s", rl::ArenaAt(a.here).name); snprintf(p.title, sizeof p.title, "New run");
            if (g_trips->run_move(RL_OWNER, &p)) { g.tidy = 1; return 0; }
        }
        Log(RL_OWNER ": before the new run: he cannot be put elsewhere, it begins where he died");
    }
    g.tidy = 2; g.tidyAt = now; InterlockedExchange(&g_dieGot, 1);  // the frame heals him once more
    return 0;
}
bool RlStay(int arena) {  // that arena did not come. true = it was on another map: now one on the map he is on
    RlActs& a = g_rl.acts; ++a.fails;
    if (a.stay || rl::ArenaAt(arena).map == a.map) return false;
    Log(RL_OWNER ": this act stays on the map he is on (%s)", rl::MapAt(a.map).name);
    return a.stay = true;
}
void RlGo(int door) {  // a door is taken
    RlRun& g = g_rl; RlActs& a = g.acts; N3ArenaPlace p; int arena;
    if (!RlNextPlace(&p, &arena)) { RlRoom(door); return; }
    RlFightOff();  // whoever still lies there goes now: nobody is carried into the next arena
    if (!RlMayTouch() || !g_trips->run_move(RL_OWNER, &p)) {
        char why[96] = ""; if (g_trips->last_refusal) g_trips->last_refusal(why, sizeof why);
        Log(RL_OWNER ": the way to %s was refused (%s), room %d", p.name, why, g.r.room + 1);
        if (RlStay(arena)) RlGo(door); else RlRoom(door);
        return;
    }
    if (rl::ArenaAt(arena).map == a.map) RlLoadRoom(g.r.door[door].room);  // the kinds of the taken door stay loaded; through a loading screen RlRoom asks again
    a.door = door; a.to = arena;
    Log(RL_OWNER ": on the way to %s (act %d, %s)", p.name, a.act + 1, rl::ArenaAt(arena).map == a.map ? "the same map" : "another map");
    RlSet(kRlMove);
}
void RlMoveTick(uint64_t now) {
    RlRun& g = g_rl; RlActs& a = g.acts; char why[120] = "";
    const int s = g_trips->run_move_state(why, sizeof why);
    if (s == N3MOVE_GOING) { if (now - g.since > kMoveMaxMs) RlEnd("the next arena did not load", false); return; }
    if (s == N3MOVE_LOST) {  // neither there nor back. While the hold is whole that is no end either: once more, to an arena on the map he came from
        a.here = -1; const bool again = RlMayTouch() && a.fails + 1 < kActTries;
        Log(RL_OWNER ": %s did not come and he is not where he was (%s)", rl::ArenaAt(a.to).name, why);
        if (!again) { RlEnd(why[0] ? why : "the next arena did not load", false); return; }
        RlStay(a.to); a.stay = true; RlGo(a.door); return;
    }
    if (s == N3MOVE_THERE) { a.here = a.to; a.map = rl::ArenaAt(a.to).map; Log(RL_OWNER ": in %s after %llu ms", rl::ArenaAt(a.to).name, (unsigned long long)(now - g.since)); }
    else { Log(RL_OWNER ": %s did not come (%s), room %d", rl::ArenaAt(a.to).name, why, g.r.room + 1); if (RlStay(a.to)) { RlGo(a.door); return; } }
    AcquireSRWLockExclusive(&g_rlEyeLock); g_rlEye.me = false; g_rlEye.at = 0; ReleaseSRWLockExclusive(&g_rlEyeLock);  // where he was seen last is the old arena: nobody is called there
    RlRoom(a.door);
}

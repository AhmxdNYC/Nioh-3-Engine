// trips_run_move.h - a mode changes arenas while it goes on (version 21): the next one is loaded ahead (trips_ahead.h), then the player is put there. The
// same world: in the dark until he stands there and what is around him is there (trips_ready.h; the loading screen comes when it takes longer). Another world: the game's own world switch inside the running mission, with the loading
// screen. Whatever does not come ends where he was; the run's hold (trips_run_game.h) never ends because of a change.
// THERE and STAYED are said when the cover is gone, not when it begins to go: whoever calls enemies then does not call them onto a player who sees nothing.
// The caller clears its enemies before it asks. Game thread: RmTick. Any thread: the four service calls. Test: tests/trips_move_test.c.
#pragma once
enum { RM_OFF = 0, RM_ASK, RM_SWAP, RM_DARK, RM_SWITCH, RM_LAND, RM_LIFT };
enum { RM_ASK_MAX = 10000, RM_SWITCH_MAX = 150000, RM_LEASE_MS = 5000, RM_LS_MS = 1500, RM_LIFT_MS = 3000, RM_LOOK_MS = 100 };
static SRWLOCK g_rm_mx = SRWLOCK_INIT;
static struct { int want, on, isIn; N3ArenaPlace p; uint32_t tSaid, tOn, tLook; AhIn in; ArNow n; } g_ra;  // g_rm_mx: the place ahead. on: it is the point of trips_ahead.h now
static struct { int st, home, landed, cover; N3ArenaPlace p; float from[4]; int fromWorld; uint32_t t0, tPh, tDark, tLift, ahead; int end, in, aThere, aNear; char owner[25], why[120]; } g_rm;
static volatile LONG g_rm_state;   // N3MOVE_*
static volatile LONG g_rm_away;    // this run left the world its arena opened in: the scroll's own spot is not his place any more
static volatile LONG g_rm_moved;
static ArenaRow g_rm_row;          // the row the world switch goes to; XwTick knows it by its address
static int RmMoved(void) { return g_rm_moved != 0; }
static int RmAway(void) { return g_rm_away != 0; }
static void RmForget(void) { g_rm_moved = g_rm_away = 0; }  // a new run

// ---- ahead
static int RmPlaceOk(const N3ArenaPlace* p) { return p && p->size >= sizeof *p && p->world > 0 && p->world < 256 && p->pos[0] == p->pos[0] && (p->pos[0] != 0.f || p->pos[2] != 0.f); }
static int RmSame(const N3ArenaPlace* a, const N3ArenaPlace* b) { return a->world == b->world && fabsf(a->pos[0] - b->pos[0]) < 50.f && fabsf(a->pos[1] - b->pos[1]) < 50.f && fabsf(a->pos[2] - b->pos[2]) < 50.f; }
static int RmAhead(const char* owner, const N3ArenaPlace* p) {
    static SRWLOCK once = SRWLOCK_INIT;
    if (!owner || !*owner) return 0;
    if (!p) { AcquireSRWLockExclusive(&g_rm_mx); g_ra.want = 0; ReleaseSRWLockExclusive(&g_rm_mx); return 1; }
    if (!RmPlaceOk(p) || p->world != CurWorld()) return 0;  // only one world is in memory
    if (!g_ah_hook) { AcquireSRWLockExclusive(&once); AhHook(); ReleaseSRWLockExclusive(&once); }
    if (g_ah_hook != 1) return 0;
    AcquireSRWLockExclusive(&g_rm_mx);
    if (!g_ra.want || !RmSame(&g_ra.p, p)) { g_ra.p = *p; g_ra.on = g_ra.isIn = 0; memset(&g_ra.in, 0, sizeof g_ra.in); memset(&g_ra.n, 0, sizeof g_ra.n); }
    g_ra.want = 1; g_ra.tSaid = GetTickCount();
    ReleaseSRWLockExclusive(&g_rm_mx);
    return 1;
}
static int RmAheadState(void) { AcquireSRWLockShared(&g_rm_mx); const int s = !g_ra.want ? N3AHEAD_NONE : g_ra.isIn ? N3AHEAD_IN : N3AHEAD_LOADING; ReleaseSRWLockShared(&g_rm_mx); return s; }
static void RmAheadTick(uint32_t now) {  // under g_rm_mx, not while a change is under way
    if (g_ra.want && ((int32_t)(now - g_ra.tSaid) > RM_LEASE_MS || g_ra.p.world != CurWorld())) g_ra.want = 0;
    if (!g_ra.want) { if (g_ra.on) { g_ra.on = g_ra.isIn = 0; AhPoint(0); } return; }
    if (!g_ra.on) { g_ra.on = 1; g_ra.tOn = g_ra.tLook = now; AhPoint(g_ra.p.pos); Log("ARENA: '%s': loading ahead begins", g_ra.p.name); return; }
    AhPaceTick(now);
    if (now - g_ra.tLook < RM_LOOK_MS) return;
    g_ra.tLook = now;
    uint32_t c, l; int b, p; PwCells(&c, &l, &b, &p); g_ra.n = ArReadEx(g_ra.p.pos, AhSeen);
    const int in = AhInStep(&g_ra.in, now, g_ah.asked > 0, c, AhMissing(&g_ra.n));
    if (in && !g_ra.isIn) { g_ra.isIn = 1; Log("ARENA: '%s': loaded ahead after %lu ms (%u cells, %d pieces nearby, %d on their way elsewhere)", g_ra.p.name, (unsigned long)(now - g_ra.tOn), c, g_ra.n.there, g_ra.n.all); }
    else if (!in && !g_ra.in.t) g_ra.isIn = 0;
}

// ---- the change
static int RmMove(const char* owner, const N3ArenaPlace* p) {  // 1 = it comes; run_move_state says how it ended
    const char* w = !owner || !RmPlaceOk(p) ? "run_move: bad request" : !RnReady(owner) ? "no run of yours is on" : p->world != CurWorld() && !TpXwOn() ? "no other map on this game version" : 0;
    if (w) { TpRefuse(w); return 0; }
    AcquireSRWLockExclusive(&g_rm_mx);
    const int ok = g_rm.st == RM_OFF;
    if (ok) {
        memset(&g_rm, 0, sizeof g_rm); g_rm.p = *p; g_rm.p.name[sizeof g_rm.p.name - 1] = g_rm.p.title[sizeof g_rm.p.title - 1] = 0;
        snprintf(g_rm.owner, sizeof g_rm.owner, "%.24s", owner); g_rm.t0 = g_rm.tPh = GetTickCount(); g_rm.st = RM_ASK; InterlockedExchange(&g_rm_state, N3MOVE_GOING);
    }
    ReleaseSRWLockExclusive(&g_rm_mx);
    if (!ok) TpRefuse("the last change of arena is still under way");
    return ok;
}
static int RmMoveState(char* why, int n) {
    AcquireSRWLockShared(&g_rm_mx); if (why && n > 0) snprintf(why, (size_t)n, "%s", g_rm.why); const int s = (int)g_rm_state; ReleaseSRWLockShared(&g_rm_mx);
    return s;
}
static void RmCover(int on, const char* why) {
    if (on == g_rm.cover) return;
    g_rm.cover = g_el_held = on; if (on && !g_rm.tDark) g_rm.tDark = g_pw.st && g_pw.tCover ? g_pw.tCover : GetTickCount();
    if (on) {
        snprintf(g_el.title, sizeof g_el.title, "%s", g_rm.p.title[0] ? g_rm.p.title : "Loading the next arena"); snprintf(g_el.stage, sizeof g_el.stage, "%s", g_rm.p.name);
        g_el.t0 = GetTickCount(); g_el.tSwap = g_el.tStable = 0; g_el.left = 0; g_el.on = 0;
    }
    FadeWant(on, why); EntryLs(on, why);
}
static void RmDone(int state, const char* why) {
    const uint32_t now = g_rm.tLift ? g_rm.tLift : GetTickCount(), floor = g_pw.floor ? g_pw.tFloor : 0; const ArNow* n = &g_pw.ar.last;
    if (g_pw.tCover && !g_rm.tDark) g_rm.tDark = g_pw.tCover;
    RmCover(0, "arena reached or not");
    snprintf(g_rm.why, sizeof g_rm.why, "%s", why);
    g_rm.st = RM_OFF; g_ra.want = g_ra.on = g_ra.isIn = 0; AhPoint(0); g_home.valid = 0;  // the way out of a run is the title
    Log("ARENA: '%s': %s after %lu ms%s%s", g_rm.p.name, state == N3MOVE_THERE ? "there" : state == N3MOVE_STAYED ? "NOT there, the player is where he was" : "NOT there, and the old one is gone",
        (unsigned long)(GetTickCount() - g_rm.t0), *why ? ": " : "", why);
    if (floor) Log("ARENA READY '%s': loaded ahead %lu ms (%s, %d pieces there, %d on their way), dark %lu ms, %lu ms of them for the surroundings (%s); still missing: %d pieces nearby, %d in all, %d cells not set up", g_rm.p.name,
        (unsigned long)g_rm.ahead, !g_rm.ahead ? "not at all" : g_rm.in ? "finished" : "not finished", g_rm.aThere, g_rm.aNear, (unsigned long)(g_rm.tDark ? now - g_rm.tDark : 0), (unsigned long)(now - floor), ArWord(g_pw.how), n->near_, n->all, n->unset);
    InterlockedExchange(&g_rm_state, state);
}
static void RmLift(int state, const char* why) {  // he stands: the cover goes, then it is said
    if (g_pw.tCover && !g_rm.tDark) g_rm.tDark = g_pw.tCover;
    char w[120]; snprintf(w, sizeof w, "%s", why); RmCover(0, "arena reached or not"); snprintf(g_rm.why, sizeof g_rm.why, "%s", w);
    g_rm.end = state; g_rm.tLift = GetTickCount(); if (!g_rm.tLift) g_rm.tLift = 1; g_rm.st = RM_LIFT;
}
static int RmSwitch(int world, const float* p) {  // the game's own world switch, in the running mission
    memset(&g_rm_row, 0, sizeof g_rm_row);
    g_rm_row.world = (uint8_t)world; memcpy(g_rm_row.p, p, sizeof g_rm_row.p); g_rm_row.start = XwReturnStart((uint8_t)world, p, 0);
    strcpy(g_rm_row.id, "RUN"); snprintf(g_rm_row.name, sizeof g_rm_row.name, "%s", g_rm.p.name);
    if (!g_rm_row.start) { snprintf(g_rm.why, sizeof g_rm.why, "no start point known on that map"); return 0; }
    if (KgStripsWorld(world, as_kg_worlds)) KeepGearBegin((uint32_t)g_sa_mission, world);
    g_rm.landed = 0; g_rm.tPh = GetTickCount();
    if (XwStart(&g_rm_row, 1)) { InterlockedExchange(&g_rm_moved, 1); InterlockedExchange(&g_rm_away, 1); return 1; }
    snprintf(g_rm.why, sizeof g_rm.why, "the map did not open");
    return 0;
}
static void RmLanded(void) { g_rm.landed = 1; }  // XwTick: the stage of the new world is ready
static void RmHome(const char* why) {  // nobody can stand there: back to the old map, once
    char w[120]; snprintf(w, sizeof w, "%s", why);
    if (!g_rm.home && RmSwitch(g_rm.fromWorld, g_rm.from)) { g_rm.home = 1; RmCover(1, "back to the old map"); g_rm.st = RM_SWITCH; snprintf(g_rm.why, sizeof g_rm.why, "%s", w); Log("ARENA: %s: back to world 0x%02X", w, g_rm.fromWorld); return; }
    RmDone(N3MOVE_LOST, w);
}
static void RmTickAsk(uint32_t now) {
    const char* why = 0;
    if (!g_pw.st) { g_pw.floor = 0; g_pw.tCover = 0; }  // what the last change left behind
    if (g_rm.p.world == CurWorld()) {
        const int in = g_ra.want && g_ra.isIn && RmSame(&g_ra.p, &g_rm.p);
        g_rm.in = in; g_rm.ahead = g_ra.want && g_ra.on && RmSame(&g_ra.p, &g_rm.p) ? now - g_ra.tOn : 0; g_rm.aThere = g_ra.n.there; g_rm.aNear = g_ra.n.near_;
        if (PwStart("RUN", g_rm.p.pos, in ? AH_CUT : AH_NOLOAD, &why)) { if (!in && g_ah_hook == 1) AhPoint(g_rm.p.pos); InterlockedExchange(&g_rm_moved, 1); g_rm.st = RM_SWAP; return; }
        if (now - g_rm.t0 > RM_ASK_MAX) RmDone(N3MOVE_STAYED, why);
        return;
    }
    const uint8_t* gs = GameState();
    if (g_xw.active || g_xr.active || g_pw.st || !PlayerChar() || !gs || gs[2] || gs[3] || gs[4] || StageState() != 5 || N3PlayerRides(N3PlayerNow()) == 1) {
        if (now - g_rm.t0 > RM_ASK_MAX) RmDone(N3MOVE_STAYED, "no moment for it");
        return;
    }
    g_rm.fromWorld = CurWorld(); PlayerPos(g_rm.from); g_rm.from[3] = N3PlayerYaw(N3PlayerNow());
    RmCover(1, "the next map"); g_rm.tPh = now; g_rm.st = RM_DARK;
}
static void RmTickSwitch(uint32_t now) {
    const uint8_t* gs = GameState();
    const int want = g_rm.home ? g_rm.fromWorld : g_rm.p.world, waits = g_xw.active || g_xr.active;
    if (g_rm.landed && gs && !gs[2] && PlayerChar()) {  // the cover stays up until his feet are on the floor
        PwLandAt("RUN", g_rm.home ? g_rm.from : g_rm.p.pos); g_rm.st = RM_LAND; return;
    }
    if ((g_rm.landed || waits) && now - g_rm.tPh < RM_SWITCH_MAX) return;
    if (waits) XwAbort("the run's map did not come");  // its own limit is a minute; this one is for a switch that never says anything
    if (CurWorld() == g_rm.fromWorld && PlayerChar()) RmDone(N3MOVE_STAYED, "that map did not load");
    else if (CurWorld() == want) RmDone(N3MOVE_LOST, "that map did not finish loading");
    else RmHome("that map did not load");
}
static void RmTick1(int allowed) {
    const uint32_t now = GetTickCount();
    if (g_rm.st == RM_OFF) { RmAheadTick(now); return; }
    if (!allowed) { if (g_pw.st) PwEnd("the run is over"); RmDone(N3MOVE_LOST, "the run is over"); return; }
    switch (g_rm.st) {
    case RM_ASK: RmTickAsk(now); break;
    case RM_SWAP:
        if (PwDark() > RM_LS_MS) RmCover(1, "the arena is still loading");
        if (g_pw.st) break;
        if (g_pw_res == PW_LOST) RmDone(N3MOVE_LOST, "no floor there in time"); else RmLift(g_pw_res == PW_THERE ? N3MOVE_THERE : N3MOVE_STAYED, g_pw_res == PW_THERE ? "" : "no floor there in time");
        break;
    case RM_DARK:
        if (g_cfg_fade && g_fd_ok && FdAlpha() < 255 && now - g_rm.tPh < (uint32_t)g_cfg_fade_out + 400u) break;
        if (RmSwitch(g_rm.p.world, g_rm.p.pos)) g_rm.st = RM_SWITCH; else { char w[120]; snprintf(w, sizeof w, "%s", g_rm.why); RmDone(N3MOVE_STAYED, w); }
        break;
    case RM_SWITCH: RmTickSwitch(now); break;
    case RM_LAND:
        if (g_pw.st) break;
        if (g_pw_res == PW_THERE) { char w[120]; snprintf(w, sizeof w, "%s", g_rm.home ? g_rm.why : ""); RmLift(g_rm.home ? N3MOVE_STAYED : N3MOVE_THERE, w); } else RmHome("no floor there in time");
        break;
    case RM_LIFT:
        if (g_cfg_fade && g_fd_ok && FdAlpha() > 0 && now - g_rm.tLift < RM_LIFT_MS) break;
        { char w[120]; snprintf(w, sizeof w, "%s", g_rm.why); const float cam = PcFar(); Log("ARENA: '%s': the cover is gone, +%lu ms, the camera is %.1f m from the player", g_rm.p.name, (unsigned long)(now - g_rm.tLift), cam < 0.0f ? -1.0f : cam / 100.0f); RmDone(g_rm.end, w); }
        break;
    default: break;
    }
}
static void RmTick(int allowed) {
    if (g_rm.st == RM_OFF && !g_ra.want && !g_ra.on) return;
    AcquireSRWLockExclusive(&g_rm_mx);
    __try { RmTick1(allowed); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("ARENA tick exception %08lX", GetExceptionCode()); g_rm.cover = 1; g_pw.st = PW_OFF; g_pw.floor = 0; RmDone(N3MOVE_LOST, "the change of arena raised an exception"); }
    ReleaseSRWLockExclusive(&g_rm_mx);
}

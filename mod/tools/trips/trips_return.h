// trips_return.h - return home ('Return to where I was') and 'Leave arena' (C1b). MOVED from Training (lines cited are the pre-move files):
// training_entry_cover.h:14-17 (the Return loading screen), training_crossworld.h:90-95 + :109-117 (g_home / g_homeKeep / g_rh, HomeCapture),
// training_pipes.h:114-210 (RhDone, RhStart, RhWorldTrip, RhTick, ReturnHome, LeaveTick, LeaveArena). Training's old names forward here
// (training/trips_access.h). Training's session pieces are host hooks (each edit marked "host edit"; defaults below for Training off).
// Stays in Training: the [Record] screen recorder (RecStart, host Record), Nioh3Training_ReturnInfo (its session bits; state() asks it).
#pragma once
#include "../../common/boss_mode_end.h"  // BossModeEndSteps (moved out of Training's BossModeEnd)

// ---- the cross-world path a return uses is the tool's own since C2 (trips_xworld.h, below in trips.c); Training called it through dr_access.h
static void XwCancel(const char* why); static uint32_t XwReturnStart(uint8_t world, const float* pos, uint32_t fallback);
static int EvSnap(uint32_t* ids); static void XsStart(const char* tag, int target);
static void DrCancel(const char* why) { XwCancel(why); }
static uint32_t DrReturnStart(uint8_t world, const float* pos, uint32_t fallback) { return XwReturnStart(world, pos, fallback); }
static int DrEvSnap(uint32_t* ids) { return EvSnap(ids); }
static void DrStreamStart(const char* tag, int target) { XsStart(tag, target); }

// ---- Training's session pieces (host hooks) and their defaults: with Training off the trip session is the tool's own (its swapped-in boss,
// a Boss Rush run between travel and flow_end)
static int TpOwnBossDead(void);  // trips_svc.h
static int Session(int what) {
    if (TH(Session)) return g_th.Session(what);
    switch (what) {
        case N3TRIPS_SESSION_ACTIVE: case N3TRIPS_SESSION_ARENA: return g_tp_boss != 0 || (g_ar.active && !g_ar.noBoss);
        case N3TRIPS_SESSION_WON: return TpOwnBossDead();
        case N3TRIPS_SESSION_HAS_START: return g_tp_trace.on || g_tp_boss != 0;  // a Boss Rush run keeps the spot it started from
        case N3TRIPS_SESSION_RUSH: return g_tp_trace.on && g_tp_boss != 0;
        default: return 0;
    }
}
static void Record(const char* why) { if (TH(Record)) g_th.Record(why); }
static void FreezeRelease(void) { if (TH(FreezeRelease)) g_th.FreezeRelease(); }
static void ReturnStop(const char* why) { if (TH(ReturnStop)) g_th.ReturnStop(why); else DespawnAll(why); }  // Training off: the tool's own boss
static void BossModeEnd(const char* why) {
    if (TH(BossModeEnd)) { g_th.BossModeEnd(why); return; }
    uint64_t cm = CharMgr(); if (!cm) return;
    BossModeEndSteps(cm);
    Log("BBM END (%s): BossBattleModeEnd steps done", why);
}
static void ArenaEnd(const char* why) { if (TH(ArenaEnd)) g_th.ArenaEnd(why); else BossModeEnd(why); }

// ---- training_entry_cover.h:14-17
// #8902/#9133 Return to where I was shows the Boss Rematch loading screen look (the overlay service's load_screen) with the title 'Return'
// instead of a plain black screen. [Return] LoadScreen = 1 (default), 0 = black only. No overlay service = black only.
static int g_cfg_rh_ls = 1, g_rh_ls_on;  // host edit: p_osdLoad is the cover's own binding (trips_cover.h)
static int g_rh_quiet;  // 2.0.16-test6: this return shows no 'Return' loading screen (Boss Rush defeat: its 'Defeated' card shows on black); RhDone clears it
static void RhLoadScreen(int on) { if (on && g_rh_quiet) { Log("RETURN loading screen skipped (Boss Rush defeat: the 'Defeated' card shows on black)"); return; }
    if (!p_osdLoad || !g_cfg_rh_ls || on == g_rh_ls_on) return; g_rh_ls_on = on; int r = p_osdLoad(on, "Return", "Returning to where you were..."); Log("RETURN loading screen %s (overlay %s)", on ? "on" : "off", r ? "drawing" : "menu off: black only"); }
// ---- training_crossworld.h:90-95
// 'Return to where I was' (Boss Rematch menu). g_home = where the player stood before the first Fight now of this arena session (world, spot,
// running mission / journey / mode); chained Fight nows keep it, a Fight now with no arena session running (or after a mission change) takes a new one.
static N3TripHome g_home;  // host edit: the struct is N3TripHome (shared/abi/trips_host_abi.h), same fields
// home-mission-1790: after a WarpOtherWorld Return the mission state reads mission 0 (the trip starts a mission-less journey), so the next HomeCapture stored 'mission 0x0' and RhTick's "mission changed" guard (g_home.mission && ...) was skipped. g_homeKeep remembers the mission a Return went back to; HomeCapture reuses it while the state still reads 0 in that world.
static N3TripHomeKeep g_homeKeep;  // host edit: N3TripHomeKeep, same fields
static N3TripReturn g_rh;  // host edit: N3TripReturn, same fields. RhTick: 1 cancel a running swap, 2 move, 3 cross-world trip, 4 settle + fade in
// ---- training_crossworld.h:109-117
static void HomeCapture(int world, const float* pos, const char* why) {
    Record(why);  // host edit: RecStart(why) (Training's [Record] recorder)
    uint32_t mis = 0, mode = 0; uint8_t jr = 0; if (world < 0 || !MsRead(&mis, &jr, &mode)) return;
    HsRemember();
    if (mis) g_homeKeep.valid = 0;
    else if (g_homeKeep.valid && g_homeKeep.world == (uint8_t)world) { Log("RETURN home: mission state reads 0 after a world trip, keeping mission 0x%X journey %u mode %u", g_homeKeep.mission, g_homeKeep.journey, g_homeKeep.mode); mis = g_homeKeep.mission; jr = g_homeKeep.journey; mode = g_homeKeep.mode; }
    if (g_home.valid && Session(N3TRIPS_SESSION_HAS_START) && mis == g_home.mission) return;  // still in the session that started there (host edit: g_tr.active && g_tr.hasStart)
    g_home.valid = 1; g_home.world = (uint8_t)world; g_home.journey = jr; g_home.mode = mode; g_home.mission = mis; g_home.start = *(uint32_t*)(B + Grva(0x45BC42C)); memcpy(g_home.pos, pos, sizeof g_home.pos);
    Log("RETURN home stored (%s): world 0x%02X %.0f %.0f %.0f yaw %.1f, mission 0x%X journey %u mode %u", why, world, pos[0], pos[1], pos[2], pos[3], mis, jr, mode);
}
// ---- training_pipes.h:114-210
// 'Return to where I was' (Boss Rematch menu): ends the arena session (boss, boss mode, BGM, bar, NoDeath) and puts the player back at g_home, after a kill,
// with no boss or mid-swap. A running cross-world swap / prewarm is cancelled through the abort path (XwCancel -> XwCancelTick WarpOtherWorld back
// -> XrTick puts the player on the spot), aimed at g_home; another world without a swap running uses the same WarpOtherWorld trip; the same world is a plain warp.
// Fade to black around it like Fight now. Game thread (pump); the export only queues.
static int g_rh_moved;  // this return put the player back: 1 = on the spot in the same world, 2 = by the trip to the home world, once it is there
static void RhDone(const char* why) { g_rh_quiet = 0; KeepGearReturned(g_rh_moved == 1 || (g_rh_moved == 2 && !g_xr.active && CurWorld() == g_xr.world), why); g_rh_moved = 0; Log("RETURN done (%s) +%lu ms", why, GetTickCount() - g_rh.t0); g_rh.active = 0; g_rh.phase = 0; RhLoadScreen(0); FadeWant(0, "return to where I was"); }  // host edit: g_kg.mission = 0 -> KeepGearReturned (a return that gives up leaves the gear protected)
static inline __attribute__((always_inline, nodebug)) void RhStart(const DWORD now) {
    g_rh_moved = 0; g_rh.active = 1; g_rh.phase = 1; g_rh.t0 = g_rh.tPh = now; g_rh.tStable = 0; g_rh.arena = Session(N3TRIPS_SESSION_ARENA);  // phase 1 ends the session, so remember an arena session here (host edit: g_tr.active && g_tr.arena)
    Log("RETURN requested (Boss Rematch menu, #6779): home world 0x%02X %.0f %.0f %.0f mission 0x%X; now world 0x%02X, swap %d (claimed %d), switch pending %d, session %d (round %d, beaten boss %d)",
        g_home.world, g_home.pos[0], g_home.pos[1], g_home.pos[2], g_home.mission, CurWorld(), g_xw.active, g_xw.claimed, g_fd.pend, Session(N3TRIPS_SESSION_ACTIVE), Session(N3TRIPS_SESSION_ROUND), Session(N3TRIPS_SESSION_WON));  // host edit: g_tr.active, g_tr.round, g_tr.tWin != 0
    g_fd.pend = 0; g_fd.phase = 0;  // a same-world switch still waiting for black is dropped
    FreezeRelease();  // host edit: #9920 the F9 debug freeze, #13274 the menu pause, #22589 the Practice freeze never hold a return (Training's three lines)
    if (g_xr.active) { Log("RETURN: an older return put-back (watch %d) dropped for this return", g_xr.watch); g_xr.active = 0; }
    if (g_xw.active) {
        g_xw.oWorld = g_home.world; g_xw.oJourney = g_home.journey; g_xw.oMode = g_home.mode; g_xw.oStart = g_home.start; memcpy(g_xw.oPos, g_home.pos, sizeof g_xw.oPos);
        g_xw.claimed = 0; g_xw.cancel = 0; DrCancel("Return to where I was");
    }
    if (g_home.valid) { FadeWant(1, "return to where I was"); RhLoadScreen(1); }
}
static inline __attribute__((always_inline)) void RhWorldTrip(const DWORD now) {
    uint64_t mm = 0, ms = 0; if (!GrRd64(Grva(0x47514D0), &mm) || !mm || !Rd64(mm + 8, &ms) || !ms) { Log("RETURN: mission state unreadable, world 0x%02X not left", CurWorld()); RhDone("mission state unreadable"); return; }
    __attribute__((aligned(16))) uint8_t prm[32] = {0};
    ((void (*)(void*))GrFn(0x1BF7D68))(prm); prm[7] = 0; prm[0xA] = 0; prm[0xE] = 1;  // as XwCancelTick
    ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x3B28FC))(2, 0, 0);
    memset(&g_xr, 0, sizeof g_xr); g_xr.world = g_home.world; g_xr.start = DrReturnStart(g_home.world, g_home.pos, g_home.start); g_xr.t0 = now; memcpy(g_xr.pos, g_home.pos, sizeof g_xr.pos); g_xr.active = 1; { int ne = DrEvSnap(g_xr.ev); if (ne) Log("RETURN: %d event scene(s) running before the world trip (cleared if they hold the load)", ne); }
    Log("RETURN: world 0x%02X -> home world 0x%02X start %u (WarpOtherWorld), put back on the spot once its cells are loaded", CurWorld(), g_home.world, g_xr.start);
    g_ps_row = 0; DrStreamStart("RETURN", g_home.world); g_xs.maxMs = 180000;  // xworld-return-1790: same streaming relief as Fight now (area-objects gate, cell cap); without it the home world needs minutes (load flag stays set)
    HsAsked(g_xr.start);
    ((void (*)(uint8_t, uint8_t, uint32_t, uint32_t, void*))GrFn(0x22399B8))(g_xr.world, g_home.journey, g_xr.start, g_home.mode, prm);
    g_rh.phase = 3; g_rh_moved = 2;
}
static void RhTick(void) {
    DWORD now = GetTickCount();
    if (InterlockedExchange(&g_rh.want, 0) && !g_rh.active) {
        RhStart(now);
    }
    if (!g_rh.active) return;
    if (now - g_rh.t0 > (g_rh.phase == 3 ? 200000u : 90000u)) { Log("RETURN: not finished after 90 s (phase %d), giving up", g_rh.phase); RhDone("timeout"); return; }
    if (g_rh.phase == 1) {
        if (g_xw.active) return;  // XwCancelTick: waits for the request to land, then sends the player back (g_xr)
        ReturnStop("return to where I was"); g_ar.active = 0;  // host edit: TrainStop + g_sp / g_vf / g_en (Training's session); g_ar is the tool's
        if (g_xr.active) { g_rh.phase = 3; g_rh_moved = 2; g_home.valid = 0; return; }
        g_rh.phase = 2; g_rh.tPh = now;
    }
    if (g_rh.phase == 2) {
        const uint8_t* st = GameState();
        if (!g_home.valid) { Log("RETURN: no stored spot (no Fight now since the game started / last return): session ended, player not moved"); RhDone("nothing stored"); return; }
        if (!st || st[2] || !PlayerChar() || StageState() != 5) return;
        if (FdAlpha() < 255 && now - g_rh.tPh < (DWORD)g_cfg_fade_out + 400) return;  // black first (or the ramp + 400 ms when the overlay cannot draw)
        { uint64_t cm = CharMgr(), c0 = 0; if (cm && Rd64(cm, &c0) && c0 && *(uint8_t*)(c0 + (TrIsDlc2() ? 0x26C2u : 0x26AAu))) BossModeEnd("return to where I was: boss mode still on"); }
        uint32_t mis = 0, mode = 0; uint8_t jr = 0;
        // xworld-return-1790: inside a cross-world Fight now arena (no mission load) the mission reads 0: that is the arena, not a mission exit
        if (g_home.mission && MsRead(&mis, &jr, &mode) && mis != g_home.mission && !(mis == 0 && g_rh.arena && CurWorld() != g_home.world)) { Log("RETURN: the mission changed 0x%X -> 0x%X since Fight now: not moved (the game's own mission exit applies)", g_home.mission, mis); g_home.valid = 0; RhDone("mission changed"); return; }
        if (g_home.mission && CurWorld() != g_home.world) { g_homeKeep.valid = 1; g_homeKeep.world = g_home.world; g_homeKeep.journey = g_home.journey; g_homeKeep.mode = g_home.mode; g_homeKeep.mission = g_home.mission; }
        g_home.valid = 0;
        if (CurWorld() == g_home.world) {
            int w = PcWarp(g_home.pos[0], g_home.pos[1], g_home.pos[2], g_home.pos[3]);
            Log("RETURN: same world 0x%02X, player put back at %.0f %.0f %.0f -> %d", g_home.world, g_home.pos[0], g_home.pos[1], g_home.pos[2], w);
            g_rh_moved = w > 0; g_rh.phase = 4; g_rh.tPh = now; return;
        }
        RhWorldTrip(now); return;
    }
    if (g_rh.phase == 3) {
        if (g_xr.active && now - g_rh.tPh < 190000u) return;  // xworld-return-1790: keep black until the home world is in and the player is put back (was lifted at 60 s into a still-loading world)
        if (g_xr.active) Log("RETURN: position fix still pending after 60 s of game time: loading screen lifted, the put-back watch keeps running");
        g_rh.phase = 4; g_rh.tPh = now;
    }
    if (g_rh.phase == 4) {  // hold black until the spot has settled (as the Fight now fade), at most 15 s
        if (now - g_rh.tPh > 15000) { RhDone("settle 15 s cap"); return; }
        if (!FadeSettled()) { g_rh.tStable = 0; return; }
        if (!g_rh.tStable) g_rh.tStable = now;
        if (now - g_rh.tStable >= (DWORD)g_cfg_fade_stable) RhDone("back where the player was");
    }
}
// 1 = queued, 2 = no stored spot: only the running session / swap is ended, 0 = nothing to do (no spot, no session, no swap), -1 = a return is already running
static int SvCancel(const char* why);  // trips_saves.h
static int RnOn(void); static int SgLeaveAsk(void);  // trips_scroll_game.h: from an empty scroll arena the way home is the game's own return
static int TpReturnHome(void) {  // host edit: was N3T_API int Nioh3Training_ReturnHome
    if (RnOn()) return SgLeaveAsk() ? 1 : -1;  // a run: its one way out is the title
    if (SvCancel("Return")) return 2;  // it had not started yet: he is where he was
    if (g_rh.active || g_rh.want) return -1;
    if (SgLeaveAsk()) return 1;
    if (!g_home.valid && !Session(N3TRIPS_SESSION_ACTIVE) && !g_xw.active && !g_fd.pend) return 0;  // host edit: g_tr.active
    int had = g_home.valid; InterlockedExchange(&g_rh.want, 1); return had ? 1 : 2;
}
// a save made inside a Fight-now arena reloads the player IN the arena with no mission (mission 0, open world) and the native area script
// starts BossBattleMode with no boss: no exit, no fast travel, no return record. 'Leave arena': on the game thread end any arena session, end the native
// boss mode (BossBattleModeEnd steps, as 'bbmend') so the map fast travel / shrine works again, and run 'Return to where I was' if a spot is stored.
// 1 = queued, -1 = already queued.
static volatile LONG g_leave;
static void LeaveTick(void) {
    if (!InterlockedExchange(&g_leave, 0)) return;
    const uint32_t bbmOff = TrIsDlc2() ? 0x26C2u : 0x26AAu;
    uint64_t cm = CharMgr(), c0 = 0; int bbm = cm && Rd64(cm, &c0) && c0 && *(uint8_t*)(c0 + bbmOff);
    uint32_t mis = 0, mode = 0; uint8_t jr = 0; MsRead(&mis, &jr, &mode);
    Log("LEAVE ARENA requested: mission 0x%X world 0x%02X, native boss mode %d, session %d, stored spot %d", mis, CurWorld(), bbm, Session(N3TRIPS_SESSION_ACTIVE), g_home.valid);  // host edit: g_tr.active
    ReturnStop("leave arena"); g_ar.active = 0;  // host edit: TrainStop + g_sp / g_vf / g_en (Training's session); g_ar is the tool's
    ArenaEnd("leave arena");  // host edit: BgmEnd(); BossModeEnd("leave arena"); g_bm.active = 0; FakeGaugeHide("leave arena"); (Training off: the native BossBattleModeEnd steps)
    if (g_home.valid && !g_rh.active) InterlockedExchange(&g_rh.want, 1);
    c0 = 0; Log("LEAVE ARENA done: native boss mode now %d; %s", cm && Rd64(cm, &c0) && c0 ? *(uint8_t*)(c0 + bbmOff) : -1, g_home.valid ? "returning to the stored spot" : "no stored spot: use the map / a shrine to travel");
}
static int TpLeaveArena(void) { return RnOn() ? (SgLeaveAsk() ? 1 : -1) : SvCancel("Leave arena") || SgLeaveAsk() ? 1 : InterlockedExchange(&g_leave, 1) ? -1 : 1; }  // host edit: was N3T_API int Nioh3Training_LeaveArena

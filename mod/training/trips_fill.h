// trips_fill.h - Training's host table for the Arena Trip tool (shared/abi/trips_host_abi.h N3TripsHost) and TpPublish. Included from
// training.c after every Training object the host entries name exist (before training_pump.h, which calls TpPublish first thing).
static volatile LONG g_tp_lock, g_tp_ready;
static int TpHostSessionArena(void) { return g_tr.active && g_tr.arena; }
static void TpHostOwnerMissing(uint32_t owner) { DumpOwnerState("arena-no-owner"); g_dump_pending = 1; g_dump_owner = owner; }
static void TpHostSpawn(float* b, uint32_t owner, uint32_t now, uint32_t dt) { ArenaSpawn(b, owner, now, dt); }
static void TpHostDespawnAll(const char* why) { BgmStop(why); for (int i = 0; i < g_nsp; ++i) if (g_sp_actor[i]) Despawn(i); }  // one swapped-in boss at a time
static void TpHostOnWarp(uint32_t now) { RpNoteWarp(now); }
static void TpHostTrace(int phase, const char* text) { RushTrace(phase, "%s", text); }
static int TpHostFellPose(float* pp) { if (!(g_native_fallback && g_en.fell && g_en.safeOk)) return 0; memcpy(pp, g_en.safe, 4 * sizeof(float)); return 1; }
static const char* TpHostSummonName(uint32_t chr) { for (int i = 0; i < g_nsum; ++i) if (g_sum[i].chr == chr) return g_sum[i].name; return 0; }
static void TpHostRosterAdd(uint32_t chr, const char* id, const char* name) {
    for (int i = 0; i < g_nsum; ++i) if (g_sum[i].chr == chr) return;
    if (g_nsum >= MAXROWS) return;
    g_sum[g_nsum].mission = 0; g_sum[g_nsum].chr = chr; snprintf(g_sum[g_nsum].id, sizeof g_sum[0].id, "%s", id); snprintf(g_sum[g_nsum].name, sizeof g_sum[0].name, "%s", name); ++g_nsum; ++g_nroster;
}
static int TpHostSumCount(int roster) { return roster ? g_nroster : g_nsum; }
// ---- host version 2 (C1 slice 2): the Training reads inside the moved cover core and Boss Rush's trips
static int TpHostEntryCoverHeld(void) { return g_entryCover.active && g_entryCover.covered; }
static int TpHostEntryCoverTick(void) { if (!g_entryCover.active) return 0; EntryCoverTick(); return 1; }
static int TpHostScrollTitle(char* t, int tn, char* st, int sn) {  // #78735: a Picture Scroll trip keeps its own title
    if (!g_entry_scroll) return 0;
    if (t && tn > 0) snprintf(t, (size_t)tn, "Loading Picture Scroll");
    if (st && sn > 0) snprintf(st, (size_t)sn, "%s", g_entry_scroll_name);
    return 1;
}
static int TpHostNativeEntryRow(const ArenaRow* r) { return g_en.confirmed && g_en.row == r; }
static int TpHostSpawnBusy(void) { return g_sp.active || g_vf.respawnAt; }
static int TpHostTraceOn(void) { return g_rf.traceOn; }
static int TpHostCoverStep(int on) { RushCoverStep(&g_rf.traceCovers, on); return g_rf.traceCovers.covers; }
static void* TpHostSmWnd(void) { return 0; }  // tools batch B: the Style Meter is its own DLL (click-through window, skipped by WS_EX_TRANSPARENT)
static void TpHostEntryAbort(void) { g_en.active = 0; }
static void TpHostRushSessionNext(int on) { g_rf.sessionNext = on; }
static int TpHostRosterMulti(const ArenaRow* r) { return r && FallbackRosterFind(r->id) != 0; }
static void TpHostTripReset(void) { memset(&g_fb, 0, sizeof g_fb); memset(&g_np, 0, sizeof g_np); }
static void TpHostStopSession(const char* why) { if (g_tr.active) TrainStop(why); }
static void TpHostClearPicks(void) { g_practice_next = 0; g_arena_only_next = 0; g_practice_arena_mission = 0; }
static void TpHostSetPick(ArenaRow* r) { g_pick = r; }
static void TpHostPreload(uint32_t mission) { (void)mission; if (g_cfg_enable && g_cfg_preload) PreloadNearby("PRELOAD (menu opened)"); }
static int TpHostFightNowApi(uint32_t mission, int arenaOnly) { Nioh3Training_SetArenaOnlyNext(arenaOnly ? 1 : 0); return Nioh3Training_FightNow(mission); }  // as Boss Matches' ExecDirect: every pick sets it
static int TpHostCounter(int id) { return id == N3TRIPS_CN_SESSIONS ? (int)g_rf.sessions : id == N3TRIPS_CN_LOSSES ? (int)g_rf.losses : -1; }
// ---- host version 3 (C1b): Training's session pieces inside the moved return home / leave arena
static int TpHostSession(int what) {
    switch (what) {
        case N3TRIPS_SESSION_ACTIVE: return g_tr.active;
        case N3TRIPS_SESSION_ARENA: return g_tr.active && g_tr.arena;
        case N3TRIPS_SESSION_ROUND: return g_tr.round;
        case N3TRIPS_SESSION_WON: return g_tr.tWin != 0;
        case N3TRIPS_SESSION_HAS_START: return g_tr.active && g_tr.hasStart;
        case N3TRIPS_SESSION_RUSH: return g_tr.active && g_rf.session;
        case N3TRIPS_SESSION_PRACTICE: return g_tr.active && g_tr.practice;
        default: return 0;
    }
}
static void TpHostFreezeRelease(void) {  // training_pipes.h RhStart (pre-C1b), verbatim
    // #9920: a Return picked while the F9 freeze holds game time never runs the world switch (it ran only after F9 was released, 2 min later): release it first
    if (g_dbg_frozen) { DbgFreeze(0); Log("RETURN: F9 debug freeze released first (game time was stopped: time scale now %.3f)", DbgTimeScale()); }
    if (g_menu_frozen) MenuFreeze(0, "Return to where I was");  // user #13274: the menu pause never holds a return
    if (g_fz_hold) FzHoldSet(0, "Return to where I was");  // user #22589: the Practice freeze never holds a return
}
static void TpHostReturnStop(const char* why) { TrainStop(why); g_sp.active = 0; g_vf.active = 0; g_vf.respawnAt = 0; g_en.active = 0; }
static void TpHostArenaEnd(const char* why) { BgmEnd(); BossModeEnd(why); g_bm.active = 0; FakeGaugeHide(why); }
static int TpPublish(void) {
    if (g_tp_ready) return 1;
    if (InterlockedCompareExchange(&g_tp_lock, 1, 0) != 0) return g_tp_ready;
    int ok = 0;
    const N3TripsHostApi* ha = TripsHostApi();
    const N3TripsView* v = ha ? ha->view() : 0;
    if (v && v->size >= offsetof(N3TripsView, KeepGear) + sizeof(void*) && v->ar && v->rows && v->nrows && v->fd && v->el && v->home && v->rh) {
        // values Training's ini loader wrote before the tool was found
        *v->cfg_fade_areawait_x = g_tpd_areawait_x; *v->cfg_coverrel = g_tpd_coverrel; *v->cfg_lsend = g_tpd_lsend; *v->cfg_ownwait = g_tpd_ownwait;
        *v->cfg_ownact = g_tpd_ownact; *v->cfg_bossdist = g_tpd_bossdist; *v->cfg_anchor = g_tpd_anchor; *v->cfg_autoarena = g_tpd_autoarena;
        g_tp_ar = v->ar; g_tp_rows = v->rows; g_tp_nrows = v->nrows;
        g_tp_areawait_x = v->cfg_fade_areawait_x; g_tp_coverrel = v->cfg_coverrel; g_tp_lsend = v->cfg_lsend; g_tp_ownwait = v->cfg_ownwait;
        g_tp_ownact = v->cfg_ownact; g_tp_bossdist = v->cfg_bossdist; g_tp_anchor = v->cfg_anchor; g_tp_autoarena = v->cfg_autoarena;
        g_tp_arena_placement = v->arena_placement; g_tp_ar_bgm = v->ar_bgm;
        *v->cfg_fade = g_tpd_fade; *v->cfg_fade_out = g_tpd_fade_out; *v->cfg_fade_in = g_tpd_fade_in; *v->cfg_fade_min = g_tpd_fade_min;
        *v->cfg_fade_stable = g_tpd_fade_stable; *v->cfg_fade_max = g_tpd_fade_max; *v->cfg_fade_areawait = g_tpd_fade_areawait;
        *v->cfg_fade_pwait = g_tpd_fade_pwait; *v->cfg_entry_ls = g_tpd_entry_ls;
        g_tp_fd = v->fd; g_tp_el = v->el; g_tp_fd_ok = v->fd_ok; g_tp_fd_want = v->fd_want;
        g_tp_fade = v->cfg_fade; g_tp_fade_out = v->cfg_fade_out; g_tp_fade_in = v->cfg_fade_in; g_tp_fade_min = v->cfg_fade_min;
        g_tp_fade_stable = v->cfg_fade_stable; g_tp_fade_max = v->cfg_fade_max; g_tp_fade_areawait = v->cfg_fade_areawait;
        g_tp_fade_pwait = v->cfg_fade_pwait; g_tp_entry_ls = v->cfg_entry_ls;
        *v->cfg_rh_ls = g_tpd_cfg_rh_ls;
        g_tp_home = v->home; g_tp_homeKeep = v->homeKeep; g_tp_rh = v->rh; g_tp_rh_ls_on = v->rh_ls_on; g_tp_rh_quiet = v->rh_quiet; g_tp_cfg_rh_ls = v->cfg_rh_ls;
        if (v->size >= offsetof(N3TripsView, gate_cfg) + sizeof(void*) && v->gate_cfg) { *v->gate_cfg = g_tpd_gate; g_tp_gate = v->gate_cfg; }
        N3TripsHost h; memset(&h, 0, sizeof h);
        h.size = sizeof h; h.version = N3_TRIPS_HOST_VERSION;
        h.FindRow = FindRow; h.FallbackDedupe = FallbackDedupe; h.SessionArena = TpHostSessionArena; h.PickOwner = PickOwner;
        h.OwnerMissing = TpHostOwnerMissing; h.Spawn = TpHostSpawn; h.DespawnAll = TpHostDespawnAll; h.OnWarp = TpHostOnWarp; h.PoolAdd = PoolAdd;
        h.Trace = TpHostTrace; h.FellPose = TpHostFellPose;
        h.AttachArena = TrainAttachArena; h.InSp = InSp;
        h.cfg_teamfix = &g_cfg_teamfix; h.cfg_fn_arena = &g_cfg_fn_arena;
        h.AddSummonRow = AddSummonRow; h.SummonName = TpHostSummonName; h.RosterAdd = TpHostRosterAdd; h.SumCount = TpHostSumCount;
        // version 2 (h.FadeWant / h.EntryLs stay 0: the cover is the tool's, Training's names forward to it)
        h.EntryCoverHeld = TpHostEntryCoverHeld; h.EntryCoverTick = TpHostEntryCoverTick;
        h.ScrollTitle = TpHostScrollTitle; h.NativeEntryRow = TpHostNativeEntryRow; h.SpawnBusy = TpHostSpawnBusy;
        h.TraceOn = TpHostTraceOn; h.TraceBegin = RushTraceBegin; h.CoverStep = TpHostCoverStep; h.SmWnd = TpHostSmWnd; h.fd_wnd = (void**)&g_fd_wnd;
        h.FightNowImpl = FightNowImpl; h.EntryAbort = TpHostEntryAbort; h.RushSessionNext = TpHostRushSessionNext; h.Summon = Nioh3Training_Summon;
        h.RosterMulti = TpHostRosterMulti; h.TripReset = TpHostTripReset; /* h.WavesFightReset stays 0 */ h.StopSession = TpHostStopSession;
        h.FightResolved = FightResolved; h.DlcBlock = TrDlcBlockMission; h.ClearPicks = TpHostClearPicks; h.SetPick = TpHostSetPick;
        h.FightNowEntry = FightNowEntry; h.FightNowApi = TpHostFightNowApi; h.FlowEnd = RushFlowEndHost; h.Counter = TpHostCounter;
        h.ReturnInfo = Nioh3Training_ReturnInfo; h.cfg_enable = &g_cfg_enable;
        // version 3 (h.ReturnActive stays 0: the return home is the tool's own)
        h.Session = TpHostSession; h.Record = RecStart; h.FreezeRelease = TpHostFreezeRelease; h.ReturnStop = TpHostReturnStop;
        h.BossModeEnd = BossModeEnd; h.ArenaEnd = TpHostArenaEnd;  // h.ReturnDone stays 0: the trip state is the tool's
        // version 4 (C2): the native Fight now request is the tool's; Training's native entry owns the destination when it armed it
        // (XwBusy / XaoSkip / XwActive / XwClaimed / XEarly / AreaObjDetail / DrReady stay 0: the cross-world path is the tool's own)
        h.NativeEntryRoute = Nioh3Training_NativeEntryRoute; h.NativeEntryResult = Nioh3Training_NativeEntryResult;
        // version 5: the service's preload() runs Training's part (Nioh3Training_Preload's nearby boss models; the tool does the prewarm)
        h.Preload = TpHostPreload; h.PracticeNext = Nioh3Training_SetPracticeNext;
        h.ScrollCover = TrScrollCover;  // version 8: a Picture Scroll trip's loading screen (the service's scroll_cover)
        h.MissionExit = TpHostMissionExit; h.EndReady = TpHostEndReady; h.GateSpot = TpHostGateSpot;  // version 9: the Return object (training_gate.h)
        h.AgainClose = TrainAgainClose; h.AgainStart = TrainAgainStart;  // version 10: Fight again (training_session.h)
        ha->attach(&h);
        g_tv = v;
        InterlockedExchange(&g_tp_ready, 1);
        ok = 1;
        Log("Trips tool attached (view size %u): the arena place engine, the arena table, the trip cover, Boss Rush's trips and return home live there", v->size);
        if (g_tp_cover_want) { g_tp_cover_want = 0; v->CoverInit(); }  // the worker asked before the tool was found
    } else {
        static int logged; if (!logged++) Log("Trips tool not found yet (%s): in-place swaps refused until it is", ha ? "an older view" : "no trips service, or an older one");
    }
    if (!ok) InterlockedExchange(&g_tp_lock, 0);
    return ok;
}

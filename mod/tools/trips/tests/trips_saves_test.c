// trips_saves_test.c - the player's save during a mode of ours (trips_saves.h, trips_saves_calc.h): the rules, then the whole tool on the made-up game of
// trips_scroll_test.c. The game saves before the start, nothing is written on the way or inside, it saves once more at home, and every way out ends it.
// Exit 0 = PASS.
#define N3_SCROLL_GAME_ONLY
#include "trips_scroll_test.c"
#define SEC(s) ((uint32_t)((s) * 1000))
// ---- the rules
enum { AT_HOME = 0x11, W_HOME = 0xA0, TRIPM = 0x40, W_TRIP = 0xB1 };
static uint32_t g_t;
static int Run(SvHold* h, SvIn i, uint32_t ms, uint32_t* after) {  // the first event within ms, -1 = none
    for (uint32_t t = 0; t < ms; t += 50) { i.now = g_t += 50; const int e = SvStep(h, &i); if (e) { if (after) *after = t + 50; return e; } }
    return -1;
}
static SvIn In1(uint32_t mission, int world) { SvIn i; memset(&i, 0, sizeof i); i.player = 1; i.missionOk = 1; i.mission = mission; i.world = world; return i; }
static SvHold H(uint32_t from) { SvHold h; SvBegin(&h, SV_TRIP, from, W_HOME, TRIPM, W_TRIP, g_t); return h; }
static void SvRules(void) {
    uint32_t a = 0; g_t = 1000000; SvHold h; SvIn i;
    const SvIn home = In1(AT_HOME, W_HOME), in = In1(TRIPM, W_TRIP), world = In1(0, W_TRIP), story = In1(0x99, 0xC0), zero = In1(0, W_HOME);
    // the boss's own mission: for hours, through deaths; then home
    h = H(AT_HOME); i = home; i.busy = 1; CHECK(Run(&h, i, SEC(60), 0) == -1);
    i = in; CHECK(Run(&h, i, SEC(7200), 0) == -1); i.loading = 1; CHECK(Run(&h, i, SEC(60), 0) == -1); i = In1(AT_HOME, W_HOME); CHECK(Run(&h, i, 1000, 0) == -1); CHECK(Run(&h, in, SEC(60), 0) == -1);
    CHECK(Run(&h, home, SEC(10), &a) == SVE_BACK && a == SV_LEFT_MS);
    // travel into another world: no mission is named there; Return leads home, where none is named either
    h = H(AT_HOME); h.run = 1; CHECK(Run(&h, world, SEC(500), 0) == -1); h.run = 0; CHECK(Run(&h, world, SEC(36000), 0) == -1);  // the run is over, he still stands there: a save would open in the arena
    i = zero; i.busy = 1; CHECK(Run(&h, i, SEC(30), 0) == -1); h.returned = 1; CHECK(Run(&h, zero, SEC(9), &a) == SVE_BACK && a == SV_DONE_MS);
    // ... or he leaves it by the map: only once nothing of ours goes on, and not by a death in the fight
    h = H(AT_HOME); i = world; i.fight = 1; CHECK(Run(&h, i, SEC(9), 0) == -1); i.loading = 1; CHECK(Run(&h, i, SEC(9), 0) == -1); i.loading = 0; CHECK(Run(&h, i, SEC(9), 0) == -1); CHECK(Run(&h, world, SEC(90), 0) == -1);
    i = world; i.loading = 1; Run(&h, i, 1000, 0); CHECK(Run(&h, world, SEC(9), 0) == SVE_LEFT);
    h = H(AT_HOME); CHECK(Run(&h, world, SEC(9), 0) == -1 && Run(&h, story, SEC(9), &a) == SVE_LEFT && a == SV_LEFT_MS);  // a mission of his own
    // an arena in his own world: his own mission goes on there
    h = H(AT_HOME); i = home; i.fight = 1; i.home = 1; CHECK(Run(&h, i, SEC(3600), 0) == -1); i.fight = 0; CHECK(Run(&h, i, SEC(300), &a) == SVE_ENDED && a == SV_ENDED_MS);
    h = H(AT_HOME); i.fight = 1; Run(&h, i, 1000, 0); h.returned = 1; i.fight = 0; i.home = 0; CHECK(Run(&h, i, SEC(9), &a) == SVE_BACK && a == SV_DONE_MS);
    h = H(AT_HOME); h.run = 1; i = home; i.home = 1; CHECK(Run(&h, i, SEC(599), 0) == -1); CHECK(Run(&h, i, SEC(90), 0) == SVE_ENDED);  // a run that never says it is over
    h = H(AT_HOME); h.run = 1; for (int k = 0; k < 9; ++k) { i.fight = 0; CHECK(Run(&h, i, SEC(400), 0) == -1); i.fight = 1; CHECK(Run(&h, i, SEC(400), 0) == -1); }  // cards between the bosses
    h = H(TRIPM); h.mission = TRIPM; h.world = W_HOME; i = In1(TRIPM, W_HOME); CHECK(Run(&h, i, SEC(9), 0) == SVE_ENDED);  // the arena is in the very mission he is in, and nothing goes on
    // a pause or a stopped game is no time; a trip that never ends its switch does not hold for good
    h = H(AT_HOME); h.returned = 1; i = home; i.paused = 1; CHECK(Run(&h, i, SEC(600), 0) == -1); i.paused = 0; i.now = g_t += SEC(500); CHECK(SvStep(&h, &i) == SVE_NONE);
    h = H(AT_HOME); i = home; i.busy = 1; CHECK(Run(&h, i, SEC(890), 0) == -1 && Run(&h, i, SEC(60), 0) == SVE_ENDED); h = H(AT_HOME); i.busy = 0; i.other = 1; CHECK(Run(&h, i, SEC(5000), 0) == -1);  // a Boss Match or a scroll arena inside: as long as it takes
    h = H(AT_HOME); i = in; i.missionOk = 0; CHECK(Run(&h, i, SEC(59), 0) == -1 && Run(&h, i, SEC(9), 0) == SVE_BLIND);
    i.player = 0; h = H(AT_HOME); CHECK(Run(&h, i, SEC(3600), 0) == -1);  // the title is not found here
    // a trial in place
    SvBegin(&h, SV_PLACE, AT_HOME, W_HOME, 0, W_HOME, g_t); for (int k = 0; k < 100; ++k) { CHECK(Run(&h, home, SEC(4), 0) == -1); h.tLease = 0; } CHECK(Run(&h, home, SEC(9), &a) == SVE_LEASE && a == SV_LEASE_MS);
    for (int k = 0; k < 4; ++k) { SvBegin(&h, SV_PLACE, AT_HOME, W_HOME, 0, W_HOME, g_t); i = home; if (k == 0) i.away = 1; if (k == 1) i.mission = 5; if (k == 2) i.world = 3; if (k == 3) { i.loading = 1; CHECK(Run(&h, i, 1000, 0) == -1); i.loading = 0; } CHECK(Run(&h, i, 1000, &a) == SVE_AWAY && a == 50); }
    CHECK(SvDead(SV_DEAD_MS + 2, 1, 1, 0) && !SvDead(SV_DEAD_MS + 2, 1, 1, 1) && !SvDead(SV_DEAD_MS + 2, 1, 0, 0) && !SvDead(SV_DEAD_MS, 1, 1, 0));
}
// ---- the whole tool
enum { BOSS = 0x40, BOSS2 = 0x41, STORY = 0x42 };
static void SvAge(uint32_t ms) {
    g_svs.sw.t0 -= ms; g_svs.sw.tAsk -= ms; g_sw_w.last -= ms; g_sw_w.okAt -= ms; g_svs.h.tLast -= ms; g_svs.tLast -= ms; g_sv_beat -= ms; OLD(g_sv_title.tGone, ms); OLD(g_sv_title.tBlind, ms);
    g_sa.t0 -= ms; g_sa.tLast -= ms; g_sa.tWarp -= ms; OLD(g_sa.tOut, ms); g_sh.tArm -= ms; OLD(g_sh.tHome, ms); g_sw.t0 -= ms; g_sw.tAsk -= ms; g_tc.tArm -= ms; OLD(g_tc.tOther, ms);
}
static void Tk(void) { SgTick(); SvTick(); ScTick(); EntryLsTick(); TpStateUpdate(TpRunning()); }
static void Pass(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 250) { SvAge(250); Tk(); } }
static uint8_t* Stage(void) { return (uint8_t*)(uintptr_t)StageMgr(); }
static void Where(uint32_t mission, int world, int loading) { Stage()[0x500] = (uint8_t)world; Stage()[0x889] = 5; Now(0, loading, !loading, mission); }
static void Stale(void) { g_sw_w.okAt -= SW_FRESH_MS + 1000; }  // the last save is long ago
static int g_fights, g_entries, g_entryOk = 1, g_picks, g_session;
static int HSession(int w) { return w == N3TRIPS_SESSION_ACTIVE && g_session; } static int HYes(void) { return 1; } static void HPicks(void) { ++g_picks; }
static int HEntry(uint32_t m) { (void)m; ++g_entries; return g_entryOk; } static int HApi(uint32_t m, int a) { (void)m; (void)a; ++g_fights; return g_entryOk; }
static void Attach(void) { static N3TripsHost h; memset(&h, 0, sizeof h); h.size = sizeof h; h.version = N3_TRIPS_HOST_VERSION; h.Session = HSession; h.FightResolved = HYes; h.FightNowEntry = HEntry; h.FightNowApi = HApi; h.ClearPicks = HPicks; TpAttach(&h); }
static N3TripReq Rq(uint32_t mission, uint32_t flags, int mode) { N3TripReq r = Req(mission); r.flags = flags; r.mode = mode; snprintf(r.owner, sizeof r.owner, "%s", mode == N3TRIP_BOSS_RUSH ? "BossRush" : "Training"); return r; }
static void Reset(void) {
    memset(&g_tn, 0, sizeof g_tn); g_tn_host = 0; g_tp_state = 0; g_ar.active = 0; g_rf.travel = 0; g_home.valid = 0; g_session = 0; g_rf_ask.on = 0; g_gd_net.due = 0; g_autoMode = 0; g_entryOk = 1;
    Taken(); Where(HOME, W_HOME, 0); g_sv_go = 0; SvSet(SV_OFF); memset(&g_svs, 0, sizeof g_svs); Stale(); TcEnd("test");
}
static void Free(int autos) { CHECK(T->saves_state() == N3SAVES_ST_NONE && g_autos == autos && SaveNow() == 1); }
static int Lock(void) { const int n = g_restores; const int s = SaveNow(); return !s && Restore() == 0 && g_restores == n; }
// asked for, saved, started: kind 0 = its own mission (Boss Rush), 1 = travel, 2 = Training's in-place
static void Off(int kind) {
    const int a = g_autos, q = g_reqs, e = g_entries, f = g_fights, s = g_saves; Stale();
    N3TripReq r = Rq(BOSS, kind ? 0 : N3TRIP_F_NATIVE_ONLY, kind == 2 ? N3TRIP_TRAINING : N3TRIP_BOSS_RUSH);
    CHECK((kind == 1 ? T->travel(&r) : T->fight_now(&r)) == 1);
    CHECK(g_reqs == q && g_entries == e && g_fights == f && (T->state() & (N3TRIPS_ST_PENDING | N3TRIPS_ST_RUNNING)) == (N3TRIPS_ST_PENDING | N3TRIPS_ST_RUNNING) && !T->can_start(0, 0, 0));
    CHECK(!T->rush_fight(&r) && strstr(Why(), "already running") && (T->state() & N3TRIPS_ST_PENDING));  // a second one changes nothing
    Pass(1250); CHECK(g_autos == a + 1 && g_saves == s + 1 && T->saves_state() == N3SAVES_ST_SAVING); Pass(1500);
    CHECK(T->saves_state() == N3SAVES_ST_HELD && g_autos == a + 1 && g_reqs == q + (kind == 0) && g_entries == e + (kind == 1) && g_fights == f + (kind == 2));
    CHECK(Lock()); g_tn.active = 0; g_tp_state = TPS_ARRIVED; g_rf.travel = 0; Taken();
}
static void Trips(void) {
    static const int world[3] = {W_TRIP, W_TRIP, W_HOME}; static const uint32_t mission[3] = {BOSS, 0, HOME};
    for (int k = 0; k < 3; ++k) for (int way = 0; way < 6; ++way) {
        Attach(); Reset(); const int a = g_autos; Off(k); g_session = 1; g_home.valid = 1;
        Where(HOME, W_HOME, 1); Pass(500); CHECK(Lock()); Where(mission[k], world[k], 0); Pass(60000); CHECK(Lock());
        { N3TripReq r = Rq(BOSS, 0, N3TRIP_BOSS_RUSH); const int e = g_autos; if (k) { r.boss_mission = BOSS2; CHECK(T->travel(&r) == 1 && g_autos == e && T->saves_state() == N3SAVES_ST_HELD); g_rf.travel = 0; g_tp_state = 0; } }  // the next one inside waits for nothing
        if (way != 1) T->flow_end("Died");
        g_session = 0;
        if (way == 0) { Where(HOME, W_HOME, 1); Pass(1000); CHECK(Lock()); Where(HOME, W_HOME, 0); KeepGearReturned(1, "back"); Pass(4000); Pass(4000); Free(a + 2); }        // Return
        if (way == 1) { Where(STORY, 0xC0, 1); Pass(1000); Where(STORY, 0xC0, 0); Pass(8000); Free(a + 2); }                                                                  // a mission of his own; nobody said the run is over
        if (way == 2) { TpAttach(0); Where(HOME, W_HOME, 1); Pass(1000); Where(HOME, W_HOME, 0); Pass(8000); Free(a + 2); }                                                   // the mode is switched off in there; the game leads him home
        if (way == 3) { Now(0, 0, 0, mission[k]); Pass(2500); CHECK(T->saves_state() == N3SAVES_ST_NONE && g_autos == a + 1); Where(BOSS, W_TRIP, 0); Pass(9000); Free(a + 1); }  // the title, then a save in that very mission: the player's own
        if (way == 4) { *(uint64_t*)(B + 0x4759910) = 0; Now(0, 0, 0, mission[k]); for (int i = 0; i < 44; ++i) { OLD(g_sv_title.tGone, 250); OLD(g_sv_title.tBlind, 250); SvTitle(); } *(uint64_t*)(B + 0x4759910) = (uint64_t)(uintptr_t)g_game; Where(HOME, W_HOME, 0); Free(a + 1); }  // only the thread runs there
        if (way == 5) { g_sv_beat -= SV_DEAD_MS + 5000; CHECK(SaveNow() == 1); Tk(); CHECK(T->saves_state() == N3SAVES_ST_HOME); Pass(4000); Free(a + 2); }                       // our tick stopped
    }
    // the way home does not come: he stands there, and the save stays the one from before
    Attach(); Reset(); Off(1); Where(0, W_TRIP, 0); T->flow_end("Died"); KeepGearReturned(0, "timeout"); Pass(600000); CHECK(Lock()); Where(0, W_HOME, 0); Pass(8000); CHECK(T->saves_state() == N3SAVES_ST_NONE);
    // our own code fails again and again
    Reset(); Off(0); Where(BOSS, W_TRIP, 0); g_svs.faults = 0; { const HRESULT x = 0; (void)x; } { N3TripsHost keep = g_th; g_th.Session = (int (*)(int))(uintptr_t)8; for (int i = 0; i < 3; ++i) { CHECK(Lock()); SvTick(); } g_th = keep; } CHECK(T->saves_state() == N3SAVES_ST_NONE && SaveNow() == 1);
}
static void Refused2(void) {
    Attach(); Reset(); int a = g_autos, q = g_reqs, p = g_picks; N3TripReq r = Rq(BOSS, N3TRIP_F_NATIVE_ONLY, N3TRIP_BOSS_RUSH), t = Rq(BOSS, 0, N3TRIP_TRAINING);
    g_autoMode = 1; CHECK(T->fight_now(&r) == 1); Pass(16000); CHECK(g_autos == a + 3 && g_reqs == q && strstr(Why(), "could not save your progress first") && (T->state() & N3TRIPS_ST_REFUSED) && T->can_start(0, 0, 0)); Free(a + 3); CHECK(g_picks == p + 1);
    Reset(); a = g_autos; g_saveErr = 5; CHECK(T->fight_now(&r) == 1); Pass(16000); CHECK(g_reqs == q && strstr(Why(), "could not save")); g_saveErr = 0; Free(a + 3);
    Reset(); a = g_autos; g_entryOk = 0; g_reqMode = 1; CHECK(T->fight_now(&t) == 1); Pass(3000); CHECK((T->state() & N3TRIPS_ST_REFUSED) && strstr(Why(), "not queued")); Free(a + 1); g_reqMode = 0;  // saved, but the game does not take the start
    Reset(); a = g_autos; CHECK(T->fight_now(&r) == 1); Pass(500); T->flow_end("Ended"); q = g_reqs; Pass(9000); CHECK(g_reqs == q && !(T->state() & N3TRIPS_ST_PENDING)); Free(a);  // called off before the save
    Reset(); a = g_autos; CHECK(T->fight_now(&t) == 1 && T->return_home() == 2); Pass(9000); Free(a);
    Reset(); a = g_autos; CHECK(T->fight_now(&r) == 1); Pass(1250); Where(HOME, W_HOME, 1); Pass(500); CHECK(strstr(Why(), "a load came")); Where(HOME, W_HOME, 0); Pass(9000); CHECK(g_reqs == q); Free(a + 1);
    Reset(); a = g_autos; g_game[0x58B] = 1; CHECK(!T->fight_now(&r)); g_game[0x58B] = 0; CHECK(T->fight_now(&r) == 1); g_game[0x58B] = 1; Pass(30000); CHECK(g_autos == a); g_game[0x58B] = 0; Pass(3000); CHECK(g_reqs == q + 1 && T->saves_state() == N3SAVES_ST_HELD);  // a menu is waited for
    Reset(); CHECK(SaveNow() == 1); SvAge(2000); a = g_autos; CHECK(T->fight_now(&r) == 1); Tk(); CHECK(g_autos == a && T->saves_state() == N3SAVES_ST_HELD);  // it saved seconds ago
    Reset();
}
// ---- the loading screen while the game saves (trips_save_cover.h)
static int g_ls, g_lsOns, g_lsOffs; static char g_lsT[96], g_lsS[96];
static int Screen(int on, const char* t, const char* s) { if (on) { ++g_lsOns; snprintf(g_lsT, sizeof g_lsT, "%s", t); snprintf(g_lsS, sizeof g_lsS, "%s", s); } else ++g_lsOffs; g_ls = on; return 1; }
static int CEntry(uint32_t m) { ++g_entries; if (g_entryOk) EntryLsBegin(FindRow(m)); return g_entryOk; }  // what every travel does first: its own screen
static uint8_t g_hps[0x100]; static void Hp(uint64_t hp) { *(uint64_t*)(PlayerChar() + 0x3A0) = hp ? (uint64_t)(uintptr_t)g_hps : 0; *(uint64_t*)(g_hps + 0x50) = 1000; *(uint64_t*)(g_hps + 0x58) = hp; }
static void CoverReset(void) { Attach(); g_th.FightNowEntry = CEntry; Reset(); g_sc_up = 0; g_el.on = 0; memset(&g_sc, 0, sizeof g_sc); g_ls = g_lsOns = g_lsOffs = 0; g_lsT[0] = 0; p_osdLoad = Screen; g_cfg_entry_ls = 1; }
static void Cover(void) {
    N3TripReq r = Rq(BOSS, 0, N3TRIP_BOSS_RUSH), n = Rq(BOSS, N3TRIP_F_NATIVE_ONLY, N3TRIP_BOSS_RUSH); char t[96], s[96]; const int ls = g_cfg_entry_ls;
    N3TripLabel l; memset(&l, 0, sizeof l); l.size = sizeof l; l.version = N3TRIPLABEL_VERSION; l.mode = N3TRIP_BOSS_RUSH; l.index = 1; l.total = 2; l.bossMission = l.arenaMission = BOSS; snprintf(l.run, sizeof l.run, "Custom"); snprintf(l.arena, sizeof l.arena, "Somewhere");
    // up with the first tick after the click, before the game is even asked to save, and never down until the trip's own: the same two lines
    CoverReset(); T->label(&l); int a = g_autos, e = g_entries; CHECK(T->travel(&r) == 1); Tk(); CHECK(g_ls == 1 && g_lsOns == 1 && g_autos == a && strstr(g_lsT, "Custom") && strstr(g_lsS, "Somewhere"));
    strcpy(t, g_lsT); strcpy(s, g_lsS); Pass(1250); CHECK(g_autos == a + 1 && g_ls && T->saves_state() == N3SAVES_ST_SAVING); Pass(1500);
    CHECK(T->saves_state() == N3SAVES_ST_HELD && g_entries == e + 1 && g_ls && g_lsOns == 2 && !g_lsOffs && !g_sc_up && !strcmp(t, g_lsT) && !strcmp(s, g_lsS) && Lock());
    EntryLs(0, "test"); CHECK(!g_ls); T->label(0);  // from here on it is the trip's
    // the save does not come, or the start is refused after it: down, and refused as before
    CoverReset(); g_autoMode = 1; a = g_autos; CHECK(T->travel(&r) == 1); Pass(3000); CHECK(g_ls); Pass(13000); CHECK(g_autos == a + 3 && !g_ls && g_lsOns == 1 && !g_sc_up && strstr(Why(), "could not save your progress first") && (T->state() & N3TRIPS_ST_REFUSED)); Free(a + 3);
    CoverReset(); g_entryOk = 0; CHECK(T->travel(&r) == 1); Pass(1000); CHECK(g_ls); Pass(2500); CHECK(!g_ls && (T->state() & N3TRIPS_ST_REFUSED) && T->saves_state() == N3SAVES_ST_NONE);
    // called off, a load, Return
    CoverReset(); CHECK(T->travel(&r) == 1); Pass(500); CHECK(g_ls); T->flow_end("Ended"); Tk(); CHECK(!g_ls);
    CoverReset(); CHECK(T->travel(&r) == 1); Pass(500); Where(HOME, W_HOME, 1); Tk(); CHECK(!g_ls && strstr(Why(), "a load came"));
    CoverReset(); CHECK(T->fight_now(&n) == 1); Pass(500); CHECK(g_ls && T->return_home() == 2); Tk(); CHECK(!g_ls);
    // a menu of the game: he sees it; closed: the screen again, and the trip
    CoverReset(); e = g_entries; CHECK(T->travel(&r) == 1); Pass(250); g_game[0x58B] = 1; Tk(); CHECK(!g_ls); Pass(5000); CHECK(!g_ls && g_entries == e); g_game[0x58B] = 0; Tk(); CHECK(g_ls); Pass(3000); CHECK(g_entries == e + 1 && g_ls);
    // the title while the tick stands: the other thread takes it down
    CoverReset(); CHECK(T->travel(&r) == 1); Pass(500); ScWatch(); CHECK(g_ls); g_sc.beat -= SC_DEAD_MS + 100; ScWatch(); CHECK(!g_ls && !g_sc_up); Tk(); CHECK(g_ls);  // it ticks again
    // a hit shows the game, for the rest of the wait; the trip still starts
    CoverReset(); CHECK(T->travel(&r) == 1); Hp(1000); Pass(500); CHECK(g_ls); Hp(900); Tk(); CHECK(!g_ls && g_lsOns == 1); Pass(750); CHECK(!g_ls && T->saves_state() == N3SAVES_ST_SAVING); e = g_entries; Pass(2000); CHECK(g_ls && g_entries == e + 1); Hp(0);
    // a mission load: up until the game loads, a little longer, then down; and not for good when no load comes
    CoverReset(); a = g_reqs; CHECK(T->fight_now(&n) == 1); Pass(3000); CHECK(g_reqs == a + 1 && g_ls && g_sc_up && TpNativeRunning()); Where(HOME, W_HOME, 1); Tk(); CHECK(g_ls); g_sc.tLoad -= SC_LINGER_MS + 50; Tk(); CHECK(!g_ls);
    CoverReset(); CHECK(T->fight_now(&n) == 1); Pass(3000); CHECK(g_ls && g_sc_up); g_sc.tGo -= SC_NATIVE_MS + 50; Tk(); CHECK(!g_ls);
    // the caller shows its own, the screen is switched off, no overlay, a trial: nothing
    for (int k = 0; k < 4; ++k) {
        CoverReset(); N3TripReq q = n; if (k == 0) q.flags |= N3TRIP_F_NO_COVER; if (k == 1) g_cfg_entry_ls = 0; if (k == 2) p_osdLoad = 0;
        a = g_autos; if (k == 3) T->saves_hold("ComboTrials", 1); else CHECK(T->fight_now(&q) == 1); Pass(3000); CHECK(!g_ls && !g_lsOns && g_autos == a + 1 && T->saves_state() == N3SAVES_ST_HELD); g_cfg_entry_ls = 1;
    }
    // saved seconds ago: the trip starts at once, no screen of ours before it
    CoverReset(); CHECK(SaveNow() == 1); SvAge(2000); e = g_entries; CHECK(T->travel(&r) == 1); Tk(); CHECK(g_entries == e + 1 && g_lsOns == 1 && !g_lsOffs);
    // the empty scroll arena
    CoverReset(); TpAttach(0); a = g_reqs; CHECK(Pick(4) == 1); Tk(); CHECK(g_ls && !strcmp(g_lsT, "Loading Picture Scroll") && g_reqs == a); strcpy(s, g_lsS); Pass(3000); CHECK(g_reqs == a + 1 && g_ls && !g_lsOffs && !g_sc_up && g_ts.active && !strcmp(s, g_lsS));
    TsEnd("test"); CHECK(!g_ls); Taken(); SgForget(); g_sa_st = SA_OFF; g_sh_armed = 0; g_sh_home = 0; g_sg_map.active = 0;
    p_osdLoad = 0; g_cfg_entry_ls = ls; g_el.on = 0; Attach(); Reset();
}
// ---- the game's own save job (trips_save_job.h): its end is the end, not a second without a write
static uint64_t g_jm[8]; static uint8_t g_jj[0x80];
static void JobOn(int on) { memset(g_jm, 0, sizeof g_jm); memset(g_jj, 0, sizeof g_jj); g_jm[0] = (uint64_t)(uintptr_t)g_jj; g_jm[3] = g_jm[4] = 0x1000; *(uint64_t*)(B + 0x47F0000) = on ? (uint64_t)(uintptr_t)g_jm : 0; memset(&g_sj, 0, sizeof g_sj); if (on) { g_sj.mgr = 0x47F0000; g_sj.busy = 0x3C; } }
static void Job(void) {
    N3TripReq r = Rq(BOSS, 0, N3TRIP_BOSS_RUSH); int a, e;
#define JOB(on) (g_jj[0x3C] = (uint8_t)(on))
#define ASKED() do { CHECK(g_autos == a + 1); JOB(1); } while (0)
    // nothing runs: asked at once. Written, but the job goes on (the backups): not begun. Over: begun with the next tick
    Attach(); Reset(); JobOn(1); g_autoMode = 1; a = g_autos; e = g_entries; CHECK(T->travel(&r) == 1); Tk(); ASKED(); Pass(500); CHECK(SaveNow() == 1); Pass(3000); CHECK(g_entries == e && T->saves_state() == N3SAVES_ST_SAVING); JOB(0); Tk(); CHECK(g_entries == e + 1 && T->saves_state() == N3SAVES_ST_HELD && Lock());
    // over, but a writer of ours still counts as at work: not begun
    Reset(); g_autoMode = 1; a = g_autos; e = g_entries; CHECK(T->travel(&r) == 1); Tk(); ASKED(); CHECK(SaveNow() == 1); JOB(0); g_sw_w.busy = 1; Pass(1000); CHECK(g_entries == e); g_sw_w.busy = 0; Tk(); CHECK(g_entries == e + 1);
    // an older save waits or runs: ours is asked for behind it, and that one does not count as ours
    for (int k = 0; k < 2; ++k) { Reset(); g_autoMode = 1; a = g_autos; e = g_entries; if (k) g_jm[4] = 0x1008; else JOB(1); CHECK(T->travel(&r) == 1); Pass(1000); CHECK(g_autos == a); CHECK(SaveNow() == 1); Pass(500); CHECK(g_autos == a && g_entries == e); g_jm[4] = 0x1000; JOB(0); Tk(); ASKED(); Pass(2000); CHECK(g_entries == e); CHECK(SaveNow() == 1); JOB(0); Tk(); CHECK(g_entries == e + 1); }
    // the job ends and nothing was written, or the write failed: asked again, three times, then refused
    for (int k = 0; k < 2; ++k) { Reset(); g_autoMode = 1; g_saveErr = k ? 5 : 0; a = g_autos; e = g_entries; CHECK(T->travel(&r) == 1); Tk(); if (k) SaveNow(); Pass(3500); CHECK(g_autos == a + 1); Pass(12000); CHECK(g_autos == a + 3 && g_entries == e && strstr(Why(), "could not save your progress first") && T->saves_state() == N3SAVES_ST_NONE); g_saveErr = 0; }
    // a job that never ends while nobody writes, or one that cannot be read: the second without a write decides, as before
    Reset(); g_autoMode = 1; a = g_autos; e = g_entries; CHECK(T->travel(&r) == 1); Tk(); ASKED(); CHECK(SaveNow() == 1); Pass(4000); CHECK(g_entries == e); Pass(1500); CHECK(g_entries == e + 1);
    for (int k = 0; k < 2; ++k) { JobOn(1); Reset(); g_autoMode = 1; if (k) g_jm[0] = 8; else *(uint64_t*)(B + 0x47F0000) = 0; a = g_autos; e = g_entries; CHECK(T->travel(&r) == 1); Pass(500); CHECK(g_autos == a); Pass(750); CHECK(g_autos == a + 1); CHECK(SaveNow() == 1); Pass(500); CHECK(g_entries == e); Pass(1000); CHECK(g_entries == e + 1); }
    // saved seconds ago, but another save is under way: that one first
    JobOn(1); Reset(); CHECK(SaveNow() == 1); SvAge(2000); JOB(1); e = g_entries; CHECK(T->travel(&r) == 1); Pass(500); CHECK(g_entries == e); a = g_autos; JOB(0); Tk(); Tk(); CHECK(g_autos == a + 1 && g_entries == e + 1);
    // home again: the save there goes by it as well
    JobOn(1); Reset(); g_autoMode = 1; CHECK(T->travel(&r) == 1); Tk(); SaveNow(); Tk(); CHECK(T->saves_state() == N3SAVES_ST_HELD); a = g_autos; SvOver(1, "test"); Tk(); ASKED(); CHECK(SaveNow() == 1); Pass(1500); CHECK(T->saves_state() == N3SAVES_ST_HOME); JOB(0); Tk(); CHECK(T->saves_state() == N3SAVES_ST_NONE);
    JobOn(0); g_autoMode = 0; Reset();
}
static void AtHome(void) {  // what belongs into the save at home
    Attach(); Reset(); int a = g_autos; Off(0); Where(BOSS, W_TRIP, 0); Pass(1000); g_rf_ask.on = 1; g_gd_net.due = 1; Where(HOME, W_HOME, 0); Pass(8000); CHECK(g_autos == a + 1 && T->saves_state() == N3SAVES_ST_HOME && SaveNow() == 1);
    g_rf_ask.on = 0; Pass(5000); CHECK(g_autos == a + 1); g_gd_net.due = 0; Pass(4000); Free(a + 2);
    Reset(); a = g_autos; Off(0); Where(BOSS, W_TRIP, 0); Pass(1000); g_gd_net.due = 1; Where(HOME, W_HOME, 0); Pass(90000); Free(a + 2); g_gd_net.due = 0;  // not for good
    Reset(); a = g_autos; Off(0); Where(BOSS, W_TRIP, 0); Pass(1000); g_autoMode = 1; Where(HOME, W_HOME, 0); Pass(30000); CHECK(T->saves_state() == N3SAVES_ST_NONE && g_autos == a + 4); g_autoMode = 0;
    Reset(); a = g_autos; Off(0); Where(BOSS, W_TRIP, 0); Pass(1000); Where(HOME, W_HOME, 0); Pass(3250); CHECK(T->saves_state() == N3SAVES_ST_HOME); N3TripReq r = Rq(BOSS, N3TRIP_F_NATIVE_ONLY, N3TRIP_BOSS_RUSH); CHECK(T->fight_now(&r) == 1); Pass(4000); CHECK(T->saves_state() == N3SAVES_ST_HELD && g_autos <= a + 3);  // the next run at once
    Reset();
}
static void Inside(void) {  // another trip with its own hold, from inside a Training arena
    Attach(); Reset(); const int a = g_autos, q = g_reqs; Off(0); Where(BOSS, W_TRIP, 0); Pass(1000); TpAttach(0);
    CHECK(Pick(4) == 1); Pass(1500); CHECK(g_reqs == q + 2 && g_autos == a + 1 && g_sh_armed); Taken(); Now(1, 0, 1, SCROLL); g_ch[0x2BEF] = kBytes[4]; Pass(9000); CHECK(Lock());
    Where(BOSS, W_TRIP, 0); Pass(9000); CHECK(!SgHolds() && g_autos == a + 1 && T->saves_state() == N3SAVES_ST_HELD && Lock()); Where(HOME, W_HOME, 0); Pass(8000); Free(a + 2);
    static Nioh3CoreApi core; memset(&core, 0, sizeof core); core.version = 4; core.size = sizeof core; core.ctx_get = CtxGet; core.svc_get = SvcGet; g_core = &core;
    Attach(); Reset(); const int b = g_autos; Off(0); Where(BOSS, W_TRIP, 0); for (int i = 0; i < 40; ++i) { g_matchHeld = (int64_t)GetTickCount64(); Where(STORY, 0xC0, 0); Pass(500); } CHECK(T->saves_state() == N3SAVES_ST_HELD && Lock());  // a Boss Match
    g_matchHeld = 0; Pass(8000); Free(b + 2); g_core = 0; Reset();
}
static void Trial(void) {  // Combo Trials
    Attach(); Reset(); int a = g_autos; Stale(); static float at[4];
    CHECK(T->saves_hold("ComboTrials", 1) == N3SAVES_COMING && T->can_start(0, 0, 0)); Pass(2750); CHECK(g_autos == a + 1 && T->saves_hold("ComboTrials", 1) == N3SAVES_HELD && Lock());
    for (int i = 0; i < 60; ++i) { Pass(1000); CHECK(T->saves_hold("ComboTrials", 1) == N3SAVES_HELD); } CHECK(Lock()); T->saves_hold("Other", 0); Pass(1000); CHECK(Lock());
    T->saves_hold("ComboTrials", 0); Pass(4000); Free(a + 2); Stale();
    a = g_autos; T->saves_hold("ComboTrials", 1); Pass(3000); CHECK(Lock()); Pass(9000); Free(a + 2); Stale();                                             // the mod is gone
    a = g_autos; T->saves_hold("ComboTrials", 1); Pass(3000); CHECK(Lock()); Now(0, 0, 0, HOME); Pass(2500); CHECK(T->saves_state() == N3SAVES_ST_NONE); Now(0, 0, 1, HOME); Free(a + 1); Stale();  // the title
    a = g_autos; T->saves_hold("ComboTrials", 1); Pass(3000); g_svs.at[0] += SV_FAR * 2; Pass(500); CHECK(T->saves_state() == N3SAVES_ST_HOME); Pass(4000); Free(a + 2); Stale(); (void)at;   // far away
    g_autoMode = 1; T->saves_hold("ComboTrials", 1); Pass(20000); CHECK(T->saves_hold("ComboTrials", 1) == N3SAVES_NO && strstr(Why(), "could not save")); T->saves_hold("ComboTrials", 0); g_autoMode = 0;
    CHECK(T->saves_hold("ComboTrials", 1) == N3SAVES_COMING); g_pmo[0x34] = 1; CHECK(T->saves_hold("ComboTrials", 1) == N3SAVES_NOT_NEEDED); g_pmo[0x34] = 0;
    // a trip from inside a trial: one hold, over when he is home
    Reset(); a = g_autos; T->saves_hold("ComboTrials", 1); Pass(3000); N3TripReq r = Rq(BOSS, N3TRIP_F_NATIVE_ONLY, N3TRIP_BOSS_RUSH); CHECK(T->fight_now(&r) == 1 && g_autos == a + 1); g_tn.active = 0; g_tp_state = 0; Where(BOSS, W_TRIP, 0); Pass(60000); CHECK(Lock());
    Where(HOME, W_HOME, 0); Pass(8000); Free(a + 2); Reset();
}
// ---- his start point: where Continue puts him. The game's switch into another world writes the point it was asked for into the mission state and into the
// journey's copy (2.02 223B4E2, 223B517); the save at home has to hold his own again
enum { SHRINE = 777, ROW_TRIP = 5, ROW_TRIP2 = 6, ROW_HOME = 2058080 };
static uint32_t g_cslot[0x40]; static uint64_t g_cdb[2]; static int g_sw_n, g_sw_to; static uint32_t g_sw_start; static uint8_t g_sw_j;
#define P14 (*(uint32_t*)(g_ms + 0x14))
#define SLOT(i) (g_cslot[0x10 + (i)])
static void FakeSwitch(uint8_t w, uint8_t j, uint32_t s, uint32_t mode, void* p) { (void)mode; GAME_ALIGNED(p, 16); ++g_sw_n; g_sw_to = w; g_sw_start = s; g_sw_j = j; g_game[0x58A] = 1; }
static void Lands(void) { g_ms[0x10] = g_sw_j; g_ms[0x11] = (uint8_t)g_sw_to; P14 = SLOT(g_sw_j) = g_sw_start; MIS = 0; Where(0, g_sw_to, 0); }
static void Tk2(void) { SvTick(); RhTick(); XrTick(); if (g_xw.active && g_xw.cancel) XwCancelTick(GetTickCount()); }
static void Pass2(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 250) { SvAge(250); OLD(g_xr.tSeen, 250); OLD(g_xr.t0, 250); OLD(g_xr.tCell, 250); OLD(g_rh.t0, 250); OLD(g_rh.tPh, 250); OLD(g_rh.tStable, 250); Tk2(); }
}
static uint32_t g_wrote; static void SeeSave(void) { const int s = g_saves; ++g_autos; if (SaveNow() == 1 && g_saves == s + 1) g_wrote = P14; }
static void StartReset(void) {
    Attach(); Reset(); HsForget(); memset(&g_xw, 0, sizeof g_xw); memset(&g_xr, 0, sizeof g_xr); memset(&g_rh, 0, sizeof g_rh); memset(&g_homeKeep, 0, sizeof g_homeKeep); g_sw_n = 0; g_wrote = 0; g_home.valid = 0;
    g_ms[0x10] = 3; g_ms[0x11] = W_HOME; P14 = SHRINE; for (int i = 0; i < 6; ++i) SLOT(i) = 100 + (uint32_t)i; SLOT(3) = SHRINE; Where(0, W_HOME, 0);
    g_gd_state = GD_OFF; AcquireSRWLockExclusive(&g_sv_mx); snprintf(g_svs.owner, sizeof g_svs.owner, "BossRush"); SvArm(SV_TRIP, BOSS); ReleaseSRWLockExclusive(&g_sv_mx);
}
static void Out(int row, int claimed) { memset(&g_xw, 0, sizeof g_xw); const int n = g_sw_n; CHECK(XwStart(&g_rows[row], claimed) == 1 && g_sw_n == n + 1 && g_sw_start == g_rows[row].start); }
static void Back(void) { g_rh.want = 1; g_fd_alpha = 255; for (int i = 0; i < 40 && g_sw_to != W_HOME; ++i) Pass2(250); CHECK(g_sw_to == W_HOME && g_sw_start == ROW_HOME); Lands(); }  // Return: the switch home asks for the table's row
static int Mine(void) { return P14 == SHRINE && SLOT(3) == SHRINE && SLOT(0) == 100 && SLOT(1) == 101 && SLOT(5) == 105; }
static void StartPoint(void) {
    const uint64_t keep = *(uint64_t*)(B + 0x4751848);
    Jump(B + 0x1BF7D68, (void*)FakeNop); Jump(B + 0x3B28FC, (void*)FakeNop); Jump(B + 0x22399B8, (void*)FakeSwitch); Jump(B + 0x5B635C, (void*)SeeSave);
    *(uint64_t*)(B + 0x4751848) = (uint64_t)(uintptr_t)g_cdb; g_cdb[1] = (uint64_t)(uintptr_t)g_cslot; g_cfg_xforce = g_cfg_xpre = 0;
    g_rows[1].start = ROW_TRIP2; g_rows[1].world = 0xB2; g_rows[2] = g_rows[0]; g_rows[2].mission = 0x43; g_rows[2].world = W_HOME; g_rows[2].start = ROW_HOME; g_nrows = 3;
    // Boss Rush, Fight now: there and back. Before anything is saved at home it is his again
    StartReset(); Out(0, 1); Lands(); CHECK(P14 == ROW_TRIP && SLOT(3) == ROW_TRIP); g_xw.active = 0; Pass2(2000); CHECK(!g_wrote && P14 == ROW_TRIP); Back(); CHECK(P14 == ROW_HOME); Tk2(); CHECK(Mine()); Pass2(20000); CHECK(Mine() && g_wrote == SHRINE && !g_hs.due);
    // one arena after the other: the first is his
    StartReset(); Out(0, 1); Lands(); g_xw.active = 0; Pass2(500); g_home.valid = 0; Out(1, 1); Lands(); g_xw.active = 0; Pass2(500); g_home.valid = 1; g_home.world = W_HOME; g_home.journey = 3; g_home.mission = 0; Back(); Pass2(20000); CHECK(Mine() && g_wrote == SHRINE);
    // the menu had opened the world ahead and nobody fought
    StartReset(); SvSet(SV_OFF); Out(0, 0); Lands(); XwCancel("test"); Tk2(); CHECK(g_sw_n == 2 && g_sw_to == W_HOME); Lands(); Tk2(); CHECK(Mine()); Pass2(3000); CHECK(Mine());
    // Return while the world still opens
    StartReset(); Out(0, 1); g_rh.want = 1; Tk2(); Lands(); Pass2(500); CHECK(g_sw_n == 2 && g_sw_to == W_HOME); Lands(); Pass2(20000); CHECK(Mine() && g_wrote == SHRINE);
    // our way home was given up and he came home later: the last look, right before the save
    StartReset(); Out(0, 1); Lands(); g_xw.active = 0; Pass2(500); Back(); g_xr.active = 0; Pass2(20000); CHECK(Mine() && g_wrote == SHRINE);
    // he prayed somewhere else in the meantime: that is his
    StartReset(); Out(0, 1); Lands(); g_xw.active = 0; Pass2(500); Back(); g_xr.active = 0; P14 = SLOT(3) = 888; Pass2(20000); CHECK(P14 == 888 && SLOT(3) == 888 && g_wrote == 888);
    // home for a while, prayed, then the next trip: the new one is remembered
    StartReset(); SvSet(SV_OFF); Out(0, 0); Lands(); XwCancel("test"); Tk2(); Lands(); Pass2(3000); CHECK(Mine() && g_hs.due); P14 = SLOT(3) = 888; Out(0, 1); CHECK(g_hs.start == 888 && g_hs.slot[3] == 888);
    // he left by himself for another world: nothing of the old one is written there
    StartReset(); Out(0, 1); Lands(); g_xw.active = 0; g_home.valid = 0; Pass2(500); g_ms[0x11] = 0xC0; P14 = 999; Where(STORY, 0xC0, 0); Pass2(20000); CHECK(P14 == 999 && g_wrote == 999 && !g_hs.due);
    // no point, or none that can be read: no guess
    StartReset(); P14 = 0; Out(0, 1); CHECK(!g_hs.due); Lands(); g_xw.active = 0; Back(); Pass2(20000); CHECK(P14 == ROW_HOME);
    StartReset(); *(uint64_t*)(B + 0x4751848) = 8; Out(0, 1); CHECK(g_hs.due && !g_hs.slots); Lands(); g_xw.active = 0; Back(); Pass2(20000); CHECK(P14 == SHRINE && SLOT(3) == ROW_HOME && g_wrote == SHRINE); *(uint64_t*)(B + 0x4751848) = (uint64_t)(uintptr_t)g_cdb;
    StartReset(); Out(0, 1); Lands(); { const uint64_t m = g_msm[1]; g_msm[1] = 8; HsPutBack(1, "test"); CHECK(P14 == ROW_TRIP && g_hs.due); g_msm[1] = m; }
    // a crash or the title in there: no save was written, and the next one loaded is not touched
    StartReset(); Out(0, 1); Lands(); g_xw.active = 0; { const int d = (int)g_disk; Pass2(5000); CHECK(!SaveNow() && (int)g_disk == d); Now(0, 0, 0, 0); Pass2(3000); CHECK(!g_hs.due && g_sv == SV_OFF); }
    P14 = ROW_TRIP; g_ms[0x11] = W_HOME; Where(HOME, W_HOME, 0); Pass2(5000); CHECK(P14 == ROW_TRIP);
    // a run ends by loading his save: nothing is remembered and nothing is written
    StartReset(); g_rn_st = RN_IN; Out(0, 1); CHECK(!g_hs.due); Lands(); HsPutBack(1, "test"); CHECK(P14 == ROW_TRIP); g_rn_st = RN_OFF;
    memset(&g_xw, 0, sizeof g_xw); HsForget(); *(uint64_t*)(B + 0x4751848) = keep; Jump(B + 0x5B635C, (void*)FakeAuto); Reset();
}
#ifndef N3_SAVES_GAME_ONLY
int main(void) {
    SvRules();
    InitializeCriticalSection(&g_logcs);
    B = (uintptr_t)VirtualAlloc(0, 0x4800000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); CHECK(B != 0); if (!B) return 1;
    FakeScripts(); MakeGame(); g_gd_table = 0; g_core = 0; g_sg_thread = 1; g_sg_seedFor = -1; BmHooks();
    Jump(B + 0x2239600, (void*)FakeById); Jump(B + 0x702B64, (void*)FakeBeaten); *(uint64_t*)(B + 0x4751848) = 0x77;
    static uint8_t stage[0x1000]; *(uint64_t*)(B + 0x45B9E58) = (uint64_t)(uintptr_t)stage;
    for (int i = 0; i < 2; ++i) { g_rows[i].mission = BOSS + (uint32_t)i; g_rows[i].world = W_TRIP; g_rows[i].start = 5; snprintf(g_rows[i].id, sizeof g_rows[i].id, "R%X", BOSS + i); } g_nrows = 2; g_tp_table_once = 1; g_tp_api.caps = 0; as_kg_known = 1;
    {   // a backup can be written in a way nobody knows: every mode refuses, says why, and none of the game's save calls is touched
        uint8_t* u = (uint8_t*)(B + UNKNOWN); uint8_t* const at = SiteFn(B + 0x5B6F37); *u = 0xE8; Rel(u + 1, B + WRITER); Attach(); Reset();
        for (int k = 0; k < 3; ++k) { N3TripReq r = Rq(BOSS, k == 2 ? 0 : N3TRIP_F_NATIVE_ONLY, k ? N3TRIP_BOSS_RUSH : N3TRIP_TRAINING); CHECK(!(k == 2 ? T->travel(&r) : T->fight_now(&r)) && strstr(Why(), "save backups cannot be protected")); }
        CHECK(T->saves_hold("ComboTrials", 1) == N3SAVES_NO && strstr(Why(), "cannot be protected")); T->saves_hold("ComboTrials", 0); Pass(3000); CHECK(!g_reqs && !g_autos && SiteFn(B + 0x5B6F37) == at); memset(u, 0, 5); }
    Trips(); Refused2(); AtHome(); Inside(); Trial(); StartPoint(); Cover(); Job();
    printf("%s trips_saves_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    fflush(stdout); TerminateProcess(GetCurrentProcess(), g_f != 0); return 0;
}
#endif

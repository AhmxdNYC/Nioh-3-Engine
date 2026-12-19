static int FightNowEntry(uint32_t mission) {
    g_en.active = 0; // a new pick supersedes any pending warp/fallback
    { const ArenaRow* kr = g_pick && g_pick->mission == mission ? g_pick : FindRow(mission);
      g_kg.mission = mission; g_kg.world = kr && kr->world ? kr->world : -1; g_kg.arrived = 0; g_kg.t = GetTickCount();
      Log("KEEPGEAR trip 0x%X world 0x%02X%s: script item/gear changes are skipped until Return", mission, g_kg.world & 0xFF, g_kg.world >= 0 && as_kg_worlds[g_kg.world] ? " (item/gear scripts in that world)" : ""); }
    if (g_xr.active && g_xr.watch) { g_xr.active = 0; Log("XWORLD return watch: cancelled by Fight now (the late put-back no longer applies)"); }  // #9920
    if (!g_xw_busy && !g_fd.inside && !g_xw.active && !g_xr.active && !g_rh.active) { float p[4] = {0}; if (PlayerPos(p)) DrHome(CurWorld(), p, "Fight now"); }  // #6779
    ArenaRow* r = FindRow(mission);
    if (NativeFirst(r)) return FightNowImpl(mission);
    if (!g_cfg_fade || !g_fd_ok || g_xw_busy || g_fd.inside || !g_cfg_enable) {
        EntryLsBegin(r); int ok = FightNowImpl(mission); if (!ok) EntryLs(0, "refused"); else g_el.tSwap = GetTickCount(); return ok;
    }
    if (g_fd.pend) return 1;  // a switch is already waiting for black; its entry screen stays up
    if (r && DrOn() && CurWorld() >= 0 && (CurWorld() != r->world || g_xw.active)) {  // cross-world (or claiming a prewarm)
        EntryLsBegin(r);
        int ok = FightNowImpl(mission);
        if (ok && g_xw.active) { FadeWant(1, "cross-world switch"); g_fd.cross = 1; g_fd.tBase = 0; g_fd.areaSkip = 0; g_fd.phase = 2; g_fd.tSwap = GetTickCount(); g_fd.tStable = 0; }
        if (!ok) EntryLs(0, "refused"); else g_el.tSwap = GetTickCount();
        return ok;
    }
    if (!FadeInPlaceOk(mission, r)) { EntryLsBegin(r); int ok = FightNowImpl(mission); if (!ok) EntryLs(0, "refused"); else g_el.tSwap = GetTickCount(); return ok; }
    EntryLsBegin(r);
    g_fd.pend = 1; g_fd.cross = 0; g_fd.mission = mission; g_fd.rushArena = 0; g_fd.tPend = GetTickCount(); g_fd.phase = 0; FadeWant(1, "same-world switch");
    return 1;
}
// Boss Rush (Boss Rematch): the run's next boss in the run's arena with Fight now's own same-world transition: the entry loading screen
// (EntryLsBegin), fade to black, the in-place arena swap at black (RushSwapImpl -> FightNowPlace), hold until the arena settled, fade in.
// Without the fade overlay: the entry loading screen and the swap at once (FightNowEntry's own fallback). 1 = started / pending.
N3T_API int Nioh3Training_RushFight(uint32_t bossMission, uint32_t arenaMission) {
    if (!FightResolved()) return 0;
    if (TrDlcBlockMission(bossMission)) { Log("RUSH boss 0x%X: refused (Buy DLC support Team Ninja!)", bossMission); return 0; }
    ArenaRow* rb = FindRow(bossMission);
    ArenaRow* ra = FindRow(arenaMission);
    if (ra && SwapGate(ra)) { Log("RUSH boss 0x%X in %s's arena: refused (%s)", bossMission, ra->id, SwapGate(ra)); return 0; }
    g_en.active = 0;  // as Fight now: a new pick supersedes any pending warp / fallback
    RushSuppressSet(ra);  // training_rush_flow.h: the arena's native boss stays deleted while the run uses it
    TripOwnSet(N3TRIP_BOSS_RUSH, bossMission, arenaMission, "Boss Rush fight");
    {   float p[4] = {0}; PlayerPos(p); char w[200];
        snprintf(w, sizeof w, "fight: boss 0x%X (%s) in arena 0x%X (%s), same-world swap, player at %.0f %.0f %.0f", bossMission, rb ? rb->name : "?", arenaMission, ra ? ra->id : "?", p[0], p[1], p[2]);
        RushTraceBegin(w); }
    if (!g_cfg_fade || !g_fd_ok || g_xw_busy || g_fd.inside || !g_cfg_enable) {
        EntryLsBegin(rb ? rb : ra); int ok = RushSwapImpl(bossMission, arenaMission); if (!ok) EntryLs(0, "refused"); else g_el.tSwap = GetTickCount(); return ok;
    }
    if (g_fd.pend) return 0;  // a switch is already waiting for black
    EntryLsBegin(rb ? rb : ra);
    g_fd.pend = 1; g_fd.cross = 0; g_fd.mission = bossMission; g_fd.rushArena = arenaMission; g_fd.tPend = GetTickCount(); g_fd.phase = 0; FadeWant(1, "same-world switch (Boss Rush)");
    return 1;
}
// bridge 6473: 1 while a prewarm world request is running or landed and not claimed yet (GAMESTATE[2] is 1 then, Boss Rematch must not refuse 'loading')
static DWORD WINAPI RmPipeThread(LPVOID p) {
    char* cmd = (char*)p; HANDLE h = CreateFileA("\\\\.\\pipe\\nioh3bossrematch", GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) { Log("CMD rm '%s': pipe not available (%lu)", cmd, GetLastError()); free(cmd); return 0; }
    char b[700], r[1024]; DWORD n = 0; snprintf(b, sizeof b, "%s\n", cmd); WriteFile(h, b, (DWORD)strlen(b), &n, 0);
    if (ReadFile(h, r, sizeof r - 1, &n, 0)) { r[n] = 0; while (n && (r[n - 1] == '\n' || r[n - 1] == '\r')) r[--n] = 0; Log("CMD rm '%s' -> %s", cmd, r); } else Log("CMD rm '%s': no reply", cmd);
    CloseHandle(h); free(cmd); return 0;
}
N3T_API int Nioh3Training_XwPending(void) { return DrPending(); }
N3T_API void Nioh3Training_PreloadCancel(void) { DrCancel("menu closed"); }
N3T_API void Nioh3Training_PreloadFor(uint32_t mission) { DrPrewarm(mission, "PreloadFor"); }
N3T_API void Nioh3Training_Preload(void) { DrPrewarm(0, "menu opened"); if (g_cfg_enable && g_cfg_preload) PreloadNearby("PRELOAD (menu opened)"); }
N3T_API int Nioh3Training_Version(void) { return 4942; }
// user #6618: Boss Rematch menu toggles = the 'deathcfg <loot> <blow> <cut>' command as an in-process API (no command file round trip).
// Get fills any non-null pointer with the live value. Set: -1 keeps a value; persist 1 also writes [Summon] BossLoot/DeathBlowRequired/CutsceneOnKill
// to Nioh3Training.ini on a short worker thread (the caller is the Rematch UI worker; no file I/O on its thread).
// Every menu/API setter persists its [Summon] keys through SummonSave: the values are copied at the call and written on a
// short worker thread (callers are the Rematch UI worker or the pipe thread; no file I/O on them).
// Regression gate T4 (#186311): two quick saves of one key run on two threads in any order; each job carries a call sequence number and a
// key is only written by a job newer than the last write of that key, so the newest setter call always wins in the ini.
typedef struct { const char* key[3]; int val[3]; int n; LONG seq; } SummonSaveJob;
static SRWLOCK g_ssLock = SRWLOCK_INIT; static volatile LONG g_ssSeq;
static struct { const char* key; LONG seq; } g_ssLast[32]; static int g_ssLastN;
static DWORD WINAPI SummonSaveThread(LPVOID p) {
    SummonSaveJob job = *(SummonSaveJob*)p; free(p);
    char ini[MAX_PATH], v[16]; TrIniPath(ini);
    AcquireSRWLockExclusive(&g_ssLock);
    for (int i = 0; i < job.n; ++i) {
        int k = 0; while (k < g_ssLastN && strcmp(g_ssLast[k].key, job.key[i])) ++k;
        if (k < g_ssLastN && g_ssLast[k].seq > job.seq) continue;  // a newer call already wrote this key
        if (k == g_ssLastN && g_ssLastN < (int)(sizeof g_ssLast / sizeof g_ssLast[0])) g_ssLast[g_ssLastN++].key = job.key[i];
        if (k < g_ssLastN) g_ssLast[k].seq = job.seq;
        snprintf(v, sizeof v, "%d", job.val[i]); WritePrivateProfileStringA("Summon", job.key[i], v, ini);
    }
    WritePrivateProfileStringA(0, 0, 0, ini); ReleaseSRWLockExclusive(&g_ssLock); return 0;
}
static void SummonSave(int n, const char* k0, int v0, const char* k1, int v1, const char* k2, int v2) {
    SummonSaveJob* job = (SummonSaveJob*)malloc(sizeof *job);
    if (!job) return;
    *job = (SummonSaveJob){{k0, k1, k2}, {v0, v1, v2}, n, InterlockedIncrement(&g_ssSeq)};
    HANDLE t = CreateThread(0, 0, SummonSaveThread, job, 0, 0);
    if (t) CloseHandle(t); else free(job);
}
#define SUMMON_SAVE1(key, val) SummonSave(1, (key), (val), 0, 0, 0, 0)
// user #14150: 'Player can't die' menu toggle (see g_cfg_cantdie). Returns the new value; persist = save [Summon] PlayerCantDie.
N3T_API int Nioh3Training_GetPlayerCantDie(void) { return g_cfg_cantdie; }
N3T_API int Nioh3Training_SetPlayerCantDie(int on, int persist) {
    g_cfg_cantdie = on < 0 ? 0 : on > PH_CANTDIE ? PH_CANTDIE : on;  // human 2026-12-05: 2 = Can't die (hits take HP, never the last 1)
    Log("API Player can't die %s%s", g_cfg_cantdie == PH_CANTDIE ? "CAN'T DIE (normal damage, a lethal hit leaves 1 HP, refilled at the floor)" : g_cfg_cantdie ? "ON (infinite health: HP refilled whenever it drops)" : "OFF (normal damage; HP at the floor = instant respawn in the arena, round reset)", persist ? " (saved to ini)" : "");
    if (persist) SUMMON_SAVE1("PlayerCantDie", g_cfg_cantdie);
    return g_cfg_cantdie;
}
N3T_API int Nioh3Training_GetAutoRetry(void) { return g_cfg_autoretry; }
N3T_API void Nioh3Training_SetAutoRetry(int on, int persist) {
    // user #13229/#13230: AutoRetryOnDeath is forced on (dying never removes the boss / sends the player to the Return gate); a request for 0 is ignored (1 is saved).
    g_cfg_autoretry = 1; Log("API AutoRetryOnDeath request %d ignored: always 1 (#13229)%s", on, persist ? " (saved to ini)" : "");
    if (persist) SUMMON_SAVE1("AutoRetryOnDeath", g_cfg_autoretry);
}
// #7465 Boss Rematch menu row 'No finisher (Ki break)': KiBreakNoFinisher live + saved. The hooks are installed by NfTick on the game thread.
N3T_API int Nioh3Training_GetNoFinisher(void) { return g_cfg_nofin; }
N3T_API void Nioh3Training_SetNoFinisher(int on, int persist) {
    g_cfg_nofin = on != 0; if (g_bmd_on) g_bmd_nofin = g_cfg_nofin; Log("API KiBreakNoFinisher %d (Boss Rematch menu)%s", g_cfg_nofin, persist ? " (saved to ini)" : "");
    if (persist) SUMMON_SAVE1("KiBreakNoFinisher", g_cfg_nofin);
}
N3T_API void Nioh3Training_GetDeathCfg(int* loot, int* blow, int* cut) { if (loot) *loot = g_cfg_loot; if (blow) *blow = g_cfg_deathblow; if (cut) *cut = g_cfg_cutscene; }
N3T_API void Nioh3Training_SetDeathCfg(int loot, int blow, int cut, int persist) {
    if (loot >= 0) { g_cfg_loot = loot != 0; if (g_bmd_on) g_bmd_loot = g_cfg_loot; } if (blow >= 0) g_cfg_deathblow = blow != 0; if (cut >= 0) g_cfg_cutscene = cut != 0;
    Log("API deathcfg (Boss Rematch menu, #6618): BossLoot %d DeathBlowRequired %d CutsceneOnKill %d%s", g_cfg_loot, g_cfg_deathblow, g_cfg_cutscene, persist ? " (saved to ini)" : "");
    if (persist) SummonSave(3, "BossLoot", g_bmd_on ? g_bmd_loot : g_cfg_loot, "DeathBlowRequired", g_cfg_deathblow, "CutsceneOnKill", g_cfg_cutscene);
}
// user #9585 (+ NEXT BUILD list item 1): Boss Rematch menu sliders. which 0 = [Summon] FinisherKillTimeoutMs (CutsceneOnKill finisher window, read live
// by BossTick), 1 = [Summon] KiBreakHp0WindowMs (HP-0 no-hit window, read live by NfTick). Only the lengths change; the DeathBlowRequired /
// CutsceneOnKill / BossLoot toggles and their behaviour are untouched. Get returns -1 for an unknown id. Set clamps, persist 1 = saved to the ini.
static void TuneRange(int which, int* lo, int* hi) { if (which == 0) { *lo = 500; *hi = 30000; } else { *lo = 200; *hi = 5000; } }
N3T_API int Nioh3Training_GetTuning(int which) { return which == 0 ? g_cfg_fin_timeout : which == 1 ? g_cfg_nofin_ms : -1; }
N3T_API int Nioh3Training_SetTuning(int which, int value, int persist) {
    if (which != 0 && which != 1) return -1;
    int lo, hi; TuneRange(which, &lo, &hi); if (value < lo) value = lo; if (value > hi) value = hi;
    if (which == 0) g_cfg_fin_timeout = value; else g_cfg_nofin_ms = value;
    Log("API tuning (Boss Rematch menu slider, #9585): %s %d ms%s", which == 0 ? "FinisherKillTimeoutMs" : "KiBreakHp0WindowMs", value, persist ? " (saved to ini)" : "");
    if (persist) SummonSave(2, "FinisherKillTimeoutMs", g_cfg_fin_timeout, "KiBreakHp0WindowMs", g_cfg_nofin_ms, 0, 0);
    return value;
}
// user #7118: legacy aliases of Get/SetAutoRetry (jumpfix 'Instant respawn on death'); same flag, persisted as [Summon] AutoRetryOnDeath.
N3T_API int Nioh3Training_GetInstantRespawn(void) { return Nioh3Training_GetAutoRetry(); }
N3T_API void Nioh3Training_SetInstantRespawn(int on, int persist) { Nioh3Training_SetAutoRetry(on, persist); }
// user #6779: 'Return to where I was' (Boss Rematch menu): ends the arena session (boss, boss mode, BGM, bar, NoDeath) and puts the player back at g_home, after a kill,
// with no boss or mid-swap. A running cross-world swap / prewarm is cancelled through the bridge 6541/6550 abort path (XwCancel -> XwCancelTick WarpOtherWorld back
// -> XrTick puts the player on the spot), aimed at g_home; another world without a swap running uses the same WarpOtherWorld trip; the same world is a plain warp.
// Fade to black around it like Fight now. Game thread (pump); the export only queues.
static void RhDone(const char* why) { g_rh_quiet = 0; g_kg.mission = 0; Log("RETURN done (%s) +%lu ms", why, GetTickCount() - g_rh.t0); g_rh.active = 0; g_rh.phase = 0; RhLoadScreen(0); FadeWant(0, "return to where I was"); }
static inline __attribute__((always_inline, nodebug)) void RhStart(const DWORD now) {
    g_rh.active = 1; g_rh.phase = 1; g_rh.t0 = g_rh.tPh = now; g_rh.tStable = 0; g_rh.arena = g_tr.active && g_tr.arena;  // phase 1 ends the session, so remember an arena session here
    Log("RETURN requested (Boss Rematch menu, #6779): home world 0x%02X %.0f %.0f %.0f mission 0x%X; now world 0x%02X, swap %d (claimed %d), switch pending %d, session %d (round %d, beaten boss %d)",
        g_home.world, g_home.pos[0], g_home.pos[1], g_home.pos[2], g_home.mission, CurWorld(), g_xw.active, g_xw.claimed, g_fd.pend, g_tr.active, g_tr.round, g_tr.tWin != 0);
    g_fd.pend = 0; g_fd.phase = 0;  // a same-world switch still waiting for black is dropped
    // #9920: a Return picked while the F9 freeze holds game time never runs the world switch (it ran only after F9 was released, 2 min later): release it first
    if (g_dbg_frozen) { DbgFreeze(0); Log("RETURN: F9 debug freeze released first (game time was stopped: time scale now %.3f)", DbgTimeScale()); }
    if (g_menu_frozen) MenuFreeze(0, "Return to where I was");  // user #13274: the menu pause never holds a return
    if (g_fz_hold) FzHoldSet(0, "Return to where I was");  // user #22589: the Practice freeze never holds a return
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
    ((void (*)(void*))(B + Grva(0x1BF7D68)))(prm); prm[7] = 0; prm[0xA] = 0; prm[0xE] = 1;  // as XwCancelTick
    ((void (*)(uint32_t, uint32_t, uint32_t))(B + Grva(0x3B28FC)))(2, 0, 0);
    memset(&g_xr, 0, sizeof g_xr); g_xr.world = g_home.world; g_xr.start = DrReturnStart(g_home.world, g_home.pos, g_home.start); g_xr.t0 = now; memcpy(g_xr.pos, g_home.pos, sizeof g_xr.pos); g_xr.active = 1; { int ne = DrEvSnap(g_xr.ev); if (ne) Log("RETURN: %d event scene(s) running before the world trip (cleared if they hold the load)", ne); }
    Log("RETURN: world 0x%02X -> home world 0x%02X start %u (WarpOtherWorld), put back on the spot once its cells are loaded", CurWorld(), g_home.world, g_xr.start);
    g_ps_row = 0; DrStreamStart("RETURN", g_home.world); g_xs.maxMs = 180000;  // xworld-return-1790: same streaming relief as Fight now (area-objects gate, cell cap); without it the home world needs minutes (load flag stays set)
    ((void (*)(uint8_t, uint8_t, uint32_t, uint32_t, void*))(B + Grva(0x22399B8)))(g_xr.world, g_home.journey, g_xr.start, g_home.mode, prm);
    g_rh.phase = 3;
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
        TrainStop("return to where I was"); g_sp.active = 0; g_vf.active = 0; g_vf.respawnAt = 0; g_ar.active = 0; g_en.active = 0;
        if (g_xr.active) { g_rh.phase = 3; g_home.valid = 0; return; }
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
            int w = Warp(g_home.pos[0], g_home.pos[1], g_home.pos[2], g_home.pos[3], 1);
            Log("RETURN: same world 0x%02X, player put back at %.0f %.0f %.0f -> %d", g_home.world, g_home.pos[0], g_home.pos[1], g_home.pos[2], w);
            g_rh.phase = 4; g_rh.tPh = now; return;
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
N3T_API int Nioh3Training_ReturnHome(void) {
    if (g_rh.active || g_rh.want) return -1;
    if (!g_home.valid && !g_tr.active && !g_xw.active && !g_fd.pend) return 0;
    int had = g_home.valid; InterlockedExchange(&g_rh.want, 1); return had ? 1 : 2;
}
// user 20261018: a save made inside a Fight-now arena reloads the player IN the arena with no mission (mission 0, open world) and the native area script
// starts BossBattleMode with no boss: no exit, no fast travel, no return record. 'Leave arena': on the game thread end any arena session, end the native
// boss mode (BossBattleModeEnd steps, as 'bbmend') so the map fast travel / shrine works again, and run 'Return to where I was' if a spot is stored.
// 1 = queued, -1 = already queued.
static volatile LONG g_leave;
static void LeaveTick(void) {
    if (!InterlockedExchange(&g_leave, 0)) return;
    const uint32_t bbmOff = TrIsDlc2() ? 0x26C2u : 0x26AAu;
    uint64_t cm = CharMgr(), c0 = 0; int bbm = cm && Rd64(cm, &c0) && c0 && *(uint8_t*)(c0 + bbmOff);
    uint32_t mis = 0, mode = 0; uint8_t jr = 0; MsRead(&mis, &jr, &mode);
    Log("LEAVE ARENA requested: mission 0x%X world 0x%02X, native boss mode %d, session %d, stored spot %d", mis, CurWorld(), bbm, g_tr.active, g_home.valid);
    TrainStop("leave arena"); g_sp.active = 0; g_vf.active = 0; g_vf.respawnAt = 0; g_ar.active = 0; g_en.active = 0;
    BgmEnd(); BossModeEnd("leave arena"); g_bm.active = 0; FakeGaugeHide("leave arena");
    if (g_home.valid && !g_rh.active) InterlockedExchange(&g_rh.want, 1);
    c0 = 0; Log("LEAVE ARENA done: native boss mode now %d; %s", cm && Rd64(cm, &c0) && c0 ? *(uint8_t*)(c0 + bbmOff) : -1, g_home.valid ? "returning to the stored spot" : "no stored spot: use the map / a shrine to travel");
}
N3T_API int Nioh3Training_LeaveArena(void) { return InterlockedExchange(&g_leave, 1) ? -1 : 1; }
// Boss Rematch menu state: 1 a spot is stored, 2 the session's boss is defeated, 4 session running with no boss in the world, 8 a swap is running, 16 a return is running
N3T_API int Nioh3Training_ReturnInfo(void) {
    int f = g_home.valid ? 1 : 0;
    if (g_tr.active && g_tr.tWin) f |= 2;
    if (g_tr.active && !g_sp.active && !g_tr.tRespawn && (g_nsp <= 0 || !g_sp_actor[g_nsp - 1] || g_tr.bodyGone)) f |= 4;
    if (g_xw.active || g_fd.pend || (g_fd.phase == 2 && !g_rh.active)) f |= 8;
    if (g_rh.active || g_rh.want) f |= 16;
    return f;
}

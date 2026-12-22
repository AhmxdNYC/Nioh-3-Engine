static int FightNowEntryRun(uint32_t mission);
enum { FN_WAITS = -100 };  // started nothing: an earlier pick's switch is still waiting for black
// The Trips tool owns the trip state (Boss Rematch's gear protection, Extra Weapons' wait): told here when a trip starts and when it was
// refused. Refused with the native entry armed is not the end: the mission request that follows carries the same trip.
static int FightNowEntry(uint32_t mission) {
    const ArenaRow* kr = g_pick && g_pick->mission == mission ? g_pick : FindRow(mission);
    KeepGearBegin(mission, kr ? kr->world : 0);
    const int ok = FightNowEntryRun(mission);
    if ((!ok && !g_en.active) || ok == FN_WAITS) KeepGearRefused();  // FN_WAITS: the switch that already waits for black keeps its own trip
    return ok != 0;
}
static int FightNowEntryRun(uint32_t mission) {
    g_en.active = 0; // a new pick supersedes any pending warp/fallback
    if (g_xr.active && g_xr.watch) { g_xr.active = 0; Log("XWORLD return watch: cancelled by Fight now (the late put-back no longer applies)"); }  // #9920
    if (!g_xw_busy && !g_fd.inside && !g_xw.active && !g_xr.active && !g_rh.active) { float p[4] = {0}; if (PlayerPos(p)) DrHome(CurWorld(), p, "Fight now"); }  // #6779
    ArenaRow* r = FindRow(mission);
    if (NativeFirst(r)) return FightNowImpl(mission);
    if (!g_cfg_fade || !g_fd_ok || g_xw_busy || g_fd.inside || !g_cfg_enable) {
        EntryLsBegin(r); int ok = FightNowImpl(mission); if (!ok) EntryLs(0, "refused"); else g_el.tSwap = GetTickCount(); return ok;
    }
    if (g_fd.pend) return FN_WAITS;  // a switch is already waiting for black; its entry screen stays up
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
// Boss Rush (Boss Rematch): the run's next boss in the run's arena with Fight now's own same-world transition. C1 slice 2: the body moved
// to the Trips tool (tools/trips/trips_rush.h TpRushFight, the "trips" service's rush_fight); kept one release as a thin forwarder.
N3T_API int Nioh3Training_RushFight(uint32_t bossMission, uint32_t arenaMission) { return g_tv ? g_tv->RushFight(bossMission, arenaMission) : 0; }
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
// user #6779 'Return to where I was' / user 20261018 'Leave arena': C1b moved RhDone, RhStart, RhWorldTrip, RhTick, the export bodies and
// LeaveTick to the Trips tool (tools/trips/trips_return.h); Training's session pieces are its host hooks (trips_fill.h). The pump still
// calls RhTick / LeaveTick at their old places; the exports stay one release as thin forwarders.
static void RhTick(void) { if (g_tv) g_tv->RhTick(); }
static void LeaveTick(void) { if (g_tv) g_tv->LeaveTick(); }
// 1 = queued, 2 = no stored spot: only the running session / swap is ended, 0 = nothing to do (no spot, no session, no swap), -1 = a return is already running
N3T_API int Nioh3Training_ReturnHome(void) { return g_tv || TpPublish() ? g_tv->ReturnHome() : 0; }
// 1 = queued, -1 = already queued.
N3T_API int Nioh3Training_LeaveArena(void) { return g_tv || TpPublish() ? g_tv->LeaveArena() : -1; }
// Boss Rematch menu state: 1 a spot is stored, 2 the session's boss is defeated, 4 session running with no boss in the world, 8 a swap is running, 16 a return is running
N3T_API int Nioh3Training_ReturnInfo(void) {
    int f = g_home.valid ? 1 : 0;
    if (g_tr.active && g_tr.tWin) f |= 2;
    if (g_tr.active && !g_sp.active && !g_tr.tRespawn && (g_nsp <= 0 || !g_sp_actor[g_nsp - 1] || g_tr.bodyGone)) f |= 4;
    if (g_xw.active || g_fd.pend || (g_fd.phase == 2 && !g_rh.active)) f |= 8;
    if (g_rh.active || g_rh.want) f |= 16;
    return f;
}

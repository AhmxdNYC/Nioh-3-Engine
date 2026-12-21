#include "aggro.h"  // Training's boss aggro / Reset boss position, after every Training object exists (aggro_decl.h declares it earlier)
#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)
// ---- Training's Combat tool users (training/combat_access.h binds the tool and calls this once). All gated by Training's own live flag:
// Training off = its users stand down; the tool's hooks and Boss Rush keep working for everyone else.
static int TrTargets(void* ctx, uint64_t* actors, uint32_t* chrs, int max) {  // Training / Rematch boss slots for the Boss Rush (the arena boss)
    (void)ctx; int n = 0;
    for (int s = 0; s < N3T_SLOTS && n < max; ++s) {
        const uint64_t a = BvActor(s); if (!a) continue;
        actors[n] = a; chrs[n] = s < BV_SLOTS && g_bv_live[s].live ? g_bv_live[s].chr : 0; ++n;
    }
    return n;
}
static void TrRegisterCombat(const N3CombatApi* t) {
    volatile long* g = TcbGate();
    int ok = 0, want = 0;
#define TR_CB(x) do { ++want; if ((x) > 0) ++ok; } while (0)
    TR_CB(t->hp_add(N3CB_SCALE, 100, TrHpScale, 0, g, "Training"));
    TR_CB(t->hp_add(N3CB_ADJUST, 100, TrHpAdjust, 0, g, "Training"));
    TR_CB(t->ki_add(N3CB_SCALE, 100, TrKiScale, 0, g, "Training"));
    TR_CB(t->ki_add(N3CB_ADJUST, 100, TrKiAdjust, 0, g, "Training"));
    TR_CB(t->ki_add(N3CB_OBSERVE, 100, TrKiObserve, 0, g, "Training"));
    TR_CB(t->speed_add(100, TrSpeedPct, 0, g, "Training"));
    TR_CB(t->targets_add(TrTargets, 0, g, "Training"));
    TR_CB(t->kibar_add(100, TrKbWant, TrKbQuadGold, 0, g, "Training"));
    TR_CB(t->kibar_add(300, NULL, TrKbQuadLearn, 0, g, "Training"));
#undef TR_CB
    Log("Combat tool: %d of %d Training users registered (HP / Ki damage, speed, Boss Rush targets, boss Ki bar)", ok, want);
}
#include "../n3engine/src/core_api.h"
// Batch F: Training's mod arena trip state for other mods, as the Core Fight Context key "trip.keepgear" (= Nioh3Training_KeepGear():
// 0 no trip, 1 a trip, 2 a trip into a gear-stripping world). Extra Weapons waits on it ([ExtraWeapons] WaitInModTrips) without reading
// Training. Written on change, 4 times a second. The Trips tool takes this key over when it lands. No Core v4 = nothing published.
static void TrTripCtxTick(void) {
    static const Nioh3CoreApi* c; static int tried, last = -1; static DWORD t;
    if (!tried) {
        tried = 1;
        HMODULE m = GetModuleHandleW(L"Core.dll");
        Nioh3Core_GetApi_t get = m ? (Nioh3Core_GetApi_t)GetProcAddress(m, "Nioh3Core_GetApi") : 0;
        const Nioh3CoreApi* a = get ? get(4) : 0;
        c = NIOH3_CORE_HAS_V4(a) ? a : 0;
    }
    const DWORD now = GetTickCount();
    if (!c || now - t < 250) return;
    t = now;
    const int v = Nioh3Training_KeepGear();
    if (v != last) { last = v; c->ctx_set("trip.keepgear", v); }
}
static volatile LONG g_dr_lock;
static volatile LONG g_dr_ready;
static int g_dr_ini_done;
static DWORD g_dr_t0;
static void DrPublishRetry(void);
void TrPagesGameTick(void);  // menu/training_pages.cpp
static __attribute__((noinline)) uint64_t h_pump(uint64_t c, uint64_t d, uint64_t r8, uint64_t r9) {
    if (InterlockedIncrement(&g_ticks) == 1) Log("pump: first game-thread tick (thread %lu)", GetCurrentThreadId());
    DrPublishRetry();  // DarkRealm may load after DllMain (step 4c fix)
    __try { TrPagesGameTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("PAGES game tick exception %08lX", GetExceptionCode()); }  // menu/training_pages.cpp (Carnage start)
    if (g_have) {
        char buf[4096]; memcpy(buf, g_cmd, sizeof buf); InterlockedExchange(&g_have, 0);
        for (char* s = strtok(buf, "\r\n"); s; s = strtok(0, "\r\n")) if (*s && *s != '#') { Log("exec: %s", s); Exec(s); }
    }
    __try { TrailTick(); VerifyTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    __try { PhaseTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    __try { PoolTick(g_sp.id); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("POOL: release faulted"); }
    __try { WatchTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_watch = 0; }
    __try { MonTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_mon.a = 0; }
    __try { EnterTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("ENTER tick exception %08lX", GetExceptionCode()); }
    N3TickRun(N3_TICK_XS);  // the Trips tool's XsTick (C2; was DarkRealm's), registered through DrHost.TickRegister (step 4a)
    __try { LeaveTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("LEAVE ARENA exception %08lX", GetExceptionCode()); }
    __try { SandboxStyleTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SANDBOX style tick exception %08lX", GetExceptionCode()); }
    __try { RhTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("RETURN tick exception %08lX", GetExceptionCode()); g_rh.active = 0; RhLoadScreen(0); }
    __try { GoldKiRatios(); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    __try { GateTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("GATE tick exception %08lX", GetExceptionCode()); g_gate.tried = 3; }
    N3TickRun(N3_TICK_XW);  // the Trips tool's XwTick then PsFarTick (C2; was DarkRealm's) (step 4a)
    __try { FadeTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("FADE tick exception %08lX", GetExceptionCode()); g_fd.pend = 0; g_fd.phase = 0; g_fd.inside = 0; g_fd_want = 0; EntryLs(0, "fade exception"); }  // the tool's fade state (trips_access.h)
    __try { EntryLsTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("ENTRY loading screen tick exception %08lX", GetExceptionCode()); EntryLs(0, "tick exception"); }
    __try { PreloadTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("PRELOAD tick exception %08lX", GetExceptionCode()); }
    __try { BgmTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("BGM tick exception %08lX", GetExceptionCode()); g_bgm_on = 0; }
    __try { GaugeTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("GAUGE tick exception %08lX", GetExceptionCode()); g_gg.pending = 0; }
    __try { NativeSlotsTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    __try { KiBreakTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    __try { MvTick(); ActLogTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }  // #9508 boss action-id logger (read only)  // #7290 passive Ki-break finisher log (read only), before BossTick
    __try { PickLogTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_cfg_picklog = 0; } __try { CurseDiagTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_cfg_cursediag = 0; Log("CURSEDIAG faulted, off"); } __try { RealmTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_cfg_realmlog = 0; Log("REALM probe faulted, off"); } __try { SwTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_sw_on = 0; Log("SECONDWIND: faulted, off"); } __try { ProbeLogTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_cfg_gestlog = 0; g_cfg_curselog = 0; }  // observe-only gesture / curse log  // observe-only move-pick log  // #9508 boss action-id logger (read only)  // #7290 passive Ki-break finisher log (read only), before BossTick
    __try { AbTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_cfg_ab = 0; }  // pc2 #23565
    __try { AmTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_cfg_am = 0; Log("AUTOMOVES tick exception %08lX, off", GetExceptionCode()); }  // pc2 #23907
    __try { TrSessionCtxTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }  // session.mode / training.active / beat ctx keys (report_ctx_game.h)
    __try { TrMeterLinkTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }  // tools batch B: Frames tool feeds for the trainers, freeze keys for the meters (meter_link.h)
    __try { FzTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { FzFail(); }  // user #22589 Practice freeze + frame advance (after the meter clock)
    __try { NfTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("NOFIN tick exception %08lX", GetExceptionCode()); }  // #7465 KiBreakNoFinisher, before BossTick
    __try { BhTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("BOSSHOLD tick exception %08lX", GetExceptionCode()); g_bh.phase = 0; }  // #9133
    __try { ByTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("BYSTANDER tick exception %08lX, off", GetExceptionCode()); g_by.n = 0; g_by.on = 0; g_cfg_by_radius = 0; }  // human #122020
    __try { HgTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("HAZARD tick fault %08lX",GetExceptionCode()); }
    __try { BossTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("BBM tick exception %08lX", GetExceptionCode()); g_bm.active = 0; }
    __try { ArenaTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("ARENA tick exception %08lX", GetExceptionCode()); g_ar.active = 0; }
    __try { RushFlowTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("RUSH flow tick exception %08lX", GetExceptionCode()); }  // the suppression has its own handler in the Trips tool
    __try { FieldArriveTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("FIELD tick exception %08lX", GetExceptionCode()); g_fa.on = 0; InterlockedExchange(&g_field_hold, 0); }
    __try { AwareTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_aw.a = 0; }
    __try { InfHpTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }  // user #22918
    __try { FightPlayerWatch(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("FIGHT watch exception %08lX", GetExceptionCode()); }
    __try { TrainTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("TRAIN tick exception %08lX", GetExceptionCode()); g_tr.active = 0; }
    __try { BvTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("BOSSVITALS tick exception %08lX", GetExceptionCode()); }  // user #14320
    __try { BtBossTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("BTREE boss tick exception %08lX", GetExceptionCode()); }  // TASK #154225 (Log 1 only)
    __try { PstTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("PRACTICE stats tick exception %08lX", GetExceptionCode()); }  // user #22389
    __try { DeadDelTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("DESPAWN deferred tick exception %08lX", GetExceptionCode()); }
    __try { RqTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("MENU request tick exception %08lX", GetExceptionCode()); }
    __try { SpPruneTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("PRUNE tick exception %08lX", GetExceptionCode()); }  // crash 2026-10-18
    __try { TrTripCtxTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }  // batch F: "trip.keepgear" for Extra Weapons
    __try { SumNoDeathTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SUMNODEATH tick exception %08lX", GetExceptionCode()); }  // user #13197
    __try { StanceTimerTick(); SphTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SUMPASSIVE tick exception %08lX", GetExceptionCode()); for (int k = 0; k < N3T_SLOTS; ++k) g_sph[k].phase = 0; }  // user #13164
    __try { SpawnTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SPAWN tick exception %08lX", GetExceptionCode()); g_sp.active = 0; }
    __try { MvRepTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("REPEAT tick exception %08lX", GetExceptionCode()); }
    __try { RpTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_cfg_rp = 0; Log("REPPROBE tick exception %08lX - off", GetExceptionCode()); }  // human 2026-12-10
    __try { IhTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("IDLEHOLD tick exception %08lX", GetExceptionCode()); IhStop("exception", 1); }
    __try { DrillTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("DRILL tick exception %08lX", GetExceptionCode()); g_dr_off = 1; DrStop("exception"); }
    __try { AggroTick(); ResetPosTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("AGGRO tick exception %08lX", GetExceptionCode()); EaAggroFault(); for (int i = 0; i < MV_CHASE_MAX; ++i) g_mv_chase[i] = 0; }  // user #13787
    __try { GaTypeTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_ga_n_fault); }  // [GroupAI] enemy types (LeaveAlone, per-type aggression)
    __try { RxTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_rx_n_fault); g_rx_pending = 0; }  // [Reactions]
    __try { SqTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_sq_n_fault); }  // [SquadRules]
    __try { AqTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_aq_on = 0; Log("AGG tick exception: off"); }
    __try { FkTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_fk_on = 0; Log("FLANK tick exception: off"); }
    __try { DaTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_da_on = 0; Log("DEFLECT ai tick exception: off"); }
    __try { DfTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_df.stage = 0; Log("DEFLECT tick exception: off"); }
    __try { TpTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_tp_on = 0; g_tp_ext = 0; Log("TEMPO tick exception: off"); }
    __try { RpnTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_rpn_on = 0; Log("READPUNISH tick exception: off"); }
    __try { ReTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_re_on = 0; Log("REPEAT tick exception: off"); }
    __try { PrTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_pr_on = 0; g_pr_bonus = 0; Log("PRESSURE tick exception: off"); }  // [Pressure]
    __try { CampWatchTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_cp_watch = 0; }
    __try { SpQueueTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SPAWNQ tick exception %08lX", GetExceptionCode()); g_spq_n = 0; }
    __try { ElTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_el_camps = 0; g_elq_n = 0; g_sp_abs = 0; g_sp_done = AdDone; Log("ELITE tick exception %08lX - off", GetExceptionCode()); }
    __try { AiMasterWatch(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_am_ready = 0; Log("AIMASTER watch exception: the F10 Enemy AI checkbox applies at the next start"); }
    __try { KrTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_kr_n_fault); Log("KIREGEN tick exception %08lX", GetExceptionCode()); }  // [KiRegen]
    return o_pump(c, d, r8, r9);
}

// Chain the per-frame call at 56529C (E8 rel32; BossRematch / EngineFix Tour may already redirect it, or do it later).
// TASK #163042: chain-correct, not timing-dependent: read the current target, point o_pump at it, then compare-exchange the
// rel32 against exactly the bytes read (shared/hookchain.h). A mod writing the site in between makes the exchange fail and we
// re-chain onto its thunk, so neither patch is dropped whichever mod installs first.
static void PumpPublish(void* ctx, uintptr_t prev) { (void)ctx; o_pump = (PumpFn)prev; }
static int HookPump(void) {
    uintptr_t prev = 0;
    int siteByte = 0;
    uint8_t* stub = 0;
    const int r = N3PumpChain((void*)h_pump, PumpPublish, 0, &prev, &siteByte, &stub);
    if (r == -1) { Log("pump site byte %02X != E8", siteByte); PSkip_Off("Training", "pump hook 56529C", NULL);  /* #163749 */ return 0; }
    if (r == -2) { Log("pump: no near stub"); return 0; }
    if (r != HC_OK) { Log("pump: 56529C not hooked (hookchain %d)", r); return 0; }
    Log("pump: hooked 56529C, previous target %p (rva %llX, %s), stub %p", (void*)prev, (unsigned long long)(prev - B),
        prev - B < 0x8000000 ? "game code" : "another module's thunk, chained", stub);
    return 1;
}

static void IniDefLog(const wchar_t* sec, const wchar_t* key, const wchar_t* from, const wchar_t* to, const char* why) {
    Log("IniDefaults: [%ls] %ls %ls -> %ls (%s)", sec, key, from, to, why);
}
// Worker phase: TASK #142228: carry changed/added shipped ini defaults in before any setting is read (split verbatim, #160394)
static void WkIniDefaults(void) {
    wchar_t wini[MAX_PATH]; char ini[MAX_PATH]; TrIniPath(ini);
    if (MultiByteToWideChar(CP_ACP, 0, ini, -1, wini, MAX_PATH) > 0) {
        int n = IniDefaultsApply(wini, kIniDefaults, INI_DEFAULTS_N, INI_DEFAULTS_REV, IniDefLog);
        if (n > 0) Log("IniDefaults: %d key(s) moved to the shipped defaults (rev %d)", n, INI_DEFAULTS_REV);
    }
}
// The Bosses tool (Mods\\Tools\\Bosses, shared/abi/bosses_abi.h) owns FindWrapper 135B78 when it is installed: Training adds its
// resolver there instead of patching the same head. The tool resolves its addresses on its own worker: wait for it (at most 15 s,
// this is Training's worker thread). 0 = no tool / no bar on this build: Training hooks 135B78 itself as before.
static int TrBossesFwBind(void) {
    const N3BossesApi* b = (const N3BossesApi*)N3ToolGet(N3_BOSSES_SVC, N3_BOSSES_VERSION, N3_BOSSES_DLL);
    if (!N3_SVC_HAS(b, N3BossesApi, fw_orig)) return 0;
    for (int i = 0; i < 150 && !(b->caps & N3_BOSSES_CAP_BAR); ++i) Sleep(100);
    if (!(b->caps & N3_BOSSES_CAP_BAR) || !b->fw_add(TrFwResolve, "Training")) { Log("FindWrapper: the Bosses tool has no boss bar on this build, Training hooks it itself"); return 0; }
    o_fw = (FwFn)b->fw_orig;
    N3ToolAcquire(N3_BOSSES_SVC, "Training", N3_BOSSES_DLL);
    return 1;
}
// Worker phase: sanity: verify prologues before hooking (FindWrapper, CreateDynamic, Load::Character, registry Post) (split verbatim, #160394)
static void WkHookCore(void) {
    const uint8_t dynp[] = {0x48, 0x8B, 0xC4, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57};
    const uint8_t lchp[] = {0x89, 0x54, 0x24, 0x10, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0xC2, 0x45, 0x33, 0xC0};
    { static const uint8_t fwp[12] = {0x48, 0x8B, 0x09, 0x45, 0x33, 0xC0, 0x44, 0x8B, 0xDA, 0x48, 0x85, 0xC9};
      if (TrBossesFwBind()) { Log("FindWrapper: the Bosses tool owns the hook, Training's boss bars resolve through it"); } else
      if (HOOK_IF(o_fw, 0x135B78, fwp, 12, 12, h_fw)) { Log("hook FindWrapper ok (boss gauge for dynamic bosses)"); } else { Log("hook FindWrapper: prologue mismatch, boss gauge falls back to the legacy call"); PSkip_Off("Training", "hook FindWrapper 135B78", NULL); }  /* #163749 */ }
    if (HOOK_IF(o_dyn, 0x1C0C5E0, dynp, 13, 13, h_dyn)) { Log("hook CreateDynamic ok"); }
    else { Log("hook CreateDynamic: prologue mismatch"); PSkip_Off("Training", "hook CreateDynamic 1C0C5E0", NULL); }  /* #163749 */
    { const uint32_t lr = Grva(0xA42A7C); const uint8_t* lp = (const uint8_t*)(B + lr);
      if (lr >= HOOK_MIN_RVA && !memcmp(lp, lchp, 8) && (lp[8] == 0x20 || lp[8] == 0x30) && !memcmp(lp + 9, lchp + 9, 5)) { HOOK_SET(o_lchr, lr, 14, h_lchr); Log("hook Load::Character ok"); }
      else { Log("hook Load::Character: prologue mismatch"); PSkip_Off("Training", "hook Load::Character A42A7C", NULL); } }  /* #163749 */
    { const uint8_t postp[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20};
      if (HOOK_IF(o_post, 0x60BE48, postp, 15, 15, h_post)) { Log("hook registry Post ok"); } else { Log("hook registry Post: prologue mismatch"); PSkip_Off("Training", "hook registry Post 60BE48", NULL); }  /* #163749 */ }
}
// Worker phase: arena swap enable, Practice / trainers / freeze keys (split verbatim, #160394; the meters read their own settings, tools batch B)
static void WkArenaPracticeIni(char* ini) {
    g_cfg_enable = GetPrivateProfileIntA("ArenaSwap", "Enable", 1, ini);
    PstLoadIni(ini);  // user #22389 [Practice]
    g_post_trace = GetPrivateProfileIntA("Debug", "PostTrace", 0, ini) ? 1 : 0;  // #106727: research trace, off by default
    g_cfg_ab = GetPrivateProfileIntA("Debug", "AutoBind", 1, ini);
    g_cfg_am = GetPrivateProfileIntA("Debug", "AutoMoves", 1, ini);  // pc2 #23907
    g_cfg_rp = GetPrivateProfileIntA("Debug", "RepeatProbe", 0, ini) ? 1 : 0; Log("REPPROBE %s ([Debug] RepeatProbe)", g_cfg_rp ? "ON" : "off");  // human 2026-12-10
    BnLoadIni(ini);  // human 2026-12-03 boss HP / Ki numbers
    BhkLoadIni(ini);  // human 2026-12-03 boss action keyboard shortcuts
    g_cfg_sm_padfast = (int)GetPrivateProfileIntA("StyleMeter", "PadPollFast", 1, ini) ? 1 : 0;  // #169692 / #170341: the pad gate's snapshot (tools batch B: read here, the Style Meter reads its own copy)
    BifLoadIni(ini);  // human 2026-12-15 Beyond Infinity timing overlay
        KptLoadIni(ini);  // human 2026-12-15 Ki Pulse timing trainer
        SopLoadIni(ini);  // human 2026-12-17 Stone of Penance +value pick
    FzLoadIni(ini);  // user #22589 Practice freeze keys
    { HANDLE t = CreateThread(0, 0, FzKeyThread, 0, 0, 0); if (t) CloseHandle(t); }
}
// Worker phase: [Summon] spawn / death / respawn settings (split verbatim, #160394)
static void WkSummonIni(char* ini) {
    g_cfg_aware = GetPrivateProfileIntA("Summon", "AwareFlag", 1, ini); g_cfg_aware_ms = GetPrivateProfileIntA("Summon", "AwareDelayMs", 400, ini);
    { int sp = (int)GetPrivateProfileIntA("Summon", "SummonPassiveMs", 3000, ini); g_cfg_sum_passive = sp < 0 ? 0 : sp > SUM_PASSIVE_MAX ? SUM_PASSIVE_MAX : sp; }  // user #13164
    g_cfg_spawnverify = GetPrivateProfileIntA("Summon", "SpawnVerify", 1, ini); g_cfg_fn_summon = GetPrivateProfileIntA("Summon", "FightNowSummon", 1, ini); g_cfg_fn_arena = GetPrivateProfileIntA("Summon", "FightNowArena", 1, ini); g_cfg_tr_dist = GetPrivateProfileIntA("Summon", "Distance", 300, ini);
    g_cfg_tr_nodeath = GetPrivateProfileIntA("Summon", "PlayerNoDeath", 1, ini); g_cfg_session_nodeath = GetPrivateProfileIntA("Summon", "SessionNoDeath", 1, ini) != 0; g_cfg_cantdie = GetPrivateProfileIntA("Summon", "PlayerCantDie", 0, ini); if (g_cfg_cantdie < 0 || g_cfg_cantdie > 2) g_cfg_cantdie = 0;
    if (!GetPrivateProfileIntA("Summon", "PlayerCantDieDefaultV", 0, ini)) {
        if (g_cfg_cantdie == 1) {
            g_cfg_cantdie = 0;
            WritePrivateProfileStringA("Summon", "PlayerCantDie", "0", ini);
            Log("ini migrate: PlayerCantDie 1->0 (infinite health now OFF by default; PlayerCantDieDefaultV=1)");
        }
        WritePrivateProfileStringA("Summon", "PlayerCantDieDefaultV", "1", ini);
    }
    g_cfg_beat_ms = GetPrivateProfileIntA("Summon", "BeatenRespawnMs", 0, ini); if (g_cfg_beat_ms < 0) g_cfg_beat_ms = 0; if (g_cfg_beat_ms > 5000) g_cfg_beat_ms = 5000; g_cfg_tr_win = GetPrivateProfileIntA("Summon", "RespawnOnWinMs", 0, ini); g_cfg_tr_respawn = GetPrivateProfileIntA("Summon", "RetryRespawnMs", 2000, ini); g_cfg_body_fade = GetPrivateProfileIntA("Summon", "BodyFade", 1, ini); g_cfg_body_delay = GetPrivateProfileIntA("Summon", "BodyFadeDelayMs", 25000, ini); g_cfg_kill_fade_frames = GetPrivateProfileIntA("Summon", "KillFadeFrames", 120, ini); g_cfg_kill_fade_delay = GetPrivateProfileIntA("Summon", "KillFadeDelayMs", 5000, ini);
    g_cfg_loot = GetPrivateProfileIntA("Summon", "BossLoot", 0, ini); g_cfg_deathblow = GetPrivateProfileIntA("Summon", "DeathBlowRequired", 1, ini); g_cfg_cutscene = GetPrivateProfileIntA("Summon", "CutsceneOnKill", 0, ini); g_cfg_fin_timeout = GetPrivateProfileIntA("Summon", "FinisherKillTimeoutMs", 6000, ini);
    Log("summon death (#6185): BossLoot %d, DeathBlowRequired %d, CutsceneOnKill %d, FinisherKillTimeoutMs %d, BodyFade %d, BodyFadeDelayMs %d, KillFadeFrames %d", g_cfg_loot, g_cfg_deathblow, g_cfg_cutscene, g_cfg_fin_timeout, g_cfg_body_fade, g_cfg_body_delay, g_cfg_kill_fade_frames);
    g_cfg_tr_nodeath_summon = GetPrivateProfileIntA("Summon", "SummonNoDeath", 0, ini);  // user #13197: default 0
    Log("summon (bridge 4942): FightNowSummon %d, Distance %d, PlayerNoDeath %d, SessionNoDeath %d (#14147), PlayerCantDie %d (#14150 infinite health), BeatenRespawnMs %d, RespawnOnWinMs %d", g_cfg_fn_summon, g_cfg_tr_dist, g_cfg_tr_nodeath, g_cfg_session_nodeath, g_cfg_cantdie, g_cfg_beat_ms, g_cfg_tr_win);
}
// Worker phase: boss mode, gauge, team fix, fade timings (split verbatim, #160394)
static void WkArenaModeIni(char* ini) {
    GetPrivateProfileStringA("Practice", "SoulCoreMin", "", g_soul_min_str, sizeof g_soul_min_str, ini); g_cfg_bossmode = GetPrivateProfileIntA("ArenaSwap", "BossMode", 1,ini); g_cfg_bgm = GetPrivateProfileIntA("ArenaSwap", "BossBgm", 1, ini); Log("Arena entry: all mission rows native-first; NativeEnter/NativeMissions legacy keys ignored");
    g_cfg_notify = GetPrivateProfileIntA("ArenaSwap", "BossModeNotify", 1, ini);
    g_cfg_ownwait = GetPrivateProfileIntA("ArenaSwap", "OwnerWaitMs", 0, ini); g_cfg_ownact = GetPrivateProfileIntA("ArenaSwap", "OwnerActivate", 0, ini);
    g_cfg_freshid = GetPrivateProfileIntA("ArenaSwap", "GaugeFreshId", 1, ini); g_cfg_gaugereset = GetPrivateProfileIntA("ArenaSwap", "GaugeStateReset", 1, ini); g_cfg_sidefix = GetPrivateProfileIntA("ArenaSwap", "SideFix", 1, ini); g_cfg_pool = GetPrivateProfileIntA("Summon", "PoolMax", 3, ini); g_cfg_awarefix = GetPrivateProfileIntA("ArenaSwap", "AwareFix", 0, ini); g_cfg_percfix = GetPrivateProfileIntA("Summon", "PerceptionFix", 0, ini); g_cfg_percdiag = GetPrivateProfileIntA("Summon", "PerceptionDiag", 1, ini); Log("perception (bridge 5201): PerceptionFix %d, PerceptionDiag %d", g_cfg_percfix, g_cfg_percdiag); g_cfg_teamfix = GetPrivateProfileIntA("ArenaSwap", "TeamFix", 1, ini); g_cfg_enemyteam = GetPrivateProfileIntA("ArenaSwap", "EnemyTeam", -1, ini); g_force_owner = (uint32_t)GetPrivateProfileIntA("ArenaSwap", "ForceOwner", 0, ini);
    Log("team fix (bridge 4878): TeamFix %d, EnemyTeam %d (-1 = from live enemies, else %d), ForceOwner %u", g_cfg_teamfix, g_cfg_enemyteam, DEFAULT_ENEMY_TEAM, g_force_owner);
    g_cfg_fade = GetPrivateProfileIntA("Fade", "Enable", 1, ini); g_cfg_fade_out = GetPrivateProfileIntA("Fade", "OutMs", 250, ini); g_cfg_fade_in = GetPrivateProfileIntA("Fade", "InMs", 400, ini);
    g_cfg_fade_min = GetPrivateProfileIntA("Fade", "MinHoldMs", 800, ini); g_cfg_fade_stable = GetPrivateProfileIntA("Fade", "StableMs", 500, ini); g_cfg_fade_max = GetPrivateProfileIntA("Fade", "MaxHoldMs", 60000, ini); g_cfg_fade_areawait = GetPrivateProfileIntA("Fade", "AreaWaitMs", 500, ini); g_cfg_fade_areawait_x = GetPrivateProfileIntA("Fade", "AreaWaitCrossMs", 15000, ini);
    g_cfg_fade_pwait = GetPrivateProfileIntA("Fade", "PlaceableWaitMs", -1, ini); Log("fade (pc2 #6801): PlaceableWaitMs %d", g_cfg_fade_pwait);
    g_cfg_coverrel = GetPrivateProfileIntA("ArenaSwap", "CoverReleaseMs", -1, ini); Log("cover release (pc2 #8619): CoverReleaseMs %d", g_cfg_coverrel); g_cfg_lsend = GetPrivateProfileIntA("ArenaSwap", "LoadingScreenEndMs", -1, ini); Log("loading screen end (#9182): LoadingScreenEndMs %d", g_cfg_lsend); g_cfg_entry_ls = GetPrivateProfileIntA("ArenaSwap", "EntryLoadScreen", 1, ini); Log("entry loading screen (#64994): [ArenaSwap] EntryLoadScreen %d", g_cfg_entry_ls); Log("fade (bridge 6519): Enable %d, OutMs %d, InMs %d, MinHoldMs %d, StableMs %d, MaxHoldMs %d, AreaWaitMs %d, AreaWaitCrossMs %d", g_cfg_fade, g_cfg_fade_out, g_cfg_fade_in, g_cfg_fade_min, g_cfg_fade_stable, g_cfg_fade_max, g_cfg_fade_areawait, g_cfg_fade_areawait_x);
}
// Worker phase: EngineFix overlay exports, Return gate mask, Record settings (split verbatim, #160394)
static void WkFadeExports(char* ini) {
    if (g_cfg_fade) {
        const N3EfFns* ef = N3Ef();  // EngineFix overlay / menustate services (export fallback)
        p_osdLoad = ef->load_screen; p_osdNote = ef->note; p_osdMask = ef->mask_buttons; p_entryTip = ef->entry_tip;
        Log("ENTRY tip confirm: EngineFix export %s", p_entryTip ? "found" : "MISSING: the post-load prompt can wait out the cover");
        g_cfg_gate_mask_r = GetPrivateProfileIntA("Return", "ReturnGateMaskRadius", 400, ini); g_cfg_gate_mask_btn = GetPrivateProfileIntA("Return", "ReturnGateMaskButtons", 0xF000, ini);
        g_cfg_gate_mask_hold = GetPrivateProfileIntA("Return", "ReturnGateMaskHoldMs", 2000, ini); if (g_cfg_gate_mask_hold < 0) g_cfg_gate_mask_hold = 0; Log("RETURN gate (#9909): ReturnGateMaskHoldMs %d (mask kept after leaving the gate radius)", g_cfg_gate_mask_hold);
        Log("RETURN gate (#9324): native interact hidden within %d cm of the gate (buttons 0x%X), EngineFix export %s", g_cfg_gate_mask_r, g_cfg_gate_mask_btn, p_osdMask ? "found" : "MISSING: the native end-mission prompt can open");
        {   char gd[MAX_PATH]; snprintf(gd, sizeof gd, "%s", ini); char* sl = strrchr(gd, '\\'); if (sl) *sl = 0; char def[MAX_PATH + 32]; snprintf(def, sizeof def, "%s\\Nioh3FightRecorder.ps1", gd);
            g_cfg_rec = GetPrivateProfileIntA("Record", "Enable", 0, ini); GetPrivateProfileStringA("Record", "Script", def, g_rec_script, sizeof g_rec_script, ini); GetPrivateProfileStringA("Record", "OutRoot", gd, g_rec_out, sizeof g_rec_out, ini);
            g_rec_max = GetPrivateProfileIntA("Record", "MaxMinutes", 20, ini); Log("RECORD (#9291): Enable %d, Script %s, OutRoot %s, MaxMinutes %d", g_cfg_rec, g_rec_script, g_rec_out, g_rec_max); }
        g_cfg_rh_ls = GetPrivateProfileIntA("Return", "LoadScreen", 1, ini); Log("RETURN loading screen (#8902): [Return] LoadScreen %d, EngineFix export %s", g_cfg_rh_ls, p_osdLoad ? "found" : "missing (black only)");
        TpCoverInit();  // C1 slice 2: the fade's overlay (EngineFix export or the GDI fallback window) is the Trips tool's (trips_cover.h)
    }
}
// Worker phase: arena table + MissionRequestById hook (split verbatim, #160394)
static void WkArenaReqHook(void) {
    g_imgSize = *(uint32_t*)(B + *(uint32_t*)(B + 0x3C) + 0x18 + 0x38);
    TpPublish();  // batch C: the arena table loads in the Trips tool, fed into Training's summon roster
    LoadTable();
    int chained = 0, rc = 0;
    const uint8_t reqp[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89, 0x78, 0x18, 0x4C, 0x89, 0x60, 0x20};
    if (!g_cfg_hook) Log("arena swap: Enable %d, Preload %d (max %d, ambient %d); API Nioh3Training_FightNow / _Preload for Boss Rematch; MissionRequestById hook off (HookFightNow = 0)", g_cfg_enable, g_cfg_preload, g_cfg_preload_max, g_cfg_ambient);
    // TASK #163188: BossRematch RLOG hooks this head too (7 bytes = mov rax,rsp ; mov [rax+8],rbx). Chain with it in either order.
    else if (HookChainIf((void**)&o_req, 0x2239600, reqp, sizeof reqp, 7, (void*)h_req, &chained, &rc)) { Log("hook MissionRequestById ok%s; arena swap on Fight now %s, preload %s (max %d), image 0x%X", chained ? " (chained onto another module's entry hook)" : "", g_cfg_enable ? "ON" : "off", g_cfg_preload ? "on" : "off", g_cfg_preload_max, g_imgSize); }
    else { Log("hook MissionRequestById: not hooked (hookchain %d: head is neither stock nor another module's E9 hook, or the body differs): Fight now keeps the native load", rc); PSkip_Off("Training", "hook MissionRequestById 2239600", "HookFightNow"); }  /* #163749 */
}
// Worker phase: user #6789 return gate + #6781 gold Ki bar / Ki-break settings (split verbatim, #160394)
static void WkGateKiIni(char* ini) {
    g_cfg_gate = GetPrivateProfileIntA("Return", "ReturnGate", 1, ini); g_cfg_gate_fake = GetPrivateProfileIntA("Return", "ReturnGateFakeRecord", 1, ini);
    g_cfg_gate_dist = GetPrivateProfileIntA("Return", "ReturnGateDistance", 220, ini); g_cfg_gate_touch = GetPrivateProfileIntA("Return", "ReturnGateTouchMs", 1500, ini);
    g_cfg_gate_radius = GetPrivateProfileIntA("Return", "ReturnGateRadius", 110, ini); g_cfg_gate_ground = GetPrivateProfileIntA("Return", "ReturnGateGround", 1, ini); g_cfg_gate_always = GetPrivateProfileIntA("Return", "ReturnGateAlways", 1, ini);GetPrivateProfileStringA("Return", "ReturnGateIds", "10,11,13,12", g_gate_ids, sizeof g_gate_ids, ini);
    g_cfg_goldki = GetPrivateProfileIntA("Summon", "GoldKiBar", 1, ini);
    g_cfg_nofin = GetPrivateProfileIntA("Summon", "KiBreakNoFinisher", 0, ini); g_cfg_nofin_ms = GetPrivateProfileIntA("Summon", "KiBreakHp0WindowMs", 1000, ini); if (g_cfg_nofin_ms < 200) g_cfg_nofin_ms = 200;
    g_nf_kneelall = GetPrivateProfileIntA("Summon", "KiBreakKneelBlockAll", 1, ini); g_nf_hp0aihold = GetPrivateProfileIntA("Summon", "KiBreakHp0AiHold", 1, ini);
    g_cfg_nofin_fade = GetPrivateProfileIntA("Summon", "KiBreakHp0FadeDelayMs", 1000, ini); if (g_cfg_nofin_fade < 0) g_cfg_nofin_fade = 0;
    Log("KiBreakKneelBlockAll %d, KiBreakHp0AiHold %d (#9542); KiBreakHp0FadeDelayMs %d, ReturnGateGround %d (#9543), ReturnGateAlways %d (#13255)", g_nf_kneelall, g_nf_hp0aihold, g_cfg_nofin_fade, g_cfg_gate_ground, g_cfg_gate_always);
    g_nf_barefix = GetPrivateProfileIntA("Summon", "KiBreakBareFix", 1, ini); g_nf_bare_ms = GetPrivateProfileIntA("Summon", "KiBreakBareMs", 200, ini); if (g_nf_bare_ms < 0) g_nf_bare_ms = 0;
    Log("KiBreakBareFix %d, KiBreakBareMs %d (#9579: bare Ki break = crouch without stagger -> cancelled, Ki primed for a real break)", g_nf_barefix, g_nf_bare_ms);
    g_nf_actfix = GetPrivateProfileIntA("Summon", "KiBreakActFix", 1, ini); g_nf_actfix_mode = GetPrivateProfileIntA("Summon", "KiBreakActFixMode", 2, ini);
    g_nf_actfix_ms = GetPrivateProfileIntA("Summon", "KiBreakActFixMs", 100, ini); g_nf_actfix_max = GetPrivateProfileIntA("Summon", "KiBreakActFixMax", 3, ini);
    g_nf_actfix_win = GetPrivateProfileIntA("Summon", "KiBreakActFixWindowMs", 4000, ini); g_nf_actfix_learn = GetPrivateProfileIntA("Summon", "KiBreakActLearnMs", 400, ini);
    if (g_nf_actfix_ms < 0) g_nf_actfix_ms = 0; if (g_nf_actfix_learn < 0) g_nf_actfix_learn = 0;
    g_nf_actfix_gap = GetPrivateProfileIntA("Summon", "KiBreakActFixGapMs", 500, ini); if (g_nf_actfix_gap < 0) g_nf_actfix_gap = 0;
}
// Worker phase: Ki-break action fix / auto stagger / HP-0 settings (split verbatim, #160394)
static void WkKiActIni(char* ini) {
    {   char sb[256], sg[32]; GetPrivateProfileStringA("Summon", "KiBreakActBadIds", "", sb, sizeof sb, ini);
        GetPrivateProfileStringA("Summon", "KiBreakActGoodId", "0", sg, sizeof sg, ini); g_nf_actgood = (uint32_t)strtoul(sg, 0, 0);
        g_nf_nactbad = 0; for (const char* q = sb; *q && g_nf_nactbad < 16; ) { char* e; unsigned long v = strtoul(q, &e, 0); if (e == q) { ++q; continue; } if (v) g_nf_actbad[g_nf_nactbad++] = (uint32_t)v; q = e; }
        char lb[200] = ""; for (int i = 0; i < g_nf_nactbad; ++i) { size_t l = strlen(lb); snprintf(lb + l, sizeof lb - l, "%s0x%X", i ? "," : "", g_nf_actbad[i]); }
        Log("KiBreakActFix %d mode %d (2 forced 66C4A8, 1 pending +2E4): bad ids {%s} -> good 0x%X after %d ms, max %d per break, gap %d ms, window %d ms (#9937, defaults seen on Yoritomo R7B35)",
            g_nf_actfix, g_nf_actfix_mode, lb, g_nf_actgood, g_nf_actfix_ms, g_nf_actfix_max, g_nf_actfix_gap, g_nf_actfix_win); }
    g_nf_autostag = GetPrivateProfileIntA("Summon", "KiBreakAutoStagger", 1, ini); g_nf_autohold = GetPrivateProfileIntA("Summon", "KiBreakAutoHoldMs", 2500, ini); if (g_nf_autohold < 0) g_nf_autohold = 0;
    Log("KiBreakAutoStagger %d, KiBreakAutoHoldMs %d (#23432: bare / no-action Ki break with no learned real stagger -> the boss's learned hit-reaction action)", g_nf_autostag, g_nf_autohold);
    g_nf_kneel = GetPrivateProfileIntA("Summon", "KiBreakHp0Kneel", 0, ini); g_nf_clear101 = GetPrivateProfileIntA("Summon", "KiBreakHp0ClearDeathBlow", 1, ini); g_nf_kirow_unbreak = GetPrivateProfileIntA("Summon", "KiBreakGoldUnbreak", 1, ini);
    Log("KiBreakHp0ClearDeathBlow %d, KiBreakGoldUnbreak %d, KillFadeDelayMs %d (#8827)", g_nf_clear101, g_nf_kirow_unbreak, g_cfg_kill_fade_delay);
    g_cfg_stag_id = GetPrivateProfileIntA("Summon", "KiBreakHp0StaggerId", 0, ini); Log("KiBreakHp0StaggerId %d (0 = learned from the boss's own Ki break, #9297)", g_cfg_stag_id);
    g_nf_st27 = GetPrivateProfileIntA("Summon", "KiBreakBlockDeathBlow", 1, ini); Log("KiBreakBlockDeathBlow %d (#9135: no death-blow offer + no plain grab box on a gold boss)", g_nf_st27);
    g_nf_stagger = GetPrivateProfileIntA("Summon", "KiBreakHp0Stagger", 1, ini); g_nf_nonlethal = GetPrivateProfileIntA("Summon", "KiBreakHp0NonLethal", 1, ini); g_nf_prime = GetPrivateProfileIntA("Summon", "KiBreakHp0Prime", 1, ini); g_nf_reserve = GetPrivateProfileIntA("Summon", "KiBreakHp0Reserve", 1, ini); Log("KiBreakHp0Prime %d, KiBreakHp0Reserve %d", g_nf_prime, g_nf_reserve); Log("KiBreakHp0NonLethal %d (#9319: HP-floor hits stay normal hits = native hit reaction + Ki-break stagger)", g_nf_nonlethal); g_cfg_nf_fade = GetPrivateProfileIntA("Summon", "KiBreakGoldFadeMs", 350, ini); if (g_cfg_nf_fade < 0) g_cfg_nf_fade = 0;
    g_cfg_bossgrace = GetPrivateProfileIntA("ArenaSwap", "BossGraceAfterCoverMs", 1500, ini); g_cfg_bosshold_max = GetPrivateProfileIntA("ArenaSwap", "BossHoldMaxMs", 60000, ini); g_cfg_by_radius = GetPrivateProfileIntA("ArenaSwap", "PracticeBystanderRadius", 4000, ini); g_cfg_by_hide = GetPrivateProfileIntA("ArenaSwap", "PracticeBystanderHide", 1, ini); g_cfg_by_remove = GetPrivateProfileIntA("ArenaSwap", "PracticeBystanderRemove", 1, ini); g_cfg_dummy_inf = GetPrivateProfileIntA("Summon", "DummyInfiniteVitals", 1, ini); Log("Practice arena bystander hold (#122020): PracticeBystanderRadius %d, PracticeBystanderHide %d (#122041), PracticeBystanderRemove %d (#122065)", g_cfg_by_radius, g_cfg_by_hide, g_cfg_by_remove);
    Log("KiBreakHp0Stagger %d, KiBreakGoldFadeMs %d, BossGraceAfterCoverMs %d, BossHoldMaxMs %d (#9133)", g_nf_stagger, g_cfg_nf_fade, g_cfg_bossgrace, g_cfg_bosshold_max);
    Log("KiBreakNoFinisher %d, KiBreakHp0WindowMs %d, KiBreakHp0Kneel %d (#7465: no grapple finisher on a boss, gold Ki bar while Ki-broken, HP-0 window)", g_cfg_nofin, g_cfg_nofin_ms, g_nf_kneel);
}
// Worker phase: move block, moves catalogue, aggro, boss AI knobs, logs (split verbatim, #160394)
static void WkMovesAiIni(char* ini) {
    { char b[512]; GetPrivateProfileStringA("Summon", "MoveBlock", "", b, sizeof b, ini); uint32_t ids[64]; int k = 0; for (char* t = strtok(b, ", "); t && k < 64; t = strtok(0, ", ")) ids[k++] = (uint32_t)strtoul(t, 0, 0); g_mv_fallback = (uint32_t)GetPrivateProfileIntA("Summon", "MoveBlockFallback", 2, ini); if (k) MvSet(ids, k); }
    g_cfg_handmoves = GetPrivateProfileIntA("Debug", "HandMoves", 1, ini); N3CatInit(g_cfg_handmoves);  // pc2 #23907, before the per-move prefs
    Log("MOVES catalogue: %d hand rows (HandMoves %d), runtime game data %s", N3_MOVE_COUNT, g_cfg_handmoves, g_cfg_am ? "on (AutoMoves 1)" : "OFF (AutoMoves 0)");
    MvLoadPrefs(ini);
    int eaOn = GetPrivateProfileIntA("Training", "BossAggro", 0, ini) != 0; int eaRange = GetPrivateProfileIntA("Training", "AggroRangeCm", 500, ini); if (eaRange < 100) eaRange = 100;
    int eaFace = GetPrivateProfileIntA("Training", "AggroFace", 1, ini) != 0; int eaWalk = GetPrivateProfileIntA("Training", "AggroWalkTimeoutMs", 6000, ini);  // user #14147 / #14267
    EaSetAggroCfg(eaOn, eaRange, eaFace, eaWalk);
    Log("BossAggro %d, AggroRangeCm %d, AggroFace %d (user #13787 / #14147: Training bosses keep the player as target and close in before the repeat, Stand still too)", eaOn, eaRange, eaFace);
    // [BossAI] AttackCooldownPct / Scope, AttackRecoveryPct, GroupTurnLog, GroupTurnsTogether: not Training's since 2.0.28 (another mod
    // reads its own copy; Training's old values are only its one-time migration source)
    BtInstall(ini);  // TASK #154225: [BossTree] edited boss behaviour trees + chr -> tree log probe, default off (not hooked)
        snprintf(g_tcb_rk_ini, sizeof g_tcb_rk_ini, "%s", ini);  // test12: the menu row writes it back (Nioh3Training_RushKiColors)
        { const int rk = GetPrivateProfileIntA("BossAI", "RushKiBarColors", 1, ini) != 0; const N3CombatApi* t = Tcb(); if (t && t->kibar_tint) t->kibar_tint("Training", rk);
          Log("RUSHKI: RushKiBarColors %d (Boss Rush only: boss Ki bar colour per speed event, painted by the Combat tool%s)", rk, t ? "" : ": not loaded"); }
        g_cfg_actlog = GetPrivateProfileIntA("Summon", "ActionLog", 1, ini); Log("ActionLog %d (#9508 boss current-action id log + Nioh3Training_actions.tsv)", g_cfg_actlog);
        if (g_cfg_actlog) Log("AIDEC on with ActionLog (#177453 timers + AI decision, #177454 attack the AI picks): plan, req, attack, timers atk/recast/1554/1930/1938/1558/1568/1DB8/192C. Not the ACTLOG move-start line.");
        g_cfg_kibreak_log = GetPrivateProfileIntA("Summon", "KiBreakLog", 1, ini); Log("KiBreakLog %d (#7290 passive Ki-break / grapple finisher log, read only)", g_cfg_kibreak_log);
        { int ini_ar = GetPrivateProfileIntA("Summon", "AutoRetryOnDeath", GetPrivateProfileIntA("Summon", "InstantRespawn", 1, ini), ini); g_cfg_autoretry = 1; Log("AutoRetryOnDeath 1 (forced, user #13229: player beaten = instant dejavu reset; ini value %d ignored)", ini_ar); }
    Log("return gate (#6789): ReturnGate %d, FakeRecord %d, Distance %d, TouchMs %d, Radius %d, Ids %s; GoldKiBar %d", g_cfg_gate, g_cfg_gate_fake, g_cfg_gate_dist, g_cfg_gate_touch, g_cfg_gate_radius, g_gate_ids, g_cfg_goldki);
}
// Worker phase: Return gate zone, debug hotkeys, menu pause, boss refill (split verbatim, #160394)
static void WkGateDbgIni(char* ini) {
    g_cfg_gate_opena = GetPrivateProfileIntA("Return", "ReturnGateOpenOnA", 1, ini); g_cfg_gate_zone = GetPrivateProfileIntA("Return", "ReturnGateZone", 1, ini);
    g_cfg_gate_open_btn = GetPrivateProfileIntA("Return", "ReturnGateOpenButtons", 0x1000, ini); g_cfg_gate_tap_ms = GetPrivateProfileIntA("Return", "ReturnGateTapMs", 350, ini);
    Log("RETURN gate zone (#13796): ReturnGateZone %d (one zone for every mode, radius ReturnGateMaskRadius %d u), open buttons 0x%X on a tap <= %d ms, hold = cancel; native modal safety net: dialog hooks",
        g_cfg_gate_zone, g_cfg_gate_mask_r, g_cfg_gate_open_btn, g_cfg_gate_tap_ms); g_cfg_bar_vis = GetPrivateProfileIntA("Summon", "BossBarAfterVisibleMs", 600, ini);
    Log("ReturnGateOpenOnA %d (#9664/#9670: pad A near the gate opens our gate page), BossBarAfterVisibleMs %d (#9685), FinisherKillTimeoutMs %d / KiBreakHp0WindowMs %d (Boss Rematch sliders, #9585)", g_cfg_gate_opena, g_cfg_bar_vis, g_cfg_fin_timeout, g_cfg_nofin_ms);
    g_dbg_on = GetPrivateProfileIntA("Debug", "Hotkeys", 1, ini); g_dbg_freeze_vk = GetPrivateProfileIntA("Debug", "FreezeKey", 0x78, ini); g_dbg_bug_vk = GetPrivateProfileIntA("Debug", "BugKey", 0x77, ini);
    {   char dd[MAX_PATH]; snprintf(dd, sizeof dd, "%s\\marks", g_rec_out[0] ? g_rec_out : g_dir); GetPrivateProfileStringA("Debug", "ShotDir", dd, g_dbg_dir, sizeof g_dbg_dir, ini); }
    if (g_dbg_on) { HANDLE t = CreateThread(0, 0, DbgThread, 0, 0, 0); if (t) CloseHandle(t); } else Log("DBG hotkeys off ([Debug] Hotkeys 0)");
    g_cfg_menupause = GetPrivateProfileIntA("Training", "MenuPause", 1, ini);  // user #13274
    g_cfg_bv_delay = GetPrivateProfileIntA("Training", "BossRefillDelayMs", 2000, ini); if (g_cfg_bv_delay < 0) g_cfg_bv_delay = 0; if (g_cfg_bv_delay > 60000) g_cfg_bv_delay = 60000;
    Log("BOSSVITALS BossRefillDelayMs %d (#127382: infinite boss health / Ki refill %s)", g_cfg_bv_delay, g_cfg_bv_delay ? "after the hits stop for that long" : "every tick (old rule)");
    { HANDLE t = CreateThread(0, 0, MenuPauseThread, 0, 0, 0); if (t) CloseHandle(t); }
    if (!g_cfg_menupause) Log("MENU PAUSE off ([Training] MenuPause 0); boss-presence sampling remains available to EngineFix");
}
// Worker phase: Return gate native prompt / pause menu / dialog hooks (split verbatim, #160394)
static void WkGateHooks(char* ini) {
    static const uint8_t rrp[15] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10, 0x48, 0x89, 0x70, 0x18};
    if (g_cfg_gate) { if (HOOK_IF(o_reqret, 0x22396D8, rrp, 15, 15, h_reqret)) { Log("hook MissionRequestReturn 22396D8 ok (return gate)"); } else { Log("hook MissionRequestReturn: prologue mismatch, gate works by touch only"); PSkip_Off("Training", "hook MissionRequestReturn 22396D8", "ReturnGate"); }  /* #163749 */ }
    g_cfg_gate_block = GetPrivateProfileIntA("Return", "ReturnGateBlockNativePrompt", 1, ini);
    {   static const uint8_t ecp[15] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x70, 0x18, 0x48, 0x89, 0x78, 0x20};  // 12A1F80 v2.02 & 23F8CC0
        static const uint8_t ecp_dlc2[15] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x70, 0x18, 0x4C, 0x89, 0x70, 0x20};  // 12A1F80 DLC2 (saves r14 instead of rdi)
        if (g_cfg_gate && g_cfg_gate_block) { if (HOOK_IF(o_endconf, 0x12A1F80, ecp, 15, 15, h_endconf) || HOOK_IF(o_endconf, 0x12A1F80, ecp_dlc2, 15, 15, h_endconf)) { Log("hook EndMissionConfirmOpen 12A1F80 ok (#9909: the native 'This will end the mission' box never opens while our Return gate is up)"); }
            else { Log("hook EndMissionConfirmOpen 12A1F80: prologue mismatch, native end-mission prompt NOT blocked (input mask only)"); PSkip_Off("Training", "hook EndMissionConfirmOpen 12A1F80", "ReturnGateBlockNativePrompt"); }  /* #163749 */
            // #10020: pause menu decide handlers, same 14-byte prologue (mov [rsp+10],rbx; push rbp; lea rbp,[rsp-120]), no rip-relative bytes
            static const uint8_t pmp[14] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x55, 0x48, 0x8D, 0xAC, 0x24, 0xE0, 0xFE, 0xFF, 0xFF};
            if (HOOK_IF(o_pmdec1, 0x1DAE4E0, pmp, 14, 14, h_pmdec1)) { Log("hook PauseMenuDecide 1DAE4E0 ok (#10020: pause-menu 'end mission' near our gate opens our gate page)"); }
            else { Log("hook PauseMenuDecide 1DAE4E0: prologue mismatch, not hooked"); PSkip_Off("Training", "hook PauseMenuDecide 1DAE4E0", "ReturnGateBlockNativePrompt"); }  /* #163749 */
            if (HOOK_IF(o_pmdec2, 0x1DB58B0, pmp, 14, 14, h_pmdec2)) { Log("hook PauseMenuDecide 1DB58B0 ok (#10020)"); }
            else { Log("hook PauseMenuDecide 1DB58B0: prologue mismatch, not hooked"); PSkip_Off("Training", "hook PauseMenuDecide 1DB58B0", "ReturnGateBlockNativePrompt"); }  /* #163749 */
            // #10022: DialogOpen 348274, 16-byte prologue (push rbp/rbx/rsi/rdi/r12/r14/r15; lea rbp,[rsp-70h]), no rip-relative bytes
            g_cfg_gate_dlg = GetPrivateProfileIntA("Return", "ReturnGateBlockDialog", 1, ini);
            static const uint8_t dop[16] = {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x6C, 0x24, 0x90};
            if (!g_cfg_gate_dlg) Log("ReturnGateBlockDialog 0: DialogOpen 348274 not hooked");
            else if (HOOK_IF(o_dlgopen, 0x348274, dop, 16, 16, h_dlgopen)) { Log("hook DialogOpen 348274 ok (#10022: any Yes/No box with the end-mission text is dropped near our gate; every box while the gate is up is logged with its stack)"); }
            else { Log("hook DialogOpen 348274: prologue mismatch, not hooked"); PSkip_Off("Training", "hook DialogOpen 348274", "ReturnGateBlockDialog"); }  /* #163749 */
            // gadget-script native UI::OpenCommonWindowTwoButton 23F8CC0: same 15-byte prologue as 12A1F80 (mov rax,rsp; 3 saves), no rip-relative bytes
            g_cfg_gate_cw2 = GetPrivateProfileIntA("Return", "ReturnGateHookScriptBox", 1, ini);
            if (!g_cfg_gate_cw2) Log("ReturnGateHookScriptBox 0: OpenCommonWindowTwoButton 23F8CC0 not hooked");
            else if (!Grva(0x44BAE44)) { Log("hook OpenCommonWindowTwoButton 23F8CC0: button result global 44BAE44 not found on this build, not hooked"); PSkip_Off("Training", "hook OpenCommonWindowTwoButton 23F8CC0 (result global 44BAE44)", "ReturnGateHookScriptBox"); }  /* #194914: h_cw2 writes it without SEH */
            else if (HOOK_IF(o_cw2, 0x23F8CC0, ecp, 15, 15, h_cw2)) { Log("hook OpenCommonWindowTwoButton 23F8CC0 ok (clear gadget script's 'This will end the mission' box -> our gate page)"); }
            else { Log("hook OpenCommonWindowTwoButton 23F8CC0: prologue mismatch, not hooked"); PSkip_Off("Training", "hook OpenCommonWindowTwoButton 23F8CC0", "ReturnGateHookScriptBox"); }  /* #163749 */ }
        else Log("ReturnGateBlockNativePrompt %d: native end-mission prompt not blocked", g_cfg_gate_block); }
}
// Worker phase: gold Ki colours + hooks, no-finisher hooks (split verbatim, #160394)
static void WkGoldKiIni(char* ini) {
    g_cfg_goldki_dump = GetPrivateProfileIntA("Summon", "GoldKiDump", 0, ini); g_cfg_goldki_learn = GetPrivateProfileIntA("Summon", "GoldKiLearn", 1, ini);
    { char b[160]; GetPrivateProfileStringA("Summon", "GoldKiColors", "", b, sizeof b, ini); for (char* s = strtok(b, ", "); s && g_goldki_ncols < 8; s = strtok(0, ", ")) g_goldki_cols[g_goldki_ncols++] = (uint32_t)strtoul(s, 0, 16);
      GetPrivateProfileStringA("Summon", "GoldKiRGB", "255,200,50", b, sizeof b, ini); int r = 255, g = 200, bl = 50; if (sscanf(b, "%d,%d,%d", &r, &g, &bl) == 3) { g_gold_r = (uint8_t)r; g_gold_g = (uint8_t)g; g_gold_b = (uint8_t)bl; } }
    if (g_cfg_goldki || g_cfg_nofin) GoldKiHooks("GoldKiBar / KiBreakNoFinisher");
    if (g_cfg_nofin) NfInstallHooks();
}
// 2026-12-16: one-off decrypted-image dump so the v3.00.01 addresses can be re-mapped offline (developer-only: Nioh3Training_dev.ini [Debug] DumpExe,
// default 0; runs once, skipped when the file exists). The Steam .text is encrypted on disk; once the game runs it is plain in memory. Writes headers..end of .data
// (everything before .bind) to Nioh3_v<stamp>_image.bin plus a sidecar with the load base. Unreadable pages are written as zeros.
static void TrDumpImage(void) {
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(B + ((const IMAGE_DOS_HEADER*)B)->e_lfanew);
    const IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nt);
    uint32_t end = nt->OptionalHeader.SizeOfImage;
    for (int k = 0; k < nt->FileHeader.NumberOfSections; ++k)
        if (!memcmp(sh[k].Name, ".bind", 5)) end = sh[k].VirtualAddress;
    char path[MAX_PATH], side[MAX_PATH];
    snprintf(path, sizeof path, "%s\\Nioh3_v%08X_image.bin", g_dir, (unsigned)nt->FileHeader.TimeDateStamp);
    snprintf(side, sizeof side, "%s\\Nioh3_v%08X_image.txt", g_dir, (unsigned)nt->FileHeader.TimeDateStamp);
    if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) { Log("DUMPEXE: %s exists, skipped", path); return; }
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (h == INVALID_HANDLE_VALUE) { Log("DUMPEXE: cannot create %s", path); return; }
    uint64_t bad = 0;
    for (uint32_t off = 0; off < end; off += 0x10000) {
        const uint32_t n = (end - off) < 0x10000u ? (end - off) : 0x10000u;
        MEMORY_BASIC_INFORMATION mbi; DWORD w = 0; int ok = 0;
        if (VirtualQuery((const void*)(B + off), &mbi, sizeof mbi) && mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) &&
            (uintptr_t)mbi.BaseAddress + mbi.RegionSize >= B + off + n) {
            __try { WriteFile(h, (const void*)(B + off), n, &w, 0); ok = (w == n); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
        }
        if (!ok) { SetFilePointer(h, (LONG)(off + n), 0, FILE_BEGIN); bad += n; }  // sparse zero hole, keeps offsets
    }
    SetFilePointer(h, (LONG)end, 0, FILE_BEGIN); SetEndOfFile(h); CloseHandle(h);
    FILE* f = fopen(side, "w");
    if (f) { fprintf(f, "base 0x%llX\nstamp 0x%08X\nsizeofimage 0x%X\ndumped_bytes 0x%X\nunreadable_bytes 0x%llX\n", (unsigned long long)B, (unsigned)nt->FileHeader.TimeDateStamp, (unsigned)nt->OptionalHeader.SizeOfImage, (unsigned)end, (unsigned long long)bad); fclose(f); }
    Log("DUMPEXE: wrote %s (0x%X bytes, %llu unreadable)", path, (unsigned)end, (unsigned long long)bad);
}
// Worker phase (AI overhaul): every enemy AI feature's settings, then [AiMaster] (forces them off), second wind, the developer-only probes.
// On a game build the AI's addresses and structure offsets were never checked on (not v2.02, not v3.00.01 / 6B223E95) the AI stays off.
static void WkAiOverhaulIni(char* ini) {
        GaLoadIni(ini); GaInstall();  // [GroupAI] group attack turns (off unless Enable = 1)
        AqLoadIni(ini);  // [AggMeter] log-only aggression numbers
        RxLoadIni(ini);  // [Reactions] opening punishes (off unless Enable = 1; no hook, runs in the pump)
        EcLoadIni(ini);  // [Encounter] [Roles] (used by squad rules: fight membership, role lean) [Spawns]
        ElLoadIni(ini);  // [Spawns] every spawn rule: elites, field human / yokai adds, ninja squads, base bosses + reinforcements, BaseHold (elite.h)
        KrLoadIni(ini);  // [KiRegen] regen-rate buff for all human enemies, bosses included (on by default, user 2026-12-05 22:31 / simplified 2026-12-07)
        FrcLoadIni(ini);  // [ForceLock] shared per-enemy priority lock: deflect > punish > squad > pressure > flank (2026-12-07)
        FkLoadIni(ini); PrLoadIni(ini); ReLoadIni(ini); TpLoadIni(ini); RpnLoadIni(ini); DaLoadIni(ini);  // [Pressure] combo pressure (off unless Enable = 1)
        SqLoadIni(ini);  // [SquadRules] tag-team rules (off unless Enable = 1; HOLD needs [GroupAI] Enable = 1)
        AiMasterLoadIni(ini);  // [AiMaster] Enable 0 = all AI features and spawns forced off (after every feature has loaded)
        { HANDLE t = CreateThread(0, 0, FzKeyThread, 0, 0, 0); if (t) CloseHandle(t); }
        g_cfg_aware = GetPrivateProfileIntA("Summon", "AwareFlag", 1, ini); g_cfg_aware_ms = GetPrivateProfileIntA("Summon", "AwareDelayMs", 400, ini);
        { int sp = (int)GetPrivateProfileIntA("Summon", "SummonPassiveMs", 3000, ini); g_cfg_sum_passive = sp < 0 ? 0 : sp > SUM_PASSIVE_MAX ? SUM_PASSIVE_MAX : sp; }  // user #13164
        g_cfg_spawnverify = GetPrivateProfileIntA("Summon", "SpawnVerify", 1, ini); g_cfg_fn_summon = GetPrivateProfileIntA("Summon", "FightNowSummon", 1, ini); g_cfg_fn_arena = GetPrivateProfileIntA("Summon", "FightNowArena", 1, ini); g_cfg_tr_dist = GetPrivateProfileIntA("Summon", "Distance", 300, ini);
        g_cfg_picklog = DevIniInt("Debug", "PickLog", 0); Log("dev ini %s; PickLog %d (observe-only regular-enemy behaviour-code / action log, PICK lines)", DevIniPresent() ? "present" : "absent (developer probes off)", g_cfg_picklog);  // d154: dev ini only
        SwLoadIni(ini); g_ga_rage_pct = SwRagePct; g_cfg_gestlog = DevIniInt("Debug", "GestLog", 0); g_cfg_curselog = DevIniInt("Debug", "CurseLog", 0); g_cfg_bufflog = DevIniInt("Debug", "BuffLog", 0);  // d154: dev ini only
        g_cfg_realmlog = DevIniInt("Debug", "RealmLog", 0); g_cfg_cursediag = DevIniInt("Debug", "CurseDiag", 0); g_cfg_vanishdiag = DevIniInt("Debug", "VanishDiag", 0);
        Log("GestLog %d CurseLog %d BuffLog %d RealmLog %d CurseDiag %d VanishDiag %d (dev ini, observe-only: GEST gesture slot changes, CURSE effect-kind mask per enemy, BUFF ApplyBuff rows, REALM pool flips, CURSEDIAG state words, VANISH snapshots + DELETE stacks)", g_cfg_gestlog, g_cfg_curselog, g_cfg_bufflog, g_cfg_realmlog, g_cfg_cursediag, g_cfg_vanishdiag); ProbeInstall();
    g_mv_audit = DevIniInt("Debug", "ForceAudit", 0);  // d118 FORCEAUDIT log of every forced move (developer-only)
    if (n3kb_classify(B) == N3KB_UNKNOWN && !g_gr_port) { AiMasterLock(); Log("AI overhaul: game build not checked for the AI (stamp unknown): every AI feature and extra spawn OFF"); }
}
static DWORD WINAPI Worker(LPVOID x) {
    {   // TASK #142228 (human #142225): the updater never rewrites an ini, so carry changed/added shipped defaults in before any setting is read
        WkIniDefaults();
    }
    Sleep(45000);  // let the loader + BossRematch finish patching, then chain
    GrVerify();  // .text is decrypted by now: log how many rvas.json entries are found (game RVAs ...)
    if (DevIniInt("Debug", "CrashLog", 0)) ClInstall();  // AI overhaul d87 fault recorder (CRASH? lines), developer-only
    if (DevIniInt("Debug", "DumpExe", 0)) { __try { TrDumpImage(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("DUMPEXE: exception"); } }  // developer-only
    { const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)(uintptr_t)B; const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)((uintptr_t)B + dos->e_lfanew);
      Log("GAME LAYOUT: TimeDateStamp 0x%08lX, known-build check %d -> %s structure offsets", (unsigned long)nt->FileHeader.TimeDateStamp, n3kb_classify((uintptr_t)B), TrIsDlc2() ? "DLC2" : "v2.02"); }
    ArLoadGame();  // immutable facts loaded before installing any hook that can publish AutoMoves
    // sanity: verify prologues before hooking
    WkHookCore();
    {   // arena swap: config, table, MissionRequestById hook
        char ini[MAX_PATH]; TrIniPath(ini);
        WkArenaPracticeIni(ini);
        WkSummonIni(ini);
        g_cfg_preload = GetPrivateProfileIntA("ArenaSwap", "Preload", 0, ini);
        g_cfg_preload_max = GetPrivateProfileIntA("ArenaSwap", "PreloadMax", 3, ini);
        g_cfg_hook = GetPrivateProfileIntA("ArenaSwap", "HookFightNow", 0, ini);
        g_cfg_bossdist = GetPrivateProfileIntA("ArenaSwap", "BossDistance", 900, ini); g_cfg_anchor = GetPrivateProfileIntA("ArenaSwap", "BossAnchor", 1, ini);
        g_cfg_ambient = GetPrivateProfileIntA("ArenaSwap", "PreloadAmbient", 0, ini);
        DrPublish();
        if (g_dr_loadini && !g_dr_ini_done) { g_dr_loadini(ini); g_dr_ini_done = 1; }
        WkArenaModeIni(ini);
        WkFadeExports(ini);
        WkArenaReqHook();
    }
    {   // user #6789 return gate + #6781 gold Ki bar
        char ini[MAX_PATH]; TrIniPath(ini);
        WkGateKiIni(ini);
        WkKiActIni(ini);
        WkMovesAiIni(ini);
        WkAiOverhaulIni(ini);
        WkGateDbgIni(ini);
        WkGateHooks(ini);
        WkGoldKiIni(ini);
    }
    HookDeathBlowCond();
    HookPump();
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\Nioh3Training.cmd", g_dir);
    DeleteFileA(p);   // d102: commands left over from an earlier run were executed on the title screen (player at 0,0,0) and wiped by the first level load
    for (;;) {
        DrPublishRetry();
        Sleep(100);
        if (g_have) continue;
        {   // d102: the file waits (and is kept) until a mission is loaded: a real player with a sane Ki bar
            float kc = 0, km = 0; int ok = 0; __try { const uint64_t pl = PlayerChar(); float pp[4] = {0, 0, 0, 0}; ok = pl && RxPlayerKi(pl, &kc, &km) && km > 0 && km < 1000000.f && PlayerPos(pp) && (fabsf(pp[0]) + fabsf(pp[1]) + fabsf(pp[2])) > 10.f; }   /* the title screen has a player too: Ki sane, position 0,0,0 */ __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
            if (!ok) continue;
        }
        HANDLE h = CreateFileA(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0);
        if (h == INVALID_HANDLE_VALUE) continue;
        DWORD r = 0; char buf[4095]; ReadFile(h, buf, sizeof buf - 1, &r, 0); CloseHandle(h);
        DeleteFileA(p);
        buf[r] = 0;
        if (r) { memcpy(g_cmd, buf, r + 1); InterlockedExchange(&g_have, 1); }
    }
    return 0;
}

static void DrHostTick(int slot, void (*fn)(void)) { N3TickRegister(slot, fn); }

// Resolve Nioh3DarkRealm.dll. The root ASI loader runs this DllMain before Nioh3Engine.asi's
// worker has loaded Mods/DarkRealm/Nioh3DarkRealm.dll, so a miss here is not final.
// Retries run from the worker and the pump until 60 s. Fight now tries once more and logs once.
static void DrPublishRetry(void) {
    if (g_dr_ready) return;
    if (!g_dr_t0) g_dr_t0 = GetTickCount();
    if (GetTickCount() - g_dr_t0 > 60000) return;
    DrPublish();
}

static int DrPublish(void) {
    TpPublish();  // batch C: DarkRealm's host table hands it the Trips tool's arena rows
    if (g_dr_ready) return 1;
    if (InterlockedCompareExchange(&g_dr_lock, 1, 0) != 0) return g_dr_ready;
    int ok = 0;
    // C2: the cross-world path is the Trips tool's (tools/trips/trips_xworld.h); same DarkRealm ABI, the tool's Nioh3Trips_Xw* exports
    HMODULE m = GetModuleHandleW(L"Nioh3Trips.dll");
    if (m) {
        DarkRealmApi* (*getApi)(void) = (DarkRealmApi* (*)(void))GetProcAddress(m, "Nioh3Trips_XwApi");
        DrStateView* (*state)(void) = (DrStateView* (*)(void))GetProcAddress(m, "Nioh3Trips_XwState");
        void (*attach)(const DrHost*) = (void (*)(const DrHost*))GetProcAddress(m, "Nioh3Trips_XwAttach");
        g_dr_loadini = (void (*)(const char*))GetProcAddress(m, "Nioh3Trips_XwLoadIni");
        g_dr_cellcap = (int (*)(int))GetProcAddress(m, "Nioh3Trips_XwCellCapSet");
        g_dr_cellstats = (int (*)(uint64_t*, uint64_t*, uint64_t*, uint64_t*, uint64_t*))GetProcAddress(m, "Nioh3Trips_XwCellStats");
        DrStateView* v = (getApi && state && attach) ? state() : 0;
        if (v && v->api && v->xw && v->xr && v->xs) {
            ok = 1;
            g_dr_p = v->api;
            g_xw_p = v->xw; g_xr_p = v->xr; g_xs_p = v->xs;
            if (v->ps) g_ps_p = v->ps;
            if (v->ps_row) g_ps_row_p = v->ps_row;
            if (v->ps_far) g_ps_far_p = v->ps_far;
            if (v->xw_busy) g_xw_busy_p = v->xw_busy;
            if (v->cfg_xearly) g_cfg_xearly_p = v->cfg_xearly;
            if (v->cfg_xcells) g_cfg_xcells_p = v->cfg_xcells;
            if (v->cfg_xaoskip) g_cfg_xaoskip_p = v->cfg_xaoskip;
            if (v->cfg_xforce) g_cfg_xforce_p = v->cfg_xforce;
            DrHost h;
            memset(&h, 0, sizeof h);
            h.TickRegister = DrHostTick;
            h.Warp = Warp;
            h.BossModeEnd = BossModeEnd;
            h.CharMgr = CharMgr;
            h.EntryLs = EntryLs;
            h.FadeWant = FadeWant;
            h.FightNowEntry = FightNowEntry;
            h.FindRow = FindRow;
            // h.LoadGates / h.PsFarTick stay 0 (C2: both moved to the Trips tool; it calls its own). Warp, BossModeEnd, CharMgr, EntryLs,
            // FadeWant, FightNowEntry, FindRow, ResEntry, HomeCapture, StageLog, AreaObjPending, cfg_enable, rows, tr and rh are not read
            // by the tool any more (its own objects); they stay filled for the ABI.
            h.DbgTimeScale = DbgTimeScale;
            h.PoolAdd = PoolAdd;
            h.ResEntry = ResEntry;
            h.NativeMissionRow = NativeMissionRow;
            h.HomeCapture = HomeCapture;
            h.StageLog = StageLog;
            h.AreaObjPending = AreaObjPending;
            h.dbg_frozen = &g_dbg_frozen;
            h.cfg_enable = &g_cfg_enable;
            h.cfg_fn_summon = &g_cfg_fn_summon;
            h.native_roster = &g_native_roster;
            h.pick = &g_pick;
            h.rows = g_rows;
            h.nrows = &g_nrows;
            h.tr = &g_tr;
            h.rh = &g_rh;
            h.DlcBlockMission = TrDlcBlockMission;
            attach(&h);
            if (g_dr_loadini && !g_dr_ini_done) {
                char ini[MAX_PATH]; TrIniPath(ini);
                g_dr_loadini(ini);
                g_dr_ini_done = 1;
            }
            InterlockedExchange(&g_dr_ready, 1);
            Log("cross-world path (Trips tool) attached after %lu ms (thread %lu)", GetTickCount() - g_dr_t0, GetCurrentThreadId());
        }
    }
    if (!ok) InterlockedExchange(&g_dr_lock, 0);
    return ok;
}

DWORD WINAPI TrPagesThread(LPVOID x);  // menu/training_pages.cpp: Training's own menu tabs (Page Provider), once Core v4 is up
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        // Layout 2: g_dir is this module's folder (Mods\Training\ in Layout 2, game root in Layout 1);
        // g_game_dir stays the game exe folder (for AsScan package/data and root fallback).
        if (!GetModuleFileNameA(h, g_dir, sizeof g_dir)) GetModuleFileNameA(0, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        if (GetModuleFileNameA(0, g_game_dir, sizeof g_game_dir)) {
            char* s = strrchr(g_game_dir, '\\'); if (s) *s = 0;
        }
        LogStart();  // #184508: file writes off the game threads
        GrInit(B, Log);  // after g_dir: Log() needs the folder (#99090)
        Log("Nioh3Training probe loaded, base %p", (void*)B);
        g_dr_t0 = GetTickCount();
        DrPublish();  // often misses here; the worker and the pump retry for 60 s
        CreateThread(0, 0, Worker, 0, 0, 0);
        CreateThread(0, 0, TrPagesThread, 0, 0, 0);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}

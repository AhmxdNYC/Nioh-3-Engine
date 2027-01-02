// ai_run.h - the AI overhaul as a whole: the features in their order, their settings (Nioh3EnemyAI.ini) and the game-thread tick.
// enemyai.c calls AiStart once (game code decrypted, before its tick exists) and AiTick every game frame. Guide: docs/engineer/ENEMY-AI.md.
#pragma once
#include "ai_host.h"        // everything from outside: tools, hooks, offsets
#include "dev_ini.h"
#include "ini_sec.h"
#include "group_ai.h"       // [GroupAI] attack slots, attack rate
#include "reactions.h"      // [Reactions] enemies punish openings (heal, items, ninjutsu, weapon switch, bow aim, dodges, low Ki)
#include "encounter_cfg.h"  // [Encounter] who is in the fight, [Roles] how much roles count
#include "ki_regen.h"       // [KiRegen]
#include "squad_rules.h"    // [SquadRules] tag-team rules
#include "pressure.h"       // [Pressure] heat from the player's hit strings
#include "aggmeter.h"       // [AggMeter] aggression numbers, log only
#include "flank.h"          // angles around the player, the instant turn
#include "deflect_ai.h"     // [Deflect] [Evade] bosses answer a repeated attack
#include "tempo.h"          // [Tempo] lull breaker, passivity punisher
#include "readpunish.h"     // [ReadPunish] a dodge into a fast poke; seen_tick.h: what each enemy has seen you do
#include "steer.h"          // [Flank] everybody without an attack slot has a job: flank, cut off, press
#include "ledge.h"          // [Ledge] over a step instead of to and fro in front of it
#include "lane.h"           // [Flank] Narrow: rows in a corridor instead of a heap
#include "steer_tick.h"
#include "burst.h"          // [GroupAI] OneBurst: one burst attack at a time
#include "iframe_tick.h"    // [GroupAI] RespectIFrames: no attack on somebody who cannot be hit
#include "slots_tick.h"     // [GroupAI] who attacks now, who is next
#include "breakoff.h"       // [GroupAI] BreakOff: no string of attacks into thin air
#include "still.h"          // [GroupAI] StillMs: nobody just stands there
#include "breakout.h"       // [Pressure] a way out of a combo
#include "spin_punish.h"    // [SpinPunish] into the gap of the Severing Spin
#include "axe_loop.h"       // [LoopPunish] Tornado Edge, Mad Spinner, Windmill
#include "area_tick.h"      // [AreaPunish] the other martial arts that clear a whole group: free once
#include "scream_tick.h"    // [Scream] an ally uses the scream that holds you
#include "pulse.h"
#include "rest.h"           // you kneel at a shrine
#include "cue.h"            // the drum and the flash of an ambush
#include "secondwind.h"     // [SecondWind]
#include "elite.h"          // [Spawns] every spawn rule
#include "wave_show.h"      // the wave fights
#include "entrance_test.h"  // developer test
#include "ambush_site.h"    // does the ground here do for an ambush?
#include "ledge_tick.h"
#include "unstick.h"
#include "unstick_tick.h"
#include "clip_tick.h"      // nobody of ours below the ground
#include "ambush.h"         // [Spawns] Ambushes: where and when a wave fight starts
#include "pursuit.h"        // [Pursuit] who fights you stays on you; what runs past in front of him he notices
#include "pursuit_tick.h"
#include "online.h"         // online co-op: off, and what the next stages have to know
#include "ai_master.h"      // [AiMaster] the one switch
#include "master_key.h"     // [AiMaster] SwitchKey: the shortcut for it
#include "red_moves.h"      // [Spawns] NewRedAttacks: other attacks are the burst attacks
#include "boss_curse.h"     // [Spawns] BossCurse: the bosses of the next one carry the curse of the Journey
#include "field_boss.h"     // [Spawns] NewFieldBosses, NewMissionBosses: 25 more bosses in the open field, 23 in main missions
static int NwHers(uint64_t a) { for (int i = 0; i < FB_ALL; ++i) if (NwLeft(FbR(i)) && g_fb[i].st != FB_AWAY && g_fb[i].a[0] == a) return 1; return 0; }   // new_boss.h
static int FbMember(uint32_t h) { if (h) for (int i = 0; i < FB_ALL; ++i) if (g_fb[i].st != FB_AWAY) for (int k = 0; k < 4; ++k) if (g_fb[i].h[k] == h) return 1; if (h) for (int i = 0; i < FB_NWITH; ++i) if (g_fw[i].st) for (int k = 1; k < 4; ++k) if (g_fw[i].h[k] == h) return 1; return 0; }   // elite.h: a new boss and his company take no room from our groups
#include "field_map.h"      // [Spawns] BossMarkers: where they are, on the game's map
#include "empty_ground.h"   // [Spawns] EmptyGround: a few small groups where nobody stands
#include "load_keep.h"      // whom a load left standing of the two above
#include "archer.h"         // [Spawns] ArcherRate: human archers shoot more often
#include "map_travel.h"     // [Spawns] BossTravel: go there at once (for testing)

static void AiStart(void) {
    char ini[MAX_PATH]; AiPath(ini, sizeof ini, "Nioh3EnemyAI.ini");
    AiSitesFind();
    if (!AI_NEED("AI overhaul", AO_ENEMYFLAG) || !Grva(0x4745348) || !Grva(0x8C8C00) || !Grva(0x66C4A8)) {
        Log("AI overhaul off: the enemy list or the move function was not found on this game version (the [BossAI] settings still work)"); const N3RunMindApi* q = AiMinds(); if (q) q->here(AI_TAG, N3RM_CANNOT); return; }
    g_ai_audit = DevIniInt("Debug", "ForceAudit", 0);
    TeInstall(); g_rx_entering = LwEntering; GaLoadIni(ini); GaInstall(); AqLoadIni(ini); RxLoadIni(ini); EcLoadIni(ini); ElLoadIni(ini); KrLoadIni(ini); FrcLoadIni(ini);
    LdLoadIni(ini); UsLoadIni(ini); PqLoadIni(ini); StLoadIni(ini); StInstall(); IfInstall(); BuLoadIni(ini); BuInstall(); BoLoadIni(ini); StlLoadIni(ini); g_rx_slot = GaForceMay; PrLoadIni(ini); TpLoadIni(ini); RpnLoadIni(ini); SpLoadIni(ini); SxLoadIni(ini); AlLoadIni(ini); GcLoadIni(ini); DaLoadIni(ini); SqLoadIni(ini); SwLoadIni(ini); g_ga_rage_pct = AiRagePct; SwInstall();   // the code search (70 ms) here, not in the first frame of the game
    if ((g_el_camps || g_bx_on) && !(AI_NEED("[Spawns]", AO_DEMON, AO_CARNAGE) && Grva(0x45B9E40))) g_el_camps = g_el_pockets = g_bx_on = 0;   // never blind in a Demon scroll
    if (g_el_camps) { ScInstall(); GvInstall(); LwInstall(); AsInstall(); AbLoadIni(ini); SoInstall(); g_rx_gone = SoGone; if (g_bx_on) HcInstall(); }   // the code searches here, not in the middle of a frame
    RxWakeInstall(); PqInstall(); g_sn_most = g_pq_enable ? SnMostRead(ini) : 0; SnInstall(); FrFindSite(); GrInstall();
    g_rm_on = GetPrivateProfileIntA("Spawns", "NewRedAttacks", 1, ini) != 0; Log("RED ATTACKS: other attacks are the burst attacks %s (%d move files, %d attacks)", g_rm_on ? "on" : "off", RM_NFILE, RM_NROW);
    g_bs_on = GetPrivateProfileIntA("Spawns", "BossSwaps", 1, ini) != 0; g_fr_want = GetPrivateProfileIntA("Spawns", "FieldBossesReturn", 1, ini) != 0; Log("BOSS SWAP %s, FIELD BOSSES return %s", g_bs_on ? "on" : "off", g_fr_want ? "on" : "off");
    g_fb_on = GetPrivateProfileIntA("Spawns", "NewFieldBosses", 1, ini) != 0; g_fb_co = GetPrivateProfileIntA("Spawns", "NewBossCompany", 1, ini) != 0; g_mb_on = GetPrivateProfileIntA("Spawns", "NewMissionBosses", 1, ini) != 0; g_fm_on = GetPrivateProfileIntA("Spawns", "BossMarkers", 0, ini) != 0; FmInstall(); Log("FIELD BOSS: %d new ones %s, MISSION BOSS: %d new ones %s, BOSS MARKERS %s", FB_N, g_fb_on ? "on" : "off", MB_N, g_mb_on ? "on" : "off", g_fm_on ? "on" : "off");
    g_bc_on = GetPrivateProfileIntA("Spawns", "BossCurse", 1, ini) != 0; BcInstall(); Log("BOSS CURSE %s%s", g_bc_on ? "on" : "off", g_bc_fn ? "" : ", not on this game version");
    g_ar_pct = ArClamp((int)GetPrivateProfileIntA("Spawns", "ArcherRate", 150, ini)); ArInstall(); Log("ARCHERS: human archers shoot at %d %% of the game's rate", g_ar_pct);
    g_eg_on = GetPrivateProfileIntA("Spawns", "EmptyGround", 1, ini) != 0; g_ab_ignore = EgHidden; g_ab_eg = g_eg_on; Log("EMPTY GROUND: %d groups %s", EG_N, g_eg_on ? "on" : "off");
    g_mt_on = GetPrivateProfileIntA("Spawns", "BossTravel", 0, ini) != 0; g_mt_key = GetPrivateProfileIntA("Spawns", "BossTravelKey", 45, ini); if (g_mt_key < 0 || g_mt_key > 254) g_mt_key = 45; MtInstall();
    AiChoose(AiChoiceRead(ini), 1); AiOwners(); g_am_want = AiMasterRead(ini); g_am_ready = 1; OnInstall(); AiMasterApply(AiMayRun(AiWanted(), lg_on(), AiKnowsBosses(), 0, g_ai_tier));
    Log("AI overhaul ready: %s (%s)", g_am_state ? "on" : "off", ini);
}
// One feature: a fault costs it this one frame, the others go on. Five of them, each within a minute of the one before, switch it off for the session. (Until 2026-12-25 the first one did: a single read of an enemy the
// game was just taking away would have ended all spawns, ambushes or second winds until the game was closed.)
static int AiFaults(int* n, ULONGLONG* t, const char* name, DWORD code) {   // 1 = off from now on
    const ULONGLONG now = GetTickCount64(); if (now - *t > 60000) *n = 0; *t = now; if (++*n > 5) return 1;
    Log(*n < 5 ? "%s: exception %08lX (number %d in a row, it goes on)" : "%s: exception %08lX (number %d in a row): OFF for this session", name, code, *n); return *n == 5; }
#define AI_STEP(call, name, stop) __try { call; } __except (EXCEPTION_EXECUTE_HANDLER) { static int n; static ULONGLONG t; if (AiFaults(&n, &t, name, GetExceptionCode())) { stop; } }
// What the whole tick costs, one line per 10 s of a fight of 3 or more: for the big rooms of a run. The clock is read twice a frame.
static struct { LONGLONG sum, max; int n, live; ULONGLONG from; } g_ac;
static void AiCost(LONGLONG t) {
    static LARGE_INTEGER f; const ULONGLONG now = GetTickCount64(); if (g_ga_tab.live < 3) { if (g_ac.n && now - g_ac.from > 60000) memset(&g_ac, 0, sizeof g_ac); return; }
    if (!f.QuadPart) QueryPerformanceFrequency(&f); if (!g_ac.n) g_ac.from = now; ++g_ac.n; g_ac.sum += t; if (t > g_ac.max) g_ac.max = t; if (g_ga_tab.live > g_ac.live) g_ac.live = g_ga_tab.live;
    if (now - g_ac.from < 10000) return;
    Log("AI COST: up to %d enemies, %d frames: %.0f us a frame, at most %.0f us", g_ac.live, g_ac.n, 1e6 * (double)g_ac.sum / (double)f.QuadPart / g_ac.n, 1e6 * (double)g_ac.max / (double)f.QuadPart); memset(&g_ac, 0, sizeof g_ac); }
static void GuestTick(void) {   // adds.h: enemies another mod called
    static ULONGLONG t; const ULONGLONG now = GetTickCount64(); if (now - t < 250) return; t = now; const N3SummonApi* s = AiSummon(); if (!s || g_ai_run) { g_guest_n = 0; return; }
    uint64_t l[RX_LIST_GUARD]; static uint32_t h[RX_LIST_GUARD]; const int n = RxList(l, RX_LIST_GUARD), was = g_guest_n; for (int i = 0; i < n; ++i) h[i] = ActorHandle(l[i]); AdGuests(h, n, s->enemy_is); for (int i = 0; i < g_guest_n; ++i) DaForget(g_guest_h[i]);   // a number used again: he is no boss of ours
    if (g_guest_n > was) Log("GUESTS: %d enemies another mod called fight here: played like the others, counted by no group of ours", g_guest_n); }
static void AiTick(void) {
    if (!g_am_ready) return; LARGE_INTEGER t0, t1; QueryPerformanceCounter(&t0); AiPlayTick(); RxFrame(1);
    __try { OnTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { static int once; g_on.on = 1; g_on.ready = 0; if (!once++) Log("ONLINE: exception %08lX: the overhaul stays off", GetExceptionCode()); }   // the one that may not fail even once
    AI_STEP(MkTick(), "SWITCH KEY", (void)0)
    AI_STEP(AiMasterWatch(), "AI overhaul switch", (void)0)
    AI_STEP(AiHitsWant(), "AI overhaul hits", (void)0)
    AI_STEP(SwTick(), "SECONDWIND", g_sw_on = 0)
    AI_STEP(PulseTick(), "PULSE", g_pu_on = 0; g_pu_t0 = 0)
    AI_STEP(GaTypeTick(), "GROUPAI types", InterlockedIncrement(&g_ga_n_fault))
    AI_STEP(RxTick(), "REACT", InterlockedIncrement(&g_rx_n_fault); g_rx_pending = 0)
    AI_STEP(SqTick(), "SQUAD", InterlockedIncrement(&g_sq_n_fault))
    AI_STEP(AqTick(), "AGG", g_aq_on = 0)
    AI_STEP(DaTick(), "DEFLECT", g_da_on = 0)
    AI_STEP(TpTick(), "TEMPO", g_tp_on = 0; g_tp_ext = 0)
    AI_STEP(SeTick(), "SEEN", SeClear())
    AI_STEP(RpnTick(), "READPUNISH", g_rpn_on = 0)
    AI_STEP(PrTick(), "PRESSURE", g_pr_on = 0; g_pr_bonus = 0)
    AI_STEP(StTick(), "FLANK", g_st_on = 0)
    AI_STEP(LdTick(), "LEDGE", g_ld_on = 0; memset((void*)g_ld_l, 0, sizeof g_ld_l))
    AI_STEP(UsTick(), "UNSTICK", g_us_on = 0; memset((void*)g_us_l, 0, sizeof g_us_l))
    AI_STEP(CtTick(), "CLIP check", g_sc_open = 0)
    AI_STEP(PqTick(), "PURSUIT", g_pq_enable = 0; memset((void*)g_pq_sel, 0, sizeof g_pq_sel))
    AI_STEP(SnTick(), "BASE sections", SnStop(); g_sn_most = 0)
    AI_STEP(BuTick(), "BURST", g_bu_on = 0)
    AI_STEP(IfTick(), "IFRAME", g_if_on = 0; g_if_safe = 0)
    AI_STEP(SpTick(), "SPINPUNISH", g_sp_on = 0; g_ga_free_c = 0)
    AI_STEP(AlTick(), "LOOPPUNISH", g_al_on = 0; g_ga_free_c = 0)
    AI_STEP(GcTick(), "AREAPUNISH", g_gc_on = 0; g_ga_free_c = 0)
    AI_STEP(SxTick(), "SCREAM", g_sx_on = 0)
    AI_STEP(SlotTick(), "GROUPAI slots", InterlockedIncrement(&g_ga_n_fault))
    AI_STEP(BoTick(), "BREAKOFF", g_bo_on = 0)
    AI_STEP(StlTick(), "STILL", g_stl_ms = 0)
    AI_STEP(RestTick(), "REST", (void)0)
    g_dlc_shut = N3DlcShutBits();
    AI_STEP(GuestTick(), "GUESTS", g_guest_n = 0)
    AI_STEP(JoTick(), "JAILER ONI", g_jo_bad = 9)
    AI_STEP(GgTick(), "GRUDGE SPIRITS", g_gr_bad = 9)
    AI_STEP(BsTick(), "BOSS SWAP", g_bs_bad = 9)
    AI_STEP(RmTick(), "RED ATTACKS", g_rm_bad = 9)
    AI_STEP(FrTick(), "FIELD BOSSES", g_fr_at = 0; g_fr_live = 0)
    AI_STEP(BcSwaps(), "BOSS CURSE", g_bc_bad = 9)
    AI_STEP(LkTick(), "LOAD KEEP", g_lk.n = 0)
    AI_STEP(FbTick(), "FIELD BOSS", g_fb_bad = 1)
    AI_STEP(EgTick(), "EMPTY GROUND", g_eg_bad = 1)
    AI_STEP(ArTick(), "ARCHERS", (void)0)
    AI_STEP(FmTick(), "BOSS MARKERS", g_fm_f[0] = 0)
    AI_STEP(MtTick(), "BOSS TRAVEL", g_mt_on = 0; g_mt.st = 0)
    AI_STEP(ElTick(), "ELITE spawns", g_el_camps = 0; g_elq_n = 0; g_el_cur_camp = -1)
    AI_STEP(TeTick(), "ENTRANCE test", g_te_on = 0)
    AI_STEP(WsTick(), "WAVES test", g_ws.on = 0)
    AI_STEP(AbTick(), "AMBUSH", g_ab_on = 0)
    AI_STEP(AsTick(), "AMBUSH sites", g_te_on = 0)
    AI_STEP(KrTick(), "KIREGEN", InterlockedIncrement(&g_kr_n_fault))
    RxFrame(0); QueryPerformanceCounter(&t1); AiCost(t1.QuadPart - t0.QuadPart);
}

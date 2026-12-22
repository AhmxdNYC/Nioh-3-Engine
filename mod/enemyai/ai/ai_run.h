// ai_run.h - the AI overhaul as a whole: the features in their order, their settings (Nioh3EnemyAI.ini) and the game-thread tick.
// enemyai.c calls AiStart once (game code decrypted, before its tick exists) and AiTick every game frame. Guide: docs/engineer/ENEMY-AI.md.
#pragma once
#include "ai_host.h"        // everything from outside: tools, hooks, offsets
#include "dev_ini.h"
#include "group_ai.h"       // [GroupAI] capped and staggered attack turns, attack rate
#include "reactions.h"      // [Reactions] enemies punish openings (heal, items, ninjutsu, weapon switch, bow aim, dodges, low Ki)
#include "encounter_cfg.h"  // [Encounter] who is in the fight, [Roles] how much roles count
#include "ki_regen.h"       // [KiRegen]
#include "squad_rules.h"    // [SquadRules] tag-team rules
#include "pressure.h"       // [Pressure] heat from the player's hit strings
#include "aggmeter.h"       // [AggMeter] aggression numbers, log only
#include "flank.h"          // [Flank] enemies spread around the player
#include "deflect_ai.h"     // [Deflect] [Evade] bosses answer a repeated attack
#include "repeat_esc.h"     // [Repeat] repetition makes enemies faster
#include "tempo.h"          // [Tempo] lull breaker, passivity punisher
#include "readpunish.h"     // [ReadPunish] a dodge into a fast poke
#include "breakout.h"       // [Pressure] a way out of a combo
#include "pulse.h"
#include "secondwind.h"     // [SecondWind]
#include "elite.h"          // [Spawns] every spawn rule
#include "ai_master.h"      // [AiMaster] the one switch

static void AiStart(void) {
    char ini[MAX_PATH]; AiPath(ini, sizeof ini, "Nioh3EnemyAI.ini");
    AiSitesFind();
    if (!AI_NEED("AI overhaul", AO_ENEMYFLAG) || !Grva(0x4745348) || !Grva(0x8C8C00) || !Grva(0x66C4A8)) {
        Log("AI overhaul off: the enemy list or the move function was not found on this game version (the [BossAI] settings still work)"); return; }
    g_ai_audit = DevIniInt("Debug", "ForceAudit", 0);
    GaLoadIni(ini); GaInstall(); AqLoadIni(ini); RxLoadIni(ini); EcLoadIni(ini); ElLoadIni(ini); KrLoadIni(ini); FrcLoadIni(ini);
    FkLoadIni(ini); PrLoadIni(ini); ReLoadIni(ini); TpLoadIni(ini); RpnLoadIni(ini); DaLoadIni(ini); SqLoadIni(ini); SwLoadIni(ini); g_ga_rage_pct = SwRagePct;
    if ((g_el_camps || g_bx_on) && !(AI_NEED("[Spawns]", AO_DEMON, AO_CARNAGE) && Grva(0x45B9E40))) g_el_camps = g_el_pockets = g_bx_on = 0;   // never blind in a Demon scroll
    if (g_el_camps) { ScInstall(); GvInstall(); if (g_bx_on) HcInstall(); }   // the code searches here, not in the middle of a frame
    g_am_want = AiMasterRead(ini); g_am_ready = 1; AiMasterApply(g_am_want && lg_on() && AiKnowsBosses());
    Log("AI overhaul ready: %s (%s)", g_am_state ? "on" : "off", ini);
}
// One feature: a fault turns it off for the session and is logged once, the others go on.
#define AI_STEP(call, name, stop) __try { call; } __except (EXCEPTION_EXECUTE_HANDLER) { static int once; stop; if (!once++) Log("%s: exception %08lX", name, GetExceptionCode()); }
static void AiTick(void) {
    if (!g_am_ready) return;
    AI_STEP(AiMasterWatch(), "AI overhaul switch", (void)0)
    AI_STEP(AiHitsWant(), "AI overhaul hits", (void)0)
    AI_STEP(SwTick(), "SECONDWIND off", g_sw_on = 0)
    AI_STEP(PulseTick(), "PULSE off", g_pu_on = 0; g_pu_t0 = 0)
    AI_STEP(GaTypeTick(), "GROUPAI types", InterlockedIncrement(&g_ga_n_fault))
    AI_STEP(RxTick(), "REACT", InterlockedIncrement(&g_rx_n_fault); g_rx_pending = 0)
    AI_STEP(SqTick(), "SQUAD", InterlockedIncrement(&g_sq_n_fault))
    AI_STEP(AqTick(), "AGG off", g_aq_on = 0)
    AI_STEP(FkTick(), "FLANK off", g_fk_on = 0)
    AI_STEP(DaTick(), "DEFLECT off", g_da_on = 0)
    AI_STEP(TpTick(), "TEMPO off", g_tp_on = 0; g_tp_ext = 0)
    AI_STEP(RpnTick(), "READPUNISH off", g_rpn_on = 0)
    AI_STEP(ReTick(), "REPEAT off", g_re_on = 0)
    AI_STEP(PrTick(), "PRESSURE off", g_pr_on = 0; g_pr_bonus = 0)
    AI_STEP(ElTick(), "ELITE spawns off", g_el_camps = 0; g_elq_n = 0; g_el_cur_camp = -1)
    AI_STEP(KrTick(), "KIREGEN", InterlockedIncrement(&g_kr_n_fault))
}

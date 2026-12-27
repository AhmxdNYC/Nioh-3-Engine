#include "../common/gdi_dib.h"
#include "../common/overlay_wnd.h"
#include "../common/xinput_raw.h"
#include "../common/card_confirm.h"  // 2.0.16-test11: the result card's confirm read, shared with Boss Rush's end card
#include "../shared/result_card.h"   // 2.0.16-test11: the card's pop-up timing and dismiss rule, shared with Boss Rush's end card
#include "../shared/hud_place.h"     // 2.0.16-test11: the meter's place rule, shared with the Boss Rush HUD
#include "../shared/bm_api.h"  // Nioh3BossRematch_BossMatch. Missing export: scoring stays, no result card (TASK #196044).
#include "../shared/meter_onoff.h"  // human 2026-12-19: loaded = on, the Mods page is the only on/off (one-time migration)
// human #126496 / #126502: style meter, game side. Included by training.c after frame_meter_game.h. Scoring: style_meter.h (tests/style_meter_test.c).
// Runs from the FRAMEPROBE pump (FpTick, game thread, FpLock held): SmCapture before FmFeed, SmFeed after it. Not tied to Training / Practice:
// [StyleMeter] StyleMeter 1 installs the pump on its own (FpTick gate) and the player entry (FpPlayerTick gate) in any mission.
// Inputs (all read only; no game memory is written):
//   hits landed / taken  NfHpDamage (HP damage 787268 in the hit apply 329890) -> SmHpEvent: attacker of the hit (325F40) == the player = a hit landed
//                        on any actor (normal enemies too); victim = the player's HP = damage taken (also counted when Infinite health cuts it to 0).
//                        The hook is the existing one (HpDmgHookInstall, shared with Infinite health / damage multipliers / KiBreakNoFinisher); with
//                        StyleMeter 1 it is installed if nothing else did. Fallback when it cannot be installed: HP drops of the boss slots and of the player.
//   blocked hits         (BlockPct) the same hit apply: the player's hit on a live enemy (not the player, not same team) that did Ki damage (KiDamage
//                        844604 at 329E9D, PstKiDamage -> SmKiEvent; the existing PstKiHookInstall, installed for this if nothing else did)
//                        and did NOT take HP = the enemy guarded it (SmBlkQ, style_meter.h; a 0 HP call alone is the player's deflect, not a
//                        guard). Needs the HP hook. Shown as a "Blocked" pop-up. STYLE BLOCKDIAG lines (log only): see SmBd* below.
//   enemy hit window     g_fp[slot].pulse / open g_fpw windows of the boss slots (BvActor: Training bosses AND native bosses with a HUD HP bar,
//                        NativeSlotsTick) = the frame meter's 'active' signal.
//   player i-frames      FmPlayerIfrBits (frame meter I-FR signal); Ki pulse landed FmPlayerKiLanded (frame meter Ki check); action id g_fp[FP_PL].run.act.
// Drawing: own click-through topmost layered window (same approach as the frame meter: GDI into a 32-bit DIB, UpdateLayeredWindow), right side.
// Sprites: style/rank_atlas.png (approved set #126376) embedded with .incbin, decoded once with WIC (ole32 loaded at run time; no new link deps).
#include "style_meter.h"
#include "style_meter_fx.h"  // #127085 pop-ups + motion
#include "style_result.h"    // boss fight result card (average rank first boss hit -> boss death)
#include "style_tmtm.h"      // human 2026-11-26: crouch (TMTM) cancel count for the result card
#include "style_jump.h"  // human 2026-11-28: jump grace / Jump Dodge! / air bonus
#include "style_gap.h"   // human 2026-11-29: Gap Closer!
#include "style_juggle.h"
#include "style_dodge_near.h"  // human 2026-12-04: Samurai I-Frame Dodge! distance, Last-Second Dodge!, Ninja Perfect Evade!  // human 2026-12-04: Juggle Combo!
#include "style_displace.h"  // human: Displacement! (avoid an attack with a move that repositions, then counter)
#include "style_atlas_gen.h"
#define COBJMACROS
#include <wincodec.h>
#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)
__asm__(".section .rdata,\"dr\"\n\t.p2align 4\n\t.globl g_sm_png\ng_sm_png:\n\t.incbin \"style/rank_atlas.png\"\n\t.globl g_sm_png_end\ng_sm_png_end:\n\t.byte 0\n\t.text\n");
extern const unsigned char g_sm_png[], g_sm_png_end[];
#ifndef N3_STYLEMETER_DLL
static SmTmtmCfg g_tmc;  // crouch cancel ids (ini). The DLL writes Training's copy through SmHost.
#endif
static uint32_t g_cfg_flux_skill = SM_FLUX_SKILL;  // [StyleMeter] FluxSkill (human 2026-11-26)
static uint32_t g_cfg_grapple_skill = SM_GRAPPLE_SKILL;  // [StyleMeter] GrappleSkill (human 2026-11-26, 1.8.48)
#define SM_PAUSE_SKILLS 16  // human 2026-11-28 [StyleMeter] DrainPauseSkills: the drain stands still while one of these skill rows plays (SmSkillHold)
static uint32_t g_cfg_pause_sk[SM_PAUSE_SKILLS] = {0xBA40}; static int g_cfg_pause_n = 1;  // grapple
// human 2026-12-05 [StyleMeter] CancelGraceSkills / CancelGraceMs: Swift Step Heavy (skill 0xCCF6: 25563 -> 25564) holds the drain while it
// plays and CancelGraceMs after it ends (crouch-cancelled early or not), when a boss was within SlowMovePauseCm as it started.
// human 2026-12-05: spear Flying Monkey (skill 0xA6E1, 25158 X -> 25255) too, same 0.5 s grace. "skill:ms" sets one move's grace.
static uint32_t g_cfg_cg_sk[SM_PAUSE_SKILLS] = {0xCCF6, 0xA6E1}; static int g_cfg_cg_skms[SM_PAUSE_SKILLS] = {-1, -1}; static int g_cfg_cg_n = 2, g_cfg_cg_ms = 500;
// "0xCCF6, 0xA6E1:1000" -> ids + per-id grace ms (-1 = CancelGraceMs). Returns the count.
static int SmCgParse(const char* s, uint32_t* ids, int* ms, int max) {
    int n = 0;
    while (*s && n < max) {
        while (*s == ' ' || *s == ',' || *s == '\t') ++s;
        if (!*s) break;
        char* e = 0; const unsigned long v = strtoul(s, &e, 0);
        if (e == s) { ++s; continue; }
        s = e; int m = -1;
        if (*s == ':') { ++s; m = (int)strtol(s, &e, 10); if (e == s) m = -1; s = e; if (m > 3000) m = 3000; if (m < -1) m = -1; }
        ids[n] = (uint32_t)v; ms[n] = m; ++n;
    }
    return n;
}
#define SM_JUMP_ACTS 16  // human 2026-11-29 [StyleMeter] JumpActs: only these actions start an airtime (style_jump.h)
static uint32_t g_cfg_jump_acts[SM_JUMP_ACTS] = {1128, 25406, 25407, 25451, 25455, 25459, 25463, 25467, 2101, 2102, 2109}; static int g_cfg_jump_n = 11;  // 2101/2102/2109: out of combat (log 12:39); 25451/25455: in combat (13:55)
static uint32_t g_cfg_jump_again[SM_JUMP_ACTS] = {25467, 2109}; static int g_cfg_jump_again_n = 2;  // human 2026-11-29 [StyleMeter] JumpAgainActs: second jump (new drain pause)
#ifndef N3_STYLEMETER_DLL
static int g_cfg_sm_padfast;  // #169692 [StyleMeter] PadPollFast (SmPadSnap). The DLL writes Training's copy.
#endif
static int g_cfg_sm_keyfast;  // #169769 [StyleMeter] KeyScanFast (SmKeysNow)
static int g_cfg_purify_win = SM_PURIFY_WIN_MS;  // human 2026-11-28 [StyleMeter] PurifyWindowMs (Yokai Realm purify: SmPurifyStep)
static int g_cfg_high_cm = SM_BOSS_HIGH_CM;  // human 2026-11-30 [StyleMeter] BossHighPauseCm: the nearest boss this far above the player's ground: no drain (0 = off)
static uint64_t g_dpBcUse;  // human 2026-12-06: use key of the Block Counter! paid this tick (fed to SmDispStep next tick as noUse)
static int g_cfg_bc_pause = 1;  // human 2026-11-28 [StyleMeter] BlockCounterPause: a move that paid Block Counter! holds the drain through it (2026-12-06: any Block Counter!, was the parry row only)
// human 2026-11-28 Block Counter! ([StyleMeter] BlockCounter / BlockCounterPts / BlockCounterMs / BlockCounterActs; style_meter.h SmBlkCtrStep)
#define SM_BC_ACTS 16
static int g_cfg_bc = 1, g_cfg_bc_ms = SM_BC_MS, g_cfg_bc_nacts = 1; static float g_cfg_bc_pts = (float)SM_BC_PTS;
static int g_cfg_bc_nsk = SM_BC_SKILLS_N; static uint32_t g_cfg_bc_sk[SM_BC_ACTS] = {0x5EC0, 0x2A, 0x551, 0xE3A, 0xA6B0, 0x1075, 0xC090, 0x13DC, 0x99AF, 0xD67F, 0x37CD, 0x35C5, 0xEC73};  // human 2026-12-19: BlockCounterSkills (SM_BC_SKILLS_DEFAULT)
static uint32_t g_cfg_bc_acts[SM_BC_ACTS] = {0x16DC};  // spear Bracing Breeze: the parry row (Tomoe log 2026-11-28: only ever after its stance 0x6338)
static volatile LONG g_sm_plGuard;  // enemy hits that did Ki damage to the player since the last tick (SmKiEvent)
// user 2026-12-23 ("make sure style meter is fully reset upon reset ... it should act as if it was a fresh fight"): a fresh round bumps
// g_sm_fresh_gen; every tick-local tracker of SmFeed that carries meter state has a SM_FRESH() block right at its declaration that puts it
// back to its game-start value once per bump (tests/style_fresh_wiring_test.py fails on a new SmFeed static without one, or a KEEP reason).
static volatile LONG g_sm_fresh_gen;
#define SM_FR_CAT2(a, b) a##b
#define SM_FR_CAT(a, b) SM_FR_CAT2(a, b)
#define SM_FRESH() static LONG SM_FR_CAT(sm_fg_, __LINE__); if (SM_FR_CAT(sm_fg_, __LINE__) != g_sm_fresh_gen && ((SM_FR_CAT(sm_fg_, __LINE__) = g_sm_fresh_gen), 1))
static int g_sm_apNote; static char g_sm_apLbl[48];  // human 2026-12-07: AP chain multiplier step pop-up (set under g_sm_lock, shown with the other pop-ups)
static int g_sm_defNote; static char g_sm_defLbl[40];  // human 2026-11-28: defensive variety tier pop-up (set in SmFeed, shown with the other pop-ups)
static SmCfg g_smc; static SmState g_sm; static SmDispCfg g_dpc; static SmJumpCfg g_jc; static SmJump g_jmp; static SmGapCfg g_gc; static SmGap g_gap; static SmJugCfg g_jgc; static SmJug g_jug[N3T_SLOTS]; static SmDnCfg g_dnc = {SM_DN_NEAR_CM, SM_DN_STEP_CM, SM_DN_LEAD_MS, SM_DN_IFR_NEAR_CM}; static SmDn g_dn; static volatile LONG g_sm_enemyMask;  // boss slots with a hit window open (SmCapture)
 static SRWLOCK g_sm_lock = SRWLOCK_INIT;
#define SM_DEF_X 200  // default meter place (StyleMeterX / Y = -1), 1/1000 of the game window: top left
#define SM_DEF_Y 270
static int g_cfg_sm_x = -1, g_cfg_sm_y = -1, g_cfg_sm_scale = 100, g_cfg_sm_alpha = 100;  // human #128855 StyleMeterOpacity %
static int g_cfg_sm_actlog, g_cfg_sm_movelog;
static int g_cfg_sm_ingame = 1;  // DrawInGame: 1 = meter + result card drawn into the game's frames by Nioh3EngineFix (OBS Game Capture records them)
static int g_cfg_sm_always;  // human #129172 AlwaysOn 1 = meter stays on screen (rank D, empty bar) between hits
static volatile LONG g_cfg_sm_classic;  // human 2026-12-04 [StyleMeter] ClassicRankColors 1 = the old medal rank colours (0 = Nioh gear colours)
static int g_cfg_sm_show = 1;  // human 2026-11-26 ShowMeter 0 = the meter (and its pop-ups / combo) is not drawn; scoring and the result card still run
#define SM_BAR_HK_DEF 1.7f  // = style_meter_draw.h default (#127273)
static float g_sm_bar_hk = SM_BAR_HK_DEF;  // human #129225 [StyleMeter] BarHeightPct (100 = 1.7x sprite gauge height), live
#define SM_BAR_HK g_sm_bar_hk
static int g_sm_letter_pct = 60;  // human #129306 [StyleMeter] LetterPct rank letter size (60 = old fixed SM_LETTER_PCT), live
#define SM_LETTER_PCT g_sm_letter_pct
#define SM_BAR_STYLE g_sm_bar_style
static int g_sm_letter_style = 0;  // human #129310 [StyleMeter] LetterStyle 1 = plain game-HUD serif text letter, 0 = sprite letter, live
#define SM_LETTER_STYLE g_sm_letter_style
static unsigned g_sm_bar_rgb = 0xA89A6Cu;  // human #129320 [StyleMeter] BarColor RRGGBB hex for the BarStyle 1 fill (default game gold), live
#define SM_GAME_BAR_RGB g_sm_bar_rgb
static int g_sm_bar_style = 0;  // human #129306 [StyleMeter] BarStyle 0 = shaded rank-colour bar, 1 = flat game-HUD bar (gold, dark outline, no sheen), live
static uint64_t g_sm_maRun;  // #127295 the player move (run key) that scored the martial art bonus (move log tag)
static uint64_t g_sm_swapRun;  // #127057 the player move (run key) that scored the weapon swap attack bonus (move log tag)  // human #126980: [StyleMeter] ActLog=1 logs every player action id change (finds stance/weapon swap, guardian, martial art ids)
static volatile LONG g_sm_hits, g_sm_taken, g_sm_thread, g_sm_vis, g_sm_rank, g_sm_gauge;  // g_sm_gauge in 1/1000
static int g_sm_enemy; static double g_sm_clock;
static int g_cfg_sm_lpfree = 1, g_cfg_sm_lpfreems = SM_LOOP_FREE_KI_MS;  // human 2026-11-25: [StyleMeter] LoopFreeHumanZeroKi / LoopFreeKiMs
// #127085 pop-ups + motion, game thread -> draw thread. [StyleMeter] PopUps 1 / Motion 1 (default on), PopUpMs, ShakePts.
static int g_cfg_sm_pops = 1, g_cfg_sm_motion = 1, g_cfg_sm_popms = SM_POP_LIFE_MS, g_cfg_sm_shakepts = SM_SHAKE_PTS;
static SRWLOCK g_smfx_lock = SRWLOCK_INIT; static SmPopQ g_smfx_q; static double g_smfx_shakeT = -1e18;
static double SmWallMs(void) { static LARGE_INTEGER f; LARGE_INTEGER c; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart * 1000.0 / (double)f.QuadPart; }
// one '<label> +pts' pop-up (any thread). Later bonuses (Perfect Ki, Martial Art, Stance Swap, Guardian Spirit) call this with their own label.
static void SmFxPop2(const char* label, float pts, float bonus) {
    if (!g_cfg_sm_pops || pts <= 0.f) return;
    AcquireSRWLockExclusive(&g_smfx_lock); SmPopPush2(&g_smfx_q, label, pts, bonus, SmWallMs(), g_cfg_sm_popms); ReleaseSRWLockExclusive(&g_smfx_lock);
}
static void SmFxPop(const char* label, float pts) { SmFxPop2(label, pts, 0.f); }
static void SmFxNote(const char* label) {  // human 2026-11-28: a pop-up line with no points (defensive variety tier)
    if (!g_cfg_sm_pops) return;
    AcquireSRWLockExclusive(&g_smfx_lock); SmPopPush2(&g_smfx_q, label, 0.f, 0.f, SmWallMs(), g_cfg_sm_popms); ReleaseSRWLockExclusive(&g_smfx_lock);
}
static void SmFxPopLoss(const char* label, float pts) {  // a loss (loop penalty): pts > 0 = the amount lost, queued negative, drawn "-N"
    if (!g_cfg_sm_pops || pts <= 0.f) return;
    AcquireSRWLockExclusive(&g_smfx_lock); SmPopPush2(&g_smfx_q, label, -pts, 0.f, SmWallMs(), g_cfg_sm_popms); ReleaseSRWLockExclusive(&g_smfx_lock);
}
static HWND g_sm_game;
// Boss fight result ([StyleMeter] ResultCard, default on with the meter). g_sr: game thread only (SmFeed). The card: g_smfx_lock.
static uint32_t g_sm_defl[SM_DEFLECT_SKILLS] = {SM_DEFLECT_SKILL}; static int g_sm_ndefl = 1;  // DeflectSkill list (low u16 of the skill word)
static float g_cfg_sr_hitpen = SR_HIT_PENALTY;  // ResultHitPenalty, hundredths (human 2026-11-26: 12.5)
static int g_cfg_sr_scale = SR_SCALE_PCT, g_cfg_sr = 1, g_cfg_sr_hold = SR_HOLD_PCT, g_cfg_sr_hold_sss = SR_HOLD_SSS_PCT, g_cfg_sr_hold_mid = SR_HOLD_MID_PCT, g_cfg_sr_delay = SR_END_DELAY_MS, g_cfg_sr_show = SR_SHOW_MS;
static SrFight g_sr;
static volatile LONG g_sm_versPct;  // human 2026-11-26: the versatility multiplier (%) shown on the variety banner
static volatile LONG g_sm_mileKind;  // human: the banner under the combo counter: 0 = combo milestone, 1 = move variety milestone (g_sm_comboMile = distinct moves)
static volatile LONG g_sm_combo, g_sm_comboMile, g_sm_comboMilePts, g_sm_comboMileGen;  // + the last combo milestone (hits, bonus) and its generation  // human: current combo (landed hits), published for the draw thread
// human 2026-12-15: summon window lock: while open, only the first same-team attacker scores as the spirit (others: g_sm_allyOther)
static volatile LONG g_sm_allyOpen, g_sm_allyOther; static volatile LONG64 g_sm_allyLock;
static volatile LONG g_sm_allyHits, g_sr_allyMask;  // SmHpEvent: hits on an enemy by a same-team actor (summoned guardian spirit), boss slots hit so
static volatile LONG g_sr_hitMask;  // SmHpEvent: bit s = the player's hit took HP off boss slot s since the last tick
static SrResult g_sr_card; static double g_sr_cardT = -1e18; static LONG g_sr_cardGen;
// One BossRematch entry. Bind once. A missing export keeps scoring and skips the result card.
static int (*g_sm_br_fn)(N3BossMatch*);
static int g_sm_br_ok, g_sm_br_tried, g_sm_br_badver;
static unsigned g_sm_br_tick;
static int g_sm_br_phase = -1, g_sm_br_in = -1, g_sm_br_slot = -2;
static int SmCardOn(void) { return g_cfg_sr && g_sm_br_ok; }
// 2.0.16-test8: Boss Rematch's Boss Rush hold (Nioh3BossRematch_RushResultHold: 1 while a run or its end card is up). Missing export = 0.
static int SmRushHold(void) {
    static int (*f)(void); static int tried;
    if (!f && !tried) { tried = 1; HMODULE rm = GetModuleHandleA("Nioh3BossRematch.dll"); if (!rm) rm = N3ModA("Nioh3BossRematch"); f = rm ? (int (*)(void))GetProcAddress(rm, "Nioh3BossRematch_RushResultHold") : 0; }
    return f ? f() != 0 : 0;
}
static void SmBrPull(void) {
    if (!g_sm_br_tried) {
        g_sm_br_tried = 1;
        HMODULE rm = GetModuleHandleA("Nioh3BossRematch.dll");
        if (!rm) rm = N3ModA("Nioh3BossRematch");
        g_sm_br_fn = rm ? (int (*)(N3BossMatch*))GetProcAddress(rm, "Nioh3BossRematch_BossMatch") : 0;
        if (!g_sm_br_fn) Log("STYLE METER: BossRematch is not loaded; scoring stays on, no result screen");
    }
    if (!g_sm_br_fn) { g_sm_br_ok = 0; g_sm_br_tick = 0; return; }
    N3BossMatch m; m.version = 0; m.inMatch = 0; m.bossSlot = -1; m.phase = 0; m.formUseTick = 0;
    if (!g_sm_br_fn(&m) || (m.version && m.version != N3_BOSSMATCH_VERSION)) {
        g_sm_br_ok = 0; g_sm_br_tick = 0;
        if (!g_sm_br_badver) { g_sm_br_badver = 1; Log("STYLE METER: BossRematch BossMatch version differs; scoring stays on, no result screen"); }
        return;
    }
    g_sm_br_ok = 1;
    g_sm_br_tick = m.formUseTick;
    if (m.phase != g_sm_br_phase || m.inMatch != g_sm_br_in || (m.bossSlot >= 0 && m.bossSlot != g_sm_br_slot)) {
        Log("STYLE METER: BossMatch phase %d inMatch %d bossSlot %d", m.phase, m.inMatch, m.bossSlot);
        g_sm_br_phase = m.phase; g_sm_br_in = m.inMatch;
        if (m.bossSlot >= 0) g_sm_br_slot = m.bossSlot;
    }
}
// human 2026-11-26: boss names on the result card and the best scores per boss (style_scores.h). g_sc: g_sc_lock (game thread writes when a
// card is made, the mod menu reads / deletes through the Nioh3Training_Score* exports). The file is read on first use, rewritten on a change.
#include "style_scores.h"
#include "../shared/tsv_file.h"  // the scores file: read / atomic save (shared with Boss Rush records)
static ScTable g_sc; static SRWLOCK g_sc_lock = SRWLOCK_INIT; static int g_sc_loaded;
static void ScPath(char* p, int n) { snprintf(p, (size_t)n, "%s\\Nioh3Training_scores.tsv", g_dir); }
static int ScLoadLine(const char* line, void* ctx) { (void)ctx; return ScParseLine(&g_sc, line); }
static void ScLoadLocked(void) {
    if (g_sc_loaded) return;
    g_sc_loaded = 1; memset(&g_sc, 0, sizeof g_sc);
    char p[MAX_PATH]; ScPath(p, sizeof p);
    static char line[SC_LINE]; int bad = 0;
    const int n = N3TsvReadA(p, line, (int)sizeof line, ScLoadLine, 0, &bad);  // shared/tsv_store.h
    if (n < 0) return;
    Log("STYLE SCORES: %d best scores of %d bosses loaded (%s)%s", n, g_sc.n, p, bad ? " (unreadable lines skipped)" : "");
}
static int ScWriteAll(FILE* f, void* ctx) {
    (void)ctx;
    fputs("# Nioh3Training best style scores per boss (local only; the mod menu Style meter > Best scores shows and deletes them).\n"
          "# key\tname\tscore\tgrade (0 D .. 6 SSS)\tfight ms\thits taken\tmod version\tdate\n", f);
    static char line[SC_LINE];
    for (int i = 0; i < g_sc.n; ++i) for (int j = 0; j < g_sc.b[i].n; ++j) { ScFmtLine(line, sizeof line, &g_sc.b[i], &g_sc.b[i].r[j]); fputs(line, f); }
    return !ferror(f);
}
static int ScSaveLocked(void) {  // the complete file or the old one: <file>.tmp, then an atomic replace (shared/tsv_store.h)
    char p[MAX_PATH]; ScPath(p, sizeof p);
    const int ok = N3TsvSaveA(p, ScWriteAll, 0);
    if (!ok) Log("STYLE SCORES: could not save %s (%lu)", p, GetLastError());
    return ok;
}
// The mod build (EngineFix's MOD_VERSION; '?' with an EngineFix older than 1.8.48).
static const char* ScModVersion(void) {
    static const char* (*f)(void); static int tried;
    if (!tried) { tried = 1; HMODULE ef = N3ModA("Nioh3EngineFix"); f = ef ? (const char* (*)(void))GetProcAddress(ef, "Nioh3EngineFix_Version") : 0; }
    const char* v = f ? f() : 0;
    return v && v[0] ? v : "?";
}
// human 2026-12-18: the Stone of Penance in use, as a label on the card (stone_penance_game.h, read only, DLC2 layout only). Taken when the
// fight starts (the bosses' HP / Ki were set by the Stone then); not readable at the start = read at the end. Never scored.
static int SopCardNow(int* kind, int* val);  // 1 = read (kind 0 = no Stone in use), 0 = not readable
static int g_sr_sop_have, g_sr_sop_kind, g_sr_sop_val;
static void SrSopStart(const char* why) {
    int k = 0, v = 0; g_sr_sop_have = SopCardNow(&k, &v); g_sr_sop_kind = g_sr_sop_have ? k : 0; g_sr_sop_val = g_sr_sop_have ? v : 0;
    if (!g_sr_sop_have) Log("STYLE RESULT: Stone of Penance at the fight start (%s): not readable (read again at the end)", why);
    else if (!k) Log("STYLE RESULT: Stone of Penance at the fight start (%s): none in use", why);
    else Log("STYLE RESULT: Stone of Penance at the fight start (%s): kind %d +%d (card label only, not scored)", why, k, v);
}
static void SrSopFill(SrResult* r) {
    int k = g_sr_sop_kind, v = g_sr_sop_val;
    if (!g_sr_sop_have && !SopCardNow(&k, &v)) k = v = 0;
    r->sopKind = (int8_t)k; r->sopVal = (int8_t)v; r->sopPad[0] = r->sopPad[1] = 0;
    char b[40]; if (!SrSopLabel(r, b, sizeof b)) { r->sopKind = r->sopVal = 0; snprintf(b, sizeof b, "none"); }
    Log("STYLE RESULT: Stone of Penance on the card: %s", b);
}
// The card title name: each known boss name once, joined with ' & ' (a second form with the same name shows once). None known: 'Boss <id>'.
static void SrNameOf(SrResult* r) {
    r->name[0] = 0; int o = 0; char seen[SR_BOSSES][64]; int ns = 0;
    for (int i = 0; i < r->nChr && i < SR_BOSSES; ++i) {
        char nm[64] = {0};
        if (!r->chr[i] || !Nioh3Training_BossName(r->chr[i], nm, (int)sizeof nm) || !nm[0]) continue;
        int dup = 0; for (int k = 0; k < ns; ++k) dup |= !strcmp(seen[k], nm);
        if (dup) continue;
        snprintf(seen[ns++], 64, "%s", nm);
        o += snprintf(r->name + o, sizeof r->name - (size_t)o, "%s%s", o ? " & " : "", nm);
        if (o >= (int)sizeof r->name - 1) break;
    }
    if (!r->name[0]) for (int i = 0; i < r->nChr; ++i) if (r->chr[i]) { snprintf(r->name, sizeof r->name, "Boss %X", r->chr[i]); break; }
}
// A finished card: its name, then keep it if it is one of the boss's best SC_KEEP scores (r->place).
static void ScRecordResult(SrResult* r) {
    SrNameOf(r); r->place = 0;
    char key[SC_KEY];
    if (!ScKeyOf(r->chr, r->nChr, key, sizeof key)) { Log("STYLE SCORES: not kept (no boss character id: a HUD-only boss)"); return; }
    ScRec rec; memset(&rec, 0, sizeof rec);
    rec.score = r->score; rec.grade = r->grade; rec.ms = r->ms; rec.hits = r->n.damaged;
    rec.hasCard = 1; rec.card = *r; rec.card.place = 0; rec.card.note[0] = 0;  // 1.8.48: the whole card, viewed again from the menu
    snprintf(rec.ver, sizeof rec.ver, "%s", ScModVersion());
    SYSTEMTIME st; GetLocalTime(&st); snprintf(rec.date, sizeof rec.date, "%04u-%02u-%02u %02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    AcquireSRWLockExclusive(&g_sc_lock);
    ScLoadLocked();
    r->place = ScInsert(&g_sc, key, r->name, &rec);
    if (r->place) ScSaveLocked();
    ReleaseSRWLockExclusive(&g_sc_lock);
    Log("STYLE SCORES: %s (%s) %.2f %s v%s: %s", r->name, key, r->score, sm_rank_name[r->grade], rec.ver, r->place ? (r->place == 1 ? "new best score" : r->place == 2 ? "2nd best score" : "3rd best score") : "not in the best 3");
}
// Mod menu (Nioh3BossRematch Style meter > Best scores). Bosses are in name order; i = boss, j = score 0..2 (best first).
N3T_API int Nioh3Training_ScoreBosses(void) { AcquireSRWLockExclusive(&g_sc_lock); ScLoadLocked(); const int n = g_sc.n; ReleaseSRWLockExclusive(&g_sc_lock); return n; }
// Name of boss i; returns its number of scores (0 = no such boss).
N3T_API int Nioh3Training_ScoreBoss(int i, char* name, int cap) {
    int n = 0; if (name && cap > 0) name[0] = 0;
    AcquireSRWLockExclusive(&g_sc_lock); ScLoadLocked();
    if (i >= 0 && i < g_sc.n) { n = g_sc.b[i].n; if (name && cap > 0) snprintf(name, (size_t)cap, "%s", g_sc.b[i].name); }
    ReleaseSRWLockExclusive(&g_sc_lock); return n;
}
// Score j of boss i as one menu line: 'SS  5.42   1:23   2 hits   1.8.48   2026-11-26 19:40'. Returns 0 when there is no such score.
N3T_API int Nioh3Training_ScoreText(int i, int j, char* out, int cap) {
    int ok = 0; if (out && cap > 0) out[0] = 0;
    AcquireSRWLockExclusive(&g_sc_lock); ScLoadLocked();
    if (out && cap > 0 && i >= 0 && i < g_sc.n && j >= 0 && j < g_sc.b[i].n) {
        const ScRec* r = &g_sc.b[i].r[j]; const int sec = (int)(r->ms / 1000.0 + 0.5);
        snprintf(out, (size_t)cap, "%-3s %.2f   %d:%02d   %u hit%s taken   build %s   %s", sm_rank_name[r->grade < 0 ? 0 : r->grade > 6 ? 6 : r->grade], r->score,
                 sec / 60, sec % 60, r->hits, r->hits == 1 ? "" : "s", r->ver, r->date);
        ok = 1;
    }
    ReleaseSRWLockExclusive(&g_sc_lock); return ok;
}
// 1.8.48: show score j of boss i's saved card again (both pages, D-pad / arrows; A / Enter closes), as when the boss died. The caller closes
// the mod menu (the card hides while it is open). Returns 1 shown, 0 no card kept with that score (saved by an older build), -1 no such score.
N3T_API int Nioh3Training_ScoreShowCard(int i, int j) {
    int rc = -1; SrResult card;
    AcquireSRWLockExclusive(&g_sc_lock); ScLoadLocked();
    if (i >= 0 && i < g_sc.n && j >= 0 && j < g_sc.b[i].n) {
        const ScRec* r = &g_sc.b[i].r[j]; rc = r->hasCard ? 1 : 0;
        if (rc) { card = r->card; snprintf(card.note, sizeof card.note, "#%d best, build %s, %s", j + 1, r->ver, r->date); card.place = 0; }
    }
    ReleaseSRWLockExclusive(&g_sc_lock);
    if (rc == 1) {
        AcquireSRWLockExclusive(&g_smfx_lock); g_sr_card = card; g_sr_cardT = SmWallMs(); g_sr_cardGen++; ReleaseSRWLockExclusive(&g_smfx_lock);
        Log("STYLE SCORES: card shown again from the mod menu (%s, %s)", card.name, card.note);
    }
    return rc;
}
// Delete score j of boss i (j < 0 = every score of that boss). Saved at once. Returns 1 when deleted.
N3T_API int Nioh3Training_ScoreDelete(int i, int j) {
    AcquireSRWLockExclusive(&g_sc_lock); ScLoadLocked();
    char nm[SC_NAME] = ""; if (i >= 0 && i < g_sc.n) snprintf(nm, sizeof nm, "%s", g_sc.b[i].name);
    const int ok = ScDelete(&g_sc, i, j);
    if (ok) ScSaveLocked();
    ReleaseSRWLockExclusive(&g_sc_lock);
    if (ok) Log("STYLE SCORES: deleted %s of %s (mod menu)", j < 0 ? "every score" : j == 0 ? "the best score" : j == 1 ? "the 2nd score" : "the 3rd score", nm);
    return ok;
}
static HWND g_sr_wnd;
// [StyleMeter] int reads (rewrite M7): SmIni = the raw value, SmIniB = 0/1, SmIniIn = the default when outside lo..hi.
static int SmIni(const char* ini, const char* key, int def) { return (int)GetPrivateProfileIntA("StyleMeter", key, def, ini); }
static int SmIniB(const char* ini, const char* key, int def) { return SmIni(ini, key, def) ? 1 : 0; }
static int SmIniIn(const char* ini, const char* key, int def, int lo, int hi) { const int v = SmIni(ini, key, def); return v < lo || v > hi ? def : v; }
// SmReadIni part: Hud: [StyleMeter] placement / look / pop-ups and the result card (globals only).
static int g_sm_sess = -1;  // human 2026-12-19: loaded = on; [Mods] StyleMeter (Mods page / Mod Forge) is the only switch (shared/meter_onoff.h)
static inline __attribute__((always_inline)) void SmReadIniHud(const char* ini) {
    g_cfg_sm = N3MeterOnLoad(&g_sm_sess, ini, "StyleMeter", "StyleMeter", SmIniB(ini, "StyleMeter", 0), "OnFromModsV", "StyleMeter");
    g_cfg_sm_x = SmIniIn(ini, "StyleMeterX", -1, -1, 1100);  // human #129276: >1000 lets the visible bar reach the mini map edge (box padding hangs off-screen)
    g_cfg_sm_y = SmIniIn(ini, "StyleMeterY", -1, -1, 1000);
    g_cfg_sm_actlog = SmIni(ini, "ActLog", 0);
    g_cfg_sm_always = SmIniB(ini, "AlwaysOn", 0);  // human #129172
    g_cfg_sm_show = SmIniB(ini, "ShowMeter", 1);  // human 2026-11-26
    InterlockedExchange(&g_cfg_sm_classic, GetPrivateProfileIntA("StyleMeter", "ClassicRankColors", 0, ini) ? 1 : 0);  // human 2026-12-04
    { int bp = SmIniIn(ini, "BarHeightPct", 100, 50, 400); g_sm_bar_hk = SM_BAR_HK_DEF * (float)bp / 100.f; }  // human #129225 thicker bar
    { int lp = SmIniIn(ini, "LetterPct", 60, 15, 150); g_sm_letter_pct = lp; }  // human #129306 smaller rank letter
    g_sm_bar_style = SmIniB(ini, "BarStyle", 0);
    g_sm_letter_style = SmIniB(ini, "LetterStyle", 0);  // human #129310
    { char cb[16] = {0}; GetPrivateProfileStringA("StyleMeter", "BarColor", "", cb, sizeof cb, ini); char* e = 0; const char* q = cb[0] == '#' ? cb + 1 : cb;
      const unsigned long v = strtoul(q, &e, 16); g_sm_bar_rgb = (q[0] && e && *e == 0 && v <= 0xFFFFFFul) ? (unsigned)v : 0xA89A6Cu; }  // human #129320 purple fill  // human #129306 game-HUD look
    g_cfg_sm_movelog = SmIni(ini, "MoveLog", 1);
    g_cfg_sm_padfast = (int)GetPrivateProfileIntA("StyleMeter", "PadPollFast", 1, ini) ? 1 : 0;  // #169692
    g_cfg_sm_keyfast = (int)GetPrivateProfileIntA("StyleMeter", "KeyScanFast", 1, ini) ? 1 : 0;  // #169769
    g_cfg_sm_pops = SmIniB(ini, "PopUps", 1);  // #127085
    g_cfg_sm_motion = SmIniB(ini, "Motion", 1);
    g_cfg_sm_popms = SmIniIn(ini, "PopUpMs", SM_POP_LIFE_MS, 300, 5000);
    g_cfg_sm_shakepts = SmIni(ini, "ShakePts", SM_SHAKE_PTS); if (g_cfg_sm_shakepts < 1) g_cfg_sm_shakepts = SM_SHAKE_PTS;  // #127003: on with the style meter (SmFeed only runs when StyleMeter=1)
    g_cfg_sm_scale = SmIniIn(ini, "StyleMeterScale", 100, 25, 400);
    g_cfg_sm_ingame = SmIniB(ini, "DrawInGame", 1);
    g_cfg_sm_alpha = SmIniIn(ini, "StyleMeterOpacity", 100, 20, 100);
    g_cfg_sr = SmIniB(ini, "ResultCard", 1);
    { char hp[32]; GetPrivateProfileStringA("StyleMeter", "ResultHitPenalty", "", hp, sizeof hp, ini);  // hundredths, decimals allowed (12.5)
      g_cfg_sr_hitpen = hp[0] ? (float)atof(hp) : SR_HIT_PENALTY; } if (!(g_cfg_sr_hitpen >= 0.f && g_cfg_sr_hitpen <= 700.f)) g_cfg_sr_hitpen = SR_HIT_PENALTY;
    g_cfg_sr_scale = SmIniIn(ini, "ResultScalePct", SR_SCALE_PCT, 50, 300);
    g_cfg_sr_hold = SmIniIn(ini, "ResultHoldPct", SR_HOLD_PCT, 0, 100);
    g_cfg_sr_hold_sss = SmIniIn(ini, "ResultHoldPctSSS", SR_HOLD_SSS_PCT, 1, 100);  // 1.8.48
    g_cfg_sr_hold_mid = SmIniIn(ini, "ResultHoldPctMid", SR_HOLD_MID_PCT, 0, 100);  // human 2026-11-29: B..SS
    g_sr_s_min_sec = (int)GetPrivateProfileIntA("StyleMeter", "ResultSMinSec", SR_S_MIN_SEC, ini); if (g_sr_s_min_sec < 0 || g_sr_s_min_sec > 3600) g_sr_s_min_sec = SR_S_MIN_SEC;  // human 2026-12-01
    g_cfg_sr_delay = SmIniIn(ini, "ResultEndDelayMs", SR_END_DELAY_MS, 0, 20000);
    g_cfg_sr_show = N3CardShowMsClamp(SmIni(ini, "ResultShowMs", SR_SHOW_MS));  // 0 = until confirm (shared/result_card.h; Boss Rush's end card reads the same key)
}
// SmReadIni part: base points, repeat / multi-hit / loop penalty, zero-Ki loop free.
static inline __attribute__((always_inline)) void SmReadIniPoints(const char* ini, SmCfg* c) {
    c->hit = (float)SmIni(ini, "HitPts", SM_HIT_PTS);
    c->dodge = (float)SmIni(ini, "DodgePts", SM_DODGE_PTS);
    c->deflect = (float)SmIni(ini, "DeflectPts", SM_DEFLECT_PTS);
    {   // DeflectSkill = "0x67D2" or a comma list of skill words (hex) that are the universal deflect; empty / bad = the default
        char buf[128] = {0}; GetPrivateProfileStringA("StyleMeter", "DeflectSkill", "", buf, sizeof buf, ini);
        uint32_t v[SM_DEFLECT_SKILLS]; int n = 0; const char* p = buf;
        while (*p && n < SM_DEFLECT_SKILLS) { while (*p == ' ' || *p == ',') ++p; if (!*p) break; char* e; const unsigned long x = strtoul(p, &e, 16); if (e == p || x == 0 || x > 0xFFFF) { n = -1; break; } v[n++] = (uint32_t)x; p = e; }
        if (n > 0) { for (int i = 0; i < n; ++i) g_sm_defl[i] = v[i]; g_sm_ndefl = n; }
        else { g_sm_defl[0] = SM_DEFLECT_SKILL; g_sm_ndefl = 1; if (buf[0]) Log("STYLE METER: DeflectSkill '%s' ignored (hex skill words, e.g. 0x67D2)", buf); }
    }
    c->ki = (float)SmIni(ini, "KiPts", SM_KI_PTS);
    c->grapplePts = (float)SmIni(ini, "GrapplePts", SM_GRAPPLE_PTS);  // human 2026-11-26
    c->purifyPts = (float)SmIni(ini, "PurifyPts", SM_PURIFY_PTS);  // human 2026-11-28: Yokai Realm purify
    { int v = (int)GetPrivateProfileIntA("StyleMeter", "PurifyWindowMs", SM_PURIFY_WIN_MS, ini); g_cfg_purify_win = v < 50 ? 50 : v > 3000 ? 3000 : v; }
    c->fluxPts = (float)SmIni(ini, "FluxPts", SM_FLUX_PTS);  // human 2026-11-26
    c->flux2Pts = (float)SmIni(ini, "Flux2Pts", SM_FLUX2_PTS);
    c->kiPerfect = (float)SmIni(ini, "KiPerfectPts", SM_KI_PERFECT_PTS);  // #127075
    c->repeatPct = SmIni(ini, "RepeatPct", SM_REPEAT_PCT);
    c->repeatFloorPct = SmIni(ini, "RepeatFloorPct", SM_REPEAT_FLOOR_PCT);
    c->multiPct = SmIni(ini, "MultiHitPct", SM_MULTI_PCT);
    c->multiHitCap = SmIni(ini, "MultiHitCap", SM_MULTI_CAP);
    c->loopReps = SmIni(ini, "LoopReps", SM_LOOP_REPS);
    c->loopPts = (float)SmIni(ini, "LoopPenaltyPts", SM_LOOP_PTS);
    c->loopHalfRank = SmIni(ini, "LoopHalfRank", SM_LOOP_HALF_RANK);
    c->loopFullRank = SmIni(ini, "LoopFullRank", SM_LOOP_FULL_RANK);
    c->loopHalfPct = SmIni(ini, "LoopHalfPct", SM_LOOP_HALF_PCT);
    g_cfg_sm_lpfree = GetPrivateProfileIntA("StyleMeter", "LoopFreeHumanZeroKi", 1, ini) ? 1 : 0;
    g_cfg_sm_lpfreems = SmIni(ini, "LoopFreeKiMs", SM_LOOP_FREE_KI_MS);
    if (g_cfg_sm_lpfreems < 0) g_cfg_sm_lpfreems = 0; if (g_cfg_sm_lpfreems > 10000) g_cfg_sm_lpfreems = 10000;
}
// SmReadIni part: drain (decay) timing and per-rank drain.
static inline __attribute__((always_inline)) void SmReadIniDecay(const char* ini, SmCfg* c) {
    c->kiHitMs = SmIni(ini, "KiHitMs", SM_KI_HIT_MS);
    c->decayDelayMs = SmIni(ini, "DecayDelayMs", SM_DECAY_DELAY_MS);
    c->decayPerS = (float)SmIni(ini, "DecayPerSec", SM_DECAY_PER_S);
    {   // human #126804 menu 'Drain speed': % of DecayPerSec (100 = as set)
        const int dp = (int)GetPrivateProfileIntA("StyleMeter", "DrainPct", 100, ini);
        if (dp >= 0 && dp != 100) c->decayPerS = c->decayPerS * (float)dp / 100.f;
    }
    c->decayRankPct = SmIni(ini, "DecayRankPct", SM_DECAY_RANK_PCT);
    c->decayRampPct = SmIni(ini, "DecayRampPct", SM_DECAY_RAMP_PCT);  // #126972
    c->combatMs = SmIni(ini, "CombatMs", SM_COMBAT_MS);
    c->damageGraceMs = SmIni(ini, "DamageGraceMs", SM_DAMAGE_GRACE_MS);
    c->damagePct = SmIni(ini, "DamagePenaltyPct", SM_DAMAGE_PCT);  // human 2026-11-26
    c->damageFullRank = SmIni(ini, "DamageFullRank", SM_DAMAGE_FULL_RANK);  // human 2026-11-28
    c->decayLowRank = SmIni(ini, "DecayLowRank", SM_DECAY_LOW_RANK);  // human 2026-11-26: D..B drain slower
    c->decayLowPct = SmIni(ini, "DecayLowPct", SM_DECAY_LOW_PCT);
    c->decayHighRank = SmIni(ini, "DecayHighRank", SM_DECAY_HIGH_RANK);  // human 2026-11-26 (1.8.48): A+ drain faster
    c->decayHighPct = SmIni(ini, "DecayHighPct", SM_DECAY_HIGH_PCT);
    c->decayTopPct[0] = (int)GetPrivateProfileIntA("StyleMeter", "DecayPctS", SM_DECAY_S_PCT, ini);
    c->decayTopPct[1] = (int)GetPrivateProfileIntA("StyleMeter", "DecayPctSS", SM_DECAY_SS_PCT, ini);
    c->decayTopPct[2] = (int)GetPrivateProfileIntA("StyleMeter", "DecayPctSSS", SM_DECAY_SSS_PCT, ini);
}
// SmReadIni part: versatility, defense mix, startup / counter / swap / guardian / combo / variety / slow / far bonuses.
static inline __attribute__((always_inline)) void SmReadIniBonus(const char* ini, SmCfg* c) {
    c->versStep = SmIni(ini, "VersatilityStep", SM_VERS_STEP);  // human 2026-11-26: versatility multiplier
    c->versBasePct = SmIni(ini, "VersatilityBasePct", SM_VERS_BASE_PCT);
    c->versIncPct = SmIni(ini, "VersatilityIncPct", SM_VERS_INC_PCT);
    c->versLateFrom = SmIni(ini, "VersatilityLateFrom", SM_VERS_LATE_FROM);  // human 2026-11-28
    c->versLateInc = SmIni(ini, "VersatilityLateIncPct", SM_VERS_LATE_INC);
    c->defMs = SmIni(ini, "DefenseMixMs", SM_DEF_MS);  // human 2026-11-28: defensive variety
    {   char b[128] = {0}; GetPrivateProfileStringA("StyleMeter", "DefenseMixPct", SM_DEF_PCT_STR, b, sizeof b, ini);
        int v[SM_DEF_N + 1], n = 0; const char* q = b;
        while (*q && n <= SM_DEF_N) { while (*q == ' ' || *q == ',') ++q; if (!*q) break; char* e; const long x = strtol(q, &e, 10); if (e == q) break; v[n++] = (int)x; q = e; }
        if (n == SM_DEF_N + 1) for (int i = 0; i <= SM_DEF_N; ++i) c->defPct[i] = v[i];
        else Log("STYLE METER: DefenseMixPct '%s' needs %d numbers (0..%d types): defaults kept", b, SM_DEF_N + 1, SM_DEF_N);
    }
    c->startupMinF = SmIni(ini, "StartupMinFrames", SM_STARTUP_MIN_F);   // #126821
    c->startupMaxF = SmIni(ini, "StartupMaxFrames", SM_STARTUP_MAX_F);
    c->startupPct = SmIni(ini, "StartupBonusPct", SM_STARTUP_PCT);
    c->counter = (float)SmIni(ini, "CounterPts", SM_COUNTER_PTS);       // #126843
    c->style = (float)SmIni(ini, "StyleSwitchPts", SM_STYLE_PTS);
    c->nin = (float)SmIni(ini, "NinjutsuPts", SM_NIN_PTS);              // #126854
    c->swap = (float)SmIni(ini, "WeaponSwapPts", SM_SWAP_PTS);          // #127057
    c->swapMs = SmIni(ini, "WeaponSwapMs", SM_SWAP_MS);
    c->switchMs = SmIni(ini, "WeaponSwitchMs", SM_SWITCH_MS);
    c->gs = (float)SmIni(ini, "GuardianSpiritPts", SM_GS_PTS);         // #127213
    c->gsMs = SmIni(ini, "GuardianSpiritMs", SM_GS_MS);
    c->gsSummonMs = SmIni(ini, "GuardianSummonMs", SM_GS_SUMMON_MS);
    c->comboMs = SmIni(ini, "ComboMs", SM_COMBO_MS); c->comboStep = (int)GetPrivateProfileIntA("StyleMeter", "ComboStep", SM_COMBO_STEP, ini);
    c->comboBase = SmIni(ini, "ComboBonus", SM_COMBO_BASE); c->comboInc = (int)GetPrivateProfileIntA("StyleMeter", "ComboBonusStep", SM_COMBO_INC, ini);
    c->comboMax = SmIni(ini, "ComboBonusMax", SM_COMBO_MAX);
    c->varStep = SmIni(ini, "VarietyStep", SM_VAR_STEP); c->varBase = (int)GetPrivateProfileIntA("StyleMeter", "VarietyBonus", SM_VAR_BASE, ini);
    c->varInc = SmIni(ini, "VarietyBonusStep", SM_VAR_INC); c->varMax = (int)GetPrivateProfileIntA("StyleMeter", "VarietyMax", SM_VAR_MAX, ini);
    c->varGrow = SmIni(ini, "VarietyBonusGrow", SM_VAR_GROW);
    c->varPct = SmIni(ini, "VarietyPct", SM_VAR_PCT);
    c->ma = SmMaPtsResolve((int)GetPrivateProfileIntA("StyleMeter", "MartialArtPts", -1, ini), c->nin);       // #127295 unset = NinjutsuPts
    c->blockPct = SmIni(ini, "BlockPct", SM_BLOCK_PCT);                // human: a guarded hit = this % of a hit
    c->slowMs = SmIni(ini, "SlowMoveMs", SM_SLOW_MS);                   // human 2026-11-26: slow moves
    c->slowPct = SmIni(ini, "SlowMovePct", SM_SLOW_PCT);
    c->slowStepPct = SmIni(ini, "SlowMoveStepPct", SM_SLOW_STEP_PCT);  // human 2026-11-26 curve
    c->slowTopPct = SmIni(ini, "SlowMoveTopPct", SM_SLOW_TOP_PCT);
    c->slowCm = SmIni(ini, "SlowMovePauseCm", SM_SLOW_CM);
    c->farCm = SmIni(ini, "FarDrainCm", SM_FAR_CM);  // human 2026-11-26
    c->farPct = SmIni(ini, "FarDrainPct", SM_FAR_PCT);
    g_cfg_high_cm = SmIni(ini, "BossHighPauseCm", SM_BOSS_HIGH_CM); if (g_cfg_high_cm < 0) g_cfg_high_cm = 0;  // human 2026-11-30
    c->slowMaxMs = SmIni(ini, "SlowMovePauseMaxMs", SM_SLOW_MAX_MS);
    c->slowPauseMs = SmIni(ini, "SlowMovePauseMs", SM_SLOW_PAUSE_MS);  // human 2026-11-28: 0.3 s (was SlowMoveMs)
}
// SmReadIni part: soul core, burst break and the TMTM / skill-id lists.
static inline __attribute__((always_inline)) void SmReadIniSoul(const char* ini, SmCfg* c) {
    c->soul = (float)SmIni(ini, "SoulCorePts", SM_SOUL_PTS);            // #126850 / #126913 (PstPlayerSoul use count)
    c->burst = (float)SmIni(ini, "BurstBreakPts", SM_BURST_PTS);  // human: Burst Break
    c->burstMs = SmIni(ini, "BurstBreakMs", SM_BURST_MS);
    c->burstSkill = SmIni(ini, "BurstBreakSkillOnly", 0);
    c->burstCtrAct = (uint32_t)GetPrivateProfileIntA("StyleMeter", "BurstCounterAct", (int)SM_BURST_CTR_ACT, ini);  // the burst counter (0 = off)
    {
        SmTmtmCfgDefaults(&g_tmc);  // human 2026-11-26: crouch (TMTM) cancels: ini id lists (empty = default)
        char tb[160] = {0}; uint32_t ids[SM_TMTM_IDS]; int k;
        GetPrivateProfileStringA("StyleMeter", "TmtmThrowIds", "", tb, sizeof tb, ini); if ((k = SmTmtmParse(tb, ids)) > 0) SmTmtmAddIds(g_tmc.thr, &g_tmc.nThr, ids, k);  // adds to the built-in throw ids
        GetPrivateProfileStringA("StyleMeter", "TmtmContinueIds", "", tb, sizeof tb, ini); if ((k = SmTmtmParse(tb, ids)) > 0) { g_tmc.nCont = k; for (int i = 0; i < k; ++i) g_tmc.cont[i] = ids[i]; }
        GetPrivateProfileStringA("StyleMeter", "CrouchIds", "", tb, sizeof tb, ini); if ((k = SmTmtmParse(tb, ids)) > 0) { g_tmc.nCrouch = k; for (int i = 0; i < k; ++i) g_tmc.crouch[i] = ids[i]; }
        g_tmc.maxMs = SmIni(ini, "TmtmMaxMs", SM_TMTM_MAX_MS); if (g_tmc.maxMs < 17) g_tmc.maxMs = 17; if (g_tmc.maxMs > 500) g_tmc.maxMs = 500;
        g_tmc.needAttack = GetPrivateProfileIntA("StyleMeter", "TmtmNeedAttack", 0, ini) != 0;
        GetPrivateProfileStringA("StyleMeter", "FluxSkill", "", tb, sizeof tb, ini); if (SmTmtmParse(tb, ids) > 0) g_cfg_flux_skill = ids[0];
        GetPrivateProfileStringA("StyleMeter", "GrappleSkill", "", tb, sizeof tb, ini); if (SmTmtmParse(tb, ids) > 0) g_cfg_grapple_skill = ids[0];
        GetPrivateProfileStringA("StyleMeter", "DrainPauseSkills", "\x01", tb, sizeof tb, ini);
        if (tb[0] != 1) {  // human 2026-11-28: key missing = defaults; empty = none
            k = SmTmtmParse(tb, ids); if (k < 0) k = 0; if (k > SM_PAUSE_SKILLS) k = SM_PAUSE_SKILLS;
            g_cfg_pause_n = k; for (int i = 0; i < k; ++i) g_cfg_pause_sk[i] = ids[i];
        }
        GetPrivateProfileStringA("StyleMeter", "CancelGraceSkills", "\x01", tb, sizeof tb, ini);
        if (tb[0] != 1) {  // human 2026-12-05: key missing = defaults; empty = none
            g_cfg_cg_n = SmCgParse(tb, g_cfg_cg_sk, g_cfg_cg_skms, SM_PAUSE_SKILLS);
        }
        g_cfg_cg_ms = (int)GetPrivateProfileIntA("StyleMeter", "CancelGraceMs", 500, ini); if (g_cfg_cg_ms < 0) g_cfg_cg_ms = 0; if (g_cfg_cg_ms > 3000) g_cfg_cg_ms = 3000;
    }
}
// SmReadIni part: RankPts and RankPtsPct.
static inline __attribute__((always_inline)) void SmReadIniRanks(const char* ini, SmCfg* c) {
    {   // human #126968: RankPts = "D,C,B,A,S,SS,SSS" points per rank (low ranks easier, top ranks harder); empty/bad = defaults
        char buf[128] = {0}; GetPrivateProfileStringA("StyleMeter", "RankPts", "", buf, sizeof buf, ini);
        float v[SM_RANKS]; int n = 0; const char* p = buf;
        while (*p && n < SM_RANKS) { char* e; const double d = strtod(p, &e); if (e == p || d < 1.0 || d > 100000.0) break; v[n++] = (float)d; p = e; while (*p == ',' || *p == ' ') ++p; }
        if (n == SM_RANKS && !*p) for (int i = 0; i < SM_RANKS; ++i) c->rankPts[i] = v[i];
        else if (buf[0]) Log("STYLE METER: RankPts '%s' ignored (needs %d numbers 1..100000)", buf, SM_RANKS);
    }
    {   // RankPtsPct: scales every rank's size (100 = defaults; 50 = the pre-#126755 easy meter)
        const int rp = (int)GetPrivateProfileIntA("StyleMeter", "RankPtsPct", 100, ini);
        if (rp > 0 && rp != 100) for (int i = 0; i < SM_RANKS; ++i) c->rankPts[i] = c->rankPts[i] * (float)rp / 100.f;
    }
}
// SmReadIni part: Displacement!, Block Counter! and DisplaceActs.
static inline __attribute__((always_inline)) void SmReadIniDisplace(const char* ini, SmDispCfg* dc) {
    dc->on = SmIniB(ini, "Displace", 1);
    dc->pts = (float)SmIni(ini, "DisplacePts", SM_DP_PTS);
    dc->triN = SmIni(ini, "DisplaceStreakN", SM_DP_TRI_N);  // human 2026-11-26
    dc->triPts = (float)SmIni(ini, "DisplaceStreakPts", SM_DP_TRI_PTS);
    dc->triStep = (int)GetPrivateProfileIntA("StyleMeter", "DisplaceStreakStepPts", SM_DP_TRI_STEP, ini);  // human 2026-12-01
    dc->followMs = SmIni(ini, "DisplaceFollowMs", SM_DP_FOLLOW_MS);
    dc->followRuns = SmIni(ini, "DisplaceFollowRuns", SM_DP_FOLLOW_RUNS);
    dc->minCm = SmIni(ini, "DisplaceMinCm", SM_DP_MIN_CM);
    dc->angDeg = SmIni(ini, "DisplaceAngleDeg", SM_DP_ANG_DEG);
    dc->threatCm = SmIni(ini, "DisplaceThreatCm", SM_DP_THREAT_CM);
    dc->listMinCm = SmIni(ini, "DisplaceListMinCm", SM_DP_LIST_MIN_CM);
    dc->listAngDeg = SmIni(ini, "DisplaceListAngleDeg", SM_DP_LIST_ANG_DEG);
    dc->tailMs = SmIni(ini, "DisplaceTailMs", SM_DP_TAIL_MS);
    dc->ctrOnly = SmIniB(ini, "DisplaceCounterOnly", 1);  // human 2026-11-27 (Just Reprisal)
    {   // human 2026-11-28 Block Counter!
        g_cfg_bc = SmIniB(ini, "BlockCounter", 1);
        g_cfg_bc_pause = SmIniB(ini, "BlockCounterPause", 1);
        int v = (int)GetPrivateProfileIntA("StyleMeter", "BlockCounterPts", SM_BC_PTS, ini); g_cfg_bc_pts = (float)(v < 0 ? 0 : v > 1000 ? 1000 : v);
        v = SmIni(ini, "BlockCounterMs", SM_BC_MS); g_cfg_bc_ms = v < 100 ? 100 : v > 3000 ? 3000 : v;
        char tb[256] = {0}; GetPrivateProfileStringA("StyleMeter", "BlockCounterActs", "0x16DC", tb, sizeof tb, ini);
        uint32_t ids[SM_TMTM_IDS]; int k = SmTmtmParse(tb, ids); if (k > SM_BC_ACTS) k = SM_BC_ACTS;
        g_cfg_bc_nacts = k > 0 ? k : 0; for (int i = 0; i < g_cfg_bc_nacts; ++i) g_cfg_bc_acts[i] = ids[i];
        // human 2026-12-19: martial arts that block a hit and counter by themselves (skill words): a guarded hit during one = Block Counter!
        char sb[256] = {0}; GetPrivateProfileStringA("StyleMeter", "BlockCounterSkills", SM_BC_SKILLS_DEFAULT, sb, sizeof sb, ini);
        uint32_t sk[SM_BC_ACTS]; int ks = SmBcParse(sb, sk, SM_BC_ACTS);
        g_cfg_bc_nsk = ks > 0 ? ks : 0; for (int i = 0; i < g_cfg_bc_nsk; ++i) g_cfg_bc_sk[i] = sk[i];
        Log("STYLE METER: Block Counter! %s, %.0f pts, a martial art within %d ms of a guarded hit, %d parry act(s)%s, %d block-counter skill(s) (BlockCounterSkills)", g_cfg_bc ? "on" : "off", g_cfg_bc_pts, g_cfg_bc_ms, g_cfg_bc_nacts, g_cfg_bc_nacts ? "" : " (none)", g_cfg_bc_nsk);
    }
    {   // known displacement moves (relaxed motion test; ids that are not skill rows become eligible). Default: Swift Step Heavy.
        char buf[256] = {0}; GetPrivateProfileStringA("StyleMeter", "DisplaceActs", SM_DP_DEFAULT_ACTS, buf, sizeof buf, ini);
        SmDispParseActs(dc, buf); }
    SmDispCfgClamp(dc);
}
// SmReadIni part: jumps (Jump Dodge!).
static inline __attribute__((always_inline)) void SmReadIniJump(const char* ini, SmJumpCfg* jc) {
    jc->on = SmIniB(ini, "JumpDodge", 1);
    jc->pts = (float)SmIni(ini, "JumpDodgePts", SM_JUMP_PTS);
    jc->minCm = SmIni(ini, "JumpMinCm", SM_JUMP_MIN_CM);
    jc->graceMs = SmIni(ini, "JumpGraceMs", SM_JUMP_GRACE_MS);
    jc->x2Pct = SmIni(ini, "JumpAirBonusPct", SM_JUMP_X2_PCT);
    jc->nearCm = SmIni(ini, "JumpNearCm", jc->nearCm);
    {   char tb[256] = {0}; GetPrivateProfileStringA("StyleMeter", "JumpActs", "\x01", tb, sizeof tb, ini);  // human 2026-11-29
        if (tb[0] != 1) { uint32_t ids[SM_TMTM_IDS]; int k = SmTmtmParse(tb, ids); if (k > SM_JUMP_ACTS) k = SM_JUMP_ACTS; if (k > 0) { g_cfg_jump_n = k; for (int i = 0; i < k; ++i) g_cfg_jump_acts[i] = ids[i]; } } }
    {   char tb[256] = {0}; GetPrivateProfileStringA("StyleMeter", "JumpAgainActs", "\x01", tb, sizeof tb, ini);  // human 2026-11-29: empty = none
        if (tb[0] != 1) { uint32_t ids[SM_TMTM_IDS]; int k = SmTmtmParse(tb, ids); if (k > SM_JUMP_ACTS) k = SM_JUMP_ACTS; if (k < 0) k = 0; g_cfg_jump_again_n = k; for (int i = 0; i < k; ++i) g_cfg_jump_again[i] = ids[i]; } }
    SmJumpCfgClamp(jc);
    Log("STYLE METER: jumps %s: in the air = feet %d cm over the ground, drain pause %d ms at a takeoff within %d cm of a boss, Jump Dodge! %.0f pts, first air move after it %d%%",
        jc->on ? "on" : "off", jc->minCm, jc->graceMs, jc->nearCm, jc->pts, jc->x2Pct);
}
// SmReadIni part: Samurai I-Frame Dodge! / Last-Second Dodge! / Perfect Evade! distances (human 2026-12-04: style_dodge_near.h).
static inline __attribute__((always_inline)) void SmReadIniDodgeNear(const char* ini) {
    SmDnCfg dc; SmDnCfgDefaults(&dc);
    dc.nearCm = (int)GetPrivateProfileIntA("StyleMeter", "DodgeNearCm", SM_DN_NEAR_CM, ini);
    dc.stepCm = (int)GetPrivateProfileIntA("StyleMeter", "DodgeStepCm", SM_DN_STEP_CM, ini);
    dc.leadMs = (int)GetPrivateProfileIntA("StyleMeter", "DodgeLeadMs", SM_DN_LEAD_MS, ini);
    dc.ifrNearCm = (int)GetPrivateProfileIntA("StyleMeter", "DodgeIFrameNearCm", SM_DN_IFR_NEAR_CM, ini);
    SmDnCfgClamp(&dc); g_dnc = dc;
    Log("STYLE METER: Samurai I-Frame Dodge! needs a boss within %d cm (DodgeIFrameNearCm); Last-Second Dodge! = %d cm+ from the spot %d ms before the attack, no i-frames, boss within %d cm (DodgeNearCm, both styles); Ninja i-frames in an attack = Perfect Evade!",
        dc.ifrNearCm, dc.stepCm, dc.leadMs, dc.nearCm);
}
// SmReadIni part: Gap Closer!.
static inline __attribute__((always_inline)) void SmReadIniGap(const char* ini, SmGapCfg* gc) {
    gc->on = SmIniB(ini, "GapCloser", 1);
    gc->farCm = SmIni(ini, "GapCloserFarCm", SM_GAP_FAR_CM);
    gc->closedCm = SmIni(ini, "GapCloserClosedCm", SM_GAP_CLOSED_CM);
    gc->ms = SmIni(ini, "GapCloserMs", SM_GAP_MS);
    gc->followMs = SmIni(ini, "GapCloserFollowMs", SM_GAP_FOLLOW_MS);
    gc->pct = SmIni(ini, "GapCloserPct", SM_GAP_PCT);
    if (gc->farCm < 0) gc->farCm = 0; if (gc->closedCm < 0) gc->closedCm = 0; if (gc->ms < 0) gc->ms = 0; if (gc->followMs < 0) gc->followMs = 0; if (gc->pct < 100) gc->pct = 100; if (gc->pct > 1000) gc->pct = 1000;
    Log("STYLE METER: Gap Closer! %s: an attack started %d cm or more from the boss lands (or the next attack within %d ms of its end), within %d ms, %d cm or more closer -> that move x%.2f",
        gc->on ? "on" : "off", gc->farCm, gc->followMs, gc->ms, gc->closedCm, gc->pct / 100.0);
}
// SmReadIni part: the four summary log lines (reads g_smc after the swap).
static inline __attribute__((always_inline)) void SmReadIniLogSummary(void) {
    Log("STYLE METER: bonuses startup x1..x%.2f over %d..%d f, counter %.0f, style switch %.0f, ninjutsu %.0f, soul core %.0f, weapon swap attack %.0f within %d ms, guardian spirit %.0f (gauge drop within %d ms), martial art %.0f (action row skill word), burst break %.0f within %d ms%s (burst counter act %u), blocked hit %d %% of a hit (#126821 #126843 #126854 #126913 #127057 #127213 #127295)",
        1.f + g_smc.startupPct / 100.f, g_smc.startupMinF, g_smc.startupMaxF, g_smc.counter, g_smc.style, g_smc.nin, g_smc.soul, g_smc.swap, g_smc.swapMs, g_smc.gs, g_smc.gsMs, g_smc.ma,
        g_smc.burst, g_smc.burstMs, g_smc.burstSkill ? " (skill / guardian spirit hits only)" : "", g_smc.burstCtrAct, g_smc.blockPct);
    Log("STYLE METER: [StyleMeter] StyleMeter %d X %d Y %d Scale %d%% | hit %.0f dodge %.0f ki %.0f repeat %d%% (floor %d%%) multi-hit %d%% decay %.0f/s +%d%%/rank +%d%%/idle s after %d ms, combat %d ms, damage grace %d ms, ki needs a hit within %d ms, ranks %.0f %.0f %.0f %.0f %.0f %.0f %.0f",
        g_cfg_sm, g_cfg_sm_x, g_cfg_sm_y, g_cfg_sm_scale, g_smc.hit, g_smc.dodge, g_smc.ki, g_smc.repeatPct, g_smc.repeatFloorPct, g_smc.multiPct,
        g_smc.decayPerS, g_smc.decayRankPct, g_smc.decayRampPct, g_smc.decayDelayMs, g_smc.combatMs, g_smc.damageGraceMs, g_smc.kiHitMs, g_smc.rankPts[0], g_smc.rankPts[1], g_smc.rankPts[2], g_smc.rankPts[3], g_smc.rankPts[4], g_smc.rankPts[5], g_smc.rankPts[6]);
    Log("STYLE METER: multi-hit cap %d hits per use%s, loop penalty after %d cycles of a 1- or 2-move loop%s: none below rank %s, %d%% points from %s, 0 and -%.0f per use from %s; zero-Ki loop on a human boss free %s (+%d ms)",
        g_smc.multiHitCap, g_smc.multiHitCap ? "" : " (off)", g_smc.loopReps, g_smc.loopReps ? "" : " (off)",
        g_smc.loopHalfRank < 7 ? sm_rank_name[g_smc.loopHalfRank] : "-", g_smc.loopHalfPct, g_smc.loopHalfRank < 7 ? sm_rank_name[g_smc.loopHalfRank] : "never",
        g_smc.loopPts, g_smc.loopFullRank < 7 ? sm_rank_name[g_smc.loopFullRank] : "never", g_cfg_sm_lpfree ? "on" : "off", g_cfg_sm_lpfreems);
    Log("STYLE METER: move variety every %d distinct moves +%d (step +%d, growing +%d) up to %d moves%s, per run (boss fight start / death / load)",
        g_smc.varStep, g_smc.varBase, g_smc.varInc, g_smc.varGrow, g_smc.varMax, g_smc.varBase > 0 && g_smc.varMax >= g_smc.varStep ? "" : " (off)");
    Log("STYLE METER: slow move: first hit %d ms or more after the move started = hits x%.2f (never below the startup ramp)%s; drain paused from %d ms into its wind-up with a boss within %d cm, at most %d ms per move; %d DrainPauseSkills (grapple / Bracing Breeze)",
        g_smc.slowMs, g_smc.slowPct / 100.f, g_smc.slowMs > 0 ? "" : " (off)", g_smc.slowPauseMs, g_smc.slowCm, g_smc.slowMaxMs, g_cfg_pause_n);
}
static void SmReadIni(const char* ini, int reset) {
    SmReadIniHud(ini);
    SmCfg c; SmCfgDefaults(&c);
    SmReadIniPoints(ini, &c);
    SmReadIniDecay(ini, &c);
    SmReadIniBonus(ini, &c);
    SmReadIniSoul(ini, &c);
    SmReadIniRanks(ini, &c);
    SmDispCfg dc; SmDispCfgDefaults(&dc);  // human: Displacement! ([StyleMeter] Displace 1 = on)
    SmReadIniDisplace(ini, &dc);
    SmJumpCfg jc; SmJumpCfgDefaults(&jc); jc.nearCm = c.farCm;  // human 2026-11-28: jumps (style_jump.h); near = the meter's near / far rule
    SmReadIniJump(ini, &jc);
    SmReadIniDodgeNear(ini);  // human 2026-12-04
    SmGapCfg gc; SmGapCfgDefaults(&gc);  // human 2026-11-29: Gap Closer! (style_gap.h)
    SmReadIniGap(ini, &gc);
    SmJugCfg jg; SmJugCfgDefaults(&jg);  // human 2026-12-04: Juggle Combo! (style_juggle.h)
    jg.pct = (int)GetPrivateProfileIntA("StyleMeter", "JugglePct", SM_JUG_PCT, ini);
    jg.minCm = (int)GetPrivateProfileIntA("StyleMeter", "JuggleMinCm", SM_JUG_MIN_CM, ini);
    jg.hits = (int)GetPrivateProfileIntA("StyleMeter", "JuggleHits", SM_JUG_HITS, ini);
    jg.moves = (int)GetPrivateProfileIntA("StyleMeter", "JuggleMoves", SM_JUG_MOVES, ini);
    SmJugCfgClamp(&jg);
    Log("STYLE METER: Juggle Combo! %s: a human boss %d cm+ in the air hit %d+ times with %d+ different moves -> those moves x%.2f until it lands",
        jg.pct > 100 ? "on" : "off", jg.minCm, jg.hits, jg.moves, jg.pct / 100.0);
    SmCfgClamp(&c);
    AcquireSRWLockExclusive(&g_sm_lock);
    g_smc = c; g_dpc = dc; g_jc = jc; g_gc = gc; g_jgc = jg;
    if (reset) SmReset(&g_sm);
    else if (g_sm.pts > g_smc.rankPts[g_sm.rank]) g_sm.pts = g_smc.rankPts[g_sm.rank];  // live re-read (#126804): keep the rank, cap the gauge
    ReleaseSRWLockExclusive(&g_sm_lock);
    SmReadIniLogSummary();
}
// human #126804: settings adjustable live. The ini is re-read when its write time changes (checked every ~0.5 s from the pump), so an edit of
// [StyleMeter] or a menu change applies without a restart.
static char g_sm_ini[MAX_PATH]; static FILETIME g_sm_ini_t;
static int SmIniTime(FILETIME* t) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!g_sm_ini[0] || !GetFileAttributesExA(g_sm_ini, GetFileExInfoStandard, &d)) return 0;
    *t = d.ftLastWriteTime; return 1;
}
static void SmLoadIni(const char* ini) {
    snprintf(g_sm_ini, sizeof g_sm_ini, "%s", ini);
    SmIniTime(&g_sm_ini_t);
    SmReadIni(ini, 1);
}
static void SmIniPoll(void) {
    static DWORD last; const DWORD now = GetTickCount();
    if (now - last < 500) return;
    last = now;
    FILETIME t;
    if (!SmIniTime(&t) || CompareFileTime(&t, &g_sm_ini_t) == 0) return;
    g_sm_ini_t = t;
    Log("STYLE METER: Nioh3Training.ini changed, re-reading [StyleMeter] (#126804)");
    SmReadIni(g_sm_ini, 0);
}
// Menu (Boss Rematch Player page, #126804; human #127379 full control for player testing): 'what' indexes sm_menu_keys.
// Get: -1 = unknown what. Set: writes [StyleMeter] and applies at once (value < 0 on an on/off key = toggle). Returns the stored value.
// Keep the order: Boss Rematch's menu rows use these indices (0..4 are the original #126804 / #127075 rows).
typedef struct { const char* key; int def, lo, hi, negDef; } SmMenuKey;  // negDef: an ini value < 0 means 'default place' -> report def
static const SmMenuKey sm_menu_keys[] = {
    {"StyleMeter", 0, 0, 1}, {"RankPtsPct", 100, 25, 400}, {"DrainPct", 100, 0, 500}, {"DecayDelayMs", SM_DECAY_DELAY_MS, 0, 15000},
    {"KiPerfectPts", SM_KI_PERFECT_PTS, 0, 200},
    {"PopUps", 1, 0, 1}, {"Motion", 1, 0, 1}, {"StyleMeterScale", 100, 25, 400}, {"PopUpMs", SM_POP_LIFE_MS, 300, 5000},
    {"HitPts", SM_HIT_PTS, 0, 200}, {"DodgePts", SM_DODGE_PTS, 0, 200}, {"KiPts", SM_KI_PTS, 0, 200}, {"CounterPts", SM_COUNTER_PTS, 0, 200},
    {"NinjutsuPts", SM_NIN_PTS, 0, 200}, {"SoulCorePts", SM_SOUL_PTS, 0, 200}, {"StyleSwitchPts", SM_STYLE_PTS, 0, 200},
    {"WeaponSwapPts", SM_SWAP_PTS, 0, 200}, {"StartupBonusPct", SM_STARTUP_PCT, 0, 500}, {"RepeatPct", SM_REPEAT_PCT, 0, 100},
    {"DecayRampPct", SM_DECAY_RAMP_PCT, 0, 200},
    {"StyleMeterX", SM_DEF_X, 0, 1100, 1}, {"StyleMeterY", SM_DEF_Y, 0, 1000, 1}, {"StyleMeterOpacity", 100, 20, 100},  // human #128855 (SM_DEF_X / Y = the -1 default place)
    {"AlwaysOn", 0, 0, 1},  // human #129172 index 23
    {"ResultCard", 1, 0, 1},  // index 24: boss fight result card (style_result.h)
    {"ShowMeter", 1, 0, 1},   // index 25 (human 2026-11-26): 0 = no meter on screen, the result card still shows
    {"ClassicRankColors", 0, 0, 1},  // index 26 (human 2026-12-04): 1 = the old medal rank colours, 0 = Nioh gear rarity colours
};
#define SM_MENU_KEYS ((int)(sizeof sm_menu_keys / sizeof sm_menu_keys[0]))
static const char* SmKey(int what) { return what >= 0 && what < SM_MENU_KEYS ? sm_menu_keys[what].key : 0; }
static int SmKeyDefault(int what) { return sm_menu_keys[what].def; }
static int SmKeyClamp(int what, int v) { const SmMenuKey* k = &sm_menu_keys[what]; return v < k->lo ? k->lo : v > k->hi ? k->hi : v; }
N3T_API int Nioh3Training_StyleKeys(void) { return SM_MENU_KEYS; }  // #127379 how many 'what' rows this build knows
// human 2026-12-19: live on/off from the Mods page (Nioh3StyleMeter_SetOn, shared/meter_onoff_abi.h). want 1 / 0 / -1 flip / -2 query.
// Only this session: [Mods] StyleMeter is written by the Mods page, the old [StyleMeter] StyleMeter key is no switch any more.
static int SmSetOn(int want) {
    if (g_sm_sess < 0 && want == -2) return g_cfg_sm ? 1 : 0;
    if (g_sm_sess < 0) g_sm_sess = g_cfg_sm ? 1 : 0;
    const int was = g_sm_sess > 0, v = MeterOnLive(&g_sm_sess, want);
    g_cfg_sm = v;
    if (v != was) Log("STYLE METER: %s (Mods page, this session)", v ? "on" : "off");
    return v;
}
N3T_API int Nioh3Training_StyleGet(int what) {
    const char* k = SmKey(what);
    if (what == 0) return SmSetOn(-2);  // the on/off is the Mods page now (row removed from Boss Match)
    if (!k || !g_sm_ini[0]) return -1;
    const int raw = (int)GetPrivateProfileIntA("StyleMeter", k, SmKeyDefault(what), g_sm_ini);
    if (raw < 0 && sm_menu_keys[what].negDef) return SmKeyDefault(what);
    return SmKeyClamp(what, raw);
}
N3T_API int Nioh3Training_StyleSet(int what, int value) {
    const char* k = SmKey(what);
    if (what == 0) return SmSetOn(value < 0 ? -1 : value ? 1 : 0);  // live only; the switch that persists is [Mods] StyleMeter
    if (!k || !g_sm_ini[0]) return -1;
    if (value < 0 && sm_menu_keys[what].hi == 1) value = !GetPrivateProfileIntA("StyleMeter", k, SmKeyDefault(what), g_sm_ini);  // on/off toggle
    value = SmKeyClamp(what, value);
    char b[16]; snprintf(b, sizeof b, "%d", value);
    WritePrivateProfileStringA("StyleMeter", k, b, g_sm_ini);
    SmIniTime(&g_sm_ini_t);
    SmReadIni(g_sm_ini, 0);
    Log("STYLE METER: menu %s = %d (#126804)", k, value);
    return value;
}
// Result card, written by SmHpEvent (hit apply) for SmFeed: the actor of each boss slot hit since the last tick (the slot can be cleared
// before SmFeed runs when the hit killed it) and the slots whose hit was lethal (raw damage >= HP: a boss torn down before HP 0 is read).
static volatile LONG64 g_sr_hitAct[32]; static volatile LONG g_sr_lethalMask;
// HUD-only bosses (Picture Scroll waves: the boss HP bar, no boss slot; style_result.h SrHud). SmFeed publishes the tracked actors in
// g_sr_hudAct; SmHpEvent notes a hit on one in the masks above at bit SR_HUD_BIT + k (above the boss slot bits, so Burst Break never sees them).
#define SR_HUD_BIT N3T_SLOTS
_Static_assert(SR_HUD_BIT + SR_HUD <= 32, "HUD boss bits must fit the 32 bit masks");
static volatile LONG64 g_sr_hudAct[SR_HUD]; static SrHud g_sr_hud;
// Blocked hits (BlockPct): the player's hits on an enemy, noted per (hit object, victim status block) from both damage calls of the hit apply.
static SmBlkQ g_sm_blk; static SRWLOCK g_sm_blk_lock = SRWLOCK_INIT;
// user 2026-12-23: the global trackers a fresh round puts back to their game-start value (called under g_sm_lock, from SmFeed)
static void SmFreshGlobals(void) {
    memset(&g_jmp, 0, sizeof g_jmp); memset(&g_gap, 0, sizeof g_gap); memset(g_jug, 0, sizeof g_jug); memset(&g_dn, 0, sizeof g_dn);
    AcquireSRWLockExclusive(&g_sm_blk_lock); memset(&g_sm_blk, 0, sizeof g_sm_blk); ReleaseSRWLockExclusive(&g_sm_blk_lock);  // blocks of the old round
    AcquireSRWLockExclusive(&g_smfx_lock); memset(&g_smfx_q, 0, sizeof g_smfx_q); g_smfx_shakeT = -1e18; ReleaseSRWLockExclusive(&g_smfx_lock);  // its pop-ups
    InterlockedExchange(&g_sr_hitMask, 0); InterlockedExchange(&g_sr_lethalMask, 0);
    g_sm_apNote = 0; g_sm_apLbl[0] = 0;
}
static void SmBlkAdd(uint64_t hit, uint64_t vst, int fl, float ki) { AcquireSRWLockExclusive(&g_sm_blk_lock); SmBlkNote(&g_sm_blk, hit, vst, fl, ki); ReleaseSRWLockExclusive(&g_sm_blk_lock); }
// The victim of the player's hit is a live enemy: [hit+0x1C8] (the hit apply's victim) is not the player, owns status block vst, is not on the
// player's team (ally / summon), status+0x48 != 1 (dead) and HP (status+0x58) > 0. Read only.
static __attribute__((noinline)) int SmBlkVictim(uint64_t hit, uint64_t me, uint64_t vst) {
    uint64_t v = 0, st = 0;
    if (!Rd64(hit + 0x1C8, &v) || !v || v == me || !Rd64(v + 0x3A0, &st) || !st || st != vst) return 0;
    const int tm = ActorTeam(me); if (tm >= 0 && ActorTeam(v) == tm) return 0;
    __try { if (*(volatile int32_t*)(vst + 0x48) == 1 || *(volatile int64_t*)(vst + 0x58) <= 0) return 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
// Blocked-hit diagnostics (log only, STYLE BLOCKDIAG; user 2026-11-25 'humans block, still no points'). Which path a guarded hit takes is
// not known for normal (human) enemies: the 2026-11-25 log had only 4 Ki-damage-without-HP hits (a boss in its guard action). So:
//  hit  = every hit apply call of the player's hit on a non-player (HP damage raw, Ki damage) when it has no HP damage, the victim's guard
//         state is on, or one of the first SM_BD_BASE hits (baseline). Guard state (FMI_GUARDX, frame_meter_iframe.h: 2A36FC without its
//         game-mode call): status+0x2DC8 bit 11 | bit 48 | ctrl+0xEA5, plus the hit object's result bytes +0x282.. (IFRAMEDM probe fields).
//  watch = once per tick, each live enemy in the actor table: guard state on / off, and its Ki (status+0x98+0x14) going down while the guard
//         state is on, with whether a hit apply of the player's hit touched it this tick (no = the guard took a path that misses both hooks).
#define SM_BD_LINES 500
#define SM_BD_BASE 40
static volatile LONG g_sm_bd_lines, g_sm_bd_base;
static volatile LONG64 g_sm_bd_mark[32]; static volatile LONG g_sm_bd_markN;  // status blocks the player's hits touched since the last tick
typedef struct { uint64_t s2dc8; float ki; uint8_t ea5, b[6]; int ok; } SmBdGrd;
static __attribute__((noinline)) void SmBdRead(uint64_t v, uint64_t hit, SmBdGrd* g) {
    const int dlc2 = TrIsDlc2();
    const int off[6] = {0x282, 0x286, 0x28E, dlc2 ? 0x29F : 0x29E, dlc2 ? 0x2A1 : 0x2A0, dlc2 ? 0x2AF : 0x2AE};
    memset(g, 0, sizeof *g);
    __try {
        const uint64_t st = *(volatile uint64_t*)(v + 0x3A0), ai = *(volatile uint64_t*)(v + 0x3B0), ctrl = ai ? *(volatile uint64_t*)(ai + 8) : 0;
        if (st) { g->s2dc8 = *(volatile uint64_t*)(st + 0x2DC8); g->ki = *(volatile float*)(st + 0x98 + 0x14); }
        if (ctrl) g->ea5 = *(volatile uint8_t*)(ctrl + (dlc2 ? 0xEA9u : 0xEA5u));
        if (hit) for (int i = 0; i < 6; ++i) g->b[i] = *(volatile uint8_t*)(hit + off[i]);
        g->ok = 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g->ok = 0; }
}
static int SmBdOn(const SmBdGrd* g) { return g->ok && ((g->s2dc8 >> 11 & 1) || (g->s2dc8 >> 48 & 1) || g->ea5); }
static void SmBdMark(uint64_t st) { const LONG i = InterlockedIncrement(&g_sm_bd_markN) - 1; if (i >= 0 && i < 32) InterlockedExchange64(&g_sm_bd_mark[i], (LONG64)st); }
// One hit apply call of the player's hit on victim actor v (kind 'hp': raw = HP damage, 'ki': amt = Ki damage).
static __attribute__((noinline)) void SmBdHit(const char* kind, uint64_t hit, uint64_t v, int raw, float amt) {
    if (g_sm_bd_lines >= SM_BD_LINES || !v) return;
    SmBdGrd g; SmBdRead(v, hit, &g);
    const int none = kind[0] == 'h' ? raw <= 0 : 0, on = SmBdOn(&g);
    if (!none && !on && InterlockedIncrement(&g_sm_bd_base) > SM_BD_BASE) return;
    if (InterlockedIncrement(&g_sm_bd_lines) > SM_BD_LINES) return;
    char d[48]; if (kind[0] == 'h') snprintf(d, sizeof d, "HP damage raw %d", raw); else snprintf(d, sizeof d, "Ki damage %.1f", amt);
    Log("STYLE BLOCKDIAG %s: hit %p victim %p team %d %s | %s (status+2DC8 bit11 %d bit48 %d, ctrl+EA5 %u) | hit +282 %u +286 %u +28E %u +29E %u +2A0 %u +2AE %u | Ki now %.1f",
        kind, (void*)hit, (void*)v, ActorTeam(v), d,
        on ? "GUARD ON" : "guard off", (int)(g.s2dc8 >> 11 & 1), (int)(g.s2dc8 >> 48 & 1), g.ea5, g.b[0], g.b[1], g.b[2], g.b[3], g.b[4], g.b[5], g.ki);
}
// Once per tick (SmFeed): the enemy watch above. act = the player's action id (log).
static __attribute__((noinline)) void SmBdWatch(uint32_t act) {
    static struct { uint64_t a; float ki; uint8_t on; } w[96]; static int nw;
    uint64_t mk[32]; LONG nm = InterlockedExchange(&g_sm_bd_markN, 0); if (nm > 32) nm = 32;
    for (LONG i = 0; i < nm; ++i) mk[i] = (uint64_t)InterlockedExchange64(&g_sm_bd_mark[i], 0);
    if (g_sm_bd_lines >= SM_BD_LINES) return;
    const uint64_t me = PlayerChar(); if (!me) { nw = 0; return; }
    const int tm = ActorTeam(me);
    uint64_t cur[1024]; const int n = Actors(cur, 1024);
    for (int i = 0; i < n && g_sm_bd_lines < SM_BD_LINES; ++i) {
        const uint64_t a = cur[i]; uint64_t st = 0;
        if (!a || a == me || (tm >= 0 && ActorTeam(a) == tm) || !Rd64(a + 0x3A0, &st) || !st) continue;
        int alive = 0; __try { alive = *(volatile int32_t*)(st + 0x48) != 1 && *(volatile int64_t*)(st + 0x58) > 0; } __except (EXCEPTION_EXECUTE_HANDLER) { alive = 0; }
        if (!alive) continue;
        SmBdGrd g; SmBdRead(a, 0, &g); if (!g.ok) continue;
        const int on = SmBdOn(&g);
        int k = 0; while (k < nw && w[k].a != a) k++;
        if (k == nw) { if (nw >= 96) continue; nw++; w[k].a = a; w[k].ki = g.ki; w[k].on = (uint8_t)on; continue; }
        int hitNow = 0; for (LONG j = 0; j < nm; ++j) if (mk[j] == st) hitNow = 1;
        const float drop = w[k].ki - g.ki;
        if (on != w[k].on) { InterlockedIncrement(&g_sm_bd_lines);
            Log("STYLE BLOCKDIAG watch: enemy %p guard %s (status+2DC8 %016llX, ctrl+EA5 %u), Ki %.1f, player act %u", (void*)a, on ? "ON" : "off", (unsigned long long)g.s2dc8, g.ea5, g.ki, act); }
        static int big;  // a hit-sized Ki drop (>= 20) no hook saw, guard state off too (in case the guard bits are not the enemy's guard): at most 150
        if (drop > 0.5f && (on || w[k].on || (!hitNow && drop >= 20.f && big < 150))) { InterlockedIncrement(&g_sm_bd_lines); if (!on && !w[k].on) big++;
            Log("STYLE BLOCKDIAG watch: enemy %p Ki %.1f -> %.1f (-%.1f) %s; player hit apply on it this tick %d%s, player act %u", (void*)a, w[k].ki, g.ki, drop,
                on || w[k].on ? "while guarding" : "guard state off", hitNow, hitNow ? "" : " (NO hook saw it)", act); }
        w[k].ki = g.ki; w[k].on = (uint8_t)on;
    }
    for (int k = 0; k < nw; ) {  // forget actors that left the table
        int f = 0; for (int i = 0; i < n && !f; ++i) f = cur[i] == w[k].a;
        if (f) k++; else w[k] = w[--nw];
    }
}
// PstKiDamage (Ki damage 844604 at 329E9D, same hit apply, game thread): K = victim status + 0x98, amt = the hit's Ki damage before any mod scaling.
static void SmKiEvent(uint64_t K, float amt, uint64_t hit) {
    if (!g_cfg_sm || g_hpdmg_hooked != 1 || !(amt > 0.f) || !K || !hit || !g_pst_atk_ok) return;  // no HP hook = no way to tell a guarded hit
    __try {
        const uint64_t me = PlayerChar(); uint64_t st = 0;
        if (!me) return;
        if (Rd64(me + 0x3A0, &st) && st && st + 0x98 == K) {  // Ki damage on the player: an enemy hit the player guarded (Block Counter!, SmFeed)
            if (g_cfg_bc && ((uint64_t (*)(uint64_t))GrFn(0x325F40))(hit) != me) InterlockedIncrement(&g_sm_plGuard);
            return;
        }
        if (g_smc.blockPct <= 0) return;
        if (((uint64_t (*)(uint64_t))GrFn(0x325F40))(hit) != me) return;
        { uint64_t v = 0; SmBdMark(K - 0x98); if (Rd64(hit + 0x1C8, &v)) SmBdHit("ki", hit, v, 0, amt); }
        if (SmBlkVictim(hit, me, K - 0x98)) SmBlkAdd(hit, K - 0x98, SM_BLK_KI, amt);
    } __except (EXCEPTION_EXECUTE_HANDLER) { }
}
// NfHpDamage (hit apply, game thread): raw = the hit's HP damage before any mod scaling / Infinite-health cut.
static void SmHpEvent(uint64_t hp, int raw, uint64_t hit) {
    if (!g_cfg_sm || !hp || !hit || !g_pst_atk_ok || (raw <= 0 && g_smc.blockPct <= 0)) return;
    __try {
        const uint64_t me = PlayerChar(); uint64_t st = 0;
        if (!me) return;
        if (Rd64(me + 0x3A0, &st) && st && st + 0x38 == hp) {
            if (raw <= 0) return;
            const uint64_t atk = ((uint64_t (*)(uint64_t))GrFn(0x325F40))(hit);
            if (atk != me) InterlockedIncrement(&g_sm_taken);
            return;
        }
        const uint64_t atk = ((uint64_t (*)(uint64_t))GrFn(0x325F40))(hit);
        if (atk == me && g_smc.blockPct > 0) {  // blocked hits: a hit that took HP is never one; a 0 HP call on a live enemy may be
            { uint64_t v = 0; SmBdMark(hp - 0x38); if (Rd64(hit + 0x1C8, &v)) SmBdHit("hp", hit, v, raw, 0.f); }
            if (raw > 0) SmBlkAdd(hit, hp - 0x38, SM_BLK_HP, 0.f);
            else if (SmBlkVictim(hit, me, hp - 0x38)) SmBlkAdd(hit, hp - 0x38, SM_BLK_HP0, 0.f);
        }
        if (raw <= 0) return;
        int ally = 0;
        if (atk && atk != me) { const int tm = ActorTeam(me); ally = tm >= 0 && ActorTeam(atk) == tm; }  // human: summoned guardian spirit (filtered by SmFeed's summon window)
        if (ally && g_sm_allyOpen) {  // human 2026-12-15: one summon = one attacker (the first ally to hit in the window)
            const LONG64 was = InterlockedCompareExchange64(&g_sm_allyLock, (LONG64)atk, 0);
            if (was && was != (LONG64)atk) { InterlockedIncrement(&g_sm_allyOther); ally = 0; }
        }
        if (atk == me || ally) {
            InterlockedIncrement(atk == me ? &g_sm_hits : &g_sm_allyHits);
            int boss = 0;
            for (int s = 0; s < N3T_SLOTS && s < 32; ++s) {  // the victim is a boss slot: the fight starts / adds that boss; Burst Break (always on)
                const uint64_t a = g_slot_act[s]; uint64_t bs = 0;
                if (a && Rd64(a + 0x3A0, &bs) && bs && bs + 0x38 == hp) {
                    InterlockedExchange64(&g_sr_hitAct[s], (LONG64)a);
                    if (*(volatile uint64_t*)(hp + 0x20) <= (uint64_t)raw) InterlockedOr(&g_sr_lethalMask, (LONG)(1u << s));  // st+0x58 = HP now
                    InterlockedOr(atk == me ? &g_sr_hitMask : &g_sr_allyMask, (LONG)(1u << s)); boss = 1; break;
                }
            }
            for (int k = 0; k < SR_HUD && !boss; ++k) {  // a HUD-only boss (Picture Scroll): same notes at bit SR_HUD_BIT + k
                const uint64_t a = (uint64_t)g_sr_hudAct[k]; uint64_t bs = 0; const int b = SR_HUD_BIT + k;
                if (a && Rd64(a + 0x3A0, &bs) && bs && bs + 0x38 == hp) {
                    InterlockedExchange64(&g_sr_hitAct[b], (LONG64)a);
                    if (*(volatile uint64_t*)(hp + 0x20) <= (uint64_t)raw) InterlockedOr(&g_sr_lethalMask, (LONG)(1u << b));
                    InterlockedOr(atk == me ? &g_sr_hitMask : &g_sr_allyMask, (LONG)(1u << b)); boss = 1;
                }
            }
            const uint64_t vmx = *(volatile uint64_t*)(hp + 0x18), pmx = st ? *(volatile uint64_t*)(st + 0x50) : 0;
            if (SmCardOn() && !boss && atk == me && pmx && vmx >= 3 * pmx) {  // diagnosis: a big enemy (max HP >= 3x the player's) that is not a boss slot
                static uint64_t seen[48]; static int nSeen;                  // (a Picture Scroll boss with no HUD bar would show up here)
                int k = 0; while (k < nSeen && seen[k] != hp) ++k;
                if (k == nSeen && nSeen < 48) { seen[nSeen++] = hp;
                    Log("STYLE RESULT: hit a big enemy that is neither a boss slot nor on the boss HP bar (HP %llu / %llu, player max %llu, hp block %p): no card for it",
                        *(volatile uint64_t*)(hp + 0x20), vmx, pmx, (void*)hp); }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { }
}
// Once per tick (SmFeed, before the hits are read): the HUD-only boss tracker (style_result.h SrHud). Every actor on the HUD boss HP bar
// (KbCollect: the gauge rows, as the KIBREAK watch reads them) that is not a boss slot, is alive and not the player is tracked with tag =
// HP block ^ handle (a Picture Scroll wave reuses the actor address for the next boss, with a new handle and HP block). Read only.
static __attribute__((noinline)) void SrHudTick(double wall) {
    const uint8_t* gs = GameState(); const uint64_t me = PlayerChar();
    if (!SmCardOn() || !me || !gs || gs[2]) { for (int k = 0; k < SR_HUD; ++k) SrHudDrop(&g_sr_hud, k); }
    else {
        uint64_t act[KB_MAX]; uint32_t who[KB_MAX] = {0}; const int n = KbCollect(act, KB_MAX, who);
        for (int i = 0; i < n; ++i) {
            const uint64_t a = act[i]; if (!a || a == me) continue;
            int k = SrHudFind(&g_sr_hud, a);
            if (SlotOf(a) >= 0) { if (k >= 0) SrHudDrop(&g_sr_hud, k); continue; }  // a boss slot: the slot path has it
            uint64_t st = 0, c = 1, mx = 0; int d = 0;
            if (!Rd64(a + 0x3A0, &st) || !st) continue;
            uint64_t tag = st ^ ((uint64_t)who[i] << 48); if (!tag) tag = 1;
            ActorDeadNow(a, &d, &c, &mx);
            if (d || !mx || !c) { if (k >= 0 && g_sr_hud.e[k].tag == tag) g_sr_hud.e[k].last = wall; continue; }  // down: kept while on the bar, never added
            int fresh = 0; SrHudSee(&g_sr_hud, a, tag, wall, &fresh);
            static int nLog;
            if (fresh && nLog < 200) { ++nLog;
                Log("STYLE RESULT: boss HP bar on actor %p (handle %08X, HP %llu / %llu, hp block %p) with no boss slot: tracked as a boss for the result card (Picture Scroll / wave boss)",
                    (void*)a, who[i], (unsigned long long)c, (unsigned long long)mx, (void*)(st + 0x38)); }
        }
        SrHudExpire(&g_sr_hud, wall, SR_HUD_KEEP_MS);
        for (int k = 0; k < SR_HUD; ++k) if (g_sr_hud.e[k].a && !ActorInTable(g_sr_hud.e[k].a)) SrHudDrop(&g_sr_hud, k);  // torn down: the address may be reused
    }
    for (int k = 0; k < SR_HUD; ++k) InterlockedExchange64(&g_sr_hudAct[k], (LONG64)g_sr_hud.e[k].a);
}
// FpTick, before FmFeed: an enemy (boss slot) hit window is open this tick (same rule as the frame meter's 'active' cell).
static void SmCapture(void) {
    int on = 0; LONG mask = 0;
    if (!g_cfg_sm) return;
    for (int s = 0; s < N3T_SLOTS; ++s) {
        if (!g_fp[s].valid) continue;
        int o = g_fp[s].pulse || g_fp[s].pulseUb || g_fp[s].pulseGrab;
        for (int w = 0; w < FP_WIN && !o; ++w) if (g_fpw[w].used && g_fpw[w].slot == s && g_fpw[w].act == g_fp[s].run.act) o = 1;
        if (o) { on = 1; if (s < 32) mask |= (LONG)(1u << s); }
    }
    g_sm_enemy = on; InterlockedExchange(&g_sm_enemyMask, mask);
}
static __attribute__((noinline)) int SmHpRead(uint64_t a, uint64_t* cur) {
    uint64_t st = 0; *cur = 0;
    if (!a || !Rd64(a + 0x3A0, &st) || !st) return 0;
    __try { *cur = *(volatile uint64_t*)(st + 0x58); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
// #126854 ninjutsu used: one of the player's 3 ninjutsu gauges (status +0x36AC + k*0x30 cur, +0x36B0 max; the Practice infinite-ninjutsu
// fields) dropped by >= 1 on the same status block. Returns the number of gauges that dropped this tick. Read only.
static __attribute__((noinline)) int SmNinjutsuUsed(uint64_t actor) {
    static uint64_t pst; static float prev[6]; static int have;
    uint64_t st = 0; int n = 0;
    if (!actor || !Rd64(actor + 0x3A0, &st) || !st) { have = 0; return 0; }
    const int dlc2 = TrIsDlc2();
    const int nslots = dlc2 ? 6 : 3;
    const uint32_t base = dlc2 ? 0x37ECu : 0x36ACu;
    float cur[6];
    __try { for (int k = 0; k < nslots; ++k) { const float c = *(volatile float*)(st + base + (uint32_t)k * 0x30u), m = *(volatile float*)(st + base + 4u + (uint32_t)k * 0x30u); cur[k] = (m > 0.f && m < 1e6f && c >= 0.f && c <= m * 1.01f) ? c : -1.f; } }
    __except (EXCEPTION_EXECUTE_HANDLER) { have = 0; return 0; }
    if (have && st == pst) for (int k = 0; k < nslots; ++k) if (cur[k] >= 0.f && prev[k] >= 0.f && prev[k] - cur[k] >= 1.f) n++;
    for (int k = 0; k < nslots; ++k) prev[k] = cur[k];
    pst = st; have = 1;
    return n;
}
// #127213 Spirit Force gauge (guardian spirit skills spend it; notes/style-gs-ma-127077.md): st = [actor+0x3A0], block G = st+0x1D8, entry
// picked like the game's 0x377D30: [[G+8]+0x188] & 2 and idx = (int)[G+0x218] != 4 -> G+0x38 + idx*0x70, else G+0x1D0 (= st+0x3A8).
// Entry = {float cur, float max}. Returns cur (-1 = unreadable / out of range / the status block changed this tick), *mx = max. Read only.
static __attribute__((noinline)) float SmSpiritForce(uint64_t actor, float* mx) {
    static uint64_t pst; uint64_t st = 0; float c = -1.f, m = 0.f; *mx = 0.f;
    if (!actor || !Rd64(actor + 0x3A0, &st) || !st) { pst = 0; return -1.f; }
    __try {
        const uint64_t g = st + 0x1D8, h = *(volatile uint64_t*)(g + 8);
        uint64_t e = g + 0x1D0;
        if (h && (*(volatile uint8_t*)(h + 0x188) & 2)) { const int32_t i = *(volatile int32_t*)(g + 0x218); if (i != 4) { if (i < 0 || i > 3) return -1.f; e = g + 0x38 + (uint64_t)i * 0x70; } }
        c = *(volatile float*)e; m = *(volatile float*)(e + 4);
    } __except (EXCEPTION_EXECUTE_HANDLER) { pst = 0; return -1.f; }
    const int same = st == pst; pst = st;
    if (!same || !(m > 0.f && m < 1e6f && c >= 0.f && c <= m * 1.01f)) return -1.f;
    *mx = m; return c;
}
// #127295 martial art marker: the player's current action object P = [ctrl+0xE8] (id = dword [P], the act the frame probe logs), its file row
// R = [P+0x20], skill word = dword [R+0xDC] (what the game's AttackSkill test cond 0x2F reads; SmSkillRow). Only when [P] == act, so a row
// of the next action is never charged to this move. Returns 1 skill row, 0 not, -1 unreadable; *w = the word. Read only.
static __attribute__((noinline)) int SmSkillWord(uint64_t ctrl, uint32_t act, uint32_t* w) {
    *w = 0xFFFFFFFFu; uint64_t p = 0, r = 0;
    if (!ctrl || act == SM_ACT_NONE || !Rd64(ctrl + 0xE8, &p) || p < 0x10000) return -1;
    __try {
        if (*(volatile uint32_t*)p != act) return -1;
        r = *(volatile uint64_t*)(p + 0x20); if (r < 0x10000) return -1;
        *w = *(volatile uint32_t*)(r + 0xDC);
    } __except (EXCEPTION_EXECUTE_HANDLER) { *w = 0xFFFFFFFFu; return -1; }
    return SmSkillRow(*w);
}
// human 2026-12-04: the game's dodge marker on the player's current action row R = [[ctrl+0xE8]+0x20] (only when [P] == act): R+0x02 bit 0x20
// and R+0xF8 bit 0x10 = a dodge move; *evade = R+0x02 bit 0x02 too (the Ninja Evade, 0x22). Returns 1 dodge, 0 not / unreadable. Read only.
static __attribute__((noinline)) int SmDodgeRow(uint64_t ctrl, uint32_t act, int* evade) {
    *evade = 0; uint64_t p = 0, r = 0; uint8_t b2 = 0, f8 = 0;
    if (!ctrl || act == SM_ACT_NONE || !Rd64(ctrl + 0xE8, &p) || p < 0x10000) return 0;
    __try {
        if (*(volatile uint32_t*)p != act) return 0;
        r = *(volatile uint64_t*)(p + 0x20); if (r < 0x10000) return 0;
        b2 = *(volatile uint8_t*)(r + 0x02); f8 = *(volatile uint8_t*)(r + 0xF8);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (!(b2 & 0x20) || !(f8 & 0x10)) return 0;
    *evade = (b2 & 0x02) != 0; return 1;
}
// human: Burst Break. A boss's current action row R = [[ctrl+0xE8]+0x20] (same object as SmSkillWord; only when [P] == act): u16 R+0x04
// bit 0x2000 = GreatAttack (the red unblockable attack, auto_moves.h), u16 R+0xE0 = its next action id. Returns 1 burst row, 0 not,
// SM_BB_ROW_RED a red attack without that bit (human bosses: their red attacks can be blocked; Rodrigo 0x5DC3, flags 0x0200) = one of the game's
// red glow events 10250 / 10251 / 10254 in the row's event list (+0x40, 16 x {u16 id, frame, length}), -1 unreadable;
// *fl = the flag word, *next = the next id (SM_ACT_NONE unread). Read only.
static __attribute__((noinline)) int SmBurstRow(uint64_t ctrl, uint32_t act, uint16_t* fl, uint32_t* next) {
    *fl = 0; *next = SM_ACT_NONE; uint64_t p = 0, r = 0;
    if (!ctrl || act == SM_ACT_NONE || !Rd64(ctrl + 0xE8, &p) || p < 0x10000) return -1;
    __try {
        if (*(volatile uint32_t*)p != act) return -1;
        r = *(volatile uint64_t*)(p + 0x20); if (r < 0x10000) return -1;
        *fl = *(volatile uint16_t*)(r + 0x04); *next = *(volatile uint16_t*)(r + 0xE0);
        if (!(*fl & 0x2000)) for (int i = 0; i < 16; ++i) if (SmRedEvent(*(volatile uint16_t*)(r + 0x40 + 6 * i))) return SM_BB_ROW_RED;
    } __except (EXCEPTION_EXECUTE_HANDLER) { *fl = 0; *next = SM_ACT_NONE; return -1; }
    return (*fl & 0x2000) != 0;
}
// #169692 [StyleMeter] PadPollFast (default 1, #170341): one pad snapshot per SmFeed tick, empty slots re-asked every 2 s (style_padpoll.h).
// Old reads: SmPadNow 1-2x + SmInputNow 1x per tick, each XInputGetState on all 4 slots. 0 = old reads.
#include "style_padpoll.h"
static SmXgsFn SmXgs(void) {
    static SmXgsFn xgs; static int tried;
    if (!xgs && !tried) { tried = 1; HMODULE x = LoadLibraryA("xinput1_4.dll"); if (!x) x = LoadLibraryA("xinput1_3.dll"); xgs = x ? (SmXgsFn)(ControllerFeaturesOn() ? (void*)GetProcAddress(x, "XInputGetState") : 0) : 0; }
    return xgs;
}
static uint32_t g_sm_feedSeq;  // ++ per SmFeed tick (game thread only, like every reader)
static SmPadPoll g_sm_pad; static int g_sm_padInit;
static const SmPadPoll* SmPadSnap(void) {  // 0 = no XInput
    const SmXgsFn xgs = SmXgs(); if (!xgs) return 0;
    if (!g_sm_padInit) { g_sm_padInit = 1; SmPadPollInit(&g_sm_pad); }
    static DWORD t0; static unsigned reads, ticks; static int lines; const DWORD now = GetTickCount();
    ticks += g_sm_pad.seq != g_sm_feedSeq; reads += (unsigned)SmPadPollTick(&g_sm_pad, g_sm_feedSeq, now, xgs);
    if (!t0) t0 = now; else if (now - t0 >= 30000u) {
        if (lines < 400) { ++lines; Log("STYLE PADPOLL: %u XInput reads in %lu ms over %u ticks (%.2f/tick, pads %d%d%d%d; old reads ~%u/tick) (#169692)", reads, (unsigned long)(now - t0),
            ticks, ticks ? (double)reads / ticks : 0.0, g_sm_pad.ok[0], g_sm_pad.ok[1], g_sm_pad.ok[2], g_sm_pad.ok[3], 8u); }
        t0 = now; reads = ticks = 0; }
    return &g_sm_pad;
}
// #127003 move logger pad snapshot: raw XInput (xinput1_4 directly, not the game's IAT slot), the first connected pad with input, else pad 0.
static void SmPadNow(uint16_t* b, uint8_t* lt, uint8_t* rt) {
    *b = 0; *lt = *rt = 0;
    if (g_cfg_sm_padfast) { const SmPadPoll* p = SmPadSnap(); if (p) SmPadPick(p, b, lt, rt); return; }
    const N3XInputGetStateFn xgs = N3XInputRaw();
    if (!xgs) return;
    for (DWORD i = 0; i < 4; ++i) { uint8_t st[16] = {0}; if (xgs(i, st) != 0) continue;  // XINPUT_STATE: packet, wButtons +4, LT +6, RT +7
        const uint16_t bb = *(uint16_t*)(st + 4); if (bb || st[6] > 64 || st[7] > 64 || !*b) { *b = bb; *lt = st[6]; *rt = st[7]; } if (bb || st[6] > 64 || st[7] > 64) return; }
}
// human 2026-11-25 APM on the result card: every button held this tick. Pads: raw XInput (xinput1_4 directly), all 4 pads OR'd (buttons
// and the larger trigger value). Keys / mouse buttons: GetAsyncKeyState, only while the game window is in front (alt-tab typing is not
// counted); the generic Shift / Ctrl / Alt codes are skipped (their left / right codes are counted).
// #169769/#169882 [StyleMeter] KeyScanFast (default 1, #170341): the 251-key GetAsyncKeyState scan only after a key / mouse button event seen by a
// WH_GETMESSAGE hook on the game window's thread (style_keyscan.h), plus one scan per second. Same held keys every tick (unit test vs
// the old loop). 0 = scan every tick.
#include "style_keyscan.h"
static SmKeyScan g_sm_keys;
static volatile LONG g_sm_keyseq;  // key / button events seen by SmKeyMsgProc
static HHOOK g_sm_keyhook; static DWORD g_sm_keyhook_tid;
static LRESULT CALLBACK SmKeyMsgProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && lp) { const MSG* m = (const MSG*)lp;
        if (SmKeyMsgCounts(m->message)) InterlockedIncrement(&g_sm_keyseq);
        else if (m->message == WM_INPUT) {  // raw input: keyboard, or mouse with a button / not just a move or wheel
            RAWINPUT ri; UINT sz = sizeof ri;
            if (GetRawInputData((HRAWINPUT)m->lParam, RID_INPUT, &ri, &sz, sizeof(RAWINPUTHEADER)) != (UINT)-1) {
                if (ri.header.dwType == RIM_TYPEKEYBOARD) InterlockedIncrement(&g_sm_keyseq);
                else if (ri.header.dwType == RIM_TYPEMOUSE && (ri.data.mouse.usButtonFlags & ~(RI_MOUSE_WHEEL | RI_MOUSE_HWHEEL)))
                    InterlockedIncrement(&g_sm_keyseq);
            } else InterlockedIncrement(&g_sm_keyseq);  // HID / unreadable: count it (one extra scan)
        }
    }
    return CallNextHookEx(0, code, wp, lp);
}
// Hook the thread that owns the game window in front; re-hooks if that window's thread changes. 1 = hook live.
static int SmKeyHookFor(HWND fg) {
    const DWORD tid = fg ? GetWindowThreadProcessId(fg, 0) : 0;
    if (!tid) return g_sm_keyhook != 0;
    if (g_sm_keyhook && tid == g_sm_keyhook_tid) return 1;
    static int fails;
    HHOOK h = SetWindowsHookExW(WH_GETMESSAGE, SmKeyMsgProc, 0, tid);
    if (!h) {
        if (fails++ < 3) Log("STYLE KEYSCAN: WH_GETMESSAGE hook on thread %lu failed (err %lu): scan every tick (#169882)",
            (unsigned long)tid, (unsigned long)GetLastError());
        return 0;
    }
    if (g_sm_keyhook) UnhookWindowsHookEx(g_sm_keyhook);
    g_sm_keyhook = h; g_sm_keyhook_tid = tid; InterlockedIncrement(&g_sm_keyseq);
    Log("STYLE KEYSCAN: key / button event hook on game window thread %lu (#169882)", (unsigned long)tid);
    return 1;
}
static void SmKeysNow(HWND fg, int front, uint32_t keys[8]) {
    const DWORD now = GetTickCount();
    const int gate = front ? SmKeyHookFor(fg) : g_sm_keyhook != 0;
    const int n = SmKeyScanTick(&g_sm_keys, front, gate, InterlockedCompareExchange(&g_sm_keyseq, 0, 0), now, GetAsyncKeyState, keys);
    static DWORD t0; static unsigned scans, ticks; static int lines; static LONG seq0; static unsigned miss0;
    ++ticks; scans += n != 0;
    if (!t0) { t0 = now; seq0 = g_sm_keyseq; } else if (now - t0 >= 30000u) {
        const LONG seq = g_sm_keyseq;
        if (lines < 400) { ++lines; Log("STYLE KEYSCAN: %u key scans in %lu ms over %u ticks (%.2f/tick, old 1/tick in front), %ld key/button events, "
            "%u misses (#169882)", scans, (unsigned long)(now - t0), ticks, ticks ? (double)scans / ticks : 0.0, (long)(seq - seq0),
            g_sm_keys.misses - miss0); }
        t0 = now; scans = ticks = 0; seq0 = seq; miss0 = g_sm_keys.misses; }
}
static void SmInputNow(uint16_t* b, uint8_t* lt, uint8_t* rt, uint32_t keys[8]) {
    *b = 0; *lt = *rt = 0; for (int i = 0; i < 8; ++i) keys[i] = 0;
    if (g_cfg_sm_padfast) { const SmPadPoll* p = SmPadSnap(); if (p) SmPadOr(p, b, lt, rt); }
    else {
        const N3XInputGetStateFn xgs = N3XInputRaw();
        if (xgs) for (DWORD i = 0; i < 4; ++i) { uint8_t st[16] = {0}; if (xgs(i, st) != 0) continue;
            *b |= *(uint16_t*)(st + 4); if (st[6] > *lt) *lt = st[6]; if (st[7] > *rt) *rt = st[7]; }
    }
    DWORD pid = 0; const HWND fg = GetForegroundWindow(); if (fg) GetWindowThreadProcessId(fg, &pid);
    if (g_cfg_sm_keyfast) { SmKeysNow(fg, pid == GetCurrentProcessId(), keys); return; }
    if (pid != GetCurrentProcessId()) return;
    for (int vk = 0x01; vk <= 0xFE; ++vk) {
        if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) continue;
        if (GetAsyncKeyState(vk) & 0x8000) keys[vk >> 5] |= 1u << (vk & 31);
    }
}
// #127057 active weapon slot = the game's own getter behind the script native "Player::GetActiveWeaponSlot" (found by name in the native
// table, like BR's sites kNative). That native pushes its result on the script VM stack, so it is not callable from here; its body is
// "fn([G2], [[G1]] + idoff)" and fn is the plain 2-load getter. The wrapper and fn bytes are checked, all addresses decoded from them
// (no fixed RVA). Resolved once on a worker thread (whole-image string scan off the game thread); any mismatch = off, logged.
static volatile LONG g_ws_state;  // 0 not started, 1 resolving, 2 ready, 3 failed
static uint32_t (*g_ws_fn)(uint64_t, uint32_t); static uint64_t g_ws_g1, g_ws_g2; static uint32_t g_ws_idoff;
static int SmHexNib(char ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : 0; }
static int SmBytesAt(const uint8_t* p, const char* pat) {  // "48 8B ?? .." ; 1 = match
    for (const char* q = pat; *q;) {
        if (*q == ' ') { ++q; continue; }
        if (q[0] != '?' && *p != (uint8_t)(SmHexNib(q[0]) << 4 | SmHexNib(q[1]))) return 0;
        ++p; q += 2;
    }
    return 1;
}
static __attribute__((noinline)) const char* SmWsResolve(void) {
    static const char key[] = "Player::GetActiveWeaponSlot";
    __try {
        const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)B; const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(B + dos->e_lfanew);
        const IMAGE_SECTION_HEADER* sh0 = IMAGE_FIRST_SECTION(nt); const int ns = nt->FileHeader.NumberOfSections;
        const uint64_t lo = B, hi = B + nt->OptionalHeader.SizeOfImage;
        uint64_t str = 0, ent = 0; int refs = 0;
        for (int k = 0; k < ns && !str; ++k) {
            const IMAGE_SECTION_HEADER* sh = sh0 + k;
            if ((sh->Characteristics & IMAGE_SCN_MEM_EXECUTE) || !(sh->Characteristics & IMAGE_SCN_MEM_READ) || sh->Misc.VirtualSize < 64) continue;
            const uint8_t* p = (const uint8_t*)(B + sh->VirtualAddress) + 1; const uint8_t* e = (const uint8_t*)(B + sh->VirtualAddress) + sh->Misc.VirtualSize - sizeof key;
            for (; p < e; ++p) if (*p == 'P' && p[-1] == 0 && !memcmp(p, key, sizeof key)) { str = (uint64_t)p; break; }
        }
        if (!str) return "name string not found";
        for (int k = 0; k < ns && !ent; ++k) {
            const IMAGE_SECTION_HEADER* sh = sh0 + k;
            if ((sh->Characteristics & IMAGE_SCN_MEM_EXECUTE) || !(sh->Characteristics & IMAGE_SCN_MEM_READ) || sh->Misc.VirtualSize < 64) continue;
            const uint64_t* p = (const uint64_t*)(B + ((sh->VirtualAddress + 7) & ~7u)); const uint64_t* e = (const uint64_t*)(B + sh->VirtualAddress + sh->Misc.VirtualSize - 16);
            // the name is referenced from more than one table (live 1.0x: a 2nd table points at another function); the native entry is
            // the one whose function is this binding's wrapper shape
            for (; p < e; ++p) if (*p == str && p[1] > lo && p[1] < hi) {
                const uint8_t* w = (const uint8_t*)p[1]; ++refs;
                if (SmBytesAt(w, "40 53 48 81 EC 70 01 00 00") && SmBytesAt(w + 0x28, "48 8B 05 ?? ?? ?? ?? 48 8B 08 8B 91 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 54 24 20 89 44 24 20")) { ent = (uint64_t)p; break; }
            }
        }
        if (!ent) return refs ? "no reference has the wrapper bytes (game patch)" : "native table entry not found";
        const uint8_t* w = (const uint8_t*)((const uint64_t*)ent)[1];
        const uint64_t g1 = (uint64_t)(w + 0x2F) + *(const int32_t*)(w + 0x2B), g2 = (uint64_t)(w + 0x3F) + *(const int32_t*)(w + 0x3B);
        const uint8_t* fn = w + 0x44 + *(const int32_t*)(w + 0x40);
        if (g1 <= lo || g1 >= hi || g2 <= lo || g2 >= hi || (uint64_t)fn <= lo || (uint64_t)fn >= hi) return "decoded address outside the image";
        if (!SmBytesAt(fn, "48 8B 01 85 D2 75 07 8B 80 ?? ?? ?? ?? C3 8B 80 ?? ?? ?? ?? C3")) return "getter bytes differ (game patch)";
        g_ws_g1 = g1; g_ws_g2 = g2; g_ws_idoff = *(const uint32_t*)(w + 0x34); g_ws_fn = (uint32_t (*)(uint64_t, uint32_t))fn;
        Log("STYLE METER: weapon slot getter %s -> +%llX (wrapper +%llX, G1 +%llX id +0x%X, G2 +%llX) (#127057)", key, (unsigned long long)((uint64_t)fn - B),
            (unsigned long long)((uint64_t)w - B), (unsigned long long)(g1 - B), g_ws_idoff, (unsigned long long)(g2 - B));
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return "fault while resolving"; }
}
static DWORD WINAPI SmWsThread(LPVOID p) {
    (void)p; const char* why = SmWsResolve();
    if (why) { Log("STYLE METER: weapon slot getter off: %s (#127057)", why); if (strncmp(why, "fault", 5)) PSkip_Off("Training", "STYLE METER weapon slot getter", "StyleMeter"); }  /* #163749 */
    InterlockedExchange(&g_ws_state, why ? 3 : 2); return 0;
}
static __attribute__((noinline)) int SmWeaponSlot(void) {  // -1 = unknown
    if (g_ws_state == 0 && InterlockedCompareExchange(&g_ws_state, 1, 0) == 0) { HANDLE t = CreateThread(0, 0, SmWsThread, 0, 0, 0); if (t) CloseHandle(t); else InterlockedExchange(&g_ws_state, 3); }
    if (g_ws_state != 2) return -1;
    __try {
        const uint64_t a = *(volatile uint64_t*)g_ws_g1; if (!a) return -1;
        const uint64_t b = *(volatile uint64_t*)a; if (!b) return -1;
        const uint32_t id = *(volatile uint32_t*)(b + g_ws_idoff);
        const uint64_t r = *(volatile uint64_t*)g_ws_g2; if (!r || !*(volatile uint64_t*)r) return -1;
        const uint32_t s = g_ws_fn(r, id);
        return s <= 8 ? (int)s : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// #126843 Samurai (0) / Ninja (1) style: chr +0xA95C (the byte Boss Rematch's FbStyleNow reads). A switch counts once the new value held
// 150 ms of game time (the byte is not the real style for a moment inside soul-core forms). Returns 1 on the tick a switch is confirmed.
static __attribute__((noinline)) int SmStyleSwitched(uint64_t actor, double t) {
    static int cur = -1, cand = -1; static double candT; static uint64_t pa;
    uint8_t v = 0xFF;
    if (actor) __try { v = *(volatile uint8_t*)(actor + (TrIsDlc2() ? 0xA96Cu : 0xA95Cu)); } __except (EXCEPTION_EXECUTE_HANDLER) { v = 0xFF; }
    if (!actor || v > 1 || actor != pa) { pa = actor; cur = v <= 1 ? v : -1; cand = -1; return 0; }
    if (cur < 0) { cur = v; return 0; }
    if (v == cur) { cand = -1; return 0; }
    if (cand != v) { cand = v; candT = t; return 0; }
    if (t - candT < 150.0) return 0;
    cur = v; cand = -1; return 1;
}
static DWORD WINAPI SmThread(LPVOID p);
static inline __attribute__((always_inline, nodebug)) void SmFeedRankLog(int r0, int a0, int r1, int a1, uint32_t nh, uint32_t nd, uint32_t nk, uint32_t nt, int fight, uint32_t act) {
    static int lines;
    if (lines++ < 400) Log("STYLE METER: rank %s%s -> %s%s (hits %u dodges %u ki %u damaged %u, fight %d, act %u)", sm_rank_name[r0], a0 ? "" : " (idle)",
        sm_rank_name[r1], a1 ? "" : " (idle)", nh, nd, nk, nt, fight, act);
}
static inline __attribute__((always_inline)) void SmFeedPulseClear(void) {
    for (int s = 0; s <= N3T_SLOTS; ++s) g_fp[s].pulse = g_fp[s].pulseUb = g_fp[s].pulseGrab = 0;
}
// FpTick, after FmFeed (FpLock held).
static void SmFeed(double gdt) {
    if (!g_cfg_sm) return;
    SmBrPull();
    ++g_sm_feedSeq;  // #169692 one pad snapshot per tick (SmPadSnap)
    if (!g_hpdmg_hooked) HpDmgHookInstall("style meter (#126502)");
    if (!g_sm_thread && InterlockedExchange(&g_sm_thread, 1) == 0) { HANDLE t = CreateThread(0, 0, SmThread, 0, 0, 0); if (t) CloseHandle(t); else Log("STYLE METER: draw thread failed (%lu)", GetLastError()); }
    double dt = gdt; if (dt < 0) dt = 0; if (dt > 150) dt = 150;
    const uint8_t* gs = GameState();
    if (((g_menu_frozen || g_dbg_frozen) && !g_fz_over) || (gs && gs[2])) dt = 0;  // same clock stops as the frame meter
    g_sm_clock += dt;
    const int pl = g_fp[FP_PL].valid;
    LONG hits = InterlockedExchange(&g_sm_hits, 0), taken = InterlockedExchange(&g_sm_taken, 0);
    const LONG plGuard = InterlockedExchange(&g_sm_plGuard, 0);  // human 2026-11-28 Block Counter!: guarded enemy hits (Ki damage, no HP below)
    // blocked hits (BlockPct) / Block Counter!: need the HP hook (a hit that took HP must be seen) and the Ki hook (the guarded hit's Ki damage)
    if ((g_smc.blockPct > 0 || g_cfg_bc) && g_hpdmg_hooked == 1 && g_pst_atk_ok && !g_pst_ki_hooked) PstKiHookInstall();
    SmBlkEv blkEv[4]; int blocked;
    AcquireSRWLockExclusive(&g_sm_blk_lock); blocked = SmBlkTake(&g_sm_blk, blkEv, 4); ReleaseSRWLockExclusive(&g_sm_blk_lock);
    if (g_smc.blockPct <= 0 || g_hpdmg_hooked != 1) blocked = 0;
    if (g_smc.blockPct > 0 && g_hpdmg_hooked == 1 && pl) SmBdWatch(g_fp[FP_PL].run.act);  // STYLE BLOCKDIAG (log only)
    if (g_hpdmg_hooked != 1 || !g_pst_atk_ok) {  // fallback: HP drops (boss slots = hits, player = damage; an ally's hit on the boss counts too)
        static uint64_t prevB[N3T_SLOTS], prevBa[N3T_SLOTS], prevP, prevPa;
        for (int s = 0; s < N3T_SLOTS; ++s) {
            uint64_t c = 0; const uint64_t a = g_fp[s].valid ? g_fp[s].a : 0;
            if (!a || !SmHpRead(a, &c)) { prevBa[s] = 0; continue; }
            if (a == prevBa[s] && c < prevB[s]) hits++;
            prevBa[s] = a; prevB[s] = c;
        }
        uint64_t c = 0; const uint64_t a = pl ? g_fp[FP_PL].a : 0;
        if (a && SmHpRead(a, &c)) { if (a == prevPa && c < prevP) taken++; prevPa = a; prevP = c; } else prevPa = 0;
    }
    int ifr = 0, ki = 0, kiPerf = 0;
    if (pl) {
        if (g_fm_pl_stamp == g_fp_frame) { ifr = g_fm_pl_ifr; ki = g_fm_pl_ki; kiPerf = g_fm_pl_kiperf; }  // the frame meter's player row already read them this tick
        else {
            static FmiState fs; float a = 0, b = 0, c = 0;
            ifr = (FmPlayerIfrBits(&fs) & FMF_NODMG) != 0;
            g_fm_ki_quiet = 1; ki = FmPlayerKiLanded(g_fp[FP_PL].a, &a, &b, &c); g_fm_ki_quiet = 0;
            // #127075 same perfect check as the player row (frame_meter_game.h): RB press edge inside the perfect window, this or last sample
            static int wasRB, prevPerfWin;
            const int open = FmPlayerKiOpen(g_fp[FP_PL].a), rb = FmPadRB(), r1Edge = rb && !wasRB;
            wasRB = rb;
            kiPerf = FmKiPressPerfect(open, r1Edge, c) || (r1Edge && prevPerfWin);
            prevPerfWin = open && FmKiPerfect(c);
            if (kiPerf) ki = 1;
        }
    }
    const uint32_t act = pl ? g_fp[FP_PL].run.act : SM_ACT_NONE;
    const uint64_t run = pl ? ((uint64_t)g_fp[FP_PL].run.f0 << 32 | act) : 0;
    if (g_cfg_sm_actlog && pl) {  // #126980: one line per action change, capped so a long session cannot flood the log
        static uint32_t lastAct = SM_ACT_NONE; static int n;
        if (act != lastAct && n < 5000) { ++n; Log("STYLE ACT: t %.0f act %u (was %u) enemy %d", g_sm_clock, act, lastAct, g_sm_enemy); }
        lastAct = act;
    }
    // #126821 startup of the current run = its first hit window (frame probe, player row); #126843 counter = i-frames inside an enemy
    // hit window during this same run. Both are per run, read from the frame meter's own signals (no move ids).
    const float startupF = pl && g_fp[FP_PL].run.hits > 0 && g_fp[FP_PL].run.hit[0] >= 0 ? (float)FpFrames60(g_fp[FP_PL].run.hit[0]) : -1.f;
    static uint64_t ctrRun; static int ctr; SM_FRESH() { ctrRun = 0; ctr = 0; }
    if (run != ctrRun) { ctrRun = run; ctr = 0; }
    if (pl && ifr && g_sm_enemy) ctr = 1;
    // #127065 one per throw (the gauge can drop twice ~10 ms apart) / #127075 only in Ninja mode (chr +0xA95C, same byte as the switch)
    static double ninT = -1e18; SM_FRESH() { ninT = -1e18; }
    int sstyle = -1;
    if (pl) { uint8_t v = 0xFF; __try { v = *(volatile uint8_t*)(g_fp[FP_PL].a + (TrIsDlc2() ? 0xA96Cu : 0xA95Cu)); } __except (EXCEPTION_EXECUTE_HANDLER) { v = 0xFF; } sstyle = v <= 1 ? v : -1; }
    const int nin = pl ? SmNinGate(&ninT, g_sm_clock, SmNinjutsuUsed(g_fp[FP_PL].a), sstyle) : 0;
    const int wslot = pl ? SmWeaponSlot() : -1;  // #127057
    int swapEv = 0;
    {   static int prevSlot = -1; static uint64_t pa; SM_FRESH() { prevSlot = -1; pa = 0; }
        const uint64_t a = pl ? g_fp[FP_PL].a : 0;
        if (wslot < 0 || a != pa) prevSlot = -1; else if (prevSlot >= 0 && wslot != prevSlot) swapEv = 1;
        if (wslot >= 0) prevSlot = wslot;
        pa = a;
    }
    static uint64_t rsRun; static double rsT; SM_FRESH() { rsRun = 0; rsT = 0; }  // game ms the current player move started (swap attack window)
    if (run != rsRun) { rsRun = run; rsT = g_sm_clock; }
    // #127213 guardian spirit skill: Spirit Force spent at the start of this move (SmGsStep), paid once when the move scores (SmGsPay)
    static SmGsMove gsm; static int gsInit; static uint64_t gsPtsRun; static float gsPts; SM_FRESH() { memset(&gsm, 0, sizeof gsm); gsInit = 0; gsPtsRun = 0; gsPts = 0.f; }
    if (!gsInit) { gsInit = 1; SmGsReset(&gsm); }
    float sfMax = 0.f; const float sfPrev = gsm.prev, sfCur = pl ? SmSpiritForce(g_fp[FP_PL].a, &sfMax) : -1.f;
    int gsMark = pl ? SmGsStep(&gsm, g_sm_clock, run, sfCur, g_smc.gsMs) : 0;
    if (!pl) SmGsReset(&gsm);
    if (run != gsPtsRun) { gsPtsRun = run; gsPts = 0.f; }
    static SmSummon gsum; static int gsumInit; SM_FRESH() { memset(&gsum, 0, sizeof gsum); gsumInit = 0; }
    if (!gsumInit) { gsumInit = 1; SmSummonReset(&gsum); }
    // #127295 martial art: the move's action row carries the game's skill word (SmSkillWord) and it is not a guardian spirit / ninjutsu move
    static SmMaMove mam; static uint64_t ninRun; static int ninMove; SM_FRESH() { memset(&mam, 0, sizeof mam); ninRun = 0; ninMove = 0; }
    if (run != ninRun) { ninRun = run; ninMove = 0; }
    if (nin) ninMove = 1;
    uint32_t skw = 0xFFFFFFFFu; const int skill = pl ? SmSkillWord(g_fp[FP_PL].ctrl, act, &skw) : -1;
    if (pl) SmGsRow(&gsm, skill);
    // any guardian spirit spend on a skill row (or an unreadable one): its spirit's own hits may follow. human 2026-12-15: a spend during a
    // plain move (gauge fell for another reason) opens no window; a new window forgets the last one's attacker
    static uint32_t gsNoRow; int gsNoRowNow = 0; SM_FRESH() { gsNoRow = 0; }
    if (gsMark && gsm.row == 0) { gsNoRow++; gsNoRowNow = 1; gsm.gs = 0; gsm.paid = 1; gsMark = 0; }  // not a guardian spirit move at all
    else if (gsMark) { SmSummonOpen(&gsum, g_sm_clock, run, act); InterlockedExchange64(&g_sm_allyLock, 0); }
    const LONG allyHits = InterlockedExchange(&g_sm_allyHits, 0), allyMask = InterlockedExchange(&g_sr_allyMask, 0);
    const int summonLive = SmSummonLive(&gsum, &g_smc, g_sm_clock);
    InterlockedExchange(&g_sm_allyOpen, summonLive);
    // human 2026-11-26: Flux 1 / Flux 2 (Ki pulse + switch to another stance): the game's flux row (skill word FluxSkill)
    static SmFluxDet fluxd; static int fluxInit; SM_FRESH() { memset(&fluxd, 0, sizeof fluxd); fluxInit = 0; } if (!fluxInit) { fluxInit = 1; SmFluxReset(&fluxd); }
    const int fluxDone = SmFluxStep(&fluxd, pl ? run : 0, skill < 0 ? -1 : skill > 0 && skw == g_cfg_flux_skill);
    
    const int maMark = pl ? SmMaStep(&mam, run, skill, gsm.gs || ninMove) : 0;
    // multi-segment martial arts (Infinite Retribution 25351 -> 25352 -> 25353): back-to-back runs of one skill word are one use for the
    // multi-hit cap / loop penalty (style_meter.h SmChainStep); variety, startup and the counter bonus stay per run
    static SmChain useCh; static int useChInit; SM_FRESH() { memset(&useCh, 0, sizeof useCh); useChInit = 0; }
    if (!useChInit) { useChInit = 1; SmChainReset(&useCh); }
    const uint64_t useKey = SmChainStep(&useCh, pl ? run : 0, act, skill, skw);
    // human 2026-11-26: crouch (TMTM) cancel: a Summoning Seal throw cut off by a crouch within a few frames (style_tmtm.h)
    static SmTmtm tmtm; static int tmtmInit; SM_FRESH() { memset(&tmtm, 0, sizeof tmtm); tmtmInit = 0; } if (!tmtmInit) { tmtmInit = 1; SmTmtmReset(&tmtm); }
    const int crouchCancel = SmTmtmStep(&tmtm, &g_tmc, g_sm_clock, pl ? act : 0, pl && g_fp[FP_PL].run.hits > 0);
    if (crouchCancel) { static int ccl; if (ccl++ < 2000) Log("STYLE CROUCH CANCEL: seal throw cut off by crouch act %u (%u so far)", (unsigned)act, tmtm.n); }
    // human 2026-11-26: slow move = the use's first landed hit came SlowMoveMs or more after the use started (its first run's start, so a
    // charge / wind-up segment of a chained martial art counts). General rule, no move ids. Acts that opened a hit window are learned as
    // attacks (SmAtkSet), so a later use is known as an attack during its wind-up (before its window opens).
    static SmSlow slw; static SmAtkSet atkSet; static int slwInit; SM_FRESH() { memset(&slw, 0, sizeof slw); slwInit = 0; }  // atkSet = learned attack acts (knowledge, kept)
    if (!slwInit) { slwInit = 1; SmSlowReset(&slw); }
    if (pl) { SmSlowUse(&slw, useKey, g_fp[FP_PL].run.t0); if (g_fp[FP_PL].run.hits > 0) SmAtkLearn(&atkSet, act); } else SmSlowReset(&slw);
    if (!pl) SmMaReset(&mam);
    const LONG soul = InterlockedExchange(&g_soul_uses, 0);  // #126913 soul core uses (PstPlayerSoul: inventory drop in the seal throw / form start)
    // human: Displacement! inputs (style_displace.h): player and boss positions (actor+0x110 x / z floats, cm), the boss whose hit window is
    // open (nearest one if several; else the nearest boss slot, for the bearing at the use start), eligible = a skill row that is not the
    // deflect / a guardian spirit spend, or a DisplaceActs id.
    // slowCm: the nearest boss slot's distance (slow-move drain pause), -1 = unknown
    // nbPos / nbY: that nearest boss's position (Gap Closer: the player's own approach) and feet height (actor+0x114, BossHighPauseCm)
    float dpPl[2] = {0.f, 0.f}, dpBoss[2] = {0.f, 0.f}; int dpPlOk = 0, dpBossOk = 0, dpSlot = -1; float dpBest = 1e30f, slowCm = -1.f;
    float nbPos[2] = {0.f, 0.f}, nbY = 0.f; int nbYOk = 0;
    if (pl && (g_dpc.on || g_jc.on || g_gc.on || g_smc.slowMs > 0 || g_smc.farPct < 100 || g_cfg_high_cm > 0)) {
        __try { dpPl[0] = *(volatile float*)(g_fp[FP_PL].a + 0x110); dpPl[1] = *(volatile float*)(g_fp[FP_PL].a + 0x118); dpPlOk = dpPl[0] == dpPl[0] && dpPl[1] == dpPl[1]; } __except (EXCEPTION_EXECUTE_HANDLER) { dpPlOk = 0; }
        const LONG em = g_sm_enemyMask;
        for (int s = 0; s < N3T_SLOTS && dpPlOk; ++s) {
            if (!g_fp[s].valid || !g_fp[s].a) continue;
            float b[2]; int ok = 0;
            __try { b[0] = *(volatile float*)(g_fp[s].a + 0x110); b[1] = *(volatile float*)(g_fp[s].a + 0x118); ok = b[0] == b[0] && b[1] == b[1]; } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
            if (!ok) continue;
            { const float d = SmDispDist(dpPl, b);
              if (slowCm < 0.f || d < slowCm) { slowCm = d; nbPos[0] = b[0]; nbPos[1] = b[1];
                  __try { nbY = *(volatile float*)(g_fp[s].a + 0x114); nbYOk = nbY == nbY && nbY > -1e7f && nbY < 1e7f; } __except (EXCEPTION_EXECUTE_HANDLER) { nbYOk = 0; } } }
            const float k = SmDispDist(dpPl, b) + (s < 32 && ((em >> s) & 1) ? 0.f : 1e6f);  // a slot that is attacking first
            if (k < dpBest) { dpBest = k; dpSlot = s; dpBoss[0] = b[0]; dpBoss[1] = b[1]; dpBossOk = 1; }
        }
    }
    if (g_cfg_sm_movelog && pl) {  // #127003 one STYLE MOVE line per player move (hit or miss) when it ends; ids are logged, not interpreted
        static uint64_t mrun; static SmMoveRec mr; static double mt0, soulT = -1e18; static int mon, mlines; SM_FRESH() { mrun = 0; memset(&mr, 0, sizeof mr); mt0 = 0; soulT = -1e18; mon = 0; }
        if (soul > 0) soulT = g_sm_clock;
        if (mon) { mr.landed += (int)hits; if (nin) mr.nin = 1; }
        if (run != mrun) {
            if (mon && mlines < 20000) { ++mlines; if (g_sm_swapRun == mrun) mr.swapped = 1; if (g_sm_maRun == mrun) mr.ma = 1; mr.ms = g_sm_clock - mt0; char b[512]; SmMoveFmt(b, sizeof b, &mr); Log("STYLE MOVE: t %.0f %s", mt0, b); }
            mrun = run; mt0 = g_sm_clock; mon = act != SM_ACT_NONE && act != 0;
            memset(&mr, 0, sizeof mr); mr.act = act; mr.startupF = -1.f; mr.enemy = g_sm_enemy;
            uint8_t v = 0xFF; __try { v = *(volatile uint8_t*)(g_fp[FP_PL].a + (TrIsDlc2() ? 0xA96Cu : 0xA95Cu)); } __except (EXCEPTION_EXECUTE_HANDLER) { v = 0xFF; }
            mr.style = v <= 1 ? v : -1; mr.slot = wslot;
            mr.posOk = dpPlOk && dpBossOk; if (mr.posOk) { mr.p0[0] = dpPl[0]; mr.p0[1] = dpPl[1]; mr.b0[0] = dpBoss[0]; mr.b0[1] = dpBoss[1]; mr.dist0 = SmDispDist(dpPl, dpBoss); }
            mr.sf0 = sfPrev; mr.sfMin = sfCur; mr.sfMax = sfMax;  // #127213 gauge just before the move / at its start
            SmPadNow(&mr.btn, &mr.lt, &mr.rt);
            const unsigned ft = g_sm_br_tick;
            mr.soulForm = g_sm_clock - soulT <= SM_MOVE_SOUL_MS || (ft && GetTickCount() - ft <= SM_MOVE_SOUL_MS);
        }
        if (mon) { if (g_fp[FP_PL].run.hits > mr.windows) mr.windows = g_fp[FP_PL].run.hits; if (g_fp[FP_PL].run.great) mr.great = 1;
                   if (startupF >= 0.f && mr.startupF < 0.f) mr.startupF = startupF;
                   if (sfCur >= 0.f) { if (mr.sfMin < 0.f || sfCur < mr.sfMin) mr.sfMin = sfCur; if (sfMax > mr.sfMax) mr.sfMax = sfMax; }
                   if (gsMark) mr.gs = 1;
                   if (mr.posOk && dpPlOk && dpBossOk) { const float m = SmDispDist(mr.p0, dpPl); if (m > mr.moved) mr.moved = m; mr.turn = SmDispTurn(mr.p0, mr.b0, dpPl, dpBoss); mr.dist1 = SmDispDist(dpPl, dpBoss); }
                   if (skill >= 0 && !mr.skillRd) { mr.skillRd = 1; mr.skill = skw; } }
    }
    const int sty = pl ? SmStyleSwitched(g_fp[FP_PL].a, g_sm_clock) : 0;
    const int fight = g_pst_live != 0;
    // Dodge / Deflect / Counter. Deflect: the move's action-row skill word (SmSkillWord) is in DeflectSkill (the universal Samurai deflect;
    // the deflect-guard bytes ctrl+0xEA7 / +0xEA8 of the outside model #37168 never came up live, so they are only logged). Other skill
    // move (counter): any other skill word, or this move spent Spirit Force (guardian spirit) / a ninjutsu gauge. Every clean avoid also logs the guard bytes seen in its window and how far the player moved
    // (actor+0x110 position), so a short live session can confirm the signal or replace it.
    uint8_t avNow = 0;  // bit 0 ea5 auto-guard, 1 ea7, 2 ea8 (deflect guard), 3 eaa
    if (pl && g_fp[FP_PL].ctrl) { const uint64_t c = g_fp[FP_PL].ctrl; const uint32_t cd = TrIsDlc2() ? 4u : 0u;
        __try { avNow = (uint8_t)((*(volatile uint8_t*)(c + 0xEA5u + cd) ? 1 : 0) | (*(volatile uint8_t*)(c + 0xEA7u + cd) ? 2 : 0) | (*(volatile uint8_t*)(c + 0xEA8u + cd) ? 4 : 0) | (*(volatile uint8_t*)(c + 0xEAAu + cd) ? 8 : 0)); }
        __except (EXCEPTION_EXECUTE_HANDLER) { avNow = 0; } }
    int deflectNow = 0;
    if (pl && skill > 0) for (int i = 0; i < g_sm_ndefl; ++i) if ((skw & 0xFFFFu) == g_sm_defl[i]) deflectNow = 1;
    const int skillNow = pl && !deflectNow && (skill > 0 || gsm.gs || ninMove);
    static uint64_t ctrPaidRun; SM_FRESH() { ctrPaidRun = 0; }  // the move that already counted as a counter (hit counter or avoid counter: one per move)
    static int avIn; static uint8_t avFl; static float avP0[3], avMove; static int avHave; SM_FRESH() { avIn = 0; avFl = 0; memset(avP0, 0, sizeof avP0); avMove = 0.f; avHave = 0; }
    {   float p3[3]; int hp = 0;
        if (pl) __try { for (int k = 0; k < 3; ++k) p3[k] = *(volatile float*)(g_fp[FP_PL].a + 0x110 + 4 * k); hp = 1; } __except (EXCEPTION_EXECUTE_HANDLER) { hp = 0; }
        if (g_sm_enemy && !avIn) { avIn = 1; avFl = 0; avMove = 0.f; avHave = hp; if (hp) memcpy(avP0, p3, sizeof avP0); }
        if (avIn || g_sm.dodge.inWin) { avFl |= avNow;
            if (hp && avHave) { const float dx = p3[0] - avP0[0], dy = p3[1] - avP0[1], dz = p3[2] - avP0[2]; const float d = sqrtf(dx * dx + dy * dy + dz * dz); if (d > avMove) avMove = d; } }
    }
    const int dpElig = pl && ((skill > 0 && !deflectNow && !gsm.gs) || SmDispListed(&g_dpc, act));
    // human 2026-11-25: zero-Ki loop exception. A human boss (automatic binding: a composed CP_HUMAN_* boss, FmHumanBoss, the same test
    // as the frame meter's negative-Ki row) at Ki <= 0 (or a negative pool) makes looping free at any rank, and LoopFreeKiMs after (the
    // hit that lands as its Ki comes back is still part of the loop).
    { static double lpFreeT = -1e18; static int lpFreeWas; SM_FRESH() { lpFreeT = -1e18; }  // lpFreeWas follows g_sm.lpFree (SmReset clears it; the change is logged)
      if (g_cfg_sm_lpfree) for (int s = 0; s < N3T_SLOTS; ++s) {
          if (!g_fp[s].valid || !g_fp[s].a || !FmHumanBoss(g_fp[s].a, g_fp[s].chr)) continue;
          float kc = 0.f, km = 0.f, k2 = 0.f; int kd = 0;
          if (NkmRead(g_fp[s].a, &kc, &km, &k2, &kd) && !kd && ((NkmSane(kc) && kc <= 0.5f) || NkmNeg(kc, k2, 0) < 0.f)) lpFreeT = g_sm_clock;
      }
      g_sm.lpFree = g_cfg_sm_lpfree && g_sm_clock - lpFreeT <= (double)g_cfg_sm_lpfreems;
      if (g_sm.lpFree != lpFreeWas) { lpFreeWas = g_sm.lpFree; Log("STYLE LOOP: zero-Ki loop on a human boss %s (looping is %s)", g_sm.lpFree ? "started" : "ended", g_sm.lpFree ? "free at any rank" : "back to the rank rule"); } }
    // Result card. srSlotA / srSlotT: the actor of each boss slot and the wall ms it was first seen there (kept after the slot clears), so
    // a boss hit in the end wait can be told apart: next form (seen as the fight went down) or the next boss of a gauntlet (SrBossHitEx).
    uint64_t srHit[SR_BOSSES], srLethal[SR_BOSSES], srTag[SR_BOSSES] = {0}; uint32_t srChr[SR_BOSSES] = {0}; double srSeen[SR_BOSSES]; int nSrHit = 0, nSrLethal = 0;
    static uint64_t srSlotA[N3T_SLOTS]; static double srSlotT[N3T_SLOTS]; SM_FRESH() { memset(srSlotA, 0, sizeof srSlotA); memset(srSlotT, 0, sizeof srSlotT); }
    const double srWall = SmWallMs();
    SrHudTick(srWall);  // Picture Scroll bosses (HUD bar, no boss slot)
    for (int s = 0; s < N3T_SLOTS; ++s) if (g_slot_act[s] && g_slot_act[s] != srSlotA[s]) { srSlotA[s] = g_slot_act[s]; srSlotT[s] = srWall; }
    const LONG bbPl = InterlockedExchange(&g_sr_hitMask, 0), bbAl = summonLive ? allyMask : 0;  // human: Burst Break, per boss slot
    {   const LONG m = bbPl | bbAl, lm = InterlockedExchange(&g_sr_lethalMask, 0);
        if (SmCardOn() && m) for (int s = 0; s < N3T_SLOTS && s < 32 && nSrHit < SR_BOSSES; ++s) if (m & (LONG)(1u << s)) {
            uint64_t a = BvActor(s);
            if (!a) a = (uint64_t)g_sr_hitAct[s];  // the slot cleared since the hit (the hit killed it): still that boss's hit
            if (!a) continue;
            srHit[nSrHit] = a; srChr[nSrHit] = g_slot_act[s] == a ? g_slot_chr[s] : 0; srSeen[nSrHit] = srSlotA[s] == a ? srSlotT[s] : srWall; nSrHit++;  // human 2026-11-26: chr = its name / best scores
            if ((lm & (LONG)(1u << s)) && nSrLethal < SR_BOSSES) srLethal[nSrLethal++] = a;
        }
        if (SmCardOn() && m) for (int k = 0; k < SR_HUD && nSrHit < SR_BOSSES; ++k) {  // HUD-only bosses: tagged, first seen = when that identity got the bar
            const int b = SR_HUD_BIT + k; if (!(m & (LONG)(1u << b))) continue;
            const uint64_t a = (uint64_t)g_sr_hitAct[b]; if (!a) continue;
            const int e = SrHudFind(&g_sr_hud, a);
            srHit[nSrHit] = a; srTag[nSrHit] = e >= 0 ? g_sr_hud.e[e].tag : 0; srSeen[nSrHit] = e >= 0 ? g_sr_hud.e[e].seen : srWall; nSrHit++;
            if ((lm & (LONG)(1u << b)) && nSrLethal < SR_BOSSES) srLethal[nSrLethal++] = a;
        }
        if (!SmCardOn() && g_sr.on) SrReset(&g_sr);
    }
    // human: Burst Break inputs per boss slot (row reads outside the lock); stepped under it once this tick's hit points are known
    static SmBurst bbs[N3T_SLOTS]; static int bbInit;
    if (!bbInit) { bbInit = 1; for (int s = 0; s < N3T_SLOTS; ++s) SmBurstReset(&bbs[s]); }
    int bbRow[N3T_SLOTS]; uint16_t bbFl[N3T_SLOTS]; uint32_t bbNext[N3T_SLOTS];
    const int bbSkill = pl && (skill > 0 || gsm.gs || ninMove);  // the player's move is a skill / guardian spirit / ninjutsu move
    for (int s = 0; s < N3T_SLOTS; ++s) { bbFl[s] = 0; bbNext[s] = SM_ACT_NONE; bbRow[s] = g_fp[s].valid ? SmBurstRow(g_fp[s].ctrl, g_fp[s].run.act, &bbFl[s], &bbNext[s]) : -1; }
    const int srWas = g_sr.on;
    // human: move variety is per run: a death (edge) or a load / no player character starts a new one (a boss fight start too, below)
    int varReset = 0;
    int plDeadNow = 0;  // human 2026-11-26: also gates dodges (no "Dodge!" in a death animation)
    {   static int varDead;
        const uint64_t me = PlayerChar(); const uint8_t* lg = GameState(); int d = 0;
        if (me && !(lg && lg[2])) { uint64_t c = 1, mx = 0; ActorDeadNow(me, &d, &c, &mx); }
        plDeadNow = d;
        if (g_sm.varN > 0) {
            if (!me || (lg && lg[2])) varReset = 1;
            if (d && !varDead) varReset = 1;
        }
        varDead = d;
    }
    int freshRound = 0;  // user 2026-12-22: Training [Summon] FreshRound: a round reset (lost round / retry) = a fresh fight for the meter
    { static LONG frSeen; if (N3FreshRoundEdge(&frSeen)) freshRound = 1; }
    SrResult srRes[2]; int srDone = 0;  // [0] a gauntlet split this tick, then the fight's own end (a newer card replaces the older one)
    AcquireSRWLockExclusive(&g_sm_lock);
    if (freshRound) {  // score, rank, combo, variety / defense / Displacement x3 run counters (all in SmState), the fight's result card, Burst Break inputs
        Log("STYLE METER: fresh round (Training round reset, FreshRound 1): meter %s %.0f pts, result card %s -> reset", sm_rank_name[g_sm.rank], g_sm.pts, g_sr.on ? "running (dropped)" : "idle");
        SmReset(&g_sm); SrReset(&g_sr); for (int s2 = 0; s2 < N3T_SLOTS; ++s2) { memset(&bbs[s2], 0, sizeof bbs[s2]); SmBurstReset(&bbs[s2]); }
        SmFreshGlobals();  // user 2026-12-23: jump / gap / juggle / dodge-near trackers, block queue, pop-ups, hit masks (as at game start)
        InterlockedIncrement(&g_sm_fresh_gen);  // every SM_FRESH() block of this tick resets its own state (blocks above this line: next tick)
    }
    for (int i = 0; i < nSrHit; ++i) {
        if (SrBossHitTag(&g_sr, &g_sm, srHit[i], srTag[i], srSeen[i], SR_FORM_MS) == 1) {  // the next boss: this fight's card now, a fresh fight from this hit
            Log("STYLE RESULT: next boss %p hit %.1f s after the fight went down (first seen %+.1f s from it, a next form is seen within %.1f s): card now, new fight",
                (void*)srHit[i], (srWall - g_sr.endWall) / 1000.0, (srSeen[i] - g_sr.endWall) / 1000.0, SR_FORM_MS / 1000.0);
            if (srDone < 2) { srRes[srDone] = SrFinishMid(&g_sr, &g_sm, g_cfg_sr_hold, g_cfg_sr_hold_mid, g_cfg_sr_hold_sss, g_cfg_sr_hitpen); SrSopFill(&srRes[srDone++]); }
            SrReset(&g_sr); SrBossHitTag(&g_sr, &g_sm, srHit[i], srTag[i], srSeen[i], SR_FORM_MS); varReset = 2;
            Log("STYLE RESULT: fight started (next boss of a gauntlet, meter %s%s)", sm_rank_name[g_sm.rank], g_sm.active ? "" : " idle");
            SrSopStart("next boss of a gauntlet");
        }
        SrBossChr(&g_sr, srHit[i], srChr[i]);
    }
    if (!srWas && g_sr.on) varReset = 2;  // a boss fight started with this tick's hit: the run starts here (before the hit is scored)
    if (varReset && g_sm.varN > 0) { Log("STYLE VARIETY: new run (%s), %d distinct moves, %u milestones so far", varReset == 2 ? "boss fight start" : "death / load", g_sm.varN, g_sm.varBonuses); SmVarietyReset(&g_sm); }
    if (varReset && g_sm.defHas) SmDefReset(&g_sm);  // human 2026-11-28: defensive variety restarts with the run too
    if (varReset && (g_sm.dispLanded || g_sm.dispStreaks)) { Log("STYLE DISPLACE: new run, x3 streak count reset (%u landed, %u streaks)", g_sm.dispLanded, g_sm.dispStreaks); SmDispRunReset(&g_sm); }  // 2026-12-12: the x3 streak bonus is per run too
    {   // human 2026-12-07: Arts Proficiency (ap_info_game.h): a boss fight start is a new run; the chain multiplier + the card's AP rows
        if (varReset == 2) ApNewRun("boss fight start");
        if (freshRound) ApNewRun("round reset");
        static int apWas; SM_FRESH() { apWas = 0; }
        const int ap = ApPctNow();
        if (ap > apWas && ap > 0) {
            snprintf(g_sm_apLbl, sizeof g_sm_apLbl, "Arts Proficiency x%.3f", 1.0 + ap / 1000.0); g_sm_apNote = 1;  // human 2026-12-07: show the multiplier like Variety / Defense Versatility
            static int apl; if (apl++ < 4000) Log("STYLE AP: chain %.1f s -> points x%.3f while it lasts (+%.0f from AP so far)", g_ap.chainMs / 1000.0, 1.0 + ap / 1000.0, g_sm.apPts);
        } else if (ap < apWas) { static int apl2; if (apl2++ < 4000) Log("STYLE AP: chain over -> points x1 (+%.0f from AP so far)", g_sm.apPts); }
        apWas = ap;
        g_sm.apPct10 = ap;
        g_sm.apLongestMs = (uint32_t)(g_ap.longestMs + 0.5); g_sm.apTotalMs = (uint32_t)(g_ap.totalMs + 0.5);
    }
    const uint32_t vb0 = g_sm.varBonuses; const float vp0 = g_sm.varPts; const int vers0 = SmVersPct(&g_sm, &g_smc);
    SmKeepD(&g_sm, g_sr.on && !g_sr.ending);  // human 2026-11-26: D is the floor during a boss fight (not unranked)
    const int r0 = g_sm.rank, a0 = g_sm.active;
    const int deflFresh = deflectNow && pl && g_fp_gms - g_fp[FP_PL].run.t0 <= SM_DEFL_CLOSE_MS;  // human 2026-12-01: projectile deflect on the closing frame
    int avoid = SmDodgeStepDf(&g_sm.dodge, g_sm_enemy, ifr, taken > 0, deflectNow, skillNow, deflFresh);  // may be taken by a burst counter below
    {   // human 2026-11-29: which player moves showed i-frames in each boss hit window (a Counter! needs them during the skill move itself)
        static int wOn, wN; static uint32_t wAct[6]; static int wSk[6]; SM_FRESH() { wOn = wN = 0; memset(wAct, 0, sizeof wAct); memset(wSk, 0, sizeof wSk); }
        if (g_sm_enemy) {
            if (!wOn) { wOn = 1; wN = 0; }
            if (pl && ifr) { int k = 0; for (; k < wN; ++k) if (wAct[k] == act) break; if (k == wN && wN < 6) { wAct[wN] = act; wSk[wN] = skillNow ? 1 : deflectNow ? 2 : 0; ++wN; } }
        } else if (wOn) {
            wOn = 0; static int wl;
            if ((avoid || wN) && wl < 4000) { ++wl; char b[160]; int k = 0; b[0] = 0;
                for (int i = 0; i < wN; ++i) k += snprintf(b + k, sizeof b - k, "%s%u%s", i ? ", " : "", (unsigned)wAct[i], wSk[i] == 1 ? " (skill)" : wSk[i] == 2 ? " (deflect)" : "");
                Log("STYLE AVOID: boss window closed, %s; i-frames seen during: %s%s", avoid == SM_AV_COUNTER ? "Counter!" : avoid == SM_AV_DEFLECT ? "Deflect!" : avoid == SM_AV_DODGE ? "Dodge!" : "no avoid", wN ? b : "none",
                    g_sm.dodge.closeDefl ? " (deflect met the hitbox on its last frame: a projectile)" : ""); }
        }
    }
    static double avHurtT = -1e18; SM_FRESH() { avHurtT = -1e18; } if (taken > 0) avHurtT = g_sm_clock;
    {   static SmHurtChain hch; static int hchInit; SM_FRESH() { memset(&hch, 0, sizeof hch); hchInit = 0; } if (!hchInit) { hchInit = 1; SmHurtReset(&hch); }
        if (SmHurtStep(&hch, g_sm_clock, pl ? run : 0, taken > 0)) avHurtT = g_sm_clock;  // human 2026-11-26: the whole knockdown + get-up
    }
    { const int av0 = avoid; avoid = SmDodgeHurtGate(avoid, g_sm_clock, avHurtT);  // knockdown / get-up i-frames are not a dodge
      if (av0 && !avoid) Log("STYLE DODGE: not paid, %.0f ms after the player's hurt / knockdown / get-up (i-frames), act %u", g_sm_clock - avHurtT, (unsigned)act); }
    if (avoid && plDeadNow) { Log("STYLE DODGE: not paid, the player is dead (act %u)", (unsigned)act); avoid = 0; }  // human 2026-11-26
    // human 2026-11-28: jumps (style_jump.h). Feet height = actor+0x114; nearest boss = slowCm (horizontal, the near / far rule).
    // human 2026-12-04: the three dodges, from the game's own dodge marker on the player's action row (SmDodgeRow; found with the user over
    // blind count tests, both styles, several weapons, deaths / reloads): R+0x02 bit 0x20 and R+0xF8 bit 0x10 = a dodge move (any weapon /
    // stance, the mid-stance follow-up too), R+0x02 bit 0x02 as well = the Evade the game switches a Ninja dodge into right before a hit.
    //   Perfect Evade!     an Evade move from DodgeLeadMs before the boss attack to its end, i-frames, no damage
    //   I-Frame Dodge!     Samurai: a dodge move had i-frames inside the attack, a boss within DodgeIFrameNearCm (150), no damage
    //   Last-Second Dodge! either style: a dodge move from DodgeLeadMs before the attack, left the spot (DodgeStepCm), a boss that near, no
    //                      damage / guard, and neither of the two above (a plain Ninja dodge, i-frames or not, is judged here)
    // i-frames from any other non-skill move are not a dodge (skill moves stay Counter!, the deflect Deflect!). Each kind has its own
    // repetition sequence (SmOnDodge / SmOnLastSecDodge / SmOnPerfectEvade).
    static int g_evadeNow, g_stepDodgeNow; g_evadeNow = 0; g_stepDodgeNow = 0;
    {   static int dnGuard, wOpen, winDodgeIfr; static double winOpenT, lastDodgeT = -1e18, lastEvadeT = -1e18; static uint32_t winDodgeAct, lastDodgeAct, winIfrAct;
        SM_FRESH() { dnGuard = wOpen = winDodgeIfr = 0; winOpenT = 0; lastDodgeT = lastEvadeT = -1e18; winDodgeAct = lastDodgeAct = winIfrAct = 0; }
        int dEv = 0; const int dMove = pl ? SmDodgeRow(g_fp[FP_PL].ctrl, act, &dEv) : 0;
        if (dMove) { lastDodgeT = g_sm_clock; lastDodgeAct = (uint32_t)act; if (dEv) lastEvadeT = g_sm_clock; }
        if (g_sm_enemy) {
            if (!wOpen) { wOpen = 1; winOpenT = g_sm_clock; winDodgeIfr = 0; dnGuard = 0; winDodgeAct = winIfrAct = 0; }
            if (pl && ifr) { if (!winIfrAct) winIfrAct = (uint32_t)act; if (dMove) { winDodgeIfr = 1; winDodgeAct = (uint32_t)act; } }
            if (plGuard > 0) dnGuard = 1;
        }
        SmDnOut dno; SmDnStep(&g_dn, &g_dnc, g_sm_clock, g_sm_enemy, pl && dpPlOk, dpPl[0], dpPl[1], pl ? slowCm : -1.f, &dno);
        if (dno.closed) {
            wOpen = 0;
            const double lead = winOpenT - (double)g_dnc.leadMs;
            const int evade = lastEvadeT >= lead, dodged = lastDodgeT >= lead;
            uint8_t sb = 0xFF; if (pl) __try { sb = *(volatile uint8_t*)(g_fp[FP_PL].a + (TrIsDlc2() ? 0xA96Cu : 0xA95Cu)); } __except (EXCEPTION_EXECUTE_HANDLER) { sb = 0xFF; }
            const int samurai = sb == 0;
            static int dnl;
            if (avoid == SM_AV_DODGE && evade) {
                avoid = SM_AV_COUNTER; g_evadeNow = 1;
                if (dnl++ < 4000) Log("STYLE EVADE: Perfect Evade! (the game's Evade move, last dodge act %u), now act %u", (unsigned)lastDodgeAct, (unsigned)act);
            } else if (avoid == SM_AV_DODGE && samurai && winDodgeIfr) {
                if (!dno.ifrNear) { avoid = SM_AV_NONE; if (dnl++ < 4000) Log("STYLE DODGE: I-Frame Dodge! not paid: nearest boss %.0f cm during the attack (DodgeIFrameNearCm %d), dodge act %u", dno.minD, g_dnc.ifrNearCm, (unsigned)winDodgeAct); }
                else if (dnl++ < 4000) Log("STYLE DODGE: I-Frame Dodge! (Samurai dodge act %u had i-frames in the attack, nearest boss %.0f cm)", (unsigned)winDodgeAct, dno.minD);
            } else if (avoid == SM_AV_DODGE) {  // i-frames, but not a Samurai dodge's: a plain Ninja dodge (Last-Second rule below) or another move
                avoid = SM_AV_NONE;
                if (!winDodgeIfr && dnl++ < 4000) Log("STYLE DODGE: i-frames from act %u in the attack, not a dodge move: no dodge", (unsigned)winIfrAct);
            }
            if (avoid == SM_AV_NONE && !g_evadeNow && dodged && !g_sm.dodge.hit && !dnGuard && dno.isNear && dno.stepped
                && g_sm_clock - avHurtT >= (double)SM_DODGE_HURT_MS && !plDeadNow) {
                avoid = SM_AV_DODGE; g_stepDodgeNow = 1;
                if (dnl++ < 4000) Log("STYLE DODGE: Last-Second Dodge! (%s dodge act %u%s): moved %.0f cm from the spot %d ms before the attack, nearest boss %.0f cm",
                    samurai ? "Samurai" : "Ninja", (unsigned)lastDodgeAct, winDodgeIfr ? ", had i-frames" : "", dno.step, g_dnc.leadMs, dno.minD);
            } else if (avoid == SM_AV_NONE && dodged && !g_sm.dodge.hit && dnl < 4000) {
                ++dnl; Log("STYLE DODGE: dodge act %u near the attack, no Last-Second Dodge! (moved %.0f cm, need %d; nearest boss %.0f cm, need %d%s)",
                    (unsigned)lastDodgeAct, dno.step, g_dnc.stepCm, dno.minD, g_dnc.nearCm, dnGuard ? "; guarded" : "");
            }
            dnGuard = 0;
        }
    }
    const int avoidRaw = avoid;  // this window's i-frame avoid before the burst counter / displacement take it
    SmJumpOut jo; {
        float fy = 0.f; int fyOk = 0;
        if (pl) __try { fy = *(volatile float*)(g_fp[FP_PL].a + 0x114); fyOk = fy == fy && fy > -1e7f && fy < 1e7f; } __except (EXCEPTION_EXECUTE_HANDLER) { fyOk = 0; }
        const int hurtNow = g_sm_clock - avHurtT < (double)SM_DODGE_HURT_MS;
        uint32_t jumpAct = 0; for (int i = 0; pl && i < g_cfg_jump_n; ++i) if (act == g_cfg_jump_acts[i]) jumpAct = act ? (uint32_t)act : 1u;  // human 2026-11-29: JumpActs
        int jumpAgain = 0; for (int i = 0; jumpAct && i < g_cfg_jump_again_n; ++i) if (act == g_cfg_jump_again[i]) jumpAgain = 1;              // ... JumpAgainActs (second jump)
        SmJumpStepEx(&g_jmp, &g_jc, g_sm_clock, dt, fyOk, fy, slowCm, hurtNow, plDeadNow, g_sm_enemy, taken > 0, pl ? useKey : 0, jumpAct, jumpAgain, &jo);
        { static uint32_t pja; static int jal; if (jumpAgain && jumpAct != pja && g_jmp.air && jal < 2000) { ++jal; Log("STYLE JUMP: second jump act %u, nearest boss %.0f cm%s", (unsigned)act, slowCm, jo.hold ? ", drain paused" : ""); } pja = jumpAct; }
        static int jl;
        if (jo.takeoff && jl < 4000) { ++jl; Log("STYLE JUMP: takeoff act %u, nearest boss %.0f cm%s%s", (unsigned)act, slowCm, g_jmp.hurtAir ? " (hurt: knocked up, no grace / Jump Dodge!)" : "", jo.hold ? ", drain paused" : ""); }
        if (jo.landed && jl < 4000) { ++jl; Log("STYLE JUMP: landed act %u, peak %.0f cm, %.0f ms in the air", (unsigned)act, jo.peakCm, jo.airMs); }
    }
    float ph = 0.f, pk = -1.f, pd = -1.f, pn = -1.f, ps = -1.f;  // human #126744: per-event play log (points each event scored)
    const uint32_t c0 = g_sm.counters, hc0 = g_sm.countedHits, cap0 = g_sm.cappedHits, lp0 = g_sm.loopPens, lh0 = g_sm.loopHalfs, lf0 = g_sm.loopFrees; const float lpl0 = g_sm.loopLost, lhl0 = g_sm.loopHalfLost;
    if (crouchCancel) g_sm.crouchCancels++;
    if (fluxDone == 1) g_sm.flux1++; else if (fluxDone >= 2) g_sm.flux2++;
    LONG grapN = InterlockedExchange(&g_sm_grappleEv, 0); float pgrap = 0.f;  // human 2026-11-26: grapple on a Ki-broken boss
    {   // 1.8.48: the grapple row (skill word GrappleSkill) landing on a boss = one grapple per throw. The finisher-state path (KiBreakTick) above
        // missed a real one (Takeda); both can see the same grapple, so one pays and the other is dropped within 3 s.
        static uint64_t grapRun; static double grapT = -1e18; SM_FRESH() { grapRun = 0; grapT = -1e18; }
        const int rowHit = pl && run && skill > 0 && skw == g_cfg_grapple_skill && bbPl != 0 && run != grapRun;
        if (rowHit) grapRun = run;
        const int recent = g_sm_clock - grapT < 3000.0;
        if (grapN > 0 && recent) { Log("STYLE GRAPPLE: finisher state after the grapple row already paid: not paid twice"); grapN = 0; }
        if (rowHit) {
            if (grapN > 0 || recent) Log("STYLE GRAPPLE: grapple row act %u landed (already paid by the finisher state)", (unsigned)act);
            else { grapN = 1; Log("STYLE GRAPPLE: grapple row act %u (skill 0x%X) landed on a boss", (unsigned)act, skw); }
        }
        if (grapN > 0) grapT = g_sm_clock;
    }
    for (LONG i = 0; i < grapN && i < 8; ++i) pgrap += SmOnGrapple(&g_sm, &g_smc, g_sm_clock);
    if (grapN) Log("STYLE GRAPPLE: grapple x%ld +%.0f", (long)grapN, pgrap);
    const float pflux = SmOnFlux(&g_sm, &g_smc, g_sm_clock, fluxDone);  // human 2026-11-26: +15 / +25 within 3 s of a hit
    if (fluxDone) { static int fxl; if (fxl++ < 2000) Log("STYLE FLUX: Flux %d (act %u ends the chain) +%.0f%s", fluxDone, (unsigned)act, pflux, pflux > 0.f ? "" : " (no hit in the last 3 s: no points)"); }
    if (swapEv) SmOnSwap(&g_sm, g_sm_clock);
    const int slowLand = pl && (hits > 0 || blocked > 0) && SmSlowLand(&slw, g_fp_gms);  // the use's first landed hit
    static int slowNear; SM_FRESH() { slowNear = 0; }  // human 2026-11-26: x2 only when a boss was within SlowMovePauseCm as the slow move landed (no far-away farming)
    if (slowLand) {
        slowNear = SmSlowNear(&g_smc, slowCm);
        if (!slowNear && SmSlowMult(&g_smc, slw.landMs) > 1.f) { static int slf; if (slf++ < 2000) Log("STYLE SLOW: act %u landed %.0f ms after the move started, but no boss within %d cm (nearest %.0f cm): no x2", (unsigned)act, slw.landMs, g_smc.slowCm, slowCm); }
    }
    const double landMs = slw.landed && slowNear ? slw.landMs : -1.0;
    const float slowX = SmSlowMult(&g_smc, landMs);
    if (slowLand && slowX > 1.f) { static int sll; if (sll++ < 4000) Log("STYLE SLOW: act %u landed %.0f ms after the move started -> x%.2f (startup ramp x%.2f, run startup %.0f f), drain was paused %.0f ms",
        (unsigned)act, landMs, SmHitMult(&g_smc, startupF, landMs), SmStartupMult(&g_smc, startupF), startupF, slw.heldMs); }
    const int def0 = SmDefCount(&g_sm, &g_smc, g_sm_clock);
    g_sm.defPctNow = SmDefPct(&g_sm, &g_smc, g_sm_clock);  // human 2026-11-28: defensive variety multiplier for this tick's gains
    g_sm.jumpPct = pl ? SmJumpX2Pct(&g_jmp, &g_jc, useKey) : 100;  // human 2026-11-28: the first air move after a Jump Dodge! (SmAdd scales its points)
    const int jumpX2 = g_sm.jumpPct > 100;
    {   // human 2026-11-29: Gap Closer! (style_gap.h): an attack (its run opened a hit window) started 5 m+ away lands, or the attack right after it
        if (pl && SmGapStep(&g_gap, &g_gc, g_sm_clock, useKey, g_fp[FP_PL].run.hits > 0, ifr, slowCm, dpPlOk ? dpPl : 0, slowCm >= 0.f ? nbPos : 0, hits > 0 || blocked > 0)) {
            static int gpl; if (gpl++ < 4000) Log("STYLE GAP: act %u closed %.0f -> %.0f cm (the player moved in %.0f cm), hit %.0f ms after the closing attack started%s: Gap Closer! x%.2f",
                (unsigned)act, g_gap.lastCm0, slowCm, g_gap.lastMoveCm, g_gap.lastAgo, g_gap.lastCm0 == g_gap.cm0 ? "" : " (the attack right after it)", g_gc.pct / 100.0);
        } else if (pl && g_gap.bossClosed) {  // human 2026-11-30: the boss came to the player
            g_gap.bossClosed = 0; static int gbl; if (gbl++ < 2000) Log("STYLE GAP: act %u landed at %.0f cm, but the player only moved in %.0f cm (the boss closed the gap): not a Gap Closer!", (unsigned)act, slowCm, g_gap.lastMoveCm);
        }
        if (!pl) SmGapReset(&g_gap);
    }
    g_sm.gapPct = pl ? SmGapPct(&g_gap, &g_gc, useKey) : 100;
    const int gapX2 = g_sm.gapPct > 100; const float gapE0 = g_sm.earned[SM_PC_GAP];
    int jugStart = 0;  // human 2026-12-04: Juggle Combo! (style_juggle.h): per boss slot, before this tick's hits score
    g_sm.jugglePct = 100;
    for (int s = 0; s < N3T_SLOTS; ++s) {
        float y = 0.f; int yOk = 0; const int valid = g_fp[s].valid && g_fp[s].a;
        if (valid) { __try { y = *(volatile float*)(g_fp[s].a + 0x114); yOk = y == y && y > -1e7f && y < 1e7f; } __except (EXCEPTION_EXECUTE_HANDLER) { yOk = 0; } }
        const int hitS = pl && s < 32 && ((bbPl >> s) & 1), human = valid && FmHumanBoss(g_fp[s].a, g_fp[s].chr);
        const int was = g_jug[s].air; const float pk = g_jug[s].peak - g_jug[s].ground, gnd = g_jug[s].ground;
        const int jr = SmJugStep(&g_jug[s], &g_jgc, g_sm_clock, dt, valid && yOk, human, y, hitS, act);
        static int jgl;
        if (jr == SM_JUG_AIR && jgl < 4000) { ++jgl; Log("STYLE JUGGLE: boss %c (%s) in the air: feet %.0f cm over its ground", 'A' + s, human ? "human" : "not human", y - g_jug[s].ground); }
        if (jr == SM_JUG_LAND && was && jgl < 4000) { ++jgl; Log("STYLE JUGGLE: boss %c landed (peak %.0f cm, %d player hits, %d different moves in the air)", 'A' + s, pk, g_jug[s].hits, g_jug[s].nActs); }
        if (jr == SM_JUG_START) { jugStart = 1; g_sm.juggles++; if (jgl < 4000) { ++jgl; Log("STYLE JUGGLE: boss %c Juggle Combo! (%d hits, %d different moves in the air, act %u) -> x%.2f until it lands", 'A' + s, g_jug[s].hits, g_jug[s].nActs, (unsigned)act, g_jgc.pct / 100.0); } }
        if (hitS && human && !g_jug[s].air && jgl < 4000) { static int jpl; if (jpl++ < 300) { ++jgl; Log("STYLE JUGGLE probe: hit on human boss %c on the ground (feet %.0f, ground %.0f), act %u", 'A' + s, y, gnd, (unsigned)act); } }
        if (hitS) { const int p = SmJugPct(&g_jug[s], &g_jgc); if (p > g_sm.jugglePct) g_sm.jugglePct = p; }
    }
    const float jugE0 = g_sm.earned[SM_PC_JUGGLE];
    const float ctrE0 = g_sm.earned[SM_PC_COUNTER];  // human 2026-12-19: the counter bonus this tick's hits book (re-booked for a Burst Counter!)
    for (LONG i = 0; i < hits && i < 64; ++i) ph += SmOnHitExL(&g_sm, &g_smc, g_sm_clock, act, useKey, startupF, landMs, ctr && run != ctrPaidRun);
    float pb = 0.f;  // blocked hits: BlockPct % of a hit of this move (no counter bonus: that is paid by a hit that lands)
    for (int i = 0; i < blocked && i < 64; ++i) pb += SmOnBlockedHitL(&g_sm, &g_smc, g_sm_clock, act, useKey, startupF, landMs, 0);
    (void)rsT;  // the old swap attack window (SmSwapHit, WeaponSwapMs) is replaced by the any-switch rule
    float psw = hits > 0 && !(g_sm.lpOn && g_sm.lpPen == SM_LP_FULL) ? SmWeaponHit(&g_sm, &g_smc, g_sm_clock, wslot) : 0.f;
    if (psw > 0.f && g_sm.lpOn && g_sm.lpPen == SM_LP_HALF) {  // rank A looped use: its weapon switch bonus at LoopHalfPct % too
        const float keep = psw * (float)g_smc.loopHalfPct / 100.f; SmSub(&g_sm, &g_smc, psw - keep, SM_PL_NONE); g_sm.earned[SM_PC_SWAP] -= psw - keep; g_sm.loopHalfLost += psw - keep; psw = keep; }
    if (psw > 0.f) g_sm_swapRun = run;
    const int ctrHit = g_sm.counters != c0;
    const int ctrEvade = 0;  // human 2026-12-04: the B+RT move (1649) carries no dodge marker: a hit counter stays Counter!
    if (gsMark) g_sm.gsUses++;
    gsPts += ph + pb;
    const float pgs0 = SmGsPay(&g_sm, &g_smc, &gsm, g_sm_clock, gsPts);  // #127213 value = the move's own points so far
    if (pgs0 > 0.f && gsm.run == gsum.run) gsum.paid = 1;  // the player's own hits paid this move's bonus
    float sumB = 0.f; const float psum = SmSummonHits(&g_sm, &g_smc, &gsum, g_sm_clock, (int)allyHits, &sumB);  // human: summoned spirit hits
    const float pgs = pgs0 + sumB;
    const int plLoop = (hits > 0 || blocked > 0) && g_sm.lpOn && g_sm.lpPen == SM_LP_FULL;  // this tick's player hits are a looped use (scored 0)
    float pbb = 0.f, bbHitPts = 0.f; int bbN = 0; SmBurstEnd bbE[N3T_SLOTS]; int bbR[N3T_SLOTS], bbNew[N3T_SLOTS], bbCand[N3T_SLOTS], bbOut[N3T_SLOTS];
    static double bbCtrT = -1e18; SM_FRESH() { bbCtrT = -1e18; }  // the last burst-counter Burst Break (its avoid may close a tick later)
    for (int s = 0; s < N3T_SLOTS; ++s) {  // human: Burst Break (style_meter.h SmBurstStep)
        const int valid = g_fp[s].valid && g_fp[s].a, pbit = s < 32 && (bbPl >> s) & 1, ab = s < 32 && (bbAl >> s) & 1;
        const int hk = pbit && !plLoop ? SmBurstHitKind(&g_smc, act, bbSkill) : ab ? SM_BB_HIT_SKILL : 0;
        const int was = bbs[s].on && (bbs[s].burst || bbs[s].red), hitsWas = bbs[s].hits; const uint64_t keyWas = bbs[s].key;
        bbOut[s] = pbit && was && bbs[s].great;  // diagnosis: a player hit on a burst run whose red attack is already out
        bbR[s] = SmBurstStep(&bbs[s], &g_smc, g_sm_clock, valid, (uint64_t)g_fp[s].run.f0 << 32 | g_fp[s].run.act, g_fp[s].run.act, bbRow[s], bbNext[s], g_fp[s].run.great, hk, pbit ? ph : psum, &bbE[s]);
        bbNew[s] = valid && (bbs[s].burst || bbs[s].red) && !(was && bbs[s].key == keyWas);          // this run was just marked a burst run (log)
        bbCand[s] = valid && bbs[s].key == keyWas && bbs[s].hits > hitsWas ? hk : 0;  // a counted hit on the live burst run (log)
        if (bbR[s] == SM_BB_AWARD) { pbb += SmOnBurst(&g_sm, &g_smc, g_sm_clock); bbN++; bbHitPts += bbE[s].hitPts; if (bbE[s].ctr) bbCtrT = g_sm_clock; }
    }
    // human 2026-12-19: the burst counter move (BurstCounterAct) landing on a boss's burst (red) run is a Burst Counter!, not a Counter!: same
    // points (nothing paid twice), its counter bonus booked to Burst Counters, not counted in Counters (the Burst Break counts the Burst Counter).
    // A plain counter move (Lightning Blade 25377 etc.) or the burst counter on a normal attack stays Counter!.
    int bcHit = 0;
    if (ctrHit && g_smc.burstCtrAct && act == g_smc.burstCtrAct) for (int s = 0; s < N3T_SLOTS; ++s) if (bbCand[s] == SM_BB_HIT_CTR || bbOut[s]) bcHit = 1;
    if (bcHit) {
        const float cb = g_sm.earned[SM_PC_COUNTER] - ctrE0;
        if (cb > 0.f) { g_sm.earned[SM_PC_COUNTER] -= cb; g_sm.earned[SM_PC_BURST] += cb; }
        if (g_sm.counters > c0) g_sm.counters--;
        static int bcl; if (bcl++ < 2000) Log("STYLE BURST: Burst Counter! act %u hit a burst run (counter bonus %.1f booked to Burst Counters, not a Counter!)", (unsigned)act, cb);
    }
    // human: a burst counter is also a clean avoid (i-frames in the boss's hit window): that avoid is the Burst Break's, not a "Dodge!" too.
    // Held while the countered run is live, dropped on its Burst Break, paid after all when the run ends without one.
    int avHeld = 0, avAte = 0, avBack = 0;
    for (int s = 0; s < N3T_SLOTS && avoid && !avAte; ++s) if (g_fp[s].valid) { const int h0 = bbs[s].held; if (SmBurstAvoid(&bbs[s], bbCtrT, g_sm_clock, avoid)) { avAte = avoid; avHeld = !h0 && bbs[s].held; } }
    if (avAte) avoid = SM_AV_NONE;
    for (int s = 0; s < N3T_SLOTS && !avoid; ++s) if (bbR[s] == SM_BB_MISS && bbE[s].held) avoid = avBack = bbE[s].held;
    // human: Displacement!: the window's avoid is held while a displacement candidate is open, replaced on an award, always paid on a miss
    // (a Counter! of a displacement move is paid as a Dodge!: Counter! is for parry skills)
    static SmDisp dps; static int dpInit; SM_FRESH() { memset(&dps, 0, sizeof dps); dpInit = 0; } if (!dpInit) { dpInit = 1; SmDispReset(&dps); }
    SmDispOut dpo; memset(&dpo, 0, sizeof dpo); float pdp = -1.f; int dpAv = avoid, dpBack = 0;
    SmDispIn dpi; memset(&dpi, 0, sizeof dpi);
    dpi.run = run; dpi.use = useKey; dpi.act = act; dpi.skw = skill > 0 ? skw : 0; dpi.elig = dpElig; dpi.ifr = ifr; dpi.move = pl && (g_fp[FP_PL].run.hits > 0 || skill > 0 || gsm.gs || ninMove); dpi.plOk = dpPlOk; dpi.pl[0] = dpPl[0]; dpi.pl[1] = dpPl[1];
    dpi.win = g_sm_enemy; dpi.bossOk = dpBossOk; dpi.boss[0] = dpBoss[0]; dpi.boss[1] = dpBoss[1]; dpi.took = taken > 0; dpi.hits = bbPl ? 1 : 0; dpi.avoid = avoid;
    // human 2026-12-06: a use that guarded a hit now, else the Block Counter! use paid last tick: never a Displacement! candidate (SmDispNo)
    if (pl && g_cfg_bc && plGuard > 0 && taken <= 0) dpi.noUse = useKey; else { dpi.noUse = g_dpBcUse; g_dpBcUse = 0; }
    const int dpr = pl ? SmDispStep(&dps, &g_dpc, g_sm_clock, &dpi, &dpo) : SM_DP_NONE;
    if (dpo.ate) { if (avoid == SM_AV_COUNTER) ctrPaidRun = run; avoid = SM_AV_NONE; }  // held (no hit-counter bonus on top for this move)
    int dpConv = 0; if (dpo.conv && avoid == SM_AV_COUNTER) { avoid = SM_AV_DODGE; dpConv = 1; }  // a displacement move's avoid is a Dodge!
    // a released held avoid is always paid: this tick, or the next one when this tick has an avoid of its own (never dropped)
    static int dpQueued; int dpQueuedNow = 0; SM_FRESH() { dpQueued = 0; }
    if (dpr == SM_DP_MISS && dpo.release) { if (!avoid) avoid = dpBack = dpo.release; else { dpQueued = dpo.release; dpQueuedNow = 1; } }
    else if (!avoid && dpQueued) { avoid = dpBack = dpQueued; dpQueued = 0; }
    const uint32_t dst0 = g_sm.dispStreaks;
    if (dpr == SM_DP_AWARD) { pdp = SmOnDisplace(&g_sm, &g_smc, &g_dpc, g_sm_clock, dpo.act, dps.pUse); }
    const float pdtri = g_sm.dispStreaks != dst0 ? g_sm.dispStreakLast : 0.f;  // human 2026-11-26: every 3rd displacement
    const int dodge = avoid == SM_AV_DODGE, deflect = avoid == SM_AV_DEFLECT, avCtr = avoid == SM_AV_COUNTER;
    // human: a guardian spirit spend in combat holds the drain while the spirit winds up (its first hit lands ~1.5 s later)
    if (gsMark && SmInCombat(&g_sm, &g_smc, g_sm_clock) && g_sm.lastScore < g_sm_clock + SM_GS_HOLD_MS) g_sm.lastScore = g_sm_clock + SM_GS_HOLD_MS;
    // human: combo of landed hits (the player's and, inside a summon window, the spirit's); milestone bonus every ComboStep hits
    // multi-hit cap / loop penalty: only the hits that scored (SmOnHitEx / SmSummonHits counted them) feed the combo
    uint32_t comboMile = 0; const float pcombo = SmComboHits(&g_sm, &g_smc, g_sm_clock, (int)(g_sm.countedHits - hc0), &comboMile);
    if (maMark) g_sm.maUses++;
    const float pma = SmMaPay(&g_sm, &g_smc, &mam, g_sm_clock, gsPts);  // #127295 same value, once per move
    if (pma > 0.f) g_sm_maRun = run;
    for (int i = 0; i < nin; ++i) pn = (pn < 0 ? 0 : pn) + SmOnSkill(&g_sm, &g_smc, g_sm_clock, 0);
    float pc = -1.f;
    for (LONG i = 0; i < soul && i < 8; ++i) pc = (pc < 0 ? 0 : pc) + SmOnSkill(&g_sm, &g_smc, g_sm_clock, 1);
    float pjx = 0.f;  // human 2026-11-28: the air bonus's extra points this tick (pop-up on the move's first scoring tick)
    if (jumpX2) {
        const float mv = ph + pb + pgs0 + (pma > 0.f ? pma : 0.f) + (pn > 0.f ? pn : 0.f) + (pc > 0.f ? pc : 0.f);
        if (mv > 0.f) {
            const int first = !g_jmp.candPaid;
            if (first) pjx = mv * (1.f - 100.f / (float)g_sm.jumpPct);
            SmJumpPaid(&g_jmp);
            static int jxl; if (jxl++ < 4000) Log("STYLE JUMP: air move act %u scored %.1f at %d%% (Jump Dodge! air bonus%s)", (unsigned)act, mv, g_sm.jumpPct, first ? ", first scoring tick" : "");
        }
    }
    g_sm.jumpPct = 0;
    float pgap = 0.f;  // human 2026-11-29: Gap Closer!'s extra points this tick (pop-up)
    if (gapX2) {
        pgap = g_sm.earned[SM_PC_GAP] - gapE0;
        if (pgap > 0.f) { if (!g_gap.candPaid) g_sm.gapClosers++; SmGapPaid(&g_gap); }
    }
    g_sm.gapPct = 0;
    const float pjug = g_sm.earned[SM_PC_JUGGLE] - jugE0; g_sm.jugglePct = 0;  // human 2026-12-04: Juggle Combo!'s extra this tick
    if (sty) ps = SmOnStyle(&g_sm, &g_smc, g_sm_clock);
    if (ki) pk = SmOnKiEx(&g_sm, &g_smc, g_sm_clock, kiPerf);
    float ppur = 0.f;
    {   // human 2026-11-28: a Ki pulse that purified a Yokai Realm pool (the game's purify check, KIFLAG hook, ran next to the pulse)
        static SmPurify pur; static int purInit; static uint32_t flagSeen; SM_FRESH() { memset(&pur, 0, sizeof pur); purInit = 0; } if (!purInit) { purInit = 1; SmPurifyReset(&pur); flagSeen = g_kp_flag.seq; }
        const uint32_t fseq = g_kp_flag.seq, fn = fseq - flagSeen; flagSeen = fseq;
        // human 2026-11-29: any Ki pulse can purify, not only one that landed in the Ki window (Demon of Pride 23:58:18: R1 straight out of a
        // martial art into a Flux purified a pool, the frame meter saw no landed pulse and it was not paid). An RB press (R1) is a pulse too.
        static int rbWas; uint16_t pb; uint8_t plt, prt; SmPadNow(&pb, &plt, &prt);
        const int rbNow = (pb & 0x0200) != 0, rbEdge = rbNow && !rbWas; rbWas = rbNow;
        const int pr = g_kp_flag_hooked == 1 ? SmPurifyStep(&pur, g_sm_clock, pl && (ki || rbEdge), fn > 0, g_cfg_purify_win) : 0;
        static int pul;
        if (fn > 0 && pul < 4000) { ++pul; Log("STYLE PURIFY: game purify check x%u (pulse or R1 press %.0f ms %s%s)", (unsigned)fn, pur.tKi > -1e17 ? g_sm_clock - pur.tKi : -1.0, pur.tKi > -1e17 ? "ago" : "never", ki ? ", landed pulse this tick" : rbEdge ? ", R1 press this tick" : ""); }
        if (pr > 0) { ppur = SmOnPurify(&g_sm, &g_smc, g_sm_clock); if (pul < 4000) { ++pul; Log("STYLE PURIFY: Yokai Realm purified by the Ki pulse +%.1f (%u this run)", ppur, g_sm.purifies); } }
        else if (pr < 0 && pul < 4000) { ++pul; Log("STYLE PURIFY: purify check with no Ki pulse within %d ms: not paid", g_cfg_purify_win); }
        { static int hl; if (!hl && g_kp_flag_hooked == 2) { hl = 1; Log("STYLE PURIFY: the purify check hook is off (game bytes differ): Yokai Realm purifies cannot score"); } }
    }
    float pp = -1.f;
    // human 2026-11-28: Jump Dodge!: the window the player was in the air for, clean. Its i-frame Dodge! (if any) is paid as this instead;
    // a window the burst counter / a displacement took (or a counter / deflect) stays theirs.
    float pjd = -1.f;
    const int jumpDodge = jo.dodge && (avoidRaw == SM_AV_NONE || (avoidRaw == SM_AV_DODGE && dodge));
    if (jumpDodge) {
        pjd = SmOnJumpDodge(&g_sm, &g_smc, g_sm_clock, g_jc.pts);
        SmJumpArm(&g_jmp, useKey);
        static int jdl; if (jdl++ < 2000) Log("STYLE JUMP: Jump Dodge! +%.0f (act %u, %s, nearest boss %.0f cm)%s", pjd, (unsigned)act, avoidRaw ? "had i-frames: paid instead of Dodge!" : "no i-frames",
            slowCm, g_jmp.armed ? g_jmp.cand ? g_jmp.air ? ", air bonus on the move already used in the air" : ", landed: air bonus on the move started in the air (still playing)" : ", air bonus on the next move in the air" : " (landed, no move started in the air still playing: no air bonus)");
    } else if (dodge) pd = g_stepDodgeNow ? SmOnLastSecDodge(&g_sm, &g_smc, g_sm_clock) : SmOnDodge(&g_sm, &g_smc, g_sm_clock);  // human 2026-12-04
    if (ctrHit) ctrPaidRun = run;
    if (deflect) pp = SmOnDeflect(&g_sm, &g_smc, g_sm_clock);
    float pac = -1.f;
    // the avoid counter is a loop step of the same use as the move's hits: the use key, not the raw run (live 2026-11-25: Lightning Blade
    // 25376 -> 25377 is one use keyed by 25376's run; keyed by 25377's run its avoid and hits alternated two keys, every switch a new
    // use = a new step of act 25377, so one cast (hit, avoid, hit, avoid) read as A A A A: 'Repetitive!' x2 on a single cast)
    if (avCtr) { pac = g_evadeNow ? SmOnPerfectEvade(&g_sm, &g_smc, g_sm_clock, 1, act, useKey)  // human 2026-12-04
                                              : SmOnAvoidCounterUse(&g_sm, &g_smc, g_sm_clock, run != ctrPaidRun, act, useKey); ctrPaidRun = run; }
    // human 2026-11-28 Block Counter!: a guarded hit then a martial art at once, or a listed parry row (Bracing Breeze 0x16DC)
    float pbc = -1.f; int bcKind = 0;
    {   static SmBlkCtr bct; static int bcInit; SM_FRESH() { memset(&bct, 0, sizeof bct); bcInit = 0; } if (!bcInit) { bcInit = 1; SmBlkCtrReset(&bct); }
        int listed = 0; for (int i = 0; i < g_cfg_bc_nacts && pl; ++i) if (act == g_cfg_bc_acts[i]) listed = 1;
        int skListed = 0; for (int i = 0; i < g_cfg_bc_nsk && pl && skill > 0; ++i) if (skw == g_cfg_bc_sk[i]) skListed = 1;  // human 2026-12-19
        const int guarded = pl && plGuard > 0 && taken <= 0, ma = skill < 0 ? -1 : (skill > 0 && !deflectNow) ? 1 : 0;
        bcKind = g_cfg_bc ? SmBlkCtrStepEx(&bct, g_sm_clock, pl ? run : 0, guarded, ma, listed, g_cfg_bc_ms, skListed) : SM_BC_NONE;
        if (guarded && g_cfg_bc) { static int gl; if (gl++ < 400) Log("STYLE BLOCKCTR: guarded hit x%ld on the player (Ki damage, no HP), act %u", (long)plGuard, (unsigned)act); }
        if (bcKind) {
            const float rf = SmBlkCtrRefund(&g_sm, &g_smc, g_sm_clock, SM_BC_REFUND_MS);  // human 2026-12-06: the drain while blocking comes back
            if (rf > 0.f) { static int rl; if (rl++ < 400) Log("STYLE BLOCKCTR: gave back %.1f drained while blocking -> %s %.0f", rf, sm_rank_name[g_sm.rank], g_sm.pts); }
            g_dpBcUse = useKey;  // human 2026-12-06: the Block Counter! move is not a Displacement! (SmDispNo)
            pbc = SmOnBlockCounter(&g_sm, &g_smc, g_sm_clock, run != ctrPaidRun, g_cfg_bc_pts, act, useKey); ctrPaidRun = run;  // loop / repeat rules of this use
            if (pbc > 0.f) SmVarietyMove(&g_sm, &g_smc, g_sm_clock, SM_VAR_COUNTER);
            static int bl; if (bl++ < 400) Log("STYLE BLOCKCTR: Block Counter! +%.1f, act %u (%s)", pbc, (unsigned)act, bcKind == SM_BC_LISTED ? "parry row in BlockCounterActs" : bcKind == SM_BC_SKILL ? "guarded hit during a BlockCounterSkills martial art" : "martial art right after a guarded hit");
        }
    }
    int dfHold = 0;
    {   // human 2026-12-06: a deflect that met a boss hit holds the drain until the avoid it belongs to is paid (the avoid is judged when the
        // boss's attack ends, a Displacement! check can hold it longer). Scoring is unchanged: only the drain clock stops while it waits.
        // Ends when an avoid of that attack is paid (any kind), a hit is taken, the attack ends with nothing held, or SlowMovePauseMaxMs.
        static int dfOn; static double dfHeld; static uint32_t dfAct; dfHold = 0; SM_FRESH() { dfOn = 0; dfHeld = 0; dfAct = 0; }
        if (pl && g_sm.active && g_sm_enemy && deflectNow && ifr && !dfOn) { dfOn = 1; dfHeld = 0.0; dfAct = act;
            static int dfl; if (dfl++ < 2000) Log("STYLE PAUSE: deflect act %u met a boss hit: drain held until its points are paid", (unsigned)act); }
        if (dfOn) {
            int heldAny = dps.pend || dpQueued; for (int s2 = 0; s2 < N3T_SLOTS; ++s2) if (bbs[s2].held) heldAny = 1;
            const char* why = 0;
            if (pp >= 0.f || pd >= 0.f || pac >= 0.f || pdp >= 0.f || pjd >= 0.f) why = "avoid paid";
            else if (taken > 0) why = "hit taken";
            else if (!pl || !g_sm.active) why = "meter off";
            else if (!g_sm_enemy && !heldAny) why = "attack over, nothing held";
            else { if (dt > 0) dfHeld += dt; if (g_smc.slowMaxMs > 0 && dfHeld >= (double)g_smc.slowMaxMs) why = "cap reached"; }
            if (why) { dfOn = 0; static int del; if (del++ < 2000) Log("STYLE PAUSE: deflect act %u: drain resumes (%s, held %.0f ms)", (unsigned)dfAct, why, dfHeld); }
            else dfHold = 1;
        }
    }
    // human 2026-11-28: defensive variety: the types that scored this tick, then the tier pop-up when it went up
    if (pp > 0.f) SmDefNote(&g_sm, SM_DEF_DEFLECT, g_sm_clock);
    if (pd > 0.f) SmDefNote(&g_sm, g_stepDodgeNow ? SM_DEF_LASTSEC : SM_DEF_DODGE, g_sm_clock);  // human 2026-12-04: own types
    if (pjd > 0.f) SmDefNote(&g_sm, SM_DEF_JUMP, g_sm_clock);
    if (pac > 0.f || (ctrHit && g_smc.counter > 0.f)) SmDefNote(&g_sm, g_evadeNow || ctrEvade ? SM_DEF_EVADE : SM_DEF_COUNTER, g_sm_clock);
    if (pbc > 0.f) SmDefNote(&g_sm, SM_DEF_BLOCKCTR, g_sm_clock);
    if (pdp > 0.f) SmDefNote(&g_sm, SM_DEF_DISPLACE, g_sm_clock);
    {   const int dn = SmDefCount(&g_sm, &g_smc, g_sm_clock), dp = g_smc.defMs > 0 ? g_smc.defPct[dn] : 0;
        static int dnWas; SM_FRESH() { dnWas = 0; }
        if (dn != dnWas) {
            char tl[120]; int k = 0; tl[0] = 0;
            for (int i = 0; i < SM_DEF_N; ++i) if ((g_sm.defHas >> i & 1) && g_sm_clock - g_sm.defT[i] <= (double)g_smc.defMs) k += snprintf(tl + k, sizeof tl - k, "%s%s", k ? ", " : "", sm_def_name[i]);
            static int dl; if (dl++ < 4000) Log("STYLE DEFENSE: %d type%s fresh (%s) -> x%.2f on all points (was %d types, +%.0f from this so far)", dn, dn == 1 ? "" : "s", k ? tl : "none", 1.0 + dp / 100.0, dnWas, g_sm.defPts);
            if (dn > def0 && dp > 0 && dp > (g_smc.defMs > 0 ? g_smc.defPct[def0] : 0)) { char l[40]; snprintf(l, sizeof l, "Defense Versatility! x%.2f", 1.0 + dp / 100.0); /* human 2026-11-29: was Defense xN! */ g_sm_defNote = 1; snprintf(g_sm_defLbl, sizeof g_sm_defLbl, "%s", l); }
            dnWas = dn;
        }
    }
    if (pd > 0.f) SmVarietyMove(&g_sm, &g_smc, g_sm_clock, g_stepDodgeNow ? SM_LOOP_LASTSEC : SM_VAR_DODGE);
    if (pjd > 0.f) SmVarietyMove(&g_sm, &g_smc, g_sm_clock, SM_LOOP_JUMP);  // human: scored non-hit moves count as distinct moves too
    if (pp > 0.f) SmVarietyMove(&g_sm, &g_smc, g_sm_clock, SM_VAR_DEFLECT);
    if (pac > 0.f) SmVarietyMove(&g_sm, &g_smc, g_sm_clock, g_evadeNow || ctrEvade ? 0xFFFFFF07u : SM_VAR_COUNTER);  // human 2026-12-04: Perfect Evade! its own
    if (pk > 0.f) SmVarietyMove(&g_sm, &g_smc, g_sm_clock, SM_VAR_KI);
    const uint32_t varN = g_sm.varBonuses - vb0; const float pvar = g_sm.varPts - vp0; const int varMile = g_sm.varMile;
    // loop penalty this tick: looped attack uses and looped dodges / deflects / avoid counters (each scored 0 and cost LoopPenaltyPts)
    const uint32_t loopN = g_sm.loopPens - lp0, capN = g_sm.cappedHits - cap0; const float loopLost = g_sm.loopLost - lpl0;
    const uint32_t loopHalfN = g_sm.loopHalfs - lh0, loopFreeN = g_sm.loopFrees - lf0; const float loopHalfLost = g_sm.loopHalfLost - lhl0;
    if (taken > 0) SmOnDamaged(&g_sm, &g_smc, g_sm_clock);
    SmComboTick(&g_sm, &g_smc, g_sm_clock);
    InterlockedExchange(&g_sm_combo, (LONG)g_sm.combo);
    // human 2026-11-26: slow-move pause. An attack move (hit window seen in this run, a learned attack act, a skill row that is not the
    // deflect, a guardian spirit spend or a ninjutsu move) running SlowMoveMs+ without a hit, a boss within SlowMovePauseCm: no drain.
    {   const int atkNow = pl && g_sm.active && !deflectNow && (skill > 0 || gsm.gs || ninMove || g_fp[FP_PL].run.hits > 0 || SmAtkKnown(&atkSet, act));
        g_sm.drainHold = pl && SmSlowHold(&slw, &g_smc, g_fp_gms, dt, atkNow, slowCm);
        if (pl && jo.hold) g_sm.drainHold = 1;  // human 2026-11-28: jump grace (takeoff near a boss, once per airtime)
        if (dfHold) g_sm.drainHold = 1;  // human 2026-12-06: a deflect waiting for its points (above)
        {   // human 2026-11-28: grapple / Bracing Breeze: no drain while the move plays (DrainPauseSkills, at most SlowMovePauseMaxMs per use)
            static SmSkillHold skh; static int skhInit, skhWas; SM_FRESH() { memset(&skh, 0, sizeof skh); skhInit = 0; skhWas = 0; } if (!skhInit) { skhInit = 1; SmSkillHoldReset(&skh); }
            int match = 0; if (pl && g_sm.active && skill > 0) for (int i = 0; i < g_cfg_pause_n; ++i) if (skw == g_cfg_pause_sk[i]) match = 1;
            const int on = SmSkillHoldStep(&skh, pl ? useKey : 0, match, dt, g_smc.slowMaxMs);
            if (on) g_sm.drainHold = 1;
            static int skl;
            if (on && !skhWas && skl < 2000) { ++skl; Log("STYLE PAUSE: act %u (skill 0x%X, DrainPauseSkills): drain held while it plays", (unsigned)act, skw); }
            if (skh.capNew && skl < 2000) { ++skl; Log("STYLE PAUSE: act %u pause cap %d ms reached (drain resumes)", (unsigned)act, g_smc.slowMaxMs); }
            skhWas = on;
        }
        {   // human 2026-12-05: Swift Step Heavy cancel grace (CancelGraceSkills): a boss within SlowMovePauseCm as the move starts = no drain
            // while it plays (at most SlowMovePauseMaxMs) and CancelGraceMs after it ends, so a crouch cancel into the next move costs nothing.
            // human 2026-12-05: only the first 2 in a row get it (a landed hit by any move starts the count over), so cancel spam cannot freeze the meter.
            static uint64_t cgKey; static int cgNear, cgOn, cgRow; static double cgHeld, cgUntil = -1e18; SM_FRESH() { cgKey = 0; cgNear = cgOn = cgRow = 0; cgHeld = 0; cgUntil = -1e18; }
            if (hits > 0 || blocked > 0) cgRow = 0;
            int match = 0, cgMs = g_cfg_cg_ms; if (pl && g_sm.active && skill > 0) for (int i = 0; i < g_cfg_cg_n; ++i) if (skw == g_cfg_cg_sk[i]) { match = 1; if (g_cfg_cg_skms[i] >= 0) cgMs = g_cfg_cg_skms[i]; }
            static int cgLastMs; SM_FRESH() { cgLastMs = 0; }
            static int cgl;
            if (match) {
                if (useKey != cgKey) { cgKey = useKey; cgHeld = 0.0; cgNear = SmSlowNear(&g_smc, slowCm);
                    const int cgFar = !cgNear; if (cgNear) ++cgRow;
                    if (cgRow > 2) cgNear = 0;
                    if (cgl < 2000) { ++cgl; Log("STYLE PAUSE: act %u (skill 0x%X, CancelGraceSkills): %s (nearest boss %.0f cm, need %d; %d in a row without a hit)", (unsigned)act, skw,
                        cgFar ? "no boss near, no hold" : cgNear ? "drain held while it plays and for CancelGraceMs after" : "3rd+ in a row, no hold", slowCm, g_smc.slowCm, cgRow); } }
                if (cgNear) { if (dt > 0) cgHeld += dt; if (g_smc.slowMaxMs <= 0 || cgHeld < (double)g_smc.slowMaxMs) { g_sm.drainHold = 1; cgUntil = g_sm_clock + (double)cgMs; cgLastMs = cgMs; } }
                cgOn = 1;
            } else {
                if (cgOn && cgNear && cgl < 2000) { ++cgl; Log("STYLE PAUSE: CancelGraceSkills move ended (now act %u): %d ms grace", (unsigned)act, cgLastMs); }
                cgOn = 0;
                if (pl && g_sm.active && g_sm_clock < cgUntil) g_sm.drainHold = 1;
            }
        }
        {   // human 2026-11-28: Bracing Breeze only when it worked: the parry row paid Block Counter! (the stance alone pauses nothing). From then
            // the drain holds while the same skill row plays (parry, then the follow-up that hits: 0x885C), at most SlowMovePauseMaxMs.
            static int bbOn; static uint32_t bbSkw; static double bbHeld; SM_FRESH() { bbOn = 0; bbSkw = 0; bbHeld = 0; }
            if (pl && g_cfg_bc_pause && bcKind && pbc >= 0.f && skill > 0) { bbOn = 1;  // human 2026-12-06: every Block Counter! (a martial art after a guarded hit too), not only the parry row
                bbSkw = skw; bbHeld = 0.0;
                static int bbl; if (bbl++ < 2000) Log("STYLE PAUSE: Block Counter! act %u (skill 0x%X): drain held through the move", (unsigned)act, skw); }
            if (bbOn && (!pl || !g_sm.active || skill <= 0 || skw != bbSkw)) bbOn = 0;  // the row ended (a new move / no skill row)
            if (bbOn) { if (dt > 0) bbHeld += dt; if (g_smc.slowMaxMs > 0 && bbHeld >= (double)g_smc.slowMaxMs) bbOn = 0; else g_sm.drainHold = 1; }
        }
        if (slw.capNew) { static int slc; if (slc++ < 2000) Log("STYLE SLOW: act %u drain pause cap %d ms reached, %.0f ms into the move with no hit (drain resumes)",
            (unsigned)act, g_smc.slowMaxMs, g_fp_gms - slw.t0); }
    }
    {   // human 2026-11-30: the nearest boss jumped / flew higher than a double jump above the player: no drain at all until it is back down
        static int highWas; static float highPeak; SM_FRESH() { highWas = 0; highPeak = 0.f; }
        const int high = pl && g_sm.active && slowCm >= 0.f && SmBossHigh(&g_jmp, g_cfg_high_cm, nbYOk, nbY);
        if (high) { g_sm.drainHold = 1; if (nbY - g_jmp.ground > highPeak) highPeak = nbY - g_jmp.ground; }
        static int hgl;
        if (high && !highWas && hgl < 2000) { ++hgl; highPeak = nbY - g_jmp.ground; Log("STYLE HIGH: the nearest boss is %.0f cm above the player's ground (over BossHighPauseCm %d, %.0f cm away): drain paused", highPeak, g_cfg_high_cm, slowCm); }
        if (!high && highWas && hgl < 2000) { ++hgl; Log("STYLE HIGH: the boss is back down (peak %.0f cm above the player's ground): drain resumes", highPeak); }
        highWas = high;
    }
    g_sm.drainFar = pl && g_smc.farPct < 100 && slowCm > (float)g_smc.farCm;  // human 2026-11-26: nearest boss over FarDrainCm away: drain x FarDrainPct
    SmTick(&g_sm, &g_smc, g_sm_clock, dt);
    g_sm.drainHold = 0; g_sm.drainFar = 0;
    {   // human 2026-11-25: button presses for the card's APM (sampled every tick so a fight start mid-hold is not a press)
        static SrInput srIn; SM_FRESH() { memset(&srIn, 0, sizeof srIn); } uint16_t ib; uint8_t il, ir; uint32_t ik[8];
        SmInputNow(&ib, &il, &ir, ik);
        SrInputs(&g_sr, SrInputStep(&srIn, ib, il, ir, ik), dt);
    }
    if (g_sr.on) {  // fight result: moves that landed, martial arts that scored, then this tick's time at the meter's value
        if (hits > 0 || blocked > 0) SrMove(&g_sr, act);
        if (pma > 0.f) SrMartialArt(&g_sr, act);
        SrTick(&g_sr, &g_sm, &g_smc, dt);
    }
    const int vis = pl && (g_cfg_sm_always || SmVisible(&g_sm, &g_smc, g_sm_clock, fight));  // human #129172
    const int r1 = g_sm.rank, a1 = g_sm.active; const float gg = SmGauge(&g_sm, &g_smc);
    const uint32_t nh = g_sm.hits, nd = g_sm.dodges, nk = g_sm.kis, nt = g_sm.damaged;
    const float gp = g_sm.pts;
    if (g_sr.on) {  // boss deaths / player death / a boss leaving alive / a load (actor table reads, still under the lock for SrFinish's counters)
        SrBossNow now[SR_BOSSES]; memset(now, 0, sizeof now);
        char bl[320]; int bn = 0; bl[0] = 0;  // per boss state, for the log lines below
        for (int i = 0; i < g_sr.nBoss; ++i) {
            const uint64_t a = g_sr.boss[i]; int lethal = 0;
            for (int k = 0; k < nSrLethal; ++k) if (srLethal[k] == a) lethal = 1;
            uint64_t c = 1, mx = 0; int d = 0;
            if (!ActorInTable(a)) { now[i].gone = 1; now[i].hp0 = lethal; }  // torn down: killed if HP 0 was seen (SrStep) or this tick's hit was lethal
            else { ActorDeadNow(a, &d, &c, &mx); now[i].dead = d; now[i].hp0 = mx && c == 0; }
            if (bn < (int)sizeof bl - 64) bn += snprintf(bl + bn, sizeof bl - bn, " %p %s", (void*)a, now[i].gone ? (g_sr.hp0[i] || lethal ? "gone after HP 0" : g_sr.dead[i] ? "gone dead" : "gone with HP left")
                : d ? "dead" : now[i].hp0 ? "HP 0" : "up");
        }
        const uint64_t me = PlayerChar(); const uint8_t* lgs = GameState();
        const int loading = !me || (lgs && lgs[2]);  // a load, or the mission ended / was left (no player character)
        int pdead = 0;
        if (!loading) { int d = 0; uint64_t c = 1, mx = 0; ActorDeadNow(me, &d, &c, &mx); pdead = d; }
        const int wasEnding = g_sr.ending;
        const int st = SrStep(&g_sr, now, pdead, loading, srWall, g_cfg_sr_delay);
        if (st == 1) Log("STYLE RESULT: every boss of the fight is down (bosses:%s), card in %d ms unless its next form is hit", bl, g_cfg_sr_delay);
        else if (st == 2) {
            if (!wasEnding) Log("STYLE RESULT: %s with every boss of the fight down (bosses:%s): card now", !me ? "the player character went away" : "a load started", bl);
            if (srDone < 2) { srRes[srDone] = SrFinishMid(&g_sr, &g_sm, g_cfg_sr_hold, g_cfg_sr_hold_mid, g_cfg_sr_hold_sss, g_cfg_sr_hitpen); SrSopFill(&srRes[srDone++]); }
            SrReset(&g_sr);
        }
        else if (st < 0) { Log("STYLE RESULT: fight dropped, no card (%s; %.1f s in; bosses:%s)", sr_drop_name[g_sr.drop], g_sr.ms / 1000.0, bl); SrReset(&g_sr); }
    }
    ReleaseSRWLockExclusive(&g_sm_lock);
    if (!srWas && g_sr.on) { Log("STYLE RESULT: fight started (first hit on a boss, meter %s%s)", sm_rank_name[g_sm.rank], g_sm.active ? "" : " idle"); SrSopStart("first hit on a boss"); }
    static SrRushHold srHold; static SrResult srHeld; static int srHeldN;  // 2.0.16-test8: Boss Rush keeps the cards until the run is over
    const int rushHold = SmRushHold();
    const int showNow = SrRushHoldStep(&srHold, rushHold, srDone > 0);
    for (int i = 0; i < srDone; ++i) {
        ScRecordResult(&srRes[i]);  // human 2026-11-26: the boss name (card title) and the best scores per boss
        char b[900]; SrFmt(b, sizeof b, &srRes[i]); Log("STYLE RESULT: %s", b);
        SrFmtPts(b, sizeof b, &srRes[i]); Log("STYLE RESULT POINTS: %s", b);  // human 2026-11-26: card page 2
        if (!showNow) { srHeld = srRes[i]; ++srHeldN; Log("STYLE RESULT: Boss Rush running: card held until the run is over (fight %d of the run)", srHeldN); continue; }
        srHeldN = 0;
        AcquireSRWLockExclusive(&g_smfx_lock); g_sr_card = srRes[i]; g_sr_cardT = SmWallMs(); g_sr_cardGen++; ReleaseSRWLockExclusive(&g_smfx_lock);
    }
    if (showNow && !srDone) {  // the run (and its end card) is over: the last fight's card, once
        Log("STYLE RESULT: Boss Rush over: showing the run's last fight card now (%d fight card(s) held; cards are per fight, not combined)", srHeldN);
        srHeldN = 0;
        AcquireSRWLockExclusive(&g_smfx_lock); g_sr_card = srHeld; g_sr_cardT = SmWallMs(); g_sr_cardGen++; ReleaseSRWLockExclusive(&g_smfx_lock);
    }
    {   static int bbl;  // human: Burst Break log (the live test reads these: burst run seen / hit in its wind-up / its end)
        for (int s = 0; s < N3T_SLOTS && bbl < 3000; ++s) {
            if (bbNew[s]) { ++bbl; Log("STYLE BURST: boss %c act 0x%X (%u) is a burst run%s (row flags 0x%04X, next 0x%X) at t %.0f", 'A' + s, g_fp[s].run.act, g_fp[s].run.act, bbs[s].burst ? "" : " (red, no GreatAttack: burst counter only)", bbFl[s], bbNext[s], g_sm_clock); }
            if (bbCand[s]) { ++bbl; Log("STYLE BURST: candidate boss %c act 0x%X hit by %s%s in its burst run (%.0f ms into the run, player act %u skill word 0x%X gs %d ninjutsu %d i-frame counter %d)", 'A' + s, g_fp[s].run.act,
                (bbPl >> s) & 1 ? "the player" : "the summoned spirit", bbCand[s] == SM_BB_HIT_CTR ? " (burst counter)" : bbCand[s] == SM_BB_HIT_SKILL ? " (skill move)" : "", g_fp_gms - g_fp[s].run.t0, act, skw, gsm.gs, ninMove, ctr); }
            if (bbOut[s]) { ++bbl; Log("STYLE BURST2: boss %c act 0x%X hit by the player after its red attack came out (%.0f ms into the run, player act %u (0x%X)%s skill word 0x%X)",
                'A' + s, bbR[s] ? bbE[s].act : g_fp[s].run.act, g_fp_gms - g_fp[s].run.t0, act, act, g_smc.burstCtrAct && act == g_smc.burstCtrAct ? " = burst counter" : " (not BurstCounterAct)", skw); }
            if (bbR[s]) { ++bbl; const SmBurstEnd* e = &bbE[s];
                Log("STYLE BURST: %s boss %c act 0x%X -> 0x%X, %d hit%s, last %.0f ms before the end (window %d ms)%s%s%s%s%s", bbR[s] == SM_BB_AWARD ? "BURST BREAK" : "no break,", 'A' + s, e->act, e->newAct, e->hits, e->hits == 1 ? "" : "s", e->ago, g_smc.burstMs,
                    e->ctr ? " | burst counter" : "", e->great ? " | unblockable collider already out" : "", e->cont ? " | the next action continues the burst (row next / burst row)" : "", e->late ? " | too late" : "", e->noSkill ? " | not a skill hit (BurstBreakSkillOnly)" : ""); }
        }
        if (avAte && bbl < 3000) { ++bbl; Log("STYLE BURST2: %s (avoid %d) taken by the burst counter: %s", avAte == SM_AV_DEFLECT ? "deflect" : avAte == SM_AV_COUNTER ? "counter (avoid)" : "dodge", avAte,
            avHeld ? "held until the countered red attack ends (paid if it is no Burst Break)" : "same event as the Burst Break, not paid"); }
        if (avBack && bbl < 3000) { ++bbl; Log("STYLE BURST2: held avoid %d paid after all (the countered red attack ended without a Burst Break)", avBack); }
    }
    if (dpo.ctr) Log("STYLE DISPLACE: act %u is a counter move (its avoid is a Counter!): Counter! paid, no Displacement!", dpo.act);
    if (dpr || dpo.ate || dpConv || dpQueuedNow) {  // human: Displacement! diagnosis (live test: thresholds, which moves qualify)
        static int dpl;
        static const char* const why[] = {"", "damage taken", "no hit in time", "too many moves before the hit", "moved too little", "did not go around the boss", "Displace turned off", "a plain dodge before the hit (the skill did not carry you out)", "a counter move: Counter! only (DisplaceCounterOnly)"};
        if (dpl < 3000) { ++dpl;
            if (dpr == SM_DP_AWARD) Log("STYLE DISPLACE: AWARD act %u%s +%.0f: moved %.2f m, around the boss %.0f deg, boss %.2f m away when its window opened, hit %.0f ms after the window, %d move(s) later (hit by act %u)%s",
                dpo.act, dpo.listed ? " (DisplaceActs)" : "", pdp, dpo.moved / 100.f, dpo.ang, dpo.dist0 / 100.f, dpo.ago, dpo.runs, act, dpo.replaced ? " (the window's avoid replaced)" : " (no i-frame avoid: out of reach)");
            else if (dpr == SM_DP_MISS) Log("STYLE DISPLACE: miss act %u%s: %s (moved %.2f m, around %.0f deg, %.0f ms, %d move(s) later, now act %u)%s%s", dpo.act, dpo.listed ? " (DisplaceActs)" : "",
                dpo.why > 0 && dpo.why <= 8 ? why[dpo.why] : "?", dpo.moved / 100.f, dpo.ang, dpo.ago, dpo.runs, act,
                dpBack ? dpBack == SM_AV_DEFLECT ? " -> held deflect paid" : dpBack == SM_AV_COUNTER ? " -> held counter paid" : " -> held dodge paid" : dpQueuedNow ? " -> held avoid paid next tick" : "",
                dpo.asDodge ? " (its Counter! paid as a Dodge!: a displacement move)" : "");
            else if (dpConv && !dpo.ate) Log("STYLE DISPLACE: act %u (DisplaceActs move) avoid paid as a Dodge!, not a Counter! (no candidate: %s)", act, dps.pend ? "one is already open" : "its window was not seen in range");
            else Log("STYLE DISPLACE: candidate act %u (skill word 0x%X, boss %c %.2f m away when its window opened): avoid %d held until the counter hit", act, skw, dpSlot >= 0 ? 'A' + dpSlot : '?', dps.pDist0 / 100.f, dpAv);
        }
    }
    {   // #127085 one pop-up per scored bonus (plain hits are not bonuses); a big bonus tick shakes the meter
        float big = 0.f;
        if (bbN) { if (bbHitPts > 0.f) SmFxPop2("Burst Break!", bbHitPts, pbb); else SmFxPop("Burst Break!", pbb); big += pbb; }  // human: the breaking hit's value, then the bonus (BurstBreakPts 0: the hit value only)
        if (ctrHit && g_smc.counter > 0.f) { SmFxPop2(bcHit ? "Burst Counter!" : ctrEvade ? "Perfect Evade!" : "Counter!", ph - g_smc.counter > 0.f ? ph - g_smc.counter : 0.f, g_smc.counter); big += g_smc.counter; }  // #127171 hit value, then the counter bonus
        if (pk > 0.f) { const int pf = kiPerf && g_smc.kiPerfect > 0.f && pk > g_smc.kiPerfect; SmFxPop2(pf ? "Perfect Ki" : "Ki Pulse", pf ? pk - g_smc.kiPerfect : pk, pf ? g_smc.kiPerfect : 0.f); big += pk; }
        if (pd > 0.f) { SmFxPop(g_stepDodgeNow ? "Last-Second Dodge!" : "I-Frame Dodge!", pd); big += pd; }  // human 2026-12-04
        if (pjd > 0.f) { SmFxPop("Jump Dodge!", pjd); big += pjd; }  // human 2026-11-28
        if (pjx > 0.f) SmFxPop("Air x2!", pjx);
        if (pgap > 0.f) { SmFxPop("Gap Closer!", pgap); big += pgap; }  // human 2026-11-29
        if (jugStart) { SmFxPop("Juggle Combo!", pjug); big += pjug; }  // human 2026-12-04: once, at its start (later juggling hits add silently)
        if (g_sm_defNote) { g_sm_defNote = 0; SmFxNote(g_sm_defLbl); }
        if (g_sm_apNote) { g_sm_apNote = 0; SmFxNote(g_sm_apLbl); }  // human 2026-12-07: AP chain multiplier step  // human 2026-11-28: defensive variety tier up
        if (pp > 0.f) { SmFxPop("Deflect!", pp); big += pp; }
        if (pb > 0.f) SmFxPop("Blocked", pb);  // human: a guarded hit (BlockPct % of the hit); plain hits have no pop-up, this one is shown so it is seen
        if (pac > 0.f) { SmFxPop(g_evadeNow || ctrEvade ? "Perfect Evade!" : "Counter!", pac); big += pac; }
        if (pbc > 0.f) { SmFxPop("Block Counter!", pbc); big += pbc; }  // human 2026-11-28
        if (pdp > 0.f) { if (pdtri > 0.f) { SmFxPop("Displacement!", pdp - pdtri); SmFxPop("Displacement x3!", pdtri); } else SmFxPop("Displacement!", pdp); big += pdp; }
        if (pgrap > 0.f) { SmFxPop("Grapple!", pgrap); big += pgrap; }  // human 2026-11-26
        if (ppur > 0.f) { SmFxPop("Purify!", ppur); big += ppur; }  // human 2026-11-28: Yokai Realm purified
        if (pn > 0.f) { SmFxPop("Ninjutsu", pn); big += pn; }
        if (pc > 0.f) { SmFxPop("Soul Core", pc); big += pc; }
        if (ps > 0.f) { SmFxPop("Style Switch", ps); big += ps; }
        if (psw > 0.f) { SmFxPop2("Weapon Switch", ph, psw); big += psw; }  // the swap attack's hit value, then the swap bonus
        if (pgs0 > 0.f) { SmFxPop2("Guardian Spirit", gsPts, pgs0); big += pgs0; }  // #127213 the skill's own points, then the bonus
        if (sumB > 0.f) { SmFxPop2("Guardian Spirit", psum, sumB); big += sumB; }  // human: summoned spirit's first hit (its points, then the bonus)
        if (pcombo > 0.f) {  // human: announced under the combo counter (not a pop-up line, which got lost among the others)
            InterlockedExchange(&g_sm_mileKind, 0); InterlockedExchange(&g_sm_comboMile, (LONG)comboMile); InterlockedExchange(&g_sm_comboMilePts, (LONG)(pcombo + 0.5f)); InterlockedIncrement(&g_sm_comboMileGen);
            big += pcombo; }
        if (varN && pvar > 0.f) {  // human: move variety milestone, same banner ("Variety x10! +30"); a combo milestone the same tick keeps it, this one pops up
            const int vpc = SmVersPct(&g_sm, &g_smc);
            if (pcombo > 0.f) { char l[40]; if (vpc > 0) snprintf(l, sizeof l, "Variety x%d! x%.2f", varMile, 1.0 + vpc / 100.0); else snprintf(l, sizeof l, "Variety x%d!", varMile); SmFxPop(l, pvar); }
            else { InterlockedExchange(&g_sm_versPct, (LONG)vpc); InterlockedExchange(&g_sm_mileKind, 1); InterlockedExchange(&g_sm_comboMile, (LONG)varMile); InterlockedExchange(&g_sm_comboMilePts, (LONG)(pvar + 0.5f)); InterlockedIncrement(&g_sm_comboMileGen); }
            big += pvar; }
        if (pma > 0.f) { SmFxPop2("Martial Art", gsPts, pma); big += pma; }  // #127295 the martial art's own points, then the bonus
        if (pflux > 0.f) { SmFxPop(fluxDone >= 2 ? "Flux 2!" : "Flux!", pflux); big += pflux; }  // human 2026-11-26
        if ((loopN || loopHalfN) && loopLost + loopHalfLost > 0.f) SmFxPopLoss("Repetitive!", loopLost + loopHalfLost);  // loop penalty (S+: lost, A: not paid): "-N"
        if (big >= (float)g_cfg_sm_shakepts) { AcquireSRWLockExclusive(&g_smfx_lock); g_smfx_shakeT = SmWallMs(); ReleaseSRWLockExclusive(&g_smfx_lock); }
    }
    if (blocked > 0) {  // live check of the guarded-hit signal: one line per blocked hit (first 40, then at most one a second)
        static int bl; static DWORD blT; static uint32_t blN; const DWORD now = GetTickCount();
        blN += (uint32_t)blocked;
        if (bl < 40 || now - blT >= 1000) {
            bl++; blT = now;
            for (int i = 0; i < blocked && i < 4; ++i) Log("STYLE BLOCK: guarded hit %p on enemy status %p (signals: Ki damage %d (%.1f), HP damage call with 0 %d; no HP taken) -> +%.1f (%d %% of a hit; %u blocked so far, Ki hook %d)",
                (void*)blkEv[i].hit, (void*)blkEv[i].vic, !!(blkEv[i].fl & SM_BLK_KI), blkEv[i].ki, !!(blkEv[i].fl & SM_BLK_HP0), pb / (float)blocked, g_smc.blockPct, blN, (int)g_pst_ki_hooked);
        }
    }
    static uint32_t gsGuardSeen; SM_FRESH() { gsGuardSeen = 0; } const int gsGuardNow = g_sm.gsGuarded > gsGuardSeen; gsGuardSeen = g_sm.gsGuarded;  // human 2026-12-15
    const LONG allyOtherNow = InterlockedExchange(&g_sm_allyOther, 0);
    if (gsNoRowNow || gsGuardNow || allyOtherNow || hits > 0 || blocked > 0 || allyHits > 0 || pcombo > 0.f || varN || ki || avoid || taken > 0 || nin || sty || soul > 0 || swapEv || gsMark || pgs > 0.f || maMark || pma > 0.f || bbN || bcKind) {
        static int evl;
        if (evl++ < 4000) {
            char e[640]; int n = 0; e[0] = 0;
            if (hits > 0) n += snprintf(e + n, sizeof e - n, " hit x%ld +%.1f (startup %.0f f%s%s)", (long)hits, ph, startupF, slowX > 1.f ? ", slow move" : "", bcHit ? ", burst counter" : ctrHit ? ", counter" : "");
            if (blocked > 0) n += snprintf(e + n, sizeof e - n, " blocked x%d +%.1f", blocked, pb);
            if (pcombo > 0.f) n += snprintf(e + n, sizeof e - n, " combo %u +%.0f", comboMile, pcombo);
            if (varN) n += snprintf(e + n, sizeof e - n, " variety %d moves +%.0f", varMile, pvar);
            if (SmVersPct(&g_sm, &g_smc) != vers0) n += snprintf(e + n, sizeof e - n, " versatility %d moves x%.2f (+%.0f so far)", g_sm.varN, 1.0 + SmVersPct(&g_sm, &g_smc) / 100.0, g_sm.versPts);
            if (loopN) n += snprintf(e + n, sizeof e - n, " repetitive x%u -%.0f (loop %u/%u uses)", loopN, loopLost, (unsigned)g_sm.lpN1, (unsigned)g_sm.lpN2);
            if (loopHalfN) n += snprintf(e + n, sizeof e - n, " repetitive-half x%u (%.0f not paid, loop %u/%u uses)", loopHalfN, loopHalfLost, (unsigned)g_sm.lpN1, (unsigned)g_sm.lpN2);
            if (loopFreeN) n += snprintf(e + n, sizeof e - n, " repetitive-free x%u (%s, loop %u/%u uses)", loopFreeN, g_sm.lpFree ? "zero-Ki human boss" : "rank below A", (unsigned)g_sm.lpN1, (unsigned)g_sm.lpN2);
            if (capN) n += snprintf(e + n, sizeof e - n, " over multi-hit cap x%u", capN);
            if (allyHits > 0) n += snprintf(e + n, sizeof e - n, summonLive ? " summoned spirit hit x%ld +%.1f" : " ally hit x%ld (no summon window, not scored)", (long)allyHits, psum);
            if (nin) n += snprintf(e + n, sizeof e - n, " ninjutsu +%.0f", pn);
            if (swapEv) n += snprintf(e + n, sizeof e - n, " weapon slot -> %d", wslot);
            if (psw > 0.f) n += snprintf(e + n, sizeof e - n, " weapon switch +%.0f", psw);
            if (gsMark) n += snprintf(e + n, sizeof e - n, " spirit force %.1f->%.1f/%.1f", gsm.base, sfCur, sfMax);
            if (gsNoRowNow) n += snprintf(e + n, sizeof e - n, " spirit force %.1f->%.1f/%.1f on a plain move (GS GUARD: not a guardian spirit skill, ignored, %u so far)", gsm.base, sfCur, sfMax, gsNoRow);
            if (gsGuardNow) n += snprintf(e + n, sizeof e - n, " GS GUARD: Guardian Spirit bonus refused (another one within %d ms, or the move was not a skill; %u so far)", SM_GS_REPEAT_MS, g_sm.gsGuarded);
            if (allyOtherNow) n += snprintf(e + n, sizeof e - n, " GS GUARD: %ld hit(s) by another ally in the summon window not scored", (long)allyOtherNow);
            if (pgs > 0.f) n += snprintf(e + n, sizeof e - n, " guardian spirit +%.0f", pgs);
            if (maMark) n += snprintf(e + n, sizeof e - n, " skill row 0x%X%s", skw, mam.other ? " (guardian spirit / ninjutsu move)" : "");
            if (pma > 0.f) n += snprintf(e + n, sizeof e - n, " martial art +%.0f", pma);
            if (bbN) n += snprintf(e + n, sizeof e - n, " burst break x%d +%.0f", bbN, pbb);
            if (soul > 0) n += snprintf(e + n, sizeof e - n, " soul core x%ld +%.0f", (long)soul, pc);
            if (sty) n += snprintf(e + n, sizeof e - n, " style switch +%.0f", ps);
            if (ki && pk > 0) n += snprintf(e + n, sizeof e - n, " ki%s +%.0f", kiPerf ? " perfect" : "", pk);
            else if (ki) n += snprintf(e + n, sizeof e - n, " ki +0 (no hit in %d ms)", g_smc.kiHitMs);
            if (avoid) n += snprintf(e + n, sizeof e - n, " %s +%.0f (guard bytes ea5 %d ea7 %d ea8 %d eaa %d, moved %.2f m, skill move %d word 0x%X)", deflect ? "deflect" : avCtr ? "counter (avoid)" : "dodge", deflect ? pp : avCtr ? pac : pd,
                avFl & 1, (avFl >> 1) & 1, (avFl >> 2) & 1, (avFl >> 3) & 1, avMove / 100.f, g_sm.dodge.sawSkill, skw);
            if (taken > 0) n += snprintf(e + n, sizeof e - n, " damaged x%ld", (long)taken);
            if (bcKind) n += snprintf(e + n, sizeof e - n, " block counter +%.1f", pbc);
            Log("STYLE EVENT: t %.0f act %u%s -> %s%s %.0f/%.0f", g_sm_clock, act, e, sm_rank_name[r1], a1 ? "" : " (idle)", gp, g_smc.rankPts[r1]);
        }
    }
    InterlockedExchange(&g_sm_rank, r1); InterlockedExchange(&g_sm_gauge, (LONG)(gg * 1000.f)); InterlockedExchange(&g_sm_vis, vis);
    if (r0 != r1 || a0 != a1) SmFeedRankLog(r0, a0, r1, a1, nh, nd, nk, nt, fight, act);
    if (!g_sm_enemy && !g_sm.dodge.inWin) avIn = 0;
    // FmFeed's early return (frame meter off) leaves the hook's pulses set; they are consumed here so a stale pulse is not a window next tick
    SmFeedPulseClear();
}
// ---- drawing (own thread) ----
#include "style_meter_draw.h"
#include "style_result_draw.h"
static BOOL CALLBACK SmFind(HWND h, LPARAM lp) { (void)lp;
    DWORD pid; GetWindowThreadProcessId(h, &pid); if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || h == g_ap_wnd || h == g_sm_wnd || h == g_sr_wnd || h == g_fm_wnd || h == g_fd_wnd || GetWindow(h, GW_OWNER)) return TRUE;
    RECT r; GetClientRect(h, &r); if (r.right < 400 || r.bottom < 300) return TRUE;
    g_sm_game = h; return FALSE;
}
// In-game drawing (DrawInGame = 1): the finished bitmap goes to Nioh3EngineFix, which draws it into the game's own frame, so OBS Game
// Capture, the Steam recorder and screenshots include it (a topmost window over the game is not part of the game's image). Without
// Nioh3EngineFix, or while its overlay is not drawing, the meter and the card use their own topmost windows as before.
typedef int (*EfLayerSetFn)(int id, int x, int y, int w, int h, int refW, int refH, const void* px, int stride, float alpha);
static EfLayerSetFn p_efLayerSet; static void (*p_efLayerHide)(int); static int (*p_efLayerLive)(void);
enum { SM_LAYER_METER = 0, SM_LAYER_CARD = 1 };
static int SmLayerOk(void) {
    static ULONGLONG nextTry; static int said = -1;
    if (!g_cfg_sm_ingame) return 0;
    if (!p_efLayerSet) {
        const ULONGLONG t = GetTickCount64(); if (t < nextTry) return 0; nextTry = t + 3000;
        HMODULE ef = N3ModA("Nioh3EngineFix"); if (!ef) ef = GetModuleHandleA("Nioh3EngineFix.dll");
        if (!ef) return 0;
        p_efLayerHide = (void (*)(int))GetProcAddress(ef, "Nioh3EngineFix_LayerHide"); p_efLayerLive = (int (*)(void))GetProcAddress(ef, "Nioh3EngineFix_LayerLive");
        EfLayerSetFn set = (EfLayerSetFn)GetProcAddress(ef, "Nioh3EngineFix_LayerSet");
        if (!set || !p_efLayerHide || !p_efLayerLive) { if (said != 2) { said = 2; Log("STYLE METER: Nioh3EngineFix has no layer API (older version) - own window, not recorded by OBS Game Capture"); } nextTry = t + 600000; return 0; }
        p_efLayerSet = set;
    }
    const int live = p_efLayerLive() != 0;
    if (live != said) { said = live; Log(live ? "STYLE METER: drawing into the game's frames through Nioh3EngineFix (OBS Game Capture records it)" : "STYLE METER: Nioh3EngineFix overlay not drawing - own window"); }
    return live;
}
static void SmLayerHide(int id) { if (p_efLayerHide) p_efLayerHide(id); }
static void SmRender(HWND wnd, const SmCanvas* c, const SmDrawSt* st, int lay, int cx, int cy, int refW, int refH) {
    const int w = c->w, h = c->h;
    HDC scr = GetDC(0), mem = CreateCompatibleDC(scr);
    uint32_t* px = 0;
    HBITMAP bmp = N3Dib32(mem, w, h, (void**)&px);
    if (bmp && px) {
        HGDIOBJ ob = SelectObject(mem, bmp);
        SmCompose(mem, px, c, st);
        GdiFlush();
        POINT src = {0, 0}; SIZE sz = {w, h};
        BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)(255 * g_cfg_sm_alpha / 100), AC_SRC_ALPHA};  // human #128855 opacity
        if (lay) p_efLayerSet(SM_LAYER_METER, cx, cy, w, h, refW, refH, px, w * 4, (float)g_cfg_sm_alpha / 100.f);
        else UpdateLayeredWindow(wnd, scr, 0, &sz, mem, &src, 0, &bf, ULW_ALPHA);
        SelectObject(mem, ob);
    }
    if (bmp) DeleteObject(bmp);
    DeleteDC(mem); ReleaseDC(0, scr);
}
// Confirm for the result card: XInput A on any pad (xinput1_4 directly, like SmPadNow; Steam Input presents PlayStation pads as XInput, so
// Cross works through it), or Enter on the keyboard. Polled from the draw thread only while the game window is in front.
static int SrConfirmDown(void) { return N3CardConfirmDown(); }  // common/card_confirm.h
// human 2026-11-26: card page switch: D-pad left / right on any pad or the arrow keys. Returns 1 on a fresh press (edge), else 0.
static int SrPageEdge(void) {
    static int was = 1; const N3XInputGetStateFn xgs = N3XInputRaw();
    int down = (GetAsyncKeyState(VK_LEFT) & 0x8000) || (GetAsyncKeyState(VK_RIGHT) & 0x8000);
    if (xgs) for (DWORD i = 0; i < 4 && !down; ++i) { uint8_t st[16] = {0}; if (xgs(i, st) == 0 && (*(uint16_t*)(st + 4) & 0x000C)) down = 1; }  // DPAD_LEFT | DPAD_RIGHT
    const int edge = down && !was; was = down; return edge;
}
// Result card window (draw thread): shows the newest g_sr_card until the player presses confirm (A / Enter; ResultShowMs > 0 also times it
// out), centred near the top of the game window. While the game is unfocused, loading or in a menu the card hides and comes back after.
// The panel is composed once per card / size; only the grade letter's motion is redrawn, then just the fade.
static void SrCardTick(int ok, int lay) {
    static LONG gen; static SrResult r; static N3CardState cs = {-1e18, -1e18, 1, 1, 0}; static int shown, w, h, settled, wasLay = -1, dirty, page;
    static HDC mem; static HBITMAP bmp; static uint32_t* px; static uint32_t* base; static RECT last;
    AcquireSRWLockShared(&g_smfx_lock);
    if (g_sr_cardGen != gen) { gen = g_sr_cardGen; r = g_sr_card; N3CardOpen(&cs, g_sr_cardT); w = 0; page = 0; }
    ReleaseSRWLockShared(&g_smfx_lock);
    const double now = SmWallMs(), age = now - cs.t0;
    const int armed = !cs.closed && ok && shown && age >= SR_ARM_MS;  // shared/result_card.h N3CardPoll (Boss Rush's end card uses the same)
    if (N3CardPoll(&cs, now, ok && shown, armed ? SrConfirmDown() : 0)) Log("STYLE RESULT: card closed by the player (confirm)");
    const int closed = cs.closed;
    const float a = N3CardAlphaNow(&cs, now, g_cfg_sr_show);
    if (lay != wasLay) { if (shown) { if (wasLay == 1) SmLayerHide(SM_LAYER_CARD); else if (g_sr_wnd) ShowWindow(g_sr_wnd, SW_HIDE); } shown = 0; dirty = 1; wasLay = lay; }
    if (!ok || a <= 0.f || !SmCardOn() || !g_sm_game) { if (shown) { if (lay) SmLayerHide(SM_LAYER_CARD); else ShowWindow(g_sr_wnd, SW_HIDE); shown = 0; } return; }
    if (!g_sr_wnd) {
        g_sr_wnd = N3OverlayCreate(L"Nioh3TrainingStyleResult");
        if (!g_sr_wnd) { Log("STYLE RESULT: card window failed (%lu)", GetLastError()); g_cfg_sr = 0; return; }
    }
    RECT cr; GetClientRect(g_sm_game, &cr); POINT o = {0, 0}; ClientToScreen(g_sm_game, &o);
    if (cr.right <= 0 || cr.bottom <= 0) return;
    int pct = g_cfg_sr_scale;  // ResultScalePct (its own size, not the meter's), but always fits the window
    { const float kf = (float)cr.bottom / 1080.f, mx1 = 0.9f * cr.bottom / SR_CARD_H / kf * 100.f, mx2 = 0.9f * cr.right / SR_CARD_W / kf * 100.f;
      if (pct > mx1) pct = (int)mx1; if (pct > mx2) pct = (int)mx2; }
    const SrGeo g = SrGeom(cr.bottom, pct);
    if (g.w != w || g.h != h || !mem) {
        if (bmp) DeleteObject(bmp); if (mem) DeleteDC(mem); free(base); bmp = 0; mem = 0; base = 0; px = 0;
        HDC scr = GetDC(0); mem = CreateCompatibleDC(scr); ReleaseDC(0, scr);
        bmp = mem ? N3Dib32(mem, g.w, g.h, (void**)&px) : 0;
        base = (uint32_t*)malloc((size_t)g.w * g.h * 4);
        if (!bmp || !px || !base) { if (bmp) DeleteObject(bmp); if (mem) DeleteDC(mem); free(base); bmp = 0; mem = 0; base = 0; px = 0; w = 0; return; }
        SelectObject(mem, bmp);
        __try { SrComposeBase(mem, px, &g, &r); GdiFlush(); } __except (EXCEPTION_EXECUTE_HANDLER) { memset(px, 0, (size_t)g.w * g.h * 4); }
        memcpy(base, px, (size_t)g.w * g.h * 4);
        w = g.w; h = g.h; settled = 0; dirty = 1;
        if (page) { __try { SrComposeBreakdown(mem, px, &g, &r); GdiFlush(); } __except (EXCEPTION_EXECUTE_HANDLER) { memcpy(px, base, (size_t)g.w * g.h * 4); } settled = 1; }
    }
    // human 2026-11-26: D-pad left / right flips between the rank page and the points breakdown (while the card is up and armed)
    if (SrPageEdge() && !closed && ok && shown && age >= SR_ARM_MS) {
        page ^= 1; dirty = 1; settled = 1;
        if (page) { __try { SrComposeBreakdown(mem, px, &g, &r); GdiFlush(); } __except (EXCEPTION_EXECUTE_HANDLER) { memcpy(px, base, (size_t)g.w * g.h * 4); } }
        else { __try { SrComposeFrame(mem, px, base, &g, &r, 1e9); } __except (EXCEPTION_EXECUTE_HANDLER) { memcpy(px, base, (size_t)g.w * g.h * 4); } }
    }
    if (!settled) {
        __try { SrComposeFrame(mem, px, base, &g, &r, age); } __except (EXCEPTION_EXECUTE_HANDLER) { memcpy(px, base, (size_t)g.w * g.h * 4); }
        if (age > SR_FADE_IN_MS + SM_UP_MS + 200) settled = 1;  // the letter's motion is over: the frame stays as it is
        dirty = 1;
    }
    const RECT want_r = {o.x + (cr.right - g.w) / 2, o.y + (cr.bottom - g.h) / 2, 0, 0};  // centred
    const float alpha = a * (float)g_cfg_sm_alpha / 100.f;
    if (lay) {  // in-game: the image only when it changed; otherwise just the fade / position / keep-alive
        GdiFlush();
        if (p_efLayerSet(SM_LAYER_CARD, want_r.left - o.x, want_r.top - o.y, g.w, g.h, cr.right, cr.bottom, dirty ? (const void*)px : 0, g.w * 4, alpha) || !dirty) dirty = 0;
        shown = 1; last = want_r;
        return;
    }
    if (!shown || want_r.left != last.left || want_r.top != last.top) {
        SetWindowPos(g_sr_wnd, HWND_TOPMOST, want_r.left, want_r.top, g.w, g.h, SWP_NOACTIVATE | SWP_SHOWWINDOW); last = want_r; shown = 1; }
    HDC scr = GetDC(0); POINT src = {0, 0}; SIZE sz = {g.w, g.h};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)(255.f * alpha), AC_SRC_ALPHA};
    UpdateLayeredWindow(g_sr_wnd, scr, 0, &sz, mem, &src, 0, &bf, ULW_ALPHA);
    ReleaseDC(0, scr);
}
static inline __attribute__((always_inline)) void SmComboSt(SmDrawSt* st, const double now) {
    // human: combo counter; after the combo ends the last count fades out over 1 s
    static int cmbShow; static double cmbEnd = -1.0;
    const int cmb = (int)g_sm_combo;
    if (cmb >= 2) { cmbShow = cmb; cmbEnd = -1.0; } else if (cmbShow && cmbEnd < 0) cmbEnd = now;
    float ca = cmbShow ? (cmbEnd < 0 ? 1.f : 1.f - (float)((now - cmbEnd) / 1000.0)) : 0.f;
    if (ca <= 0.f) { ca = 0.f; cmbShow = 0; cmbEnd = -1.0; }
    st->combo = cmbShow; st->comboA = ca;
    static LONG mileGen; static double mileT = -1e18;  // milestone banner: 1.6 s, then fades over 0.6 s
    if (g_sm_comboMileGen != mileGen) { mileGen = g_sm_comboMileGen; mileT = now; }
    const double ma = now - mileT;
    st->mileMs = ma; st->mile = (int)g_sm_comboMile; st->milePts = (int)g_sm_comboMilePts; st->mileKind = (int)g_sm_mileKind; st->versPct = (int)g_sm_versPct;
    st->mileA = ma < 0 ? 0.f : ma < 1600 ? 1.f : ma < 2200 ? 1.f - (float)((ma - 1600) / 600.0) : 0.f;
}
static DWORD WINAPI SmThread(LPVOID p) {
    (void)p;
    int palette = (int)InterlockedCompareExchange(&g_cfg_sm_classic, 0, 0); SmRankPalette(palette);
    __try { SmAtlasLoad(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_sm_atlas_dc = 0; Log("STYLE METER: atlas decode faulted, text fallback"); }
    Log("STYLE METER: rank colours %s", palette ? "classic (ClassicRankColors 1)" : "Nioh gear");
    g_sm_wnd = N3OverlayCreate(L"Nioh3TrainingStyleMeter");
    if (!g_sm_wnd) { Log("STYLE METER: overlay window failed (%lu), meter not drawn", GetLastError()); return 0; }
    Log("STYLE METER: overlay window ready");
    int shown = 0, lastRank = -1, lastGauge = -1, seenRank = -1, wasLay = 0; RECT last = {0};
    float eased = 0.f; SmShownBar bar = {-1, 0.f}; int upFrom = -1; double lastT = SmWallMs(), rankUpT = -1e18;
    for (;;) {
        Sleep(33);
        const double now = SmWallMs(), dtw = now - lastT; lastT = now;
        MSG msg; while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        {   // human 2026-12-04: 'Classic rank colors' changed: new palette, and the letter sprites are re-decoded so they are tinted with it
            const int pal = (int)InterlockedCompareExchange(&g_cfg_sm_classic, 0, 0);
            if (pal != palette) {
                palette = pal; SmRankPalette(pal);
                if (g_sm_atlas_dc) DeleteDC(g_sm_atlas_dc); if (g_sm_atlas_bmp) DeleteObject(g_sm_atlas_bmp); g_sm_atlas_dc = 0; g_sm_atlas_bmp = 0;
                __try { SmAtlasLoad(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_sm_atlas_dc = 0; Log("STYLE METER: atlas decode faulted, text fallback"); }
                Log("STYLE METER: rank colours now %s", pal ? "classic" : "Nioh gear");
                lastRank = -1;  // redraw
            }
        }
        if (!g_sm_game || !IsWindow(g_sm_game)) { g_sm_game = 0; EnumWindows(SmFind, 0); }
        const int gameOk = g_sm_game && !IsIconic(g_sm_game);
        const int fg = gameOk && (GetForegroundWindow() == g_sm_game || g_cfg_fm_unfocused);
        const uint8_t* lgs = GameState(); const int loading = lgs && lgs[2];
        const int menu = GateMenuOpen();
        const int lay = SmLayerOk();
        SrCardTick(g_cfg_sm && gameOk && fg && !loading && !menu, lay);
        if (lay != wasLay) { if (shown) { if (wasLay) SmLayerHide(SM_LAYER_METER); else ShowWindow(g_sm_wnd, SW_HIDE); } shown = 0; wasLay = lay; }
        const int want = g_cfg_sm && g_cfg_sm_show && g_sm_vis && gameOk && fg && !loading && !menu && !OvGameMenuHide();  // ShowMeter 0: card only; human #156704 game menus
        if (!want) { if (shown) { if (lay) SmLayerHide(SM_LAYER_METER); else ShowWindow(g_sm_wnd, SW_HIDE); shown = 0; } continue; }
        RECT cr; GetClientRect(g_sm_game, &cr); POINT o = {0, 0}; ClientToScreen(g_sm_game, &o);
        if (cr.right <= 0 || cr.bottom <= 0) continue;
        const SmCanvas cv = SmCanvasGeom(cr.bottom, g_cfg_sm_pops); const SmGeo g = cv.g;
        // human: default place top left, below the game's health / Ki bars and the FPS counter, away from the fight: box right edge at 200/1000
        // of the width (room for the widest pop-ups), letter centre at 270/1000 of the height
        const int rx = N3PlaceAnchor(cr.right, g_cfg_sm_x, cr.right * SM_DEF_X / 1000);  // shared/hud_place.h (the Boss Rush HUD uses the same)
        const int cy = N3PlaceAnchor(cr.bottom, g_cfg_sm_y, cr.bottom * SM_DEF_Y / 1000);
        const int left = o.x + rx - g.w, top = o.y + cy - (int)(SM_LETTER_H_1080P * SM_LK * SM_SIZE_K * (float)cr.bottom / 1080.f * (float)g_cfg_sm_scale / 100.f) / 2 - g.pad;
        RECT want_r = {left - cv.mx, top - cv.my, left - cv.mx + cv.w, top - cv.my + cv.h};  // same meter position, margin around it
        const int rank = (int)g_sm_rank, gauge = (int)g_sm_gauge;
        // #127085 motion: rank-up bounce (seen here), shake (big bonus, game thread), glow at S+, eased fill
        // #127253 the bar fills to the end before the shown rank steps up (motion on); without motion the real rank shows at once
        int showRank = rank;
        if (g_cfg_sm_motion) { const int was = bar.rank; if (SmBarStep(&bar, rank, (float)gauge, dtw)) { rankUpT = now; upFrom = was; } showRank = bar.rank; eased = bar.g; }
        else { if (seenRank >= 0 && rank > seenRank) rankUpT = now; bar.rank = rank; bar.g = (float)gauge; }
        seenRank = rank;
        SmDrawSt st; memset(&st, 0, sizeof st); st.upMs = -1.0; st.prevRank = -1;  // #127299 no transition unless motion sets it
        st.rank = showRank; st.now = now; st.lifeMs = g_cfg_sm_popms; st.scale = 1.f;
        double shakeT;
        AcquireSRWLockShared(&g_smfx_lock); shakeT = g_smfx_shakeT; ReleaseSRWLockShared(&g_smfx_lock);
        if (g_cfg_sm_pops) {
            AcquireSRWLockExclusive(&g_smfx_lock); SmPopPrune(&g_smfx_q, now, g_cfg_sm_popms);
            st.npops = g_smfx_q.n; memcpy(st.pops, g_smfx_q.p, sizeof st.pops); ReleaseSRWLockExclusive(&g_smfx_lock);
        }
        if (g_cfg_sm_motion) {
            st.scale = 1.f; st.upMs = now - rankUpT; st.prevRank = upFrom; SmShake(now - shakeT, &st.dx, &st.dy); st.glow = 0.f;  // #127149 glow removed
        } else eased = (float)gauge;
        st.gauge = eased;
        SmComboSt(&st, now);
        const int anim = st.npops > 0 || st.scale != 1.f || st.dx != 0.f || st.dy != 0.f || st.glow > 0.f || eased != (float)gauge || showRank != rank || (st.upMs >= 0.0 && st.upMs < SM_UP_MS) || (st.comboA > 0.f && st.comboA < 1.f) || (st.mileMs >= 0 && st.mileMs < 2300);
        const int gpx = (int)(sm_atlas_gauge_fill[2] * g.k) * gauge / 1000;  // redraw only when the gauge moves a pixel (or something animates)
        if (!shown || memcmp(&want_r, &last, sizeof last)) {
            if (!lay) SetWindowPos(g_sm_wnd, HWND_TOPMOST, want_r.left, want_r.top, cv.w, cv.h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            last = want_r; shown = 1; lastRank = -1;
        }
        static int wasAnim, lastAlpha = -1;
        static int lastCombo = -1;
        if (showRank != lastRank || gpx != lastGauge || anim || wasAnim || g_cfg_sm_alpha != lastAlpha || st.combo != lastCombo) {
            lastRank = showRank; lastGauge = gpx; wasAnim = anim; lastAlpha = g_cfg_sm_alpha; lastCombo = st.combo;
            __try { SmRender(g_sm_wnd, &cv, &st, lay, want_r.left - o.x, want_r.top - o.y, cr.right, cr.bottom); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        } else if (lay) p_efLayerSet(SM_LAYER_METER, want_r.left - o.x, want_r.top - o.y, cv.w, cv.h, cr.right, cr.bottom, 0, 0, (float)g_cfg_sm_alpha / 100.f);  // keep it alive
    }
}

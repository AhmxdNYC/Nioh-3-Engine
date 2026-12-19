// Nioh3EnemyAI.dll (TASK #195909).
// Bodies from aggro.h and boss_ai_cd.h. The loader maps this before Training.
// Training resolves the table. It does not link us.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "../shared/ea_abi.h"
#include "../common/gamerva.h"
#include "../shared/hookchain.h"
#include "../common/mod_base.h"

static EaHost g_eah;
static void (*const EaFileLog)(const char*, ...) = Log;

#undef Log
#define Log(...) do { if (g_eah.Log) g_eah.Log(__VA_ARGS__); } while (0)

#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../shared/pattern_skip.h"
#include "../boss_moves.h"

#define N3T_SLOTS 26
#define MV_CHASE_MAX (N3T_SLOTS + 1)
#define SPH_TRAINING (-1)
#define N3T_API static

static EaTr* g_ea_tr;
static EaIh* g_ea_ih;
static EaBm* g_ea_bm;
static EaBh* g_ea_bh;
static EaSph* g_ea_sph;
static EaDr* g_ea_dr;
static volatile LONG* g_ea_dr_state;
static volatile LONG* g_ea_ih_drill_ai;
static volatile LONG* g_ea_ih_chase_t;
static volatile LONG* g_ea_dr_hold;
static volatile LONG* g_ea_slot_aggro;
static uint64_t* g_ea_slot_act;
static uint32_t* g_ea_slot_chr;
static float (*g_ea_slot_sp)[4];
static int* g_ea_slot_sp_ok;
static int* g_ea_slot_ih;
static volatile uint64_t* g_ea_mv_chase;
static volatile LONG* g_ea_rep_seq;
static int* g_ea_rep_phase;

#define g_tr (*g_ea_tr)
#define g_ih (*g_ea_ih)
#define g_bm (*g_ea_bm)
#define g_bh (*g_ea_bh)
#define g_sph g_ea_sph
#define g_dr (*g_ea_dr)
#define g_dr_state (*g_ea_dr_state)
#define g_ih_drill_ai (*g_ea_ih_drill_ai)
#define g_ih_chase_t (*g_ea_ih_chase_t)
#define g_dr_hold (*g_ea_dr_hold)
#define g_slot_aggro g_ea_slot_aggro
#define g_slot_act g_ea_slot_act
#define g_slot_chr g_ea_slot_chr
#define g_slot_sp g_ea_slot_sp
#define g_slot_sp_ok g_ea_slot_sp_ok
#define g_slot_ih g_ea_slot_ih
#define g_mv_chase g_ea_mv_chase
#define g_rep_seq g_ea_rep_seq
#define g_rep_phase g_ea_rep_phase

static int (*SlotOf)(uint64_t a);
static int (*SlotAlive)(int s);
static int (*IhAlive)(uint64_t actor);
static uint32_t (*MvRepeatId)(uint32_t chr);
static int (*MvSeqBusy)(uint32_t chr);
static int (*MvRepFind)(uint32_t chr);
static int (*Nioh3Training_GetMoveRepeatSeq)(uint32_t chr);

static uint64_t PercOf(uint64_t actor, uint64_t* comp, uint64_t* ai) {
    uint64_t c = 0, a = 0, p = 0;
    if (!actor || !Rd64(actor + 0x3B0, &c) || !c || !Rd64(c + 0x50, &a) || !a || !Rd64(a + 0x10, &p)) return 0;
    if (comp) *comp = c; if (ai) *ai = a; return p;
}
static uint64_t PercEntry(uint64_t perc, int i) { return ((uint64_t (*)(uint64_t, int))(B + Grva(0x20A6F0)))(perc, i); }
static int PercFind(uint64_t perc, uint64_t who) { for (int i = 0; i < 8; ++i) if (who && PercEntry(perc, i) == who) return i; return -1; }
static void IhNativeAi(uint64_t actor, int on) { ((void (*)(uint64_t))(B + (on ? Grva(0x66982C) : Grva(0x668D74))))(actor); }
static uint32_t IhReadAction(uint64_t ctrl) { return ((uint32_t (*)(uint64_t))(B + Grva(0x358528)))(ctrl); }
static __attribute__((noinline)) int BhAiOn(uint64_t a) {
    uint64_t c = 0, ai = 0; uint32_t f = 0;
    if (!Rd64(a + 0x3B0, &c) || !c || !Rd64(c + 0x50, &ai) || !ai) return -1;
    __try { f = *(volatile uint32_t*)(ai + 0x1574); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return f != 0;
}
static __attribute__((noinline)) uint32_t ActIdOf(uint64_t ctrl) {
    uint64_t p = 0;
    if (!ctrl || !Rd64(ctrl + 0xE8, &p)) return 0xFFFFFFFFu;
    if (!p) return 0xFFFF;
    __try { return *(volatile uint32_t*)p; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0xFFFFFFFFu; }
}
static int SphChaseWanted(int wasChasing, float d, float range, int busy) {
    if (wasChasing) return d > range;
    return !busy && d > range + 100.0f;
}

#include "../training/boss_ai/aggro.h"
#include "../training/boss_ai/boss_ai_cd.h"

static EnemyAiApi g_ea_api;
static int g_ea_api_ready;

static void EaAggroFaultImpl(void) { g_ag_off = 1; }
static void EaSetAggroCfgImpl(int on, int range, int face, int walkMs) {
    g_cfg_aggro = on;
    g_cfg_aggro_range = range;
    g_cfg_aggro_face = face;
    g_cfg_aggro_walk_ms = walkMs;
}
static int EaCfgAggroImpl(void) { return g_cfg_aggro; }
static long EaAcdStateImpl(void) { return g_acd_state; }
static long EaRecStateImpl(void) { return g_ea_state; }

static void FillApi(void) {
    g_ea_api.Tick = AggroTick;
    g_ea_api.ResetPos = ResetPosTick;
    g_ea_api.DrillFace = AgDrillFace;
    g_ea_api.SeqFace = AgSeqFace;
    g_ea_api.DrillEnd = AgDrillEnd;
    g_ea_api.AggroFault = EaAggroFaultImpl;
    g_ea_api.SetAggroCfg = EaSetAggroCfgImpl;
    g_ea_api.CfgAggro = EaCfgAggroImpl;
    g_ea_api.GetBossAggro = Nioh3Training_GetBossAggro;
    g_ea_api.SetBossAggro = Nioh3Training_SetBossAggro;
    g_ea_api.GetSlotAggro = Nioh3Training_GetSlotAggro;
    g_ea_api.SetSlotAggro = Nioh3Training_SetSlotAggro;
    g_ea_api.ResetBossPos = Nioh3Training_ResetBossPos;
    g_ea_api.ResetSlotPos = Nioh3Training_ResetSlotPos;
    g_ea_api.Publish = AcdPublish;
    g_ea_api.ScopeParse = AcdScopeParse;
    g_ea_api.InstallCooldown = AcdInstall;
    g_ea_api.SetGroupLog = GtSetLog;
    g_ea_api.SetGroupAll = GtSetAll;
    g_ea_api.InstallGroupAll = GtAllInstall;
    g_ea_api.InstallAttackTimer = AtkInstall;
    g_ea_api.InstallRecovery = EaInstall;
    g_ea_api.InstallAlgoTimer = TmrInstall;
    g_ea_api.Place = BossPlace;
    g_ea_api.AcdState = EaAcdStateImpl;
    g_ea_api.RecState = EaRecStateImpl;
}

__declspec(dllexport) EnemyAiApi* Nioh3EnemyAI_GetApi(void) {
    if (!g_ea_api_ready) { FillApi(); g_ea_api_ready = 1; }
    return &g_ea_api;
}

__declspec(dllexport) void Nioh3EnemyAI_Attach(const EaHost* h) {
    if (!h) return;
    g_eah = *h;
    g_ea_tr = h->tr;
    g_ea_ih = h->ih;
    g_ea_bm = h->bm;
    g_ea_bh = h->bh;
    g_ea_sph = h->sph;
    g_ea_dr = h->dr;
    g_ea_dr_state = h->dr_state;
    g_ea_ih_drill_ai = h->ih_drill_ai;
    g_ea_ih_chase_t = h->ih_chase_t;
    g_ea_dr_hold = h->dr_hold;
    g_ea_slot_aggro = h->slot_aggro;
    g_ea_slot_act = h->slot_act;
    g_ea_slot_chr = h->slot_chr;
    g_ea_slot_sp = h->slot_sp;
    g_ea_slot_sp_ok = h->slot_sp_ok;
    g_ea_slot_ih = h->slot_ih;
    g_ea_mv_chase = h->mv_chase;
    g_ea_rep_seq = h->rep_seq;
    g_ea_rep_phase = h->rep_phase;
    SlotOf = h->SlotOf;
    SlotAlive = h->SlotAlive;
    IhAlive = h->IhAlive;
    MvRepeatId = h->MvRepeatId;
    MvSeqBusy = h->MvSeqBusy;
    MvRepFind = h->MvRepFind;
    Nioh3Training_GetMoveRepeatSeq = h->GetMoveRepeatSeq;
    if (!g_ea_api_ready) { FillApi(); g_ea_api_ready = 1; }
}

// Boss Rush move cancelling (resolved by name, so an older Training or EnemyAI simply has none): arm the decide-frame hook at stock at
// game start, then set its pct live while a rush runs and back after it.
__declspec(dllexport) int Nioh3EnemyAI_RecoveryArm(void) { return EaArmStock(); }
__declspec(dllexport) int Nioh3EnemyAI_RecoverySetLive(int pct) { return EaSetLive(pct); }
// Boss Rush move-cancel lockout: chance % per attack + cooldown ms after a cancel (100 / 0 = off); Report logs the counts per boss
// (one fight) and clears them.
__declspec(dllexport) int Nioh3EnemyAI_RecoverySetGate(int chancePct, int cooldownMs) { return EaSetGate(chancePct, cooldownMs); }
__declspec(dllexport) int Nioh3EnemyAI_RecoveryGateReport(const char* why) { return EaGateReport(why); }

__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    (void)api;
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandle(NULL);
        GetModuleFileNameA(0, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        GrInit(B, EaFileLog);
        EaFileLog("Nioh3EnemyAI loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}

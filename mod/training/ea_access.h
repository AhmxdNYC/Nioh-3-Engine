// Training side of the EnemyAI split (TASK #195909). Included once from training.c,
// before the training headers. Call sites keep the old names. Until Nioh3EnemyAI.dll
// resolves, aggro stays off and attack cooldowns stay stock.
#ifndef N3_EA_ACCESS_H
#define N3_EA_ACCESS_H
#include "../shared/ea_abi.h"
#include <string.h>

static EnemyAiApi* g_ea_p;
static int g_ea_miss;
static volatile LONG g_ea_lock;
static volatile LONG g_ea_ready;
static DWORD g_ea_t0;
static int g_ea_inst_done;

static int g_ea_cfg_set, g_ea_cfg_on, g_ea_cfg_range, g_ea_cfg_face, g_ea_cfg_walk;
static int g_ea_cd_set, g_ea_cd_pct, g_ea_cd_scope;
static int g_ea_atk_set, g_ea_atk_pct;
static int g_ea_rec_set, g_ea_rec_pct;
static int g_ea_tmr_set, g_ea_tmr_pct;
static int g_ea_gt_log_set, g_ea_gt_log;
static int g_ea_gt_all_set, g_ea_gt_all;
static int g_ea_gt_inst_set;
// Boss Rush move cancelling drives the existing [BossAI] AttackRecoveryPct decide-frame hook live and puts the ini value back after.
// The hook is in when AttackRecoveryPct != 100 installed it (its own path, EaInstall), or [BossAI] RushMoveCancel = 1 (the default
// below) arms the same hook at 100 at game start when Boss Rematch (Boss Rush) is installed. At 100 every patched load returns the
// game's own value (boss_ai_cd_test "stock at 100"), and it only arms when all five sites match this build (3.00.01 / 3.00.02 checked);
// otherwise one log line and nothing is patched. Exports by name: an older EnemyAI has none.
#define N3_RUSH_MOVE_CANCEL_DEFAULT 1  /* [BossAI] RushMoveCancel when the ini has no value (0 = never arm at 100) */
static int g_ea_rush_arm_set, g_ea_rush_arm;
static int (*g_ea_rec_live)(int);
static int (*g_ea_rec_gate)(int, int);          // Boss Rush move-cancel lockout (older EnemyAI: none)
static int (*g_ea_rec_report)(const char*);
// Boss Rematch installed: loaded already, or its file in the layout-2 Mods folder / the game root (it may load after Training)
static int EaBossRematchPresent(void) {
    if (GetModuleHandleA("Nioh3BossRematch.dll") || GetModuleHandleA("Nioh3BossRematch.asi")) return 1;
    char root[MAX_PATH] = {0};
    DWORD n = GetModuleFileNameA(NULL, root, MAX_PATH);
    while (n && root[n - 1] != '\\') --n;
    root[n] = 0;
    static const char* const kRel[] = {"Mods\\BossRematch\\Nioh3BossRematch.dll", "Nioh3BossRematch.asi"};
    for (int i = 0; i < 2; ++i) {
        char f[MAX_PATH * 2];
        snprintf(f, sizeof f, "%s%s", root, kRel[i]);
        if (GetFileAttributesA(f) != INVALID_FILE_ATTRIBUTES) return 1;
    }
    return 0;
}
static void EaRushArmNow(void) {
    HMODULE m = GetModuleHandleW(L"Nioh3EnemyAI.dll");
    if (!m) return;
    int (*arm)(void) = (int (*)(void))GetProcAddress(m, "Nioh3EnemyAI_RecoveryArm");
    g_ea_rec_live = (int (*)(int))GetProcAddress(m, "Nioh3EnemyAI_RecoverySetLive");
    g_ea_rec_gate = (int (*)(int, int))GetProcAddress(m, "Nioh3EnemyAI_RecoverySetGate");
    g_ea_rec_report = (int (*)(const char*))GetProcAddress(m, "Nioh3EnemyAI_RecoveryGateReport");
    if (!arm || !g_ea_rec_live) { g_ea_rec_live = 0; Log("Boss Rush move cancelling: EnemyAI.dll too old (no live decide frame)"); return; }
    const int pct = g_ea_rec_set ? g_ea_rec_pct : 100;
    if (pct != 100) { Log("Boss Rush move cancelling: drives [BossAI] AttackRecoveryPct (hook installed by it at %d %%)", pct); return; }
    if (!g_ea_rush_arm) { Log("Boss Rush move cancelling: off ([BossAI] RushMoveCancel = 0, AttackRecoveryPct 100 = hook not installed)"); return; }
    if (!EaBossRematchPresent()) { Log("Boss Rush move cancelling: not armed (Boss Rematch is not installed)"); return; }
    Log("Boss Rush move cancelling: AttackRecoveryPct hook %s", arm() ? "armed at 100 (stock: the game's own decide frame until a rush sets it)" : "not armed (sites do not match this build, see AGGREA; stock)");
}
// Boss Rush: the decide-frame pct while a rush runs, or the ini value (AttackRecoveryPct, 100 = stock) after it. 0 = not available.
static int EaRecoveryLive(int pct) {
    if (!g_ea_ready || !g_ea_rec_live) return 0;  // EaSetLive answers 0 when the AttackRecoveryPct hook is not in
    if (pct <= 0) pct = g_ea_rec_set ? g_ea_rec_pct : 100;
    return g_ea_rec_live(pct);
}
// Boss Rush: the cancel lockout (chance %, cooldown ms; 100 / 0 = off). 0 = not available (older EnemyAI).
// last move-cancel gate sent (RushDebugHud reads it; the per-boss counts live in Nioh3EnemyAI.dll and are logged by its gate report)
static volatile LONG g_ea_gate_chance_sent, g_ea_gate_cd_sent, g_ea_gate_ok_sent;
static int EaRecoveryGate(int chance, int cdMs) {
    const int ok = g_ea_ready && g_ea_rec_gate ? g_ea_rec_gate(chance, cdMs) : 0;
    InterlockedExchange(&g_ea_gate_chance_sent, chance); InterlockedExchange(&g_ea_gate_cd_sent, cdMs); InterlockedExchange(&g_ea_gate_ok_sent, ok);
    return ok;
}
// Boss Rush: one fight is over: log the cancel counts per boss and clear them.
static void EaRecoveryGateReport(const char* why) { if (g_ea_ready && g_ea_rec_report) g_ea_rec_report(why); }

static int SlotOf(uint64_t a);
static int SlotAlive(int s);
static int IhAlive(uint64_t actor);
static uint32_t MvRepeatId(uint32_t chr);
static int MvSeqBusy(uint32_t chr);
static int MvRepFind(uint32_t chr);
__declspec(dllexport) int Nioh3Training_GetMoveRepeatSeq(uint32_t chr);
static void EaFillHost(EaHost* h);
static int EaPublish(void);

static void EaApplySaved(void) {
    if (!g_ea_p || g_ea_inst_done) return;
    g_ea_inst_done = 1;
    if (g_ea_cfg_set && g_ea_p->SetAggroCfg) g_ea_p->SetAggroCfg(g_ea_cfg_on, g_ea_cfg_range, g_ea_cfg_face, g_ea_cfg_walk);
    if (g_ea_cd_set && g_ea_p->InstallCooldown) g_ea_p->InstallCooldown(g_ea_cd_pct, g_ea_cd_scope);
    if (g_ea_gt_log_set && g_ea_p->SetGroupLog) g_ea_p->SetGroupLog(g_ea_gt_log);
    if (g_ea_gt_all_set && g_ea_p->SetGroupAll) g_ea_p->SetGroupAll(g_ea_gt_all);
    if (g_ea_gt_inst_set && g_ea_p->InstallGroupAll) g_ea_p->InstallGroupAll();
    if (g_ea_atk_set && g_ea_p->InstallAttackTimer) g_ea_p->InstallAttackTimer(g_ea_atk_pct);
    if (g_ea_rec_set && g_ea_p->InstallRecovery) g_ea_p->InstallRecovery(g_ea_rec_pct);
    if (g_ea_tmr_set && g_ea_p->InstallAlgoTimer) g_ea_p->InstallAlgoTimer(g_ea_tmr_pct);
    if (g_ea_rush_arm_set) EaRushArmNow();  // after InstallRecovery: an ini pct already installed is kept as is
}

static int EaPublish(void) {
    if (g_ea_ready) return 1;
    if (InterlockedCompareExchange(&g_ea_lock, 1, 0) != 0) return g_ea_ready;
    int ok = 0;
    HMODULE m = GetModuleHandleW(L"Nioh3EnemyAI.dll");
    if (m) {
        EnemyAiApi* (*getApi)(void) = (EnemyAiApi* (*)(void))GetProcAddress(m, "Nioh3EnemyAI_GetApi");
        void (*attach)(const EaHost*) = (void (*)(const EaHost*))GetProcAddress(m, "Nioh3EnemyAI_Attach");
        EnemyAiApi* api = (getApi && attach) ? getApi() : 0;
        if (api) {
            EaHost h;
            memset(&h, 0, sizeof h);
            h.Log = Log;
            EaFillHost(&h);
            attach(&h);
            g_ea_p = api;
            ok = 1;
            g_ea_miss = 0;
            InterlockedExchange(&g_ea_ready, 1);
            Log("EnemyAI.dll attached after %lu ms (thread %lu)", GetTickCount() - g_ea_t0, GetCurrentThreadId());
            EaApplySaved();
        }
    }
    if (!ok) InterlockedExchange(&g_ea_lock, 0);
    return ok;
}

static void EaPublishRetry(void) {
    if (g_ea_ready) return;
    if (!g_ea_t0) g_ea_t0 = GetTickCount();
    if (GetTickCount() - g_ea_t0 > 60000) return;
    EaPublish();
}

// One refusal after the 60 s load window. Ticks stay quiet.
static void EaRefuseOnce(void) {
    if (g_ea_miss || !g_ea_t0 || GetTickCount() - g_ea_t0 <= 60000) return;
    g_ea_miss = 1;
    Log("enemy AI refused: EnemyAI.dll is not loaded");
}

static int EaReady(void) {
    if (!g_ea_ready) EaPublish();
    return g_ea_ready && g_ea_p;
}

static __attribute__((noinline)) void AggroTick(void) {
    if (!g_ea_ready) {
        if (!g_ea_t0 || GetTickCount() - g_ea_t0 <= 60000 || !g_ea_miss) EaPublish();
        if (!g_ea_ready) { EaRefuseOnce(); return; }
    }
    if (g_ea_p && g_ea_p->Tick) g_ea_p->Tick();
}
static __attribute__((noinline)) void ResetPosTick(void) {
    if (!EaReady()) return;
    if (g_ea_p->ResetPos) g_ea_p->ResetPos();
}
static __attribute__((noinline)) void AgDrillFace(uint64_t a) {
    if (!EaReady()) return;
    if (g_ea_p->DrillFace) g_ea_p->DrillFace(a);
}
static __attribute__((noinline)) void AgSeqFace(uint64_t st) {
    if (!EaReady()) return;
    if (g_ea_p->SeqFace) g_ea_p->SeqFace(st);
}
static __attribute__((noinline)) void AgDrillEnd(const char* why) {
    if (!EaReady()) return;
    if (g_ea_p->DrillEnd) g_ea_p->DrillEnd(why);
}
static void EaAggroFault(void) {
    if (!EaReady()) return;
    if (g_ea_p->AggroFault) g_ea_p->AggroFault();
}
static void EaSetAggroCfg(int on, int range, int face, int walkMs) {
    g_ea_cfg_on = on; g_ea_cfg_range = range; g_ea_cfg_face = face; g_ea_cfg_walk = walkMs; g_ea_cfg_set = 1;
    if (EaReady() && g_ea_p->SetAggroCfg) g_ea_p->SetAggroCfg(on, range, face, walkMs);
}
static int EaCfgAggro(void) {
    if (EaReady() && g_ea_p->CfgAggro) return g_ea_p->CfgAggro();
    return g_ea_cfg_set ? g_ea_cfg_on : 0;
}
static __attribute__((noinline)) void AcdPublish(const AcdBoss* list, int n) {
    if (!EaReady()) return;
    if (g_ea_p->Publish) g_ea_p->Publish(list, n);
}
static __attribute__((noinline)) int AcdScopeParse(const char* v) {
    if (EaReady() && g_ea_p->ScopeParse) return g_ea_p->ScopeParse(v);
    if (!v) return ACD_SCOPE_BOSS;
    while (*v == ' ' || *v == '\t') ++v;
    const char a[] = "all";
    int i = 0;
    for (; i < 3; ++i) if (!v[i] || (v[i] | 0x20) != a[i]) return ACD_SCOPE_BOSS;
    for (v += 3; *v; ++v) if (*v != ' ' && *v != '\t' && *v != '\r' && *v != '\n') return ACD_SCOPE_BOSS;
    return ACD_SCOPE_ALL;
}
static __attribute__((noinline)) int AcdInstall(int pct, int scope) {
    g_ea_cd_pct = pct; g_ea_cd_scope = scope; g_ea_cd_set = 1;
    if (EaReady() && g_ea_p->InstallCooldown) return g_ea_p->InstallCooldown(pct, scope);
    EaRefuseOnce();
    return 0;
}
static __attribute__((noinline)) void GtSetLog(int on) {
    g_ea_gt_log = on; g_ea_gt_log_set = 1;
    if (EaReady() && g_ea_p->SetGroupLog) g_ea_p->SetGroupLog(on);
}
static __attribute__((noinline)) void GtSetAll(int on) {
    g_ea_gt_all = on; g_ea_gt_all_set = 1;
    if (EaReady() && g_ea_p->SetGroupAll) g_ea_p->SetGroupAll(on);
}
static __attribute__((noinline)) int GtAllInstall(void) {
    g_ea_gt_inst_set = 1;
    if (EaReady() && g_ea_p->InstallGroupAll) return g_ea_p->InstallGroupAll();
    EaRefuseOnce();
    return 0;
}
static __attribute__((noinline)) int AtkInstall(int pct) {
    g_ea_atk_pct = pct; g_ea_atk_set = 1;
    if (EaReady() && g_ea_p->InstallAttackTimer) return g_ea_p->InstallAttackTimer(pct);
    EaRefuseOnce();
    return 0;
}
static __attribute__((noinline)) int EaInstall(int pct) {
    g_ea_rec_pct = pct; g_ea_rec_set = 1;
    if (EaReady() && g_ea_p->InstallRecovery) return g_ea_p->InstallRecovery(pct);
    EaRefuseOnce();
    return 0;
}
static __attribute__((noinline)) void EaRushArm(int on) {
    g_ea_rush_arm = on != 0; g_ea_rush_arm_set = 1;
    if (EaReady()) EaRushArmNow();
}
static __attribute__((noinline)) int TmrInstall(int pct) {
    g_ea_tmr_pct = pct; g_ea_tmr_set = 1;
    if (EaReady() && g_ea_p->InstallAlgoTimer) return g_ea_p->InstallAlgoTimer(pct);
    EaRefuseOnce();
    return 0;
}
static __attribute__((noinline)) int BossPlace(uint64_t a, const float* p3, float yawDeg, const char* who) {
    if (EaReady() && g_ea_p->Place) return g_ea_p->Place(a, p3, yawDeg, who);
    EaRefuseOnce();
    return 0;
}
static int EaCdHooksLive(void) {
    if (!EaReady()) return 0;
    long acd = g_ea_p->AcdState ? g_ea_p->AcdState() : 0;
    long rec = g_ea_p->RecState ? g_ea_p->RecState() : 0;
    return acd == 1 || rec == 1;
}

__declspec(dllexport) int Nioh3Training_GetBossAggro(void) {
    if (EaReady() && g_ea_p->GetBossAggro) return g_ea_p->GetBossAggro();
    return 0;
}
__declspec(dllexport) int Nioh3Training_SetBossAggro(int on, int persist) {
    if (EaReady() && g_ea_p->SetBossAggro) return g_ea_p->SetBossAggro(on, persist);
    EaRefuseOnce();
    return 0;
}
__declspec(dllexport) int Nioh3Training_GetSlotAggro(int s) {
    if (EaReady() && g_ea_p->GetSlotAggro) return g_ea_p->GetSlotAggro(s);
    return 0;
}
__declspec(dllexport) int Nioh3Training_SetSlotAggro(int s, int on) {
    if (EaReady() && g_ea_p->SetSlotAggro) return g_ea_p->SetSlotAggro(s, on);
    EaRefuseOnce();
    return 0;
}
__declspec(dllexport) int Nioh3Training_ResetBossPos(void) {
    if (EaReady() && g_ea_p->ResetBossPos) return g_ea_p->ResetBossPos();
    EaRefuseOnce();
    return 0;
}
__declspec(dllexport) int Nioh3Training_ResetSlotPos(int s) {
    if (EaReady() && g_ea_p->ResetSlotPos) return g_ea_p->ResetSlotPos(s);
    EaRefuseOnce();
    return 0;
}

#endif

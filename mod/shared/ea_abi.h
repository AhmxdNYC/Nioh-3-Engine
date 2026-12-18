// EnemyAI ABI (TASK #195909). Training calls Nioh3EnemyAI.dll through this table.
// No import library. A missing table leaves aggro off and attack cooldowns stock.
#ifndef N3_EA_ABI_H
#define N3_EA_ABI_H
#include <stdint.h>
#include <windows.h>

#define ACD_SCOPE_BOSS 0
#define ACD_SCOPE_ALL 1
#define ACD_BOSS_MAX 12
typedef struct AcdBoss { uint64_t ai, actor; uint32_t chr; char name[48]; } AcdBoss;

// Layout copies of the Training objects aggro.h reads. Field order matches the
// static definitions those objects replace (training_spawn.h, idle_hold.h,
// training_boss_mode.h, training_entry_cover.h, training_actors.h, drill.h).
typedef struct EaTr {
    int active, round, nodeath, beaten, hasStart, bodyGone, lost, practice, arena;
    uint32_t chr, bgm;
    char tok[32];
    DWORD tCmd, tWin, tBeat, tRespawn, tReport, tFade, tFadeAt;
    uint64_t fadeAct;
    float pp[4], bp[3], face;
} EaTr;
typedef struct EaIh {
    int phase, owns_ai;
    LONG epoch;
    uint32_t handle, chr;
    uint64_t actor, ctrl;
    DWORD started, recheck;
} EaIh;
typedef struct EaBm {
    int active;
    uint32_t id;
    int v0, diff, await;
    uint32_t seq;
    uint64_t actor;
    DWORD t0, last, since;
} EaBm;
typedef struct EaBh {
    uint32_t h;
    uint64_t a;
    DWORD t0, tVis, tReapply;
    int phase, nOff, logged;
} EaBh;
typedef struct EaSph {
    uint64_t a;
    DWORD t0, tRe;
    int ms, phase, nOff, sess, chase;
} EaSph;
typedef struct EaDr {
    uint32_t chr, id, last, before;
    uint64_t ctrl;
    int phase, fails, seen;
    DWORD tEnd, tForce, tLast;
    LONG n;
} EaDr;

typedef struct EnemyAiApi {
    void (*Tick)(void);
    void (*ResetPos)(void);
    void (*DrillFace)(uint64_t a);
    void (*SeqFace)(uint64_t st);
    void (*DrillEnd)(const char* why);
    void (*AggroFault)(void);
    void (*SetAggroCfg)(int on, int range, int face, int walkMs);
    int (*CfgAggro)(void);
    int (*GetBossAggro)(void);
    int (*SetBossAggro)(int on, int persist);
    int (*GetSlotAggro)(int s);
    int (*SetSlotAggro)(int s, int on);
    int (*ResetBossPos)(void);
    int (*ResetSlotPos)(int s);
    void (*Publish)(const AcdBoss* list, int n);
    int (*ScopeParse)(const char* v);
    int (*InstallCooldown)(int pct, int scope);
    void (*SetGroupLog)(int on);
    void (*SetGroupAll)(int on);
    int (*InstallGroupAll)(void);
    int (*InstallAttackTimer)(int pct);
    int (*InstallRecovery)(int pct);
    int (*InstallAlgoTimer)(int pct);
    int (*Place)(uint64_t a, const float* p3, float yawDeg, const char* who);
    long (*AcdState)(void);
    long (*RecState)(void);
} EnemyAiApi;

// Filled by Training at attach. The DLL does not link Training.
typedef struct EaHost {
    void (*Log)(const char* fmt, ...);
    int (*SlotOf)(uint64_t a);
    int (*SlotAlive)(int s);
    int (*IhAlive)(uint64_t actor);
    uint32_t (*MvRepeatId)(uint32_t chr);
    int (*MvSeqBusy)(uint32_t chr);
    int (*MvRepFind)(uint32_t chr);
    int (*GetMoveRepeatSeq)(uint32_t chr);
    EaTr* tr;
    EaIh* ih;
    EaBm* bm;
    EaBh* bh;
    EaSph* sph;
    EaDr* dr;
    volatile LONG* dr_state;
    volatile LONG* ih_drill_ai;
    volatile LONG* ih_chase_t;
    volatile LONG* dr_hold;
    volatile LONG* slot_aggro;
    uint64_t* slot_act;
    uint32_t* slot_chr;
    float (*slot_sp)[4];
    int* slot_sp_ok;
    int* slot_ih;
    volatile uint64_t* mv_chase;
    volatile LONG* rep_seq;
    int* rep_phase;
} EaHost;

#endif

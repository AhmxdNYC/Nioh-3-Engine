// Training objects the Style Meter DLL reads and writes (TASK #196044).
// Filled by Nioh3StyleMeter_Attach. Pointers are Training's own statics.
#ifndef N3_SM_HOST_H
#define N3_SM_HOST_H
#include <stdint.h>
#include <windows.h>
#include "sm_abi.h"
#define N3_SM_HOST_VERSION 1
typedef struct SmHost {
    uint32_t version;
    void* fp;
    void* fpw;
    double* fp_gms;
    volatile uint32_t* fp_frame;
    uint64_t* slot_act;
    uint32_t* slot_chr;
    volatile LONG* pst_live;
    volatile LONG* pst_atk_ok;
    volatile LONG* pst_ki_hooked;
    volatile LONG* hpdmg_hooked;
    volatile LONG* soul_uses;
    volatile LONG* grapple_ev;
    int* cfg_sm;
    HWND* sm_wnd;
    int* cfg_padfast;
    SmTmtmCfg* tmc;
    volatile LONG* dbg_frozen;
    volatile LONG* menu_frozen;
    HWND* fd_wnd;
    HWND* fm_wnd;
    HWND* ap_wnd;
    volatile LONG* fz_over;
    int* fm_ki_quiet;
    uint32_t* fm_pl_stamp;
    int* fm_pl_ifr;
    int* fm_pl_ki;
    int* fm_pl_kiperf;
    void* kp_flag;
    int* kp_flag_hooked;
    int* cfg_fm_unfocused;
    void* ap;
    int (*ActorTeam)(uint64_t);
    int (*ActorDeadNow)(uint64_t, int*, uint64_t*, uint64_t*);
    uint64_t (*BvActor)(int);
    int (*KbCollect)(uint64_t*, int, uint32_t*);
    int (*FmHumanBoss)(uint64_t, uint32_t);
    int (*FmPlayerIfrBits)(void*);
    int (*FmPlayerKiOpen)(uint64_t);
    int (*FmPlayerKiLanded)(uint64_t, float*, float*, float*);
    int (*FmPadRB)(void);
    int (*HpDmgHookInstall)(const char*);
    void (*PstKiHookInstall)(void);
    void (*ApNewRun)(const char*);
    int (*ApPctNow)(void);
    int (*NkmRead)(uint64_t, float*, float*, float*, int*);
    int (*BossName)(uint32_t, char*, int);
    int (*GateMenuOpen)(void);
    int (*OvGameMenuHide)(void);
    int (*ControllerFeaturesOn)(void);
} SmHost;
#endif

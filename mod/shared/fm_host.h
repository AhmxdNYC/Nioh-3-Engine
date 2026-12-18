// Training objects the Frame Meter DLL reads (TASK #196146).
// Filled by Nioh3FrameMeter_Attach. The DLL does not link Training.
#ifndef N3_FM_HOST_H
#define N3_FM_HOST_H
#include <stdint.h>
#include <windows.h>
#include "fm_abi.h"
#include "../practice/practice_stats.h"
#include "../training/dr_api.h"
#define N3_FRAMEMETER_HOST_VERSION 3  // 3: Ki Pulse timing trainer (kpt_on, KptFeed)
typedef struct FmHost {
    uint32_t version;
    PstCfg* pst;
    volatile LONG* pst_live;
    int* cfg_sm;
    volatile LONG* cc_on;
    volatile LONG* bif_on;
    uint32_t* slot_chr;
    ArenaRow* rows;
    int* nrows;
    volatile LONG* menu_frozen;
    volatile LONG* dbg_frozen;
    volatile LONG* fz_over;
    HWND* ap_wnd;
    HWND* fd_wnd;
    HWND* sm_wnd;
    uint64_t (*BvActor)(int);
    int (*GateMenuOpen)(void);
    int (*OvGameMenuHide)(void);
    int (*FmHumanBoss)(uint64_t, uint32_t);
    int (*ControllerFeaturesOn)(void);
    float (*KfStock)(void);
    float (*KfEffective)(uint64_t, float);
    void (*SmCapture)(void);
    void (*SmFeed)(double);
    void (*SmIniPoll)(void);
    void (*CcFeed)(void);
    void (*BifFeed)(void);
    volatile LONG* kpt_on;  // human 2026-12-15 Ki Pulse timing trainer ([KiPulseTrainer] On)
    void (*KptFeed)(void);
} FmHost;
#endif

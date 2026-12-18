// Frame Meter ABI (TASK #196146). Training calls this table.
// It does not include the game headers and it does not link the DLL.
#ifndef N3_FM_ABI_H
#define N3_FM_ABI_H
#include <stdint.h>
#include <windows.h>
#include "../frame_meter/frame_probe.h"
// 2 (v2.0.9): must change whenever FmHost (fm_host.h) changes. A Frame Meter older than the host refuses Attach, and only a
// table version that differs keeps Training from calling into it (GH #328: v2.0.8 Training + v2.0.7 Frame Meter crashed at +0x3ec0).
#define N3_FRAMEMETER_VERSION 2
#ifndef FP_WIN
#define FP_WIN 128
#endif
typedef struct FrameMeterApi {
    uint32_t version;
    FmSlot* fp;
    FmWin* fpw;
    double* fp_gms;
    volatile uint32_t* fp_frame;
    int* cfg_fp;
    HWND* fm_wnd;
    int* fm_ki_quiet;
    uint32_t* fm_pl_stamp;
    int* fm_pl_ifr;
    int* fm_pl_ki;
    int* fm_pl_kiperf;
    void* kp_flag;
    int* kp_flag_hooked;
    int* cfg_fm_unfocused;
    volatile LONG* fp_hooked;
    double* fm_clock;
    HWND* nkm_wnd;
    void (*Tick)(void);
    void (*Install)(void);
    void (*Unlock)(void);
    void (*LoadIni)(const char*);
    void (*NkmLoadIni)(const char*);
    void (*NkmTick)(int);
    void (*IfHpLog)(uint64_t, int, int, int, uint64_t);
    int (*NkmRead)(uint64_t, float*, float*, float*, int*);
    int (*PlayerIfrBits)(void*);
    int (*PlayerKiOpen)(uint64_t);
    int (*PlayerKiLanded)(uint64_t, float*, float*, float*);
    int (*PadRB)(void);
} FrameMeterApi;
#endif

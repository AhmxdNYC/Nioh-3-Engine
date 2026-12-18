// Crouch cancel trainer inside Nioh3SoulCores.dll (TASK #197465, human #197460: crouch cancel belongs to soul cores).
// Training still owns the frame probe the trainer reads (Nioh3FrameMeter.dll pumps it while [CrouchCancel] On), so Training
// feeds each probe step in through CcApi.Feed. Plain C, shared by soulcores/crouchcancel.c and training/cc_access.h.
#ifndef N3_CC_HOST_H
#define N3_CC_HOST_H
#include <stdint.h>
#include <windows.h>
#include "../style_meter/style_tmtm.h"
#define N3_CC_VERSION 1
#define N3_CC_HOST_VERSION 1
typedef struct CcHost {
    uint32_t version;
    volatile LONG* cc_on;      // Training's flag: the frame-probe gates read it
    int (*GateMenuOpen)(void);
    void (*Log)(const char* fmt, ...);
} CcHost;
typedef struct CcApi {
    uint32_t version;
    void (*LoadIni)(const char* ini);
    // One probe step (FpTick, game thread). cfg = the style meter's throw / crouch ids, gms = game ms, act = player action (0 = none).
    void (*Feed)(const SmTmtmCfg* cfg, double gms, uint32_t act, int hitOpened);
} CcApi;
#endif

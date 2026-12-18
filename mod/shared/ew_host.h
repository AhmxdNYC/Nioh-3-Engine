// Extra Weapons split (TASK #197465, human #197461): the table Nioh3ExtraWeapons.dll gives Training and Boss Rematch,
// and the few Training functions the DLL calls back. The DLL does not link Training.
#ifndef N3_EW_HOST_H
#define N3_EW_HOST_H
#include <stdint.h>
#include <windows.h>
#define N3_EXTRAWEAPONS_VERSION 1
#define N3_EXTRAWEAPONS_HOST_VERSION 1
typedef struct EwHost {
    uint32_t version;
    int (*GateMenuOpen)(void);
    int (*GatePadSnapButtons)(void* xinputGetState);
    int (*ControllerFeaturesOn)(void);
    int (*KeepGear)(void);
    uint32_t (*ReadAction)(uint64_t ctrl);
    void (*ForceAction)(uint64_t ctrl, uint32_t id);
} EwHost;
typedef struct ExtraWeaponsApi {
    uint32_t version;
    void (*LoadIni)(const char* ini);
    void (*Tick)(void);
    void (*Cmd)(int mode, long long arg);
    void (*Off)(void);  // tick fault: off for this session
} ExtraWeaponsApi;
#endif

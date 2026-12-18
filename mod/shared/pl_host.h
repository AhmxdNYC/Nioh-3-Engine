// Player Log split (TASK #197465, human #197461): Nioh3PlayerLog.dll writes Nioh3PlayerLog.txt ([Record] PlayerLog / PlayerClock).
// Training gives the DLL four reads; the DLL does not link Training.
#ifndef N3_PL_HOST_H
#define N3_PL_HOST_H
#include <stdint.h>
#define N3_PL_VERSION 1
#define N3_PL_HOST_VERSION 1
typedef struct PlHost {
    uint32_t version;
    uint32_t (*ActIdOf)(uint64_t ctrl);  // the player's action id, same read as boss moves
    int (*ControllerFeaturesOn)(void);
    int (*TrainingVersion)(void);
    int (*WeaponSlot)(void);             // style meter's active weapon slot (-1 = unknown)
} PlHost;
typedef struct PlayerLogApi {
    uint32_t version;
    void (*LoadIni)(const char* ini);
    void (*Tick)(void);  // game thread, every pump tick
    void (*Off)(void);   // tick fault: both keys off for this session
} PlayerLogApi;
#endif

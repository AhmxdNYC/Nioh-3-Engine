// BossInsert ABI shared by Nioh3BossInsert.dll and Nioh3Training (TASK #195783).
// Training does not link the DLL. It resolves this table after the common loader has loaded it.
// A missing table keeps the fight bar and owner pick on the small fallbacks. Insert is refused.
#ifndef N3_BI_API_H
#define N3_BI_API_H
#include <stdint.h>
#include <windows.h>

typedef struct BossInsertApi {
    void (*Tick)(void);
    void (*LoadIni)(const char* ini);
    uint64_t (*InsertActor)(void);
    int (*InsertAt)(uint32_t mission, float x, float y, float z, float yaw, uint32_t chr);
    int (*OwnerBusy)(uint32_t id, uint32_t reserved, int needFree, int dynAlive);
    int (*BarHideKind)(int hidingShown, int otherShown);
    void (*GaugeIds)(int mainShown, uint32_t mainId, int insShown, uint32_t insId, uint32_t out[3]);
    uint32_t (*Bar2Id)(uint32_t n);
    void (*Disarm)(void);
} BossInsertApi;

// Training functions the DLL calls. Filled by Nioh3BossInsert_Attach. No link-time cycle.
typedef struct BiHost {
    void (*Log)(const char* fmt, ...);
    uint64_t (*ResEntry)(uint32_t id);
    uint32_t (*PickOwnerEx)(int needFree);
    uint32_t (*CreateBoss)(uint32_t chr, const float* p, float yaw, uint32_t owner, const char* tag);
    void (*PoolAdd)(uint32_t chr);
    uint32_t (*MainCellId)(void);
    int (*CellStarOf)(uint32_t id);
    int (*AreaObjPending)(int* blocking, int* pending);
    void (*AreaObjDetail)(const char* why);
    int (*ActorDeadNow)(uint64_t a, int* dead, uint64_t* cur, uint64_t* mx);
    int (*AsArenaWall)(uint32_t mission, uint32_t hash);
    int (*KbCollect)(uint64_t* out, int max, uint32_t* who);
    void (*BarHide)(int two, const char* why);
    void (*BarRequest)(int two, uint32_t handle, uint32_t owner);
    int (*BarOurs)(int two, uint32_t handle);
    int (*BarShown)(int two);
    uint32_t* owner_resv;
    int* cfg_two;
} BiHost;

#endif

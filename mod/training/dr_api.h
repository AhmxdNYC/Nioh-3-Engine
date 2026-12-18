// DarkRealm ABI shared by Nioh3DarkRealm.dll and Nioh3Training (step 4c, TASK #195675).
// Training does not link the DLL. It resolves these exports after the common loader has loaded it.
// A missing table leaves the pointers null: same-world fights stay, cross-world Fight now is refused.
#ifndef N3_DR_API_H
#define N3_DR_API_H
#include <stdint.h>
#include <windows.h>

typedef struct {
    uint32_t mission, start, chr, placement, bgm;
    uint8_t world;
    float p[4], b[3];
    char kind[8], id[16], name[64];
    uint32_t cells[32], wcells[32];
    int ncells, nwcells, wlOwn;
} ArenaRow;

typedef struct {
    int active, claimed, preDeferred, cancel, forced;
    ArenaRow* row;
    DWORD t0, tReady, tClaim, tCancel;
    uint8_t oWorld, oJourney;
    uint32_t oStart, oMode;
    float oPos[4];
} DrXw;

typedef struct {
    int active;
    uint8_t world, journey;
    uint32_t start, mode;
    float pos[4];
    DWORD t0, tSeen, tLast, run, paused, tSeq9, tCell;
    int watch, pauseLogged;
    uint32_t ev[9];
    uint64_t lastR;
} DrXr;

typedef struct {
    int on, sawReset, lastSt, patched, lastSeq, lastG, target, aoSkips, blk, oldSkips;
    DWORD t0, t5, tAll, lastLog, tSeq, tAo, tAo4, maxMs;
    uint8_t w0, last58A, blkOld;
    uint64_t lastN, lastR, lastF;
    char tag[24];
    int lgs;
} DrXs;

typedef struct {
    volatile LONG on;
    uint8_t w0, target;
    int nwl;
    uint32_t wl[32];
    DWORD t0;
    char tag[24];
} DrPs;

typedef struct DarkRealmApi {
    int (*Start)(ArenaRow* row, int claimed);
    void (*Cancel)(const char* why);
    int (*Prewarm)(uint32_t mission, const char* tag);
    uint32_t (*ReturnStart)(uint8_t world, const float* pos, uint32_t fallback);
    int (*Enabled)(void);
    void (*StreamWindowClose)(const char* why);
    int (*Pending)(void);
    void (*HomeCapture)(int world, const float* pos, const char* why);
    void (*StreamStart)(const char* tag, int target);
    int (*EvSnap)(uint32_t* ids);
    int (*Command)(const char* op, const long long* a, int n);
} DarkRealmApi;

// Training functions the DLL calls. Filled by Nioh3DarkRealm_Attach. No link-time cycle.
typedef struct DrHost {
    void (*TickRegister)(int slot, void (*fn)(void));
    int (*Warp)(float x, float y, float z, float yaw, int full);
    void (*BossModeEnd)(const char* why);
    uint64_t (*CharMgr)(void);
    void (*EntryLs)(int on, const char* why);
    void (*FadeWant)(int on, const char* why);
    int (*FightNowEntry)(uint32_t mission);
    ArenaRow* (*FindRow)(uint32_t mission);
    int (*LoadGates)(void);
    float (*DbgTimeScale)(void);
    void (*PsFarTick)(void);
    void (*PoolAdd)(uint32_t chr);
    uint64_t (*ResEntry)(uint32_t chr);
    int (*NativeMissionRow)(const ArenaRow* r);
    void (*HomeCapture)(int world, const float* pos, const char* why);
    void (*StageLog)(const char* tag);
    int (*AreaObjPending)(int* blocking, int* pending);
    volatile LONG* dbg_frozen;
    int* cfg_enable;
    int* cfg_fn_summon;
    int* native_roster;
    ArenaRow** pick;
    ArenaRow* rows;
    int* nrows;
    void* tr;
    void* rh;  // Training g_rh; the DLL reads .active (second field)
    int (*DlcBlockMission)(uint32_t mission);
} DrHost;

// Addresses of the DLL-owned objects Training still reads and writes.
typedef struct DrStateView {
    DrXw* xw;
    DrXr* xr;
    DrXs* xs;
    DrPs* ps;
    const ArenaRow** ps_row;
    int* ps_far;
    int* xw_busy;
    int* cfg_xearly;
    int* cfg_xcells;
    int* cfg_xaoskip;
    int* cfg_xforce;
    DarkRealmApi* api;
} DrStateView;

#endif

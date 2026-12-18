// poolopt.cpp - Batch 3: MeshletCap, PoolConsolidate, HybridPin (+ SingleCCD), and PrioFix. See poolopt.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <vector>

#include "../shared/gamerva.h"
#include "../Nioh3EngineFix/src/patch_defaults.h"
#include "poolopt.h"
#include "fewcores.h"
#include "../shared/pattern_skip.h"

namespace poolopt {
namespace {

// ---- v2.02 RVAs (all verified against re\Nioh3.dump.exe) -------------------------------------------------------
constexpr uint32_t kRvaSchedCreateFixedPool = 0x32474BC;  // bool(void* sched, PoolParams* params, uint32_t slot)
constexpr uint32_t kRvaSchedCreatePool      = 0x32475C4;  // int32_t(void* sched, PoolParams* params)
constexpr uint32_t kRvaKidsWorkerCreator    = 0x3250F88;  // void*(void* workerObj, void* slotObj, PoolParams* params)
constexpr uint32_t kRvaSynDispCreate        = 0x2EECF9C;  // bool(void* self, void* buf, void* owner, SynDispCfg* cfg)
constexpr uint32_t kRvaAppThreadCreate      = 0x05B7434;  // void*(void* sys, void* entry, void* arg, u32 stack, i32 prio, i32 unk, const char* name)
constexpr uint32_t kRvaCacheThreadCreate    = 0x2EF00F8;  // bool(void* thrObj, CacheThreadDesc* desc, void* arg)

constexpr uint32_t kRvaSetA_ECores          = 0x2EEDC5C;  // BOOL(HANDLE hThread) - EfficiencyClass == 0 (E-cores on hybrid)
constexpr uint32_t kRvaSetB_PCores          = 0x2EEDD0C;  // BOOL(HANDLE hThread) - EfficiencyClass > 0  (P-cores on hybrid)
constexpr uint32_t kRvaPowerThrot           = 0x2EEDD40;  // BOOL(HANDLE hThread, int32_t mode) (1=HighQoS, 2=EcoQoS)

constexpr uint32_t kRvaSysGlobalPtr         = 0x45BA780;  // +0x118/0x120 Set A (E-cores), +0x128/0x130 Set B (P-cores)
constexpr uint32_t kRvaPoolBaseByte         = 0x4B72A10;  // written by SizeWorkerPools (0x1FE2FD4): 0 before it runs
constexpr uint32_t kRvaGameMainPtr          = 0x4759910;  // g_GameMainPtr (+0x6A4 = StageUpdate slot ID)

// ---- unique v2.02 prologue signatures (verified count == 1 in .text of Nioh3.dump.exe) -------------------------
// SchedCreateFixedPool (steal 7: mov rax, rsp [3] ; mov [rax+8], rbx [4])
constexpr uint8_t kSigSchedCreateFixedPool[36] = {
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10, 0x48,
    0x89, 0x70, 0x18, 0x48, 0x89, 0x78, 0x20, 0x41, 0x54, 0x41, 0x56, 0x41,
    0x57, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xF9, 0xBD, 0x01, 0x00, 0x00};

// SchedCreatePool (steal 7: mov rax, rsp [3] ; mov [rax+0x10], rbx [4])
constexpr uint8_t kSigSchedCreatePool[28] = {
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x68, 0x18, 0x48,
    0x89, 0x70, 0x20, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x30,
    0x4C, 0x8B, 0x81, 0xA0};

// KidsWorkerCreator (steal 5: mov [rsp+0x20], rbx [5]; bytes 22-23 RIP disp omitted for multi-build match)
constexpr uint8_t kSigKidsWorkerCreator[22] = {
    0x48, 0x89, 0x5C, 0x24, 0x20, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57,
    0x48, 0x8B, 0xEC, 0x48, 0x83, 0xEC, 0x60, 0x48, 0x8B, 0x05};

// SynergisticDispatcherTask creator (steal 5: mov [rsp+8], rbx [5])
constexpr uint8_t kSigSynDispCreate[16] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x45, 0x8B,
    0x11, 0x48, 0x8B, 0xF9};

// AppThreadCreateWithEntry (steal 7: mov rax, rsp [3] ; mov [rax+0x10], rbx [4])
constexpr uint8_t kSigAppThreadCreate[28] = {
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x68, 0x18, 0x48,
    0x89, 0x70, 0x20, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x40,
    0x48, 0x8B, 0xE9, 0xC7};

// CacheThreadCreate 0x2EF00F8 (steal 5: mov [rsp+8], rbx [5])
constexpr uint8_t kSigCacheThreadCreate[28] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48,
    0x83, 0xEC, 0x20, 0x49, 0x8B, 0xF0, 0x48, 0x8B, 0xFA, 0x48, 0x8B, 0xD9,
    0x45, 0x33, 0xC0, 0x48};

// ---- verified engine parameter structs -------------------------------------------------------------------------
struct PoolParams {
    uint32_t threadCount;        // +0x00
    uint32_t stackSize;          // +0x04
    int32_t  priorityIdx;        // +0x08 (0=-15, 1=-2, 2=-1, 3=0, 4=+1, 5=+2, 6=15)
    int32_t  unk0C;              // +0x0C
    uint64_t unk10;              // +0x10
    const char* name;            // +0x18 (nullptr for KIDSTaskScheduler slot 0)
    uint32_t flags;              // +0x20 (bit0=SetA E-core, bit1=SetB P-core, bit2=disable priority boost)
    uint32_t memoryPriority;     // +0x24 (4=default)
    uint32_t powerThrottling;    // +0x28 (0=default, 1=HighQoS, 2=EcoQoS)
    uint32_t pad2C;              // +0x2C
    const ULONG* customCpuSets;  // +0x30 (used when (flags & 3) == 0)
    int32_t  customCpuSetCount;  // +0x38
    uint32_t pad3C;              // +0x3C
    const char* poolTag;         // +0x40
    uint8_t  noSleep0;           // +0x48
    uint8_t  tail[15];           // +0x49..+0x57
};
static_assert(sizeof(PoolParams) == 0x58, "PoolParams size");
static_assert(offsetof(PoolParams, name) == 0x18, "PoolParams::name");
static_assert(offsetof(PoolParams, flags) == 0x20, "PoolParams::flags");
static_assert(offsetof(PoolParams, powerThrottling) == 0x28, "PoolParams::powerThrottling");
static_assert(offsetof(PoolParams, customCpuSets) == 0x30, "PoolParams::customCpuSets");
static_assert(offsetof(PoolParams, customCpuSetCount) == 0x38, "PoolParams::customCpuSetCount");
static_assert(offsetof(PoolParams, poolTag) == 0x40, "PoolParams::poolTag");
static_assert(offsetof(PoolParams, noSleep0) == 0x48, "PoolParams::noSleep0");

struct SynDispCfg {
    uint8_t  head[0x10];         // +0x00..+0x0F
    uint32_t flags;              // +0x10 (bit0=SetA, bit1=SetB, bit2=disable boost)
    uint32_t memoryPriority;     // +0x14
    uint32_t powerThrottling;    // +0x18 (1=HighQoS, 2=EcoQoS)
    uint32_t pad1C;              // +0x1C
    const ULONG* customCpuSets;  // +0x20
    int32_t  customCpuSetCount;  // +0x28
    uint8_t  tail[0x0C];         // +0x2C..+0x37 (total 0x38, 8-byte aligned; caller block is 0x3C)
};
static_assert(sizeof(SynDispCfg) == 0x38, "SynDispCfg size");
static_assert(offsetof(SynDispCfg, flags) == 0x10, "SynDispCfg::flags");
static_assert(offsetof(SynDispCfg, powerThrottling) == 0x18, "SynDispCfg::powerThrottling");
static_assert(offsetof(SynDispCfg, customCpuSets) == 0x20, "SynDispCfg::customCpuSets");
static_assert(offsetof(SynDispCfg, customCpuSetCount) == 0x28, "SynDispCfg::customCpuSetCount");

struct CacheThreadDesc {
    void* entry;                 // +0x00
    uint32_t stackSize;          // +0x08
    int32_t priorityIdx;         // +0x0C
    const wchar_t* name;         // +0x10
};
static_assert(sizeof(CacheThreadDesc) == 0x18, "CacheThreadDesc size");
static_assert(offsetof(CacheThreadDesc, priorityIdx) == 0x0C, "CacheThreadDesc::priorityIdx");
static_assert(offsetof(CacheThreadDesc, name) == 0x10, "CacheThreadDesc::name");

// ---- function typedefs -----------------------------------------------------------------------------------------
using SchedCreateFixedPoolFn = bool(__fastcall*)(void* sched, PoolParams* params, uint32_t slot);
using SchedCreatePoolFn      = int32_t(__fastcall*)(void* sched, PoolParams* params);
using KidsWorkerCreatorFn    = void*(__fastcall*)(void* workerObj, void* slotObj, PoolParams* params);
using SynDispCreateFn        = bool(__fastcall*)(void* self, void* buf, void* owner, SynDispCfg* cfg);
using AppThreadCreateFn      = void*(__fastcall*)(void* sys, void* entry, void* arg, uint32_t stackSize, int32_t prioIdx, int32_t unk, const char* name);
using CacheThreadCreateFn    = bool(__fastcall*)(void* thrObj, CacheThreadDesc* desc, void* arg);

using EngineSetCpuSetFn      = BOOL(__fastcall*)(HANDLE hThread);
using EnginePowerThrotFn     = BOOL(__fastcall*)(HANDLE hThread, int32_t mode);

using GetSystemCpuSetInfoFn  = BOOL(WINAPI*)(PSYSTEM_CPU_SET_INFORMATION, ULONG, PULONG, HANDLE, ULONG);
using SetThreadCpuSetsFn     = BOOL(WINAPI*)(HANDLE, const ULONG*, ULONG);
using GetThreadDescFn        = HRESULT(WINAPI*)(HANDLE, PWSTR*);

// ---- config & runtime state ------------------------------------------------------------------------------------
struct Cfg {
    int meshletCap = 0;          // [Patches] MeshletCap (0=stock, >=1 cap)
    int poolConsolidate = 0;     // [Patches] PoolConsolidate (0/1)
    int hybridPin = 0;           // [Patches] HybridPin (0/1)
    int prioFix = 0;             // [Patches] PrioFix (0/1)
    int consolidateWorkers = 0;  // [Tuning]  PoolConsolidate_Workers (0=auto)
    int consolidateBgWorkers = 3;// [Tuning]  PoolConsolidate_BgWorkers (default 3)
    int singleCcd = 0;           // [Tuning]  HybridPin_SingleCCD (0/1)
};

Cfg g_cfg;
LogFn g_log = nullptr;
uintptr_t g_base = 0;
uint8_t* g_page = nullptr;
size_t g_pageOff = 0;
bool g_wine = false;

enum HookId : int {
    kHkFixedPool = 0,
    kHkCreatePool,
    kHkKidsWorker,
    kHkSynDisp,
    kHkAppThread,
    kHkCacheThread,
    kNumHooks
};

bool g_wantHook[kNumHooks] = {};
bool g_doneHook[kNumHooks] = {};
bool g_failedHook[kNumHooks] = {};
bool g_bootLogged = false;

SchedCreateFixedPoolFn g_origFixedPool   = nullptr;
SchedCreatePoolFn      g_origCreatePool  = nullptr;
KidsWorkerCreatorFn    g_origKidsWorker  = nullptr;
SynDispCreateFn        g_origSynDisp     = nullptr;
AppThreadCreateFn      g_origAppThread   = nullptr;
CacheThreadCreateFn    g_origCacheThread = nullptr;

// PoolConsolidate state
SRWLOCK g_conLock = SRWLOCK_INIT;
void*   g_conSched = nullptr;
int32_t g_frameSyncId = -1;
int32_t g_bgPoolId = -1;
uint32_t g_stockFrameThreads = 0;
uint32_t g_actualFrameThreads = 0;
uint32_t g_stockBgThreads = 0;
uint32_t g_actualBgThreads = 0;
int g_frameSeen = 0;
int g_bgSeen = 0;

// CPU topology state (resolved lazily on first hook hit, after engine's 0x30AB080 has populated 0x45BA780)
SRWLOCK g_topoLock = SRWLOCK_INIT;
bool g_topoChecked = false;
bool g_isHybrid = false;
int32_t g_pCoreLogicals = 0;
int32_t g_eCoreLogicals = 0;
bool g_singleCcdActive = false;
ULONG g_ccd0Ids[256] = {};
int32_t g_ccd0Count = 0;
SetThreadCpuSetsFn g_setThreadCpuSets = nullptr;
GetThreadDescFn g_getThreadDesc = nullptr;
volatile LONG g_appGamePinned = 0;

// Deduplicated per-pool logging (avoids spamming one line per worker thread)
SRWLOCK g_logSetLock = SRWLOCK_INIT;
char g_loggedHybrid[32][48] = {};
int  g_loggedHybridN = 0;
char g_loggedPrio[32][48] = {};
int  g_loggedPrioN = 0;

#define PLOG(...) do { if (g_log) g_log(__VA_ARGS__); } while (0)

bool LogOnce(char tbl[32][48], int& n, const char* name) {
    if (!name || !*name) return false;
    AcquireSRWLockExclusive(&g_logSetLock);
    for (int i = 0; i < n; ++i) {
        if (!strcmp(tbl[i], name)) {
            ReleaseSRWLockExclusive(&g_logSetLock);
            return false;
        }
    }
    if (n < 32) {
        strncpy_s(tbl[n], sizeof(tbl[0]), name, _TRUNCATE);
        ++n;
    }
    ReleaseSRWLockExclusive(&g_logSetLock);
    return true;
}

bool SafeRead(uintptr_t addr, void* out, size_t n) {
    if (addr < 0x10000) return false;
    __try {
        memcpy(out, (const void*)addr, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool DetectWine() {
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    return nt && GetProcAddress(nt, "wine_get_version") != nullptr;
}

// ---- physical / P-core count for PoolConsolidate_Workers auto --------------------------------------------------
int AutoFrameSyncWorkers() {
    DWORD len = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &len);
    int totalPhys = 0, pPhys = 0;
    if (len > 0) {
        std::vector<uint8_t> buf(len);
        if (GetLogicalProcessorInformationEx(RelationProcessorCore,
                                             reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data()), &len)) {
            size_t off = 0;
            while (off + sizeof(DWORD) * 2 <= len) {
                const auto* info = reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buf.data() + off);
                if (info->Size == 0 || off + info->Size > len) break;
                if (info->Relationship == RelationProcessorCore) {
                    ++totalPhys;
                    if (info->Processor.EfficiencyClass > 0) ++pPhys;
                }
                off += info->Size;
            }
        }
    }
    int cores = pPhys > 0 ? pPhys : totalPhys;
    if (cores <= 0) {
        const DWORD logical = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
        cores = (int)(logical >= 2 ? logical / 2 : logical);
    }
    return std::min(std::max(4, cores), 8);
}

// ---- hybrid / dual-CCD topology detection ----------------------------------------------------------------------
void InitSingleCcdCpuSets() {
    if (g_wine) {
        PLOG("POOLOPT: HybridPin_SingleCCD: skipped under Wine/Proton");
        return;
    }
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    HMODULE kb  = GetModuleHandleW(L"kernelbase.dll");
    auto getCpuSets = k32 ? reinterpret_cast<GetSystemCpuSetInfoFn>(GetProcAddress(k32, "GetSystemCpuSetInformation")) : nullptr;
    if (!getCpuSets && kb) getCpuSets = reinterpret_cast<GetSystemCpuSetInfoFn>(GetProcAddress(kb, "GetSystemCpuSetInformation"));
    if (!getCpuSets || !g_setThreadCpuSets) {
        PLOG("POOLOPT: HybridPin_SingleCCD: CPU-set API unavailable on this OS");
        return;
    }

    DWORD len = 0;
    GetLogicalProcessorInformationEx(RelationCache, nullptr, &len);
    if (!len) return;
    std::vector<uint8_t> buf(len);
    if (!GetLogicalProcessorInformationEx(RelationCache,
                                          reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data()), &len))
        return;

    struct L3Group {
        WORD group;
        KAFFINITY mask;
    };
    std::vector<L3Group> l3s;
    size_t off = 0;
    while (off + sizeof(DWORD) * 2 <= len) {
        const auto* info = reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buf.data() + off);
        if (info->Size == 0 || off + info->Size > len) break;
        if (info->Relationship == RelationCache && info->Cache.Level == 3) {
            const GROUP_AFFINITY& ga = info->Cache.GroupMask;
            bool dup = false;
            for (const auto& g : l3s)
                if (g.group == ga.Group && g.mask == ga.Mask) dup = true;
            if (!dup && ga.Mask != 0) l3s.push_back({ga.Group, ga.Mask});
        }
        off += info->Size;
    }

    if (l3s.size() < 2) {
        PLOG("POOLOPT: HybridPin_SingleCCD: %zu L3 cache group(s) detected (single-CCD) - no CCD restriction needed", l3s.size());
        return;
    }

    ULONG csLen = 0;
    getCpuSets(nullptr, 0, &csLen, GetCurrentProcess(), 0);
    if (!csLen) return;
    std::vector<uint8_t> csBuf(csLen);
    if (!getCpuSets(reinterpret_cast<PSYSTEM_CPU_SET_INFORMATION>(csBuf.data()), csLen, &csLen, GetCurrentProcess(), 0))
        return;

    const L3Group ccd0 = l3s[0];
    int32_t cnt = 0;
    size_t pos = 0;
    while (pos + sizeof(DWORD) * 2 <= csLen && cnt < 256) {
        const auto* e = reinterpret_cast<const SYSTEM_CPU_SET_INFORMATION*>(csBuf.data() + pos);
        if (e->Size == 0 || pos + e->Size > csLen) break;
        if (e->Type == CpuSetInformation) {
            if (e->CpuSet.Group == ccd0.group && e->CpuSet.LogicalProcessorIndex < 64 &&
                ((ccd0.mask & (KAFFINITY(1) << e->CpuSet.LogicalProcessorIndex)) != 0)) {
                g_ccd0Ids[cnt++] = e->CpuSet.Id;
            }
        }
        pos += e->Size;
    }

    if (cnt > 0) {
        g_ccd0Count = cnt;
        g_singleCcdActive = true;
        PLOG("POOLOPT: HybridPin_SingleCCD: detected %zu L3 cache groups (dual-CCD) -> pinning frame-critical pools/threads to CCD0 (%d logical CPUs, mask 0x%llX)",
             l3s.size(), cnt, (unsigned long long)ccd0.mask);
    }
}

void EnsureTopologyChecked() {
    if (g_topoChecked) return;
    AcquireSRWLockExclusive(&g_topoLock);
    if (!g_topoChecked) {
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        HMODULE kb  = GetModuleHandleW(L"kernelbase.dll");
        if (!g_setThreadCpuSets) {
            if (k32) g_setThreadCpuSets = reinterpret_cast<SetThreadCpuSetsFn>(GetProcAddress(k32, "SetThreadSelectedCpuSets"));
            if (!g_setThreadCpuSets && kb) g_setThreadCpuSets = reinterpret_cast<SetThreadCpuSetsFn>(GetProcAddress(kb, "SetThreadSelectedCpuSets"));
        }
        if (!g_getThreadDesc) {
            if (kb) g_getThreadDesc = reinterpret_cast<GetThreadDescFn>(GetProcAddress(kb, "GetThreadDescription"));
            if (!g_getThreadDesc && k32) g_getThreadDesc = reinterpret_cast<GetThreadDescFn>(GetProcAddress(k32, "GetThreadDescription"));
        }

        uintptr_t sys = 0;
        const uint32_t rSys = Grva(kRvaSysGlobalPtr);
        if (g_base && rSys && SafeRead(g_base + rSys, &sys, sizeof(sys)) && sys >= 0x10000) {
            void* ePtr = nullptr;
            void* pPtr = nullptr;
            int32_t eCnt = 0, pCnt = 0;
            SafeRead(sys + 0x118, &ePtr, sizeof(ePtr));
            SafeRead(sys + 0x120, &eCnt, sizeof(eCnt));
            SafeRead(sys + 0x128, &pPtr, sizeof(pPtr));
            SafeRead(sys + 0x130, &pCnt, sizeof(pCnt));
            g_eCoreLogicals = eCnt;
            g_pCoreLogicals = pCnt;
            g_isHybrid = !g_wine && pCnt > 0 && pPtr != nullptr && eCnt > 0 && ePtr != nullptr;
        }
        g_topoChecked = true;

        if (g_cfg.hybridPin) {
            if (g_isHybrid) {
                PLOG("POOLOPT: HybridPin: hybrid CPU detected (P-core Set B = %d logicals, E-core Set A = %d logicals) - P/E CpuSets + HighQoS/EcoQoS active",
                     g_pCoreLogicals, g_eCoreLogicals);
            } else {
                PLOG("POOLOPT: HybridPin: CPU is non-hybrid (0 E-cores; P-core Set B count = %d, Set A count = %d)%s",
                     g_pCoreLogicals, g_eCoreLogicals, g_wine ? " [Wine/Proton]" : "");
                if (g_cfg.singleCcd) InitSingleCcdCpuSets();
            }
        }
    }
    ReleaseSRWLockExclusive(&g_topoLock);
}

// ---- pool classification helpers -------------------------------------------------------------------------------
bool IsFrameSyncPool(const char* name) {
    if (!name) return false;
    return !strcmp(name, "StageUpdate") || !strcmp(name, "CharacterUpdate") ||
           !strcmp(name, "UpdStgEdt") || !strcmp(name, "UpdSclEdt") ||
           !strcmp(name, "CollisionUpdate") || !strcmp(name, "StgGdtUpd") ||
           !strcmp(name, "BackupThread") || !strcmp(name, "PhysUpdate");
}

bool IsBackgroundConsolidatePool(const char* name) {
    if (!name) return false;
    return !strcmp(name, "TrySync") || !strcmp(name, "RequestLoad") || !strcmp(name, "MiscAsync");
}

// GH #272: streaming/async loader pools that burst across 4+ threads on 4-core CPUs during transitions.
// Lowering only these (never TrySync) to BELOW_NORMAL lets frame threads preempt bursts without deadlock risk.
bool IsBackgroundPrioFixPool(const char* name) {
    if (!name) return false;
    return !strcmp(name, "ResourceLoad") || !strcmp(name, "RequestLoad") ||
           !strcmp(name, "MiscAsync") || !strcmp(name, "TS_MESHLET_REQ");
}

bool IsHybridPCoreKidsPool(const char* name) {
    if (!name) return false;
    return !strcmp(name, "KIDSTaskScheduler") ||
           !strcmp(name, "StageUpdate") || !strcmp(name, "CharacterUpdate") ||
           !strcmp(name, "UpdStgEdt") || !strcmp(name, "UpdSclEdt") ||
           !strcmp(name, "CollisionUpdate") || !strcmp(name, "StgGdtUpd") ||
           !strcmp(name, "PhysUpdate");
}

bool IsHybridECoreKidsPool(const char* name) {
    if (!name) return false;
    return !strcmp(name, "ResourceLoad") || !strcmp(name, "RequestLoad") ||
           !strcmp(name, "TrySync") || !strcmp(name, "MiscAsync") ||
           !strcmp(name, "TS_MESHLET_REQ");
}

void ApplyHandlePin(HANDLE hThread, bool pCore, const char* label) {
    if (!hThread || !g_base) return;
    if (g_isHybrid) {
        auto setA = reinterpret_cast<EngineSetCpuSetFn>(g_base + Grva(kRvaSetA_ECores));
        auto setB = reinterpret_cast<EngineSetCpuSetFn>(g_base + Grva(kRvaSetB_PCores));
        auto setQ = reinterpret_cast<EnginePowerThrotFn>(g_base + Grva(kRvaPowerThrot));
        if (pCore) {
            setB(hThread);
            setQ(hThread, 1);  // HighQoS
            if (LogOnce(g_loggedHybrid, g_loggedHybridN, label))
                PLOG("POOLOPT: HybridPin '%s' -> P-cores (Set B) + HighQoS", label);
        } else {
            setA(hThread);
            setQ(hThread, 2);  // EcoQoS
            if (LogOnce(g_loggedHybrid, g_loggedHybridN, label))
                PLOG("POOLOPT: HybridPin '%s' -> E-cores (Set A) + EcoQoS", label);
        }
    } else if (g_singleCcdActive && pCore && g_setThreadCpuSets && g_ccd0Count > 0) {
        g_setThreadCpuSets(hThread, g_ccd0Ids, (ULONG)g_ccd0Count);
        if (LogOnce(g_loggedHybrid, g_loggedHybridN, label))
            PLOG("POOLOPT: HybridPin_SingleCCD '%s' -> CCD0 (%d logical CPUs)", label, g_ccd0Count);
    }
}

// [App]Game is spawned in an inlined copy of AppThreadCreate (0x1A6BD80) and executes MainLoopFrameCaller itself;
// pin it once when the first KIDS worker/pool hook fires on [App]Game.
void TryPinCurrentIfAppGame() {
    if (!g_cfg.hybridPin || g_appGamePinned) return;
    if (!g_isHybrid && !g_singleCcdActive) return;
    if (!g_getThreadDesc) return;
    PWSTR desc = nullptr;
    if (SUCCEEDED(g_getThreadDesc(GetCurrentThread(), &desc)) && desc) {
        const bool isGame = !wcscmp(desc, L"[App]Game");
        LocalFree(desc);
        if (isGame && InterlockedCompareExchange(&g_appGamePinned, 1, 0) == 0) {
            ApplyHandlePin(GetCurrentThread(), true, "[App]Game");
        }
    }
}

// ---- hook detours ----------------------------------------------------------------------------------------------

// 1. SchedCreateFixedPool (0x32474BC): MeshletCap on slot 0x42 (TS_MESHLET_REQ)
bool __fastcall HookSchedCreateFixedPool(void* sched, PoolParams* params, uint32_t slot) {
    if (g_cfg.meshletCap > 0 && slot == 0x42 && params) {
        PoolParams copy = *params;
        const uint32_t stock = copy.threadCount;
        const uint32_t capped = std::min<uint32_t>(stock, (uint32_t)g_cfg.meshletCap);
        if (capped != stock) {
            copy.threadCount = capped;
            PLOG("POOLOPT: TS_MESHLET_REQ capped %u -> %u", stock, capped);
        } else {
            PLOG("POOLOPT: TS_MESHLET_REQ stock %u <= MeshletCap %d (unchanged)", stock, g_cfg.meshletCap);
        }
        return g_origFixedPool(sched, &copy, slot);
    }
    return g_origFixedPool(sched, params, slot);
}

// 2. SchedCreatePool (0x32475C4): PoolConsolidate (8 prio=5 frame-sync -> 1, 3 bg -> 1)
int32_t __fastcall HookSchedCreatePool(void* sched, PoolParams* params) {
    if (!g_cfg.poolConsolidate || !params) {
        return g_origCreatePool(sched, params);
    }
    const char* name = params->name ? params->name : params->poolTag;
    const bool isFrame = IsFrameSyncPool(name);
    const bool isBg = !isFrame && IsBackgroundConsolidatePool(name);
    if (!isFrame && !isBg) {
        return g_origCreatePool(sched, params);
    }

    AcquireSRWLockExclusive(&g_conLock);
    if (g_conSched != sched) {
        g_conSched = sched;
        g_frameSyncId = -1;
        g_bgPoolId = -1;
        g_stockFrameThreads = 0;
        g_actualFrameThreads = 0;
        g_stockBgThreads = 0;
        g_actualBgThreads = 0;
        g_frameSeen = 0;
        g_bgSeen = 0;
    }

    const uint32_t stockCnt = params->threadCount;
    int32_t ret = -1;
    bool needCreate = false;
    PoolParams copy = *params;

    if (isFrame) {
        g_stockFrameThreads += stockCnt;
        ++g_frameSeen;
        if (g_frameSyncId >= 0) {
            ret = g_frameSyncId;
            PLOG("POOLOPT: PoolConsolidate '%s' (stock %u) -> reused frame-sync slot %d", name, stockCnt, ret);
        } else {
            const uint32_t w = g_cfg.consolidateWorkers > 0 ? (uint32_t)g_cfg.consolidateWorkers : (uint32_t)AutoFrameSyncWorkers();
            copy.stackSize = std::max<uint32_t>(copy.stackSize, 0x4CCCCu);
            copy.threadCount = w;
            needCreate = true;
        }
    } else {  // isBg
        g_stockBgThreads += stockCnt;
        ++g_bgSeen;
        if (g_bgPoolId >= 0) {
            ret = g_bgPoolId;
            PLOG("POOLOPT: PoolConsolidate '%s' (stock %u) -> reused background slot %d", name, stockCnt, ret);
        } else {
            const uint32_t w = (uint32_t)g_cfg.consolidateBgWorkers;
            copy.stackSize = std::max<uint32_t>(copy.stackSize, 0x60000u);
            copy.priorityIdx = 2;  // BELOW_NORMAL
            copy.noSleep0 = 0;
            copy.threadCount = w;
            needCreate = true;
        }
    }
    ReleaseSRWLockExclusive(&g_conLock);

    if (needCreate) {
        ret = g_origCreatePool(sched, &copy);
        AcquireSRWLockExclusive(&g_conLock);
        if (ret >= 0 && g_conSched == sched) {
            if (isFrame) {
                g_frameSyncId = ret;
                g_actualFrameThreads = copy.threadCount;
                PLOG("POOLOPT: PoolConsolidate frame-sync shared pool created on '%s' -> slot %d (%u workers, stack 0x%X, stock %u)",
                     name, ret, copy.threadCount, copy.stackSize, stockCnt);
            } else {
                g_bgPoolId = ret;
                g_actualBgThreads = copy.threadCount;
                PLOG("POOLOPT: PoolConsolidate background shared pool created on '%s' -> slot %d (%u workers, stack 0x%X, prio=2, noSleep0=0, stock %u)",
                     name, ret, copy.threadCount, copy.stackSize, stockCnt);
            }
        }
        ReleaseSRWLockExclusive(&g_conLock);
    }

    // Log summary once all 8 frame-sync and 3 background pools have been processed
    AcquireSRWLockShared(&g_conLock);
    if (g_frameSeen == 8 && g_bgSeen == 3 && g_frameSyncId >= 0 && g_bgPoolId >= 0) {
        const uint32_t stockTot = g_stockFrameThreads + g_stockBgThreads;
        const uint32_t consTot = g_actualFrameThreads + g_actualBgThreads;
        const int saved = (int)stockTot - (int)consTot;
        PLOG("POOLOPT: PoolConsolidate saved %d threads (stock %u -> consolidated %u: frame-sync slot %d = %u workers across 8 pools, bg slot %d = %u workers across 3 pools)",
             saved, stockTot, consTot, g_frameSyncId, g_actualFrameThreads, g_bgPoolId, g_actualBgThreads);
    }
    ReleaseSRWLockShared(&g_conLock);
    return ret;
}

// 3. KidsWorkerCreator (0x3250F88): HybridPin + PrioFix for all KIDS pools (incl. slot 0, fixed slots, dynamic pools)
void* __fastcall HookKidsWorkerCreator(void* workerObj, void* slotObj, PoolParams* params) {
    if (!params) return g_origKidsWorker(workerObj, slotObj, params);

    const char* name = params->name ? params->name : params->poolTag;
    int32_t slotId = -1;
    if (slotObj) {
        uintptr_t pool = 0;
        if (SafeRead((uintptr_t)slotObj + 0x440, &pool, sizeof(pool)) && pool >= 0x10000) {
            SafeRead(pool + 0x34, &slotId, sizeof(slotId));
        }
    }
    if (!name && slotId == 0) name = "KIDSTaskScheduler";

    PoolParams copy = *params;
    bool modified = false;

    if (g_cfg.prioFix && name) {
        if (!strcmp(name, "KIDSTaskScheduler") || slotId == 0) {
            if (copy.priorityIdx >= 5) {
                const int32_t oldP = copy.priorityIdx;
                copy.priorityIdx = 4;  // ABOVE_NORMAL (+1)
                modified = true;
                if (LogOnce(g_loggedPrio, g_loggedPrioN, "KIDSTaskScheduler"))
                    PLOG("POOLOPT: PrioFix pool 'KIDSTaskScheduler' prio %d (HIGHEST +2) -> 4 (ABOVE_NORMAL +1)", oldP);
            }
        } else if (IsFrameSyncPool(name)) {
            if (copy.priorityIdx >= 5) {
                const int32_t oldP = copy.priorityIdx;
                copy.priorityIdx = 3;  // NORMAL (0)
                modified = true;
                if (LogOnce(g_loggedPrio, g_loggedPrioN, name))
                    PLOG("POOLOPT: PrioFix pool '%s' prio %d (HIGHEST +2) -> 3 (NORMAL 0)", name, oldP);
            }
        } else if (IsBackgroundPrioFixPool(name)) {
            if (copy.priorityIdx > 2) {
                const int32_t oldP = copy.priorityIdx;
                copy.priorityIdx = 2;  // BELOW_NORMAL (-1)
                modified = true;
                if (LogOnce(g_loggedPrio, g_loggedPrioN, name))
                    PLOG("POOLOPT: PrioFix bg pool '%s' prio %d -> 2 (BELOW_NORMAL -1)", name, oldP);
            }
        }
    }

    if (g_cfg.hybridPin && name) {
        EnsureTopologyChecked();
        TryPinCurrentIfAppGame();
        if (g_isHybrid) {
            if (IsHybridPCoreKidsPool(name)) {
                copy.flags = (copy.flags & ~3u) | 2u;  // Set B = P-cores via 0x2EEDD0C
                copy.powerThrottling = 1;              // HighQoS via 0x2EEDD40
                modified = true;
                if (LogOnce(g_loggedHybrid, g_loggedHybridN, name))
                    PLOG("POOLOPT: HybridPin pool '%s' -> P-cores (Set B) + HighQoS", name);
            } else if (IsHybridECoreKidsPool(name)) {
                copy.flags = (copy.flags & ~3u) | 1u;  // Set A = E-cores via 0x2EEDC5C
                copy.powerThrottling = 2;              // EcoQoS via 0x2EEDD40
                modified = true;
                if (LogOnce(g_loggedHybrid, g_loggedHybridN, name))
                    PLOG("POOLOPT: HybridPin pool '%s' -> E-cores (Set A) + EcoQoS", name);
            }
        } else if (g_singleCcdActive && IsHybridPCoreKidsPool(name)) {
            copy.flags &= ~3u;
            copy.customCpuSets = g_ccd0Ids;
            copy.customCpuSetCount = g_ccd0Count;
            modified = true;
            if (LogOnce(g_loggedHybrid, g_loggedHybridN, name))
                PLOG("POOLOPT: HybridPin_SingleCCD pool '%s' -> CCD0 (%d logical CPUs)", name, g_ccd0Count);
        }
    }

    return g_origKidsWorker(workerObj, slotObj, modified ? &copy : params);
}

// 4. SynergisticDispatcherTask creator (0x2EECF9C): HybridPin (Set B + HighQoS, or CCD0)
bool __fastcall HookSynDispCreate(void* self, void* buf, void* owner, SynDispCfg* cfg) {
    if (g_cfg.hybridPin && cfg) {
        EnsureTopologyChecked();
        if (g_isHybrid) {
            SynDispCfg copy = *cfg;
            copy.flags = (copy.flags & ~3u) | 2u;  // Set B = P-cores via 0x2EEDD0C
            copy.powerThrottling = 1;              // HighQoS via 0x2EEDD40
            PLOG("POOLOPT: HybridPin 'SynergisticDispatcherTask' -> P-cores (Set B) + HighQoS");
            return g_origSynDisp(self, buf, owner, &copy);
        } else if (g_singleCcdActive) {
            SynDispCfg copy = *cfg;
            copy.flags &= ~3u;
            copy.customCpuSets = g_ccd0Ids;
            copy.customCpuSetCount = g_ccd0Count;
            PLOG("POOLOPT: HybridPin_SingleCCD 'SynergisticDispatcherTask' -> CCD0 (%d logical CPUs)", g_ccd0Count);
            return g_origSynDisp(self, buf, owner, &copy);
        }
    }
    return g_origSynDisp(self, buf, owner, cfg);
}

// 5. AppThreadCreateWithEntry (0x5B7434): HybridPin for named [App]* threads
void* __fastcall HookAppThreadCreate(void* sys, void* entry, void* arg, uint32_t stackSize,
                                     int32_t prioIdx, int32_t unk, const char* name) {
    void* obj = g_origAppThread(sys, entry, arg, stackSize, prioIdx, unk, name);
    if (g_cfg.hybridPin && obj && name) {
        EnsureTopologyChecked();
        if (g_isHybrid || g_singleCcdActive) {
            HANDLE hThread = nullptr;
            if (SafeRead((uintptr_t)obj + 0x18, &hThread, sizeof(hThread)) && hThread) {
                if (!strcmp(name, "[App]MuscleLoadManager") ||
                    !strcmp(name, "[App]TrySyncManager") ||
                    !strncmp(name, "[App]ProceduralUpdateSubThread", 30)) {
                    if (g_isHybrid) ApplyHandlePin(hThread, false, name);
                } else if (!strcmp(name, "[App]Game") ||
                           !strncmp(name, "[App]EffectUpdateDispThread", 27)) {
                    if (!strcmp(name, "[App]Game")) InterlockedExchange(&g_appGamePinned, 1);
                    ApplyHandlePin(hThread, true, name);
                }
            }
        }
    }
    return obj;
}

// 6. CacheThreadCreate (0x2EF00F8): PrioFix for KTGLGraph.Cache.UpdateTileMapping & KTGLGraph.Cache.Release
bool __fastcall HookCacheThreadCreate(void* thrObj, CacheThreadDesc* desc, void* arg) {
    if (g_cfg.prioFix && desc && desc->name) {
        if (!wcscmp(desc->name, L"KTGLGraph.Cache.UpdateTileMapping") ||
            !wcscmp(desc->name, L"KTGLGraph.Cache.Release")) {
            if (desc->priorityIdx > 2) {
                CacheThreadDesc copy = *desc;
                const int32_t oldP = copy.priorityIdx;
                copy.priorityIdx = 2;  // BELOW_NORMAL (-1)
                PLOG("POOLOPT: PrioFix '%ls' prio %d -> 2 (BELOW_NORMAL -1)", desc->name, oldP);
                return g_origCacheThread(thrObj, &copy, arg);
            }
        }
    }
    return g_origCacheThread(thrObj, desc, arg);
}

// ---- near-page inline prologue hook installer ------------------------------------------------------------------
uint8_t* AllocIn(uintptr_t lo, uintptr_t hi, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t gr = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (lo + gr - 1) & ~(gr - 1); a < hi;) {
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (std::max)(a, (rb + gr - 1) & ~(gr - 1));
            if (c + size <= re && c + size <= hi)
                if (void* p = VirtualAlloc((void*)c, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE))
                    return (uint8_t*)p;
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}

uint8_t* AllocNear(uintptr_t lo, uintptr_t hi, size_t size) {
    const uintptr_t reach = 0x7FF00000ull - (hi - lo);
    if (uint8_t* p = AllocIn(hi, hi + reach, size)) return p;
    return AllocIn(lo > reach + 0x10000 ? lo - reach : 0x10000, lo, size);
}

bool WriteCodeBytes(uintptr_t addr, const uint8_t* bytes, size_t len) {
    const uintptr_t w8 = addr & ~uintptr_t(7);
    const uintptr_t w16 = addr & ~uintptr_t(15);
    const bool fit8 = addr + len <= w8 + 8;
    const bool fit16 = !fit8 && (addr + len <= w16 + 16);
    void* win = fit8 ? (void*)w8 : fit16 ? (void*)w16 : (void*)addr;
    const size_t wlen = fit8 ? 8 : fit16 ? 16 : len;

    DWORD old = 0, tmp = 0;
    if (!VirtualProtect(win, wlen, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok = false;
    if (fit8) {
        volatile LONG64* q = reinterpret_cast<volatile LONG64*>(w8);
        const LONG64 cur = *q;
        LONG64 nw = cur;
        memcpy(reinterpret_cast<uint8_t*>(&nw) + (addr - w8), bytes, len);
        ok = InterlockedCompareExchange64(q, nw, cur) == cur;
    } else if (fit16) {
        volatile LONG64* q = reinterpret_cast<volatile LONG64*>(w16);
        alignas(16) LONG64 cur[2] = {q[0], q[1]};
        LONG64 nw[2] = {cur[0], cur[1]};
        memcpy(reinterpret_cast<uint8_t*>(nw) + (addr - w16), bytes, len);
        ok = _InterlockedCompareExchange128(q, nw[1], nw[0], cur) != 0;
    } else {
        memcpy((void*)addr, bytes, len);
        ok = true;
    }
    VirtualProtect(win, wlen, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), win, wlen);
    return ok;
}

// Installs a prologue hook at `target` (stealing `stealLen` bytes, 5 or 7, with no RIP-relative operands).
// Publishes *outOrig BEFORE patching target so a concurrent caller never observes a null original pointer.
bool InstallPrologueHook(uintptr_t target, const uint8_t* sig, size_t sigLen, size_t stealLen,
                         const void* detourFn, void** outOrig) {
    if (!g_page || g_pageOff + 64 > 4096 || !outOrig) return false;
    if (stealLen != 5 && stealLen != 7) return false;
    if (memcmp((const void*)target, sig, sigLen) != 0) return false;

    uint8_t* slot = g_page + g_pageOff;
    g_pageOff += 64;

    // 1) Detour thunk at slot+0x00: mov rax, detourFn ; jmp rax (12 bytes; rax is volatile/dead on entry to all 6 targets)
    uint8_t* thunk = slot;
    const uint64_t fnAddr = (uint64_t)(uintptr_t)detourFn;
    thunk[0] = 0x48;
    thunk[1] = 0xB8;
    memcpy(thunk + 2, &fnAddr, 8);
    thunk[10] = 0xFF;
    thunk[11] = 0xE0;

    // 2) Original trampoline at slot+0x10: stolen prologue bytes + jmp qword ptr [rip+0] <target + stealLen>
    //    (FF 25 00 00 00 00 imm64 preserves EVERY register including rax = original rsp!)
    uint8_t* tramp = slot + 0x10;
    memcpy(tramp, (const void*)target, stealLen);
    tramp[stealLen + 0] = 0xFF;
    tramp[stealLen + 1] = 0x25;
    tramp[stealLen + 2] = 0x00;
    tramp[stealLen + 3] = 0x00;
    tramp[stealLen + 4] = 0x00;
    tramp[stealLen + 5] = 0x00;
    const uint64_t retAddr = (uint64_t)(target + stealLen);
    memcpy(tramp + stealLen + 6, &retAddr, 8);

    FlushInstructionCache(GetCurrentProcess(), slot, 64);

    // Publish trampoline pointer BEFORE patching entry bytes
    *outOrig = tramp;
    MemoryBarrier();

    // 3) Patch target entry with 5-byte jmp rel32 to thunk (+ 2-byte nop if stealLen == 7)
    const intptr_t disp = (intptr_t)thunk - (intptr_t)(target + 5);
    if (disp < INT32_MIN || disp > INT32_MAX) {
        *outOrig = nullptr;
        return false;
    }
    uint8_t patch[7] = {0xE9, 0, 0, 0, 0, 0x66, 0x90};
    const int32_t rel = (int32_t)disp;
    memcpy(patch + 1, &rel, 4);

    if (!WriteCodeBytes(target, patch, stealLen)) {
        *outOrig = nullptr;
        return false;
    }
    return true;
}

bool TryInstallOne(HookId id, uint32_t rva, const uint8_t* sig, size_t sigLen, size_t stealLen,
                   const void* detourFn, void** outOrig, const char* label) {
    if (!g_wantHook[id] || g_doneHook[id] || g_failedHook[id]) return false;
    const uintptr_t target = g_base + Grva(rva);
    // Still encrypted if prologue bytes don't match yet: keep polling in decrypt-wait loop.
    if (memcmp((const void*)target, sig, sigLen) != 0) return true;

    if (!InstallPrologueHook(target, sig, sigLen, stealLen, detourFn, outOrig)) {
        PLOG("POOLOPT: failed to install %s hook at +0x%X", label, rva);
        g_failedHook[id] = true;
        return false;
    }
    g_doneHook[id] = true;
    PLOG("POOLOPT: hook installed %s (+0x%X, %zu stolen bytes)", label, rva, stealLen);
    return false;
}

}  // namespace

bool BootInit(uintptr_t base, const wchar_t* iniPath, bool knownBuild, LogFn log) {
    g_base = base;
    g_log = log;
    g_wine = DetectWine();
    if (!base || !iniPath) return false;

    const int mc = (int)patchdef::SecIniInt(L"Patches", L"MeshletCap", 4, iniPath);
    g_cfg.meshletCap = mc <= 0 ? 0 : (mc > 64 ? 64 : mc);
    const int maxFew = std::clamp((int)patchdef::SecIniInt(L"Tuning", L"FewCores_MaxCpus", 4, iniPath), 1, 64);
    int logCpus = 0;
    const int physCores = fewcores::PhysicalCoresForProcess(&logCpus);
    const int rawPc = (int)patchdef::SecIniInt(L"Patches", L"PoolConsolidate", 0, iniPath);
    const int rawPf = (int)patchdef::SecIniInt(L"Patches", L"PrioFix", -1, iniPath);
    // GH #269: PoolConsolidate is strictly opt-in (0 and legacy -1 both resolve to OFF).
    g_cfg.poolConsolidate = rawPc == 1 ? 1 : 0;
    g_cfg.hybridPin = patchdef::SecIniInt(L"Patches", L"HybridPin", 1, iniPath) != 0 ? 1 : 0;
    g_cfg.prioFix = fewcores::ResolveAuto(rawPf, physCores, maxFew);
    if (rawPf < 0 || rawPc < 0) {
        PLOG("POOLOPT: auto on %d physical cores (%d logical, cap %d) -> PoolConsolidate=%d%s PrioFix=%d%s",
             physCores, logCpus, maxFew, g_cfg.poolConsolidate, rawPc < 0 ? " (disabled; legacy -1 -> 0)" : "",
             g_cfg.prioFix, rawPf < 0 ? " (auto)" : "");
    }

    const int cw = (int)GetPrivateProfileIntW(L"Tuning", L"PoolConsolidate_Workers", 4, iniPath);
    g_cfg.consolidateWorkers = cw <= 0 ? 0 : (cw > 32 ? 32 : cw);
    const int bgw = (int)GetPrivateProfileIntW(L"Tuning", L"PoolConsolidate_BgWorkers", 3, iniPath);
    g_cfg.consolidateBgWorkers = bgw < 1 ? 1 : (bgw > 16 ? 16 : bgw);
    g_cfg.singleCcd = GetPrivateProfileIntW(L"Tuning", L"HybridPin_SingleCCD", 0, iniPath) != 0 ? 1 : 0;

    const bool anyOn = g_cfg.meshletCap > 0 || g_cfg.poolConsolidate || g_cfg.hybridPin || g_cfg.prioFix;
    if (!anyOn) return false;

    if (!knownBuild) {
        PLOG("POOLOPT: skipped on unknown build (boot-time pool hooks require known build v2.02)");
        if (g_cfg.meshletCap > 0)    PSkip_UnknownBuild("EngineFix", "POOLOPT MeshletCap", "MeshletCap");
        if (g_cfg.poolConsolidate)   PSkip_UnknownBuild("EngineFix", "POOLOPT PoolConsolidate", "PoolConsolidate");
        if (g_cfg.hybridPin)         PSkip_UnknownBuild("EngineFix", "POOLOPT HybridPin", "HybridPin");
        if (g_cfg.prioFix)           PSkip_UnknownBuild("EngineFix", "POOLOPT PrioFix", "PrioFix");
        return false;
    }

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt  = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    g_page = AllocNear(base, base + nt->OptionalHeader.SizeOfImage, 4096);
    if (!g_page) {
        PLOG("POOLOPT: could not allocate executable page within 2 GB of image - skipped");
        return false;
    }
    memset(g_page, 0xCC, 4096);
    g_pageOff = 0;

    // Strictly independent: only request hooks needed by the enabled toggles
    g_wantHook[kHkFixedPool]   = g_cfg.meshletCap > 0;
    g_wantHook[kHkCreatePool]  = g_cfg.poolConsolidate != 0;
    g_wantHook[kHkKidsWorker]  = g_cfg.hybridPin != 0 || g_cfg.prioFix != 0;
    g_wantHook[kHkSynDisp]     = g_cfg.hybridPin != 0;
    g_wantHook[kHkAppThread]   = g_cfg.hybridPin != 0;
    g_wantHook[kHkCacheThread] = g_cfg.prioFix != 0;

    PLOG("POOLOPT: enabled (MeshletCap=%d, PoolConsolidate=%d [workers=%d, bg=%d], HybridPin=%d [SingleCCD=%d], PrioFix=%d) - arming boot hooks",
         g_cfg.meshletCap, g_cfg.poolConsolidate, g_cfg.consolidateWorkers, g_cfg.consolidateBgWorkers,
         g_cfg.hybridPin, g_cfg.singleCcd, g_cfg.prioFix);
    return true;
}

bool BootTry() {
    bool pending = false;
    pending |= TryInstallOne(kHkFixedPool,   kRvaSchedCreateFixedPool, kSigSchedCreateFixedPool, sizeof(kSigSchedCreateFixedPool), 7,
                             (const void*)&HookSchedCreateFixedPool, reinterpret_cast<void**>(&g_origFixedPool),   "SchedCreateFixedPool");
    pending |= TryInstallOne(kHkCreatePool,  kRvaSchedCreatePool,      kSigSchedCreatePool,      sizeof(kSigSchedCreatePool),      7,
                             (const void*)&HookSchedCreatePool,      reinterpret_cast<void**>(&g_origCreatePool),  "SchedCreatePool");
    pending |= TryInstallOne(kHkKidsWorker,  kRvaKidsWorkerCreator,    kSigKidsWorkerCreator,    sizeof(kSigKidsWorkerCreator),    5,
                             (const void*)&HookKidsWorkerCreator,    reinterpret_cast<void**>(&g_origKidsWorker),  "KidsWorkerCreator");
    pending |= TryInstallOne(kHkSynDisp,     kRvaSynDispCreate,        kSigSynDispCreate,        sizeof(kSigSynDispCreate),        5,
                             (const void*)&HookSynDispCreate,        reinterpret_cast<void**>(&g_origSynDisp),     "SynDispCreate");
    pending |= TryInstallOne(kHkAppThread,   kRvaAppThreadCreate,      kSigAppThreadCreate,      sizeof(kSigAppThreadCreate),      7,
                             (const void*)&HookAppThreadCreate,      reinterpret_cast<void**>(&g_origAppThread),   "AppThreadCreate");
    pending |= TryInstallOne(kHkCacheThread, kRvaCacheThreadCreate,    kSigCacheThreadCreate,    sizeof(kSigCacheThreadCreate),    5,
                             (const void*)&HookCacheThreadCreate,    reinterpret_cast<void**>(&g_origCacheThread), "CacheThreadCreate");

    if (!pending && !g_bootLogged) {
        g_bootLogged = true;
        int installed = 0;
        for (int i = 0; i < kNumHooks; ++i)
            if (g_doneHook[i]) ++installed;
        uint8_t poolBase = 0;
        uintptr_t gm = 0;
        SafeRead(g_base + Grva(kRvaPoolBaseByte), &poolBase, 1);
        SafeRead(g_base + Grva(kRvaGameMainPtr), &gm, sizeof(gm));
        PLOG("POOLOPT: boot install complete (%d hook(s) active; SizeWorkerPools_ran=%u, GameMain=%s)",
             installed, (unsigned)poolBase, gm ? "already_init" : "not_yet_init");
    }
    return pending;
}

void BootGiveUp() {
    static const char* const kNames[kNumHooks] = {
        "SchedCreateFixedPool", "SchedCreatePool", "KidsWorkerCreator",
        "SynDispCreate", "AppThreadCreate", "CacheThreadCreate"};
    for (int i = 0; i < kNumHooks; ++i) {
        if (g_wantHook[i] && !g_doneHook[i] && !g_failedHook[i]) {
            PLOG("POOLOPT: %s prologue did not match v2.02 after decryption - skipped", kNames[i]);
        }
    }
    if (g_wantHook[kHkFixedPool] && !g_doneHook[kHkFixedPool])
        PSkip_Off("EngineFix", "POOLOPT MeshletCap", "MeshletCap");
    if (g_wantHook[kHkCreatePool] && !g_doneHook[kHkCreatePool])
        PSkip_Off("EngineFix", "POOLOPT PoolConsolidate", "PoolConsolidate");
    if (g_cfg.hybridPin && (!g_doneHook[kHkKidsWorker] || !g_doneHook[kHkSynDisp] || !g_doneHook[kHkAppThread]))
        PSkip_Off("EngineFix", "POOLOPT HybridPin", "HybridPin");
    if (g_cfg.prioFix && (!g_doneHook[kHkKidsWorker] || !g_doneHook[kHkCacheThread]))
        PSkip_Off("EngineFix", "POOLOPT PrioFix", "PrioFix");
}

}  // namespace poolopt

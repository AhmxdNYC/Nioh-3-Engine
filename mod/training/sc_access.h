// Training side of the SoulCores split (TASK #195806). Included once from training.c.
// Call sites keep ScwTick, ScnLogName and the Nioh3Training_SoulCore* exports.
// The bodies are in Nioh3SoulCores.dll. A missing table refuses a swap with one log line.
#ifndef N3_SC_ACCESS_H
#define N3_SC_ACCESS_H
#include "../shared/sc_abi.h"

static SoulCoresApi* g_soul_p;
static int g_soul_miss;
static volatile LONG g_soul_lock;
static volatile LONG g_soul_ready;
static DWORD g_soul_t0;

static int ScPublish(void) {
    if (g_soul_ready) return 1;
    if (InterlockedCompareExchange(&g_soul_lock, 1, 0) != 0) return g_soul_ready;
    int ok = 0;
    HMODULE m = GetModuleHandleW(L"Nioh3SoulCores.dll");
    if (m) {
        SoulCoresApi* (*getApi)(void) = (SoulCoresApi* (*)(void))GetProcAddress(m, "Nioh3SoulCores_GetApi");
        void (*attach)(const ScTrainHost*) = (void (*)(const ScTrainHost*))GetProcAddress(m, "Nioh3SoulCores_AttachTrain");
        SoulCoresApi* api = (getApi && attach) ? getApi() : 0;
        if (api) {
            ScTrainHost h;
            h.Log = Log;
            attach(&h);
            g_soul_p = api;
            ok = 1;
            g_soul_miss = 0;
            InterlockedExchange(&g_soul_ready, 1);
            Log("SoulCores.dll attached after %lu ms (thread %lu)", GetTickCount() - g_soul_t0, GetCurrentThreadId());
        }
    }
    if (!ok) InterlockedExchange(&g_soul_lock, 0);
    return ok;
}

static void ScPublishRetry(void) {
    if (g_soul_ready) return;
    if (!g_soul_t0) g_soul_t0 = GetTickCount();
    if (GetTickCount() - g_soul_t0 > 60000) return;
    ScPublish();
}

// One line for a swap the menu or a pipe actually asked for. Tick stays quiet.
static void ScRefuseOnce(void) {
    if (g_soul_miss) return;
    g_soul_miss = 1;
    Log("soul-core swap refused: SoulCores.dll is not loaded");
}

static __attribute__((noinline)) void ScwTick(void) {
    if (!g_soul_ready) {
        if (!g_soul_t0 || GetTickCount() - g_soul_t0 <= 60000 || !g_soul_miss) ScPublish();
        if (!g_soul_ready) return;
    }
    if (g_soul_p && g_soul_p->Tick) g_soul_p->Tick();
}

static __attribute__((noinline)) void ScwClearReq(void) {
    if (!g_soul_ready) ScPublish();
    if (g_soul_p && g_soul_p->ClearReq) g_soul_p->ClearReq();
}

static __attribute__((noinline)) const char* ScnLogName(unsigned itemId) {
    if (!g_soul_ready) ScPublish();
    if (g_soul_ready && g_soul_p && g_soul_p->LogName) return g_soul_p->LogName(itemId);
    return "?";
}

__declspec(dllexport) int Nioh3Training_SoulCoreState(uint32_t* slots8, uint32_t* idx, uint16_t* item, int cap) {
    if (!g_soul_ready) ScPublish();
    if (g_soul_ready && g_soul_p && g_soul_p->State) return g_soul_p->State(slots8, idx, item, cap);
    return -1;
}
__declspec(dllexport) int Nioh3Training_SoulCoreEquip(int slot, int idx) {
    if (!g_soul_ready) ScPublish();
    if (g_soul_ready && g_soul_p && g_soul_p->Equip) return g_soul_p->Equip(slot, idx);
    ScRefuseOnce();
    return -1;
}
__declspec(dllexport) int Nioh3Training_SoulCoreEquipResult(int* seq) {
    if (!g_soul_ready) ScPublish();
    if (g_soul_ready && g_soul_p && g_soul_p->EquipResult) return g_soul_p->EquipResult(seq);
    if (seq) *seq = 0;
    return 0;
}
__declspec(dllexport) int Nioh3Training_SoulCoreCatalog(uint16_t* ids, int cap, uint16_t* slotItem8) {
    if (!g_soul_ready) ScPublish();
    if (g_soul_ready && g_soul_p && g_soul_p->Catalog) return g_soul_p->Catalog(ids, cap, slotItem8);
    return -1;
}
__declspec(dllexport) int Nioh3Training_SoulCoreEquipItem(int slot, int itemId) {
    if (!g_soul_ready) ScPublish();
    if (g_soul_ready && g_soul_p && g_soul_p->EquipItem) return g_soul_p->EquipItem(slot, itemId);
    ScRefuseOnce();
    return -1;
}
__declspec(dllexport) int Nioh3Training_SoulCoreEquipItemYang(int slot, int itemId) {
    if (!g_soul_ready) ScPublish();
    if (g_soul_ready && g_soul_p && g_soul_p->EquipItemYang) return g_soul_p->EquipItemYang(slot, itemId);
    ScRefuseOnce();
    return -1;
}
__declspec(dllexport) int Nioh3Training_SoulCoreName(int itemId, char* out, int cap) {
    if (!g_soul_ready) ScPublish();
    if (g_soul_ready && g_soul_p && g_soul_p->Name) return g_soul_p->Name(itemId, out, cap);
    if (out && cap > 0) out[0] = 0;
    return 0;
}
__declspec(dllexport) int Nioh3Training_SoulCoreNameCached(unsigned id, int bySpawn, char* out, int cap) {
    if (!g_soul_ready) ScPublish();
    if (g_soul_ready && g_soul_p && g_soul_p->NameCached) return g_soul_p->NameCached(id, bySpawn, out, cap);
    if (out && cap > 0) out[0] = 0;
    return 0;
}

#endif

// EngineFix side of Nioh3Streaming.dll (TASK #196279).
// Load, stream, and IO bodies are gone from this ASI. These functions call the DLL.
// A missing DLL logs once and leaves loads stock. GF, W6, RWb and the VRR online disarm stay here.
#include "../../shared/st_abi.h"
#include "../../shared/gamerva.h"
#include "../../shared/pattern_skip.h"
#include "../../loading/bootio.h"
#include "../../loading/ptstart.h"
#include "../../loading/loadmem.h"
#include "../../loading/loadonly.h"
#include "../../loading/loadstats.h"
#include "../../loading/zinflate.h"
#include "../../loading/readhook.h"
#include "../../loading/readprobe.h"
#include <windows.h>
#include "../../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)

extern void (*N3EngineFix_Log)(const char* fmt, ...);

static StreamingApi* g_api = nullptr;
static int g_state = 0;  // 0 unknown, 1 bound, 2 missing or wrong version

static int HostProtect(void* addr, size_t size, unsigned long prot, unsigned long* oldp) {
    return VirtualProtect(addr, size, prot, oldp) ? 1 : 0;
}

static void LogMissing(bool version) {
    if (N3EngineFix_Log)
        N3EngineFix_Log("%s", version ? "STREAMING: Nioh3Streaming.dll table version differs; loads stay stock"
                                      : "STREAMING: Nioh3Streaming.dll is not loaded; loads stay stock");
}

static StreamingApi* FindApi(bool* version) {
    *version = false;
    HMODULE h = GetModuleHandleW(L"Nioh3Streaming.dll");
    if (!h) h = N3ModA("Nioh3Streaming");
    using GetFn = StreamingApi* (*)();
    auto get = h ? (GetFn)GetProcAddress(h, "Nioh3Streaming_GetApi") : nullptr;
    StreamingApi* api = get ? get() : nullptr;
    if (!api || api->version != N3_STREAMING_VERSION || !api->BindHost || !api->BiBootWanted || !api->BiBootTry ||
        !api->BiBootGiveUp || !api->BiWcSettled || !api->PtsBootWanted || !api->PtsBootTry || !api->PtsApplied ||
        !api->PtsWaitRounds || !api->LmStart || !api->LmLogLine || !api->ZiStart || !api->LsWants ||
        !api->LsInflateTimer || !api->LsStart || !api->LsLoaderQueues || !api->LsInflatesNow || !api->RhWantsReads ||
        !api->RhStartLoadStats || !api->RhStart || !api->RpStart || !api->LoStart || !api->LoWanted) {
        *version = api != nullptr;
        return nullptr;
    }
    return api;
}

static StreamingApi* Ready() {
    if (g_state == 1) return g_api;
    if (g_state == 2) return nullptr;
    bool version = false;
    StreamingApi* api = FindApi(&version);
    if (!api) {
        g_state = 2;
        LogMissing(version);
        return nullptr;
    }
    static StHost host{};
    host.version = N3_ST_HOST_VERSION;
    host.grvaKnown = gamerva::g_known ? 1 : 0;
    host.grvaResolve = gamerva::g_resolve;
    host.protect = &HostProtect;
    host.pskipOff = &PSkip_Off;
    api->BindHost(&host);
    g_api = api;
    g_state = 1;
    return g_api;
}

namespace st {
// Present and the right table. Does not bind, so gamerva::Init can still run first.
bool Loaded() {
    if (g_state == 1) return true;
    if (g_state == 2) return false;
    bool version = false;
    if (!FindApi(&version)) {
        g_state = 2;
        LogMissing(version);
        return false;
    }
    return true;
}
// audit #1: [Patches] LoadOnlyCpuFixes lives in Nioh3Streaming.ini now (Streaming owns it). No DLL = off (its gate thread is
// in the DLL). Does not bind either.
int LoadOnlyCpuFixes() {
    bool version = false;
    StreamingApi* api = g_state == 1 ? g_api : g_state == 2 ? nullptr : FindApi(&version);
    return api ? api->LoWanted() : 0;
}
}  // namespace st

namespace bootio {
bool BootWanted(const ioctx::Ctx& ctx, BootCfg& cfg) {
    auto* a = Ready();
    return a && a->BiBootWanted ? a->BiBootWanted(&ctx, &cfg) : false;
}
bool BootTry(const ioctx::Ctx& ctx, BootCfg& cfg, int wcCap, unsigned long logicalCpus) {
    auto* a = Ready();
    return a && a->BiBootTry ? a->BiBootTry(&ctx, &cfg, wcCap, logicalCpus) : false;
}
void BootGiveUp(const ioctx::Ctx& ctx, BootCfg& cfg) {
    auto* a = Ready();
    if (a && a->BiBootGiveUp) a->BiBootGiveUp(&ctx, &cfg);
}
void WcSettled(const ioctx::Ctx& ctx, int wcCap) {
    auto* a = Ready();
    if (a && a->BiWcSettled) a->BiWcSettled(&ctx, wcCap);
}
}  // namespace bootio

namespace ptstart {
bool BootWanted(const wchar_t* iniPath) {
    auto* a = Ready();
    return a && a->PtsBootWanted ? a->PtsBootWanted(iniPath) : false;
}
bool BootTry(uintptr_t base, LogFn log) {
    auto* a = Ready();
    return a && a->PtsBootTry ? a->PtsBootTry(base, reinterpret_cast<void*>(log)) : false;
}
bool Applied() {
    auto* a = Ready();
    return a && a->PtsApplied ? a->PtsApplied() : false;
}
long WaitRounds() {
    auto* a = Ready();
    return a && a->PtsWaitRounds ? a->PtsWaitRounds() : 0;
}
}  // namespace ptstart

namespace loadmem {
bool Start(const StartInfo& info) {
    auto* a = Ready();
    return a && a->LmStart ? a->LmStart(&info) : false;
}
void LogLine() {
    auto* a = Ready();
    if (a && a->LmLogLine) a->LmLogLine();
}
}  // namespace loadmem

namespace zinfl {
bool Start(const ioctx::Ctx& ctx, const void* (*timer)(int w, InflFn inner)) {
    auto* a = Ready();
    return a && a->ZiStart ? a->ZiStart(&ctx, reinterpret_cast<const void*>(timer)) : false;
}
}  // namespace zinfl

namespace loadstats {
bool Wants(const ioctx::Ctx& ctx) {
    auto* a = Ready();
    return a && a->LsWants ? a->LsWants(&ctx) : false;
}
const void* InflateTimer(int w, InflFn inner) {
    auto* a = Ready();
    return a && a->LsInflateTimer ? a->LsInflateTimer(w, reinterpret_cast<void*>(inner)) : nullptr;
}
bool Start(const ioctx::Ctx& ctx, int loaderCap, bool readsByProbe) {
    auto* a = Ready();
    return a && a->LsStart ? a->LsStart(&ctx, loaderCap, readsByProbe ? 1 : 0) : false;
}
bool LoaderQueues(int act[2], int pend[2]) {
    auto* a = Ready();
    return a && a->LsLoaderQueues ? a->LsLoaderQueues(act, pend) : false;
}
int InflatesNow() {
    auto* a = Ready();
    return a && a->LsInflatesNow ? a->LsInflatesNow() : -1;
}
}  // namespace loadstats

namespace readhook {
bool WantsReads(const ioctx::Ctx& ctx) {
    auto* a = Ready();
    return a && a->RhWantsReads ? a->RhWantsReads(&ctx) : false;
}
bool StartLoadStats(const ioctx::Ctx& ctx) {
    auto* a = Ready();
    return a && a->RhStartLoadStats ? a->RhStartLoadStats(&ctx) : false;
}
bool Start(const ioctx::Ctx& ctx, bool loadStatsOn) {
    auto* a = Ready();
    return a && a->RhStart ? a->RhStart(&ctx, loadStatsOn ? 1 : 0) : false;
}
}  // namespace readhook

namespace readprobe {
bool Start(const ioctx::Ctx& ctx, bool loadStatsOn) {
    auto* a = Ready();
    return a && a->RpStart ? a->RpStart(&ctx, loadStatsOn ? 1 : 0) : false;
}
}  // namespace readprobe

namespace loadonly {
bool Start(const StartInfo& info) {
    auto* a = Ready();
    return a && a->LoStart ? a->LoStart(&info) : false;
}
}  // namespace loadonly

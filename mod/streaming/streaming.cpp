// Nioh3Streaming.dll (TASK #196279). Load, stream, and IO bodies live here.
// EngineFix keeps GF, W6, RWb and the VRR online disarm. A missing export is not this
// file's problem: EngineFix logs once and leaves loads stock.
#include "../shared/st_abi.h"
#include "../shared/gamerva.h"
#include "../shared/gamerva_sites.h"
#include "st_state.h"
#include "../loading/bootio.h"
#include "../loading/ptstart.h"
#include "../loading/loadmem.h"
#include "../loading/loadonly.h"
#include "../loading/loadstats.h"
#include "../loading/zinflate.h"
#include "../loading/readhook.h"
#include "../loading/readprobe.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static StHost g_hostStore{};

BOOL StHostProtect(LPVOID addr, SIZE_T size, DWORD newProt, PDWORD oldProt) {
    if (!g_hostStore.protect || !oldProt) return FALSE;
    return g_hostStore.protect(addr, size, newProt, oldProt) ? TRUE : FALSE;
}

int StHostPSkipOff(const char* mod, const char* feature, const char* iniName) {
    if (!g_hostStore.pskipOff) return 0;
    return g_hostStore.pskipOff(mod, feature, iniName);
}

static void BindHost(const StHost* h) {
    if (!h || h->version != N3_ST_HOST_VERSION || !h->protect || !h->pskipOff) return;
    // Copy. The caller's StHost can be a local. Hooks run after BindHost returns.
    g_hostStore = *h;
    g_stHost = g_hostStore;
    gamerva::g_known = h->grvaKnown != 0;
    gamerva::g_resolve = h->grvaResolve;
    gamerva::g_sitesMissing = &gamerva::SitesMissingHosted;  // #anybuild: SitesOk checks the feature's own addresses here too
    gamerva::g_isDlc2 = false;
    gamerva::g_playerSlot0Off = 0xCDu * 0x18u;
    if (!gamerva::g_known) {
        const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        if (base) {
            const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
            if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
                const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
                if (nt->Signature == IMAGE_NT_SIGNATURE && nt->FileHeader.TimeDateStamp >= 0x6B1FC343u) {
                    gamerva::g_isDlc2 = true;
                    gamerva::g_playerSlot0Off = 0x1360u;
                }
            }
        }
    }
}

static bool BiBootWanted(const void* ctx, void* cfg) {
    if (!ctx || !cfg) return false;
    return bootio::BootWanted(*static_cast<const ioctx::Ctx*>(ctx), *static_cast<bootio::BootCfg*>(cfg));
}
static bool BiBootTry(const void* ctx, void* cfg, int wcCap, unsigned long logical) {
    if (!ctx || !cfg) return false;
    return bootio::BootTry(*static_cast<const ioctx::Ctx*>(ctx), *static_cast<bootio::BootCfg*>(cfg), wcCap, logical);
}
static void BiBootGiveUp(const void* ctx, void* cfg) {
    if (ctx && cfg) bootio::BootGiveUp(*static_cast<const ioctx::Ctx*>(ctx), *static_cast<bootio::BootCfg*>(cfg));
}
static void BiWcSettled(const void* ctx, int wcCap) {
    if (ctx) bootio::WcSettled(*static_cast<const ioctx::Ctx*>(ctx), wcCap);
}
static bool PtsBootWanted(const wchar_t* iniPath) { return ptstart::BootWanted(iniPath); }
static bool PtsBootTry(uintptr_t base, void* log) {
    return ptstart::BootTry(base, reinterpret_cast<ptstart::LogFn>(log));
}
static bool PtsApplied() { return ptstart::Applied(); }
static long PtsWaitRounds() { return ptstart::WaitRounds(); }
static bool LmStart(const void* info) {
    return info && loadmem::Start(*static_cast<const loadmem::StartInfo*>(info));
}
static void LmLogLine() { loadmem::LogLine(); }
static bool ZiStart(const void* ctx, const void* timer) {
    if (!ctx) return false;
    using Timer = const void* (*)(int, zinfl::InflFn);
    return zinfl::Start(*static_cast<const ioctx::Ctx*>(ctx), reinterpret_cast<Timer>(timer));
}
static bool LsWants(const void* ctx) {
    return ctx && loadstats::Wants(*static_cast<const ioctx::Ctx*>(ctx));
}
static const void* LsInflateTimer(int w, void* inner) {
    return loadstats::InflateTimer(w, reinterpret_cast<loadstats::InflFn>(inner));
}
static bool LsStart(const void* ctx, int loaderCap, int readsByProbe) {
    return ctx && loadstats::Start(*static_cast<const ioctx::Ctx*>(ctx), loaderCap, readsByProbe != 0);
}
static bool LsLoaderQueues(int act[2], int pend[2]) { return loadstats::LoaderQueues(act, pend); }
static int LsInflatesNow() { return loadstats::InflatesNow(); }
static bool RhWantsReads(const void* ctx) {
    return ctx && readhook::WantsReads(*static_cast<const ioctx::Ctx*>(ctx));
}
static bool RhStartLoadStats(const void* ctx) {
    return ctx && readhook::StartLoadStats(*static_cast<const ioctx::Ctx*>(ctx));
}
static bool RhStart(const void* ctx, int loadStatsOn) {
    return ctx && readhook::Start(*static_cast<const ioctx::Ctx*>(ctx), loadStatsOn != 0);
}
static bool RpStart(const void* ctx, int loadStatsOn) {
    return ctx && readprobe::Start(*static_cast<const ioctx::Ctx*>(ctx), loadStatsOn != 0);
}
static bool LoStart(const void* info) {
    return info && loadonly::Start(*static_cast<const loadonly::StartInfo*>(info));
}

static StreamingApi g_api;

extern "C" __declspec(dllexport) StreamingApi* Nioh3Streaming_GetApi(void) {
    g_api.version = N3_STREAMING_VERSION;
    g_api.BindHost = BindHost;
    g_api.BiBootWanted = BiBootWanted;
    g_api.BiBootTry = BiBootTry;
    g_api.BiBootGiveUp = BiBootGiveUp;
    g_api.BiWcSettled = BiWcSettled;
    g_api.PtsBootWanted = PtsBootWanted;
    g_api.PtsBootTry = PtsBootTry;
    g_api.PtsApplied = PtsApplied;
    g_api.PtsWaitRounds = PtsWaitRounds;
    g_api.LmStart = LmStart;
    g_api.LmLogLine = LmLogLine;
    g_api.ZiStart = ZiStart;
    g_api.LsWants = LsWants;
    g_api.LsInflateTimer = LsInflateTimer;
    g_api.LsStart = LsStart;
    g_api.LsLoaderQueues = LsLoaderQueues;
    g_api.LsInflatesNow = LsInflatesNow;
    g_api.RhWantsReads = RhWantsReads;
    g_api.RhStartLoadStats = RhStartLoadStats;
    g_api.RhStart = RhStart;
    g_api.RpStart = RpStart;
    g_api.LoStart = LoStart;
    return &g_api;
}

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    (void)api;
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}

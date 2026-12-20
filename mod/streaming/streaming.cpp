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
#include <cstdarg>
#include "../n3engine/src/core_api.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/sections_abi.h"
#include "../shared/abi/streaming_abi.h"
#include "../common/own_ini_calc.h"
#include "../common/catsec.h"
#include "st_catalog_gen.h"  // Streaming's rows (mod/settings/catalog.json "owner": "Streaming"; generate_catalog.py)
#include "st_ini_calc.h"

// audit #1: Streaming owns its settings. Its own ini beside the DLL (one-time move out of Nioh3EngineFix.ini, st_ini_calc.h);
// every Start EngineFix calls gets this file instead of EngineFix's; its rows are its own page section, anchored where
// EngineFix drew them (Optimizations > CPU: RC, Inflate; the layout-1 Patches / Profiler / Memory pages: all of them).
static wchar_t g_iniW[MAX_PATH] = L"";
static char g_iniA[MAX_PATH] = "";
static const Nioh3CoreApi* g_core = nullptr;
static catsec::Section g_sec;
N3CATSEC_PROVIDER(StSec, g_sec, "Streaming", "EngineFix.Cpu")

static void StLog(const char* fmt, ...) {
    char b[512];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    if (g_core && g_core->log) g_core->log("Streaming", N3_LOG_INFO, "%s", b);
}

static void Migrate(const char* ownDir) {
    if (!OwnIniNeedRun(GetPrivateProfileIntA("Migrated", "FromEngineFix", 0, g_iniA) != 0)) return;
    char exeDir[MAX_PATH] = "";
    const DWORD en = GetModuleFileNameA(nullptr, exeDir, MAX_PATH);
    if (en && en < MAX_PATH) {
        char* slash = strrchr(exeDir, '\\');
        if (slash) slash[1] = 0;
    }
    char cand[3][260];
    const int n = stini::OldIniCandidates(ownDir, exeDir, cand);
    const char* old = nullptr;
    for (int i = 0; i < n && !old; ++i)
        if (GetFileAttributesA(cand[i]) != INVALID_FILE_ATTRIBUTES) old = cand[i];
    int moved = 0;
    if (old) {
        const int lfd = (int)GetPrivateProfileIntA("Patches", "LoadFixDefaultV", 0, old);
        for (int i = 0; i < stini::kKeyN; ++i) {
            const stini::Key& k = stini::kKeys[i];
            char v[256], nv[8];
            const int haveOld = GetPrivateProfileStringA(k.section, k.key, "\x01", v, sizeof v, old) != 1 || v[0] != '\x01';
            const int haveNew = GetPrivateProfileStringA(k.section, k.key, "\x01", nv, sizeof nv, g_iniA) != 1 || nv[0] != '\x01';
            const int plan = OwnIniKeyPlan(0, haveOld, haveNew, 0);
            if (plan == OWNINI_KEEP) continue;
            if (!haveNew) WritePrivateProfileStringA(k.section, k.key, stini::CarryValue(k.section, k.key, v, lfd), g_iniA);
            if (plan == OWNINI_MOVE) WritePrivateProfileStringA(k.section, k.key, nullptr, old);
            ++moved;
        }
    }
    WritePrivateProfileStringA("Migrated", "FromEngineFix", "1", g_iniA);
    StLog("settings file %s (%d key(s) taken over once from %s)", g_iniA, moved, old ? old : "no EngineFix ini");
}

static BOOL CALLBACK InitOnceFn(PINIT_ONCE, PVOID, PVOID*) {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&InitOnceFn), &self);
    char dir[MAX_PATH] = "";
    const DWORD n = GetModuleFileNameA(self, dir, MAX_PATH);
    if (n && n < MAX_PATH) {
        char* slash = strrchr(dir, '\\');
        if (slash) slash[1] = 0;
    }
    snprintf(g_iniA, sizeof g_iniA, "%sNioh3Streaming.ini", dir);
    MultiByteToWideChar(CP_ACP, 0, g_iniA, -1, g_iniW, MAX_PATH);
    Migrate(dir);
    g_sec.Init(ownercat::kRows, ownercat::kRowN, g_iniW);
    return TRUE;
}
static void EnsureInit() {
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    InitOnceExecuteOnce(&once, InitOnceFn, nullptr, nullptr);
}

// EngineFix's io context with this DLL's ini: the path, and the keys EngineFix read for it (ioctx Ini) from this file. A key
// this file lacks keeps EngineFix's value, which is then the shipped value (the key moved out of its ini).
static ioctx::Ctx g_io;
static const ioctx::Ctx& Own(const void* ctx) {
    EnsureInit();
    g_io = *static_cast<const ioctx::Ctx*>(ctx);
    g_io.iniPath = g_iniW;
    g_io.ini.loadStats = (int)GetPrivateProfileIntW(L"Profiler", L"LoadStats", g_io.ini.loadStats, g_iniW);
    g_io.ini.readProbe = (int)GetPrivateProfileIntW(L"Profiler", L"ReadProbe", g_io.ini.readProbe, g_iniW);
    g_io.ini.rc = (int)GetPrivateProfileIntW(L"Patches", L"RC", g_io.ini.rc, g_iniW);
    g_io.ini.aq = (int)GetPrivateProfileIntW(L"Patches", L"AQ", g_io.ini.aq, g_iniW);
    g_io.ini.sr = (int)GetPrivateProfileIntW(L"Patches", L"SR", g_io.ini.sr, g_iniW);
    g_io.ini.pf = (int)GetPrivateProfileIntW(L"Patches", L"PF", g_io.ini.pf, g_iniW);
    return g_io;
}

static StHost g_hostStore{};

BOOL StHostProtect(LPVOID addr, SIZE_T size, DWORD newProt, PDWORD oldProt) {
    if (!g_hostStore.protect || !oldProt) return FALSE;
    return g_hostStore.protect(addr, size, newProt, oldProt) ? TRUE : FALSE;
}

int StHostPSkipOff(const char* mod, const char* feature, const char* iniName) {
    if (!g_hostStore.pskipOff) return 0;
    return g_hostStore.pskipOff(mod, feature, iniName);
}

static volatile long g_hostBound = 0;  // EngineFix bound its host (it runs the boot IO gate in 2.0.28)

// One clear line when EngineFix never binds: in 2.0.28 the boot IO gate still lives in EngineFix (followups-229), so
// without it Streaming's load patches stay off. Its settings rows and the "streaming" service still work.
static DWORD WINAPI NoHostCheck(LPVOID) {
    Sleep(60000);
    if (!g_hostBound)
        StLog("EngineFix is not loaded: Streaming's load patches need it in this version and stay off (settings kept)");
    return 0;
}

static void BindHost(const StHost* h) {
    if (!h || h->version != N3_ST_HOST_VERSION || !h->protect || !h->pskipOff) return;
    // Copy. The caller's StHost can be a local. Hooks run after BindHost returns.
    g_hostStore = *h;
    g_stHost = g_hostStore;
    InterlockedExchange(&g_hostBound, 1);
    gamerva::BindHosted(h->grvaKnown != 0, h->grvaResolve, reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)));
}

static bool BiBootWanted(const void* ctx, void* cfg) {
    if (!ctx || !cfg) return false;
    return bootio::BootWanted(Own(ctx), *static_cast<bootio::BootCfg*>(cfg));
}
static bool BiBootTry(const void* ctx, void* cfg, int wcCap, unsigned long logical) {
    if (!ctx || !cfg) return false;
    return bootio::BootTry(Own(ctx), *static_cast<bootio::BootCfg*>(cfg), wcCap, logical);
}
static void BiBootGiveUp(const void* ctx, void* cfg) {
    if (ctx && cfg) bootio::BootGiveUp(Own(ctx), *static_cast<bootio::BootCfg*>(cfg));
}
static void BiWcSettled(const void* ctx, int wcCap) {
    if (ctx) bootio::WcSettled(Own(ctx), wcCap);
}
static bool PtsBootWanted(const wchar_t*) {
    EnsureInit();
    return ptstart::BootWanted(g_iniW);  // its own ini, never EngineFix's
}
static bool PtsBootTry(uintptr_t base, void* log) {
    return ptstart::BootTry(base, reinterpret_cast<ptstart::LogFn>(log));
}
static bool PtsApplied() { return ptstart::Applied(); }
static long PtsWaitRounds() { return ptstart::WaitRounds(); }
static bool LmStart(const void* info) {
    if (!info) return false;
    EnsureInit();
    static loadmem::StartInfo own;
    own = *static_cast<const loadmem::StartInfo*>(info);
    own.iniPath = g_iniW;
    return loadmem::Start(own);
}
static int LoWanted() {  // [Patches] LoadOnlyCpuFixes, which EngineFix used to read from its own ini (v2)
    EnsureInit();
    return (int)GetPrivateProfileIntW(L"Patches", L"LoadOnlyCpuFixes", 0, g_iniW);
}
static void LmLogLine() { loadmem::LogLine(); }
static bool ZiStart(const void* ctx, const void* timer) {
    if (!ctx) return false;
    using Timer = const void* (*)(int, zinfl::InflFn);
    return zinfl::Start(Own(ctx), reinterpret_cast<Timer>(timer));
}
static bool LsWants(const void* ctx) {
    return ctx && loadstats::Wants(Own(ctx));
}
static const void* LsInflateTimer(int w, void* inner) {
    return loadstats::InflateTimer(w, reinterpret_cast<loadstats::InflFn>(inner));
}
static bool LsStart(const void* ctx, int loaderCap, int readsByProbe) {
    return ctx && loadstats::Start(Own(ctx), loaderCap, readsByProbe != 0);
}
static bool LsLoaderQueues(int act[2], int pend[2]) { return loadstats::LoaderQueues(act, pend); }
static int LsInflatesNow() { return loadstats::InflatesNow(); }
static bool RhWantsReads(const void* ctx) {
    return ctx && readhook::WantsReads(Own(ctx));
}
static bool RhStartLoadStats(const void* ctx) {
    return ctx && readhook::StartLoadStats(Own(ctx));
}
static bool RhStart(const void* ctx, int loadStatsOn) {
    return ctx && readhook::Start(Own(ctx), loadStatsOn != 0);
}
static bool RpStart(const void* ctx, int loadStatsOn) {
    return ctx && readprobe::Start(Own(ctx), loadStatsOn != 0);
}
static bool LoStart(const void* info) {
    return info && loadonly::Start(*static_cast<const loadonly::StartInfo*>(info));
}

// "streaming" service (shared/abi/streaming_abi.h): live load counters for other mods (Diagnostics' hitch log), no EngineFix.
static int32_t SvcLoaderQueues(int32_t act[2], int32_t pend[2]) {
    int a[2] = {0, 0}, p[2] = {0, 0};
    if (!act || !pend || !loadstats::LoaderQueues(a, p)) return 0;
    act[0] = a[0]; act[1] = a[1]; pend[0] = p[0]; pend[1] = p[1];
    return 1;
}
static int32_t SvcInflatesNow(void) { return loadstats::InflatesNow(); }
static const N3StreamingSvc g_statsSvc = {N3_SVC_HDR(N3StreamingSvc, N3_STREAMING_SVC_VERSION), SvcLoaderQueues, SvcInflatesNow};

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
    g_api.LoWanted = LoWanted;
    EnsureInit();
    return &g_api;
}

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    g_core = api;
    EnsureInit();
    if (NIOH3_CORE_HAS_V4(api) && api->svc_publish &&
        !api->svc_publish("section.EngineFix.Cpu.Streaming", N3_SECTIONS_VERSION, &StSec_section, (uint32_t)sizeof StSec_section, "Streaming"))
        StLog("could not publish its settings rows (section.EngineFix.Cpu.Streaming)");
    if (NIOH3_CORE_HAS_V4(api) && api->svc_publish &&
        !api->svc_publish(N3_STREAMING_SVC, N3_STREAMING_SVC_VERSION, &g_statsSvc, (uint32_t)sizeof g_statsSvc, "Streaming"))
        StLog("could not publish the streaming service");
    if (HANDLE t = CreateThread(nullptr, 0, NoHostCheck, nullptr, 0, nullptr)) CloseHandle(t);
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}

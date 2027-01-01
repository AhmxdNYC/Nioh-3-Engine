// Nioh3Streaming.dll - fast loading and asset streaming (2.0.28: standalone). Read fixes (RC / SR / AQ / EP), the fast unpacker
// (Inflate), trace prefetch (PF), the boot-time IO patches (TSY / SH), the load-memory sweeper (LM) and the load measurements
// (LoadStats / LoadGates / ReadProbe). Everything starts from here: own settings file (Nioh3Streaming.ini), own log
// (Nioh3Streaming.log), own byte-pattern table (rvas.json -> rvas_gen.h). This DLL calls no other mod. With EngineFix present it
// reads three keys of Core's service "start" (shared/abi/start_abi.h, st_boot_calc.h): when its patches are in, its worker cap, its loader cap.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "../n3engine/src/core_api.h"
#include "../shared/start_line.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/probe_abi.h"
#include "../shared/abi/sections_abi.h"
#include "../shared/abi/streaming_abi.h"
#include "../shared/abi/start_abi.h"
#include "../shared/gamerva.h"
#include "../shared/known_build.h"
#include "../shared/loader_ctx.h"
#include "../shared/pattern_skip.h"
#include "../shared/st_ctx_keys.h"
#include "../common/catsec.h"
#include "../common/logprev.h"
#include "st_catalog_gen.h"  // Streaming's rows (mod/settings/catalog.json "owner": "Streaming"; generate_catalog.py)
#include "st_boot_calc.h"
#include "st_gamerva.h"
#include "ioctx_make.h"
#include "bootio.h"
#include "latelog.h"
#include "loadend.h"
#include "loadmem.h"
#include "loadphases.h"
#include "loadstats.h"
#include "openfiles.h"
#include "pageload.h"
#include "proporder.h"
#include "propplaces.h"
#include "readhook.h"
#include "readprobe.h"
#include "zinflate.h"
#include "../shared/n3abort.h"
#include "../shared/plugins_wait.h"

namespace {

const Nioh3CoreApi* g_core = nullptr;
volatile long* g_flag = nullptr;    // Core [Mods] Streaming (null = no v3 Core: on)
wchar_t g_ini[MAX_PATH] = L"";      // Nioh3Streaming.ini beside this DLL
HANDLE g_logFile = INVALID_HANDLE_VALUE;
SRWLOCK g_logLock = SRWLOCK_INIT;
uintptr_t g_base = 0;

// The rows are Streaming's own page section, anchored where they have always been (Optimizations > CPU: RC, Inflate; the
// layout-1 Patches / Profiler / Memory pages: all of them). Every row applies at the next launch.
catsec::Section g_sec;
N3CATSEC_PROVIDER(StSec, g_sec, "Streaming", "EngineFix.Cpu")

void Log(const char* fmt, ...) {
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    SYSTEMTIME st;
    GetLocalTime(&st);
    char line[1100];
    const int n = snprintf(line, sizeof line, "[%02u:%02u:%02u.%03u] %s\r\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, msg);
    AcquireSRWLockExclusive(&g_logLock);
    if (g_logFile != INVALID_HANDLE_VALUE && n > 0) {
        DWORD w = 0;
        WriteFile(g_logFile, line, (DWORD)(n < (int)sizeof line ? n : (int)sizeof line - 1), &w, nullptr);
    }
    ReleaseSRWLockExclusive(&g_logLock);
}

int64_t Ctx(const char* key, int64_t def) { return NIOH3_CORE_HAS_V4(g_core) && g_core->ctx_get ? g_core->ctx_get(key, def) : def; }

// to the loader: the game may start (shared/loader_ctx.h)
void SayReady() {
    static bool said;
    if (!said && NIOH3_CORE_HAS_V4(g_core) && g_core->ctx_set) g_core->ctx_set(N3CTX_LOADER_READY "Streaming", 1);
    said = true;
}

// ---- boot -------------------------------------------------------------------------------------------------------------------
// From our load until the game's code is unpacked: TSY and SH must land before the game sizes its thread pools and opens its
// archives. Returns once the code is ready (or never came). `cap` keeps following EngineFix's worker cap in WaitForEngineFix.
void WaitForCode(const ioctx::Ctx& io, stboot::WorkerCap& cap) {
    bootio::BootCfg cfg;
    bool pending = bootio::BootWanted(io, cfg);
    const DWORD logical = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    const DWORD t0 = GetTickCount();
    DWORD first = 0;
    bool ready = false;
    auto boot = [&] {
        const bool capChanged = cap.Update(Ctx(N3CTX_START_STAGE, N3START_NONE), Ctx(N3CTX_START_WORKER_CAP, 0));
        if (pending) pending = bootio::BootTry(io, cfg, cap.cap, logical, ready);
        if (capChanged) bootio::WcSettled(io, cap.cap, cap.final);
    };
    for (;;) {
        boot();
        const DWORD now = GetTickCount();
        const int spots = stgame::CodeSpots();
        if (spots && !first) first = now ? now : 1;
        ready = stboot::CodeReady(spots, stgame::kCheckSpots, first ? now - first : 0);
        if (ready || now - t0 > 60000) break;
        SayReady();  // tried once, and this loop writes what the packed code still hides
        Sleep(pending && now - t0 < 2000 ? 0 : 20);
    }
    boot();
    SayReady();
    if (ready && (!g_flag || *g_flag)) pageload::Boot(io);  // [Patches] PageLoad: seconds before the game creates its graphics device
    if (pending) bootio::BootGiveUp(io, cfg);
    if (ready) Sleep(200);  // let the unpacker finish whatever it does after the last byte
    Log(ready ? "code is decrypted (%lu ms after start)" : "code did not reach the expected state within %lu ms - starting anyway, each site is still verified",
        GetTickCount() - t0);
}

void WaitForEngineFix(const ioctx::Ctx& io, stboot::WorkerCap& cap) {
    N3PluginsWait plugins(g_core, "Streaming");  // they check the game's own code while they start, and EngineFix's own patches wait for them too
    DWORD t0 = GetTickCount();
    for (;;) {
        const bool loaderDone = Ctx(N3CTX_LOADER_DONE, 0) != 0;  // first: whoever patches the start says so while it is being loaded
        const int64_t boot = Ctx(N3CTX_START_STAGE, N3START_NONE);
        if (cap.Update(boot, Ctx(N3CTX_START_WORKER_CAP, 0))) bootio::WcSettled(io, cap.cap, cap.final);
        if (plugins.Pending()) {
            Sleep(20);
            t0 = GetTickCount();  // EngineFix's time counts from when it may go on
            continue;
        }
        const DWORD ms = GetTickCount() - t0;
        switch (stboot::HooksMayStart(boot, loaderDone, ms)) {
            case stboot::Go::kWait: break;
            case stboot::Go::kNow: Log("EngineFix's patches are in (waited %lu ms)", ms); return;
            case stboot::Go::kNoEngineFix: Log("EngineFix is off or not installed - running without it"); return;
            case stboot::Go::kTimeout: Log("EngineFix did not finish starting in %lu ms - going on", ms); return;
        }
        Sleep(20);
    }
}

// The live load counters for EngineFix's stall lines (shared/st_ctx_keys.h). Only while LoadStats measures.
void PublishCounters() {
    static int64_t last[3] = {N3ST_LOAD_NONE, N3ST_LOAD_NONE, -1};
    static const char* const kKey[3] = {N3CTX_ST_LOAD_A, N3CTX_ST_LOAD_B, N3CTX_ST_INFLATES};
    int act[2], pend[2];
    loadstats::LoaderQueues(act, pend);
    const int64_t now[3] = {N3StLoadPack(act[0], pend[0]), N3StLoadPack(act[1], pend[1]), loadstats::InflatesNow()};
    for (int i = 0; i < 3; ++i)
        if (now[i] != last[i]) g_core->ctx_set(kKey[i], last[i] = now[i]);
}

bool StartHooks(const ioctx::Ctx& io) {
    {  // load-memory sweeper ([Memory] LM = 0 by default)
        loadmem::StartInfo li;
        li.log = &Log;
        li.iniPath = g_ini;
        li.base = g_base;
        li.knownBuild = io.knownBuild;
        loadmem::Start(li);
    }
    propplaces::Start(io);   // [Patches] PropPlaces (0 by default)
    proporder::Start(io);    // [Patches] NearFirst, [Profiler] PropLog (0 by default), LateLog
    openfiles::Start(io);    // [Profiler] OpenFileLog, [Patches] OpenFileLimit (0 by default), LateLog
    // Inflate patches its own call sites before LoadStats, which then leaves them alone (with LoadStats on they go through its
    // timing hook).
    zinfl::Start(io, loadstats::Wants(io) ? &loadstats::InflateTimer : nullptr);
    const bool readsByProbe = readhook::WantsReads(io);
    readhook::StartLoadStats(io);  // LoadStats alone: the dispatcher patches its 7 read sites first (loadstats::Start counts them)
    // not published: EngineFix is off, or it stopped before [Patches] LC could change anything = the game's own cap
    int64_t cap = Ctx(N3CTX_START_LOADER_CAP, N3START_CAP_NONE);
    if (cap == N3START_CAP_NONE) {
        const int64_t boot = Ctx(N3CTX_START_STAGE, N3START_NONE);
        if (boot > N3START_NONE && boot < N3START_DONE) Log("EngineFix's loader cap is unknown - LoadStats counts with the game's own");
        cap = N3START_LOADER_CAP_STOCK;
    }
    const bool lsOn = loadstats::Start(io, (int)cap, readsByProbe);
    readprobe::Start(io, lsOn);  // ReadProbe (needs LoadStats) + the EP event pool
    // the read-site dispatcher: starts readfix (RC / AQ / SR) and prefetch (PF), then patches the 14 read sites
    readhook::Start(io, lsOn);
    return lsOn && NIOH3_CORE_HAS_V4(g_core) && g_core->ctx_set;
}

DWORD WINAPI Worker(void*) {
    const bool known = n3kb_classify(g_base) != N3KB_UNKNOWN;
    gamerva::Init(g_base, known, &Log);
    const ioctx::Ctx io = ioctx::Make(&Log, g_ini, g_base, known);
    stboot::WorkerCap cap;
    WaitForCode(io, cap);
    if (!openfiles::Asked(io)) gamerva::QuietFile("openfiles.cpp");  // off: a missing address is no report line
    if (!proporder::Asked(io)) gamerva::QuietFile("proporder.cpp");
    if (!propplaces::Wants(io)) gamerva::QuietFile("propplaces.cpp");
    gamerva::QuietFile("propsteps_sites.h");  // log only: without these places there are no "PropSteps:" lines, and nobody needs to know
    if (!pageload::Wants(io)) gamerva::QuietFile("pageload.cpp");
    if (!loadend::Wants(io)) gamerva::QuietFile("loadend.cpp");
    if (!loadphases::Wants(io)) gamerva::QuietFile("loadphases.cpp");
    gamerva::Verify();  // before EngineFix patches: every address is found in the game's own code
    if (!g_flag || *g_flag) {
        // not after EngineFix like the rest: LoadPhases times the start from its first screen on. No other mod uses these places.
        loadphases::Start(io);  // [Profiler] LoadPhases (0 by default)
        loadend::Start(io);     // [Patches] ShortLoadEnd (0 by default)
    }
    if (latelog::OldGame(io))
        Log("this game version is older than 3.00.01: PageLoad, NearFirst, PropPlaces and OpenFileLimit do nothing here, whatever they are set to, and there are "
            "no lines about late models. The game loads them its own way.");
    pageload::Start(io);  // the "Pages:" line: reads only
    WaitForEngineFix(io, cap);
    if (g_flag && !*g_flag) {
        Log("turned off in Mod Forge before the start - no hooks installed");
        return 0;
    }
    const bool counters = StartHooks(io);
    for (DWORD lastLine = GetTickCount();;) {
        Sleep(counters ? 250 : 30000);
        if (counters) PublishCounters();
        if (GetTickCount() - lastLine < 29000) continue;
        lastLine = GetTickCount();
        loadmem::LogLine();  // no-op unless [Memory] LM = 1
    }
}

// ---- live load counters for other mods: "streaming" service (shared/abi/streaming_abi.h) and the Probe tool ----
int32_t LoaderQueues(int32_t act[2], int32_t pend[2]) {
    int a[2] = {0, 0}, p[2] = {0, 0};
    if (!act || !pend || !loadstats::LoaderQueues(a, p)) return 0;
    act[0] = a[0]; act[1] = a[1]; pend[0] = p[0]; pend[1] = p[1];
    return 1;
}
int32_t InflatesNow(void) { return loadstats::InflatesNow(); }
const N3StreamingSvc g_statsSvc = {N3_SVC_HDR(N3StreamingSvc, N3_STREAMING_SVC_VERSION), LoaderQueues, InflatesNow};

// what reports and freeze lines say about this mod (Probe tool)
uint32_t SettingsSection(const wchar_t* section, wchar_t* out, uint32_t cap) { return GetPrivateProfileSectionW(section, out, cap, g_ini); }
const N3ProbePart kReportPart = {N3_SVC_HDR(N3ProbePart, N3_PROBE_PART_VERSION), &SettingsSection, &LoaderQueues, &InflatesNow};

void OpenFiles() {
    wchar_t path[MAX_PATH] = L"";
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&OpenFiles), &self))
        GetModuleFileNameW(self, path, MAX_PATH);
    if (wchar_t* s = wcsrchr(path, L'\\')) s[1] = 0;
    _snwprintf_s(g_ini, _TRUNCATE, L"%sNioh3Streaming.ini", path);
    // the previous session's log stays as Nioh3Streaming-prev.log (a hang leaves its load lines for the next report)
    const std::wstring log = std::wstring(path) + L"Nioh3Streaming.log";
    g_logFile = logprev::Open(log);
}

}  // namespace

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    g_core = api;
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    OpenFiles();
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "Streaming", Log);
    if (NIOH3_CORE_HAS_V3(api) && api->mod_flag) g_flag = api->mod_flag("Streaming");
    Log("Nioh3Streaming.dll started (Core v%u)", api ? api->version : 0u);
    Log("settings file %ls", g_ini);
    g_sec.Init(ownercat::kRows, ownercat::kRowN, g_ini);
    if (NIOH3_CORE_HAS_V4(api) && api->svc_publish) {
        if (!api->svc_publish("section.EngineFix.Cpu.Streaming", N3_SECTIONS_VERSION, &StSec_section, (uint32_t)sizeof StSec_section, "Streaming"))
            Log("could not publish its settings rows (section.EngineFix.Cpu.Streaming)");
        if (!api->svc_publish(N3_STREAMING_SVC, N3_STREAMING_SVC_VERSION, &g_statsSvc, (uint32_t)sizeof g_statsSvc, "Streaming"))
            Log("could not publish the streaming service");
    }
    const auto* probe = static_cast<const N3ProbeApi*>(N3SvcGet(api, N3_PROBE_SVC, 2));
    if (!probe || !probe->part_add(&kReportPart, "Streaming"))
        Log("Probe tool not loaded (Mods\\Tools\\Probe) - reports do not list these settings, freeze lines show no load queues this session");
    if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h);
    else SayReady();
    return 7;
}

extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    Log("turned %s (installed patches stay until the game restarts)", on ? "on" : "off");
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}

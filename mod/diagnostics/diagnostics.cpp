// Nioh3Diagnostics.dll - performance and freeze diagnostics: the freeze log and report snapshot (hitchlog, perfsnap), the back-end waits (bkstats), the particle counters (vfxstats), the sampling,
// GPU, replay, meshlet, job and function profilers, the OSS probes (ossprobe), the draw counter (dsubcount), the pad latency (padlat), memory lines (memstats), loading times and the asset log (assetlog), FileLinger,
// live control and the DXGI call trace.
// Standalone: own settings (Nioh3Diagnostics.ini), own byte-pattern table (rvas.json), own code sites (dg_sites.cpp). What it
// measures from other modules' hooks comes through tools (dg_feed.h, dg_sink.h): Probe, Present, Pso, Ktgl. This DLL calls no other
// mod and none calls it; without them the lines that need them are left out. Every profiler that is off costs nothing.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cwchar>

#include "../controller_features.h"
#include "../shared/loader_ctx.h"
#include "../shared/code_ready.h"
#include "../shared/gamerva.h"
#include "../shared/known_build.h"
#include "../common/catsec.h"
#include "assetlog.h"
#include "assetlog_row_calc.h"
#include "bkstats.h"
#include "dg_catalog_gen.h"
#include "dg_feed.h"
#include "dg_log.h"
#include "dg_scan.h"
#include "dg_sink.h"
#include "dg_sites.h"
#include "dg_start_calc.h"
#include "dsubcount.h"
#include "dxgidiag.h"
#include "fhlinger.h"
#include "fnprobe.h"
#include "gpuprof.h"
#include "hitchlog.h"
#include "livectl.h"
#include "memstats.h"
#include "mlprobe.h"
#include "ossprobe.h"
#include "padlat.h"
#include "perfsnap.h"
#include "replayprof.h"
#include "sp.h"
#include "vfxstats.h"
#include "../shared/start_line.h"
#include "../shared/n3abort.h"
#include "../shared/plugins_wait.h"

namespace {

volatile long* g_flag = nullptr;  // Core [Mods] Diagnostics (null = no v3 Core: on)
wchar_t g_dir[MAX_PATH] = L"";    // this DLL's folder, trailing backslash
wchar_t g_ini[MAX_PATH] = L"";    // Nioh3Diagnostics.ini
uintptr_t g_base = 0;
using dg::Log;

bool On() { return !g_flag || *g_flag != 0; }
int Ini(const wchar_t* sec, const wchar_t* key, int def) { return (int)GetPrivateProfileIntW(sec, key, def, g_ini); }
int Prof(const wchar_t* key, int def = 0) { return Ini(L"Profiler", key, def); }

const char* WineVersion() {
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    auto f = nt ? reinterpret_cast<const char* (*)()>(GetProcAddress(nt, "wine_get_version")) : nullptr;
    return f ? f() : nullptr;
}

// SteamStub decrypts .text after we load: wait until all of it is there (shared/code_ready.h); every feature still checks its own bytes.
codeready::Result WaitDecrypted() {
    const codeready::Result r = codeready::Wait([](const char* s) { return dgscan::Unique(g_base, s) != 0; },
                                                [] { return (uint32_t)GetTickCount(); },
                                                [](uint32_t ms) {
                                                    dg::LogFlush();
                                                    Sleep(ms);
                                                });
    gamerva::g_missWhy = r.Why();
    return r;
}

// Someone feeds (EngineFix): start after its own installs, as before the split - the freeze log's counters exist then, and the
// replay profiler wraps the token table last.
void WaitForFeed() {
    // Our probes patch game code, which the drop-in plugins look at while they start. The feed's own installs wait for them too, so the time
    // limits below count from there.
    N3PluginsWait plugins(dg::Core(), "Diagnostics");
    while (plugins.Pending()) {
        dg::LogFlush();
        Sleep(50);
    }
    const DWORD t0 = GetTickCount();
    DWORD tFed = 0;
    for (;; Sleep(50)) {
        N3PbSession s{};
        dgstart::Seen seen{};
        const Nioh3CoreApi* c = dg::Core();
        seen.loaderDone = c && c->ctx_get(N3CTX_LOADER_DONE, 0) != 0;  // before the look for a feed: a feed is set while its mod loads
        seen.feed = dg::HaveFeed();
        if (seen.feed) dg::LogFlush();
        const auto session = dg::Feed().session;
        seen.tellsWhen = session != nullptr;
        seen.done = session && session(&s);
        const DWORD now = GetTickCount();
        if (seen.feed && !tFed) tFed = now ? now : 1;
        const dgstart::Go go = dgstart::MayStart(seen, now - t0, tFed ? now - tFed : 0);
        if (go == dgstart::Go::kWait) continue;
        if (go == dgstart::Go::kAlone) {
            dg::LogAlone();
            if (dg::ProbeTool())  // without the tool dg_sink.cpp has said so already
                Log("DIAGNOSTICS: Engine Fix is off or missing - its wait counters, particle peaks, kick limit, frame stamps and settings are left out");
        }
        return;
    }
}

template <class T>
T Info() {
    T i;
    i.log = &Log;
    i.iniPath = g_ini;
    return i;
}
template <class T>
T GameInfo(bool known) {
    T i = Info<T>();
    i.base = g_base;
    i.knownBuild = known;
    return i;
}

void StartPadLatency(bool known) {  // Engine Fix has published ControllerFeatures and installed the stamps by now
    if (!padlat::Wanted(g_ini)) return;
    if (!ControllerFeaturesOn()) {
        Log("PadLatency: off - [General] ControllerFeatures = 0 (Nioh3Menu.ini)");
        return;
    }
    padlat::StartInfo li = Info<padlat::StartInfo>();
    li.base = reinterpret_cast<uint8_t*>(g_base);
    li.knownBuild = known;
    N3PbStamps s{};
    if (dg::FrameStamps(s) && s.slots == 4096) {  // padlat's DrainTs reads a ring of that size
        li.tsRing = s.ring;
        li.tsRingIdx = s.next;
        li.tsOn = s.on;
    }
    padlat::Start(li);
}

void StartProfilers(bool known) {
    const bool gpuProf = Prof(L"GPUProf") != 0, markers = Prof(L"GPUProf_Markers") != 0;
    gp::StartInfo pi = Info<gp::StartInfo>();
    pi.base = reinterpret_cast<uint8_t*>(g_base);
    pi.codeOk = (gpuProf || markers) && dgsites::MarkerCodeOk(g_base, &Log, gpuProf ? "GPUProf" : "GPUProf_Markers");
    pi.wine = WineVersion();
    if (Prof(L"JT", Ini(L"Patches", L"JT", 0))) {
        const Nioh3CoreApi* c = dg::Core();
        dgsites::InstallJobTimer(g_base, g_ini, &Log, c ? c->hook_claim : nullptr);
    }
    replayprof::Start(GameInfo<replayprof::StartInfo>(known));
    gp::Start(pi);
    sp::StartInfo si = Info<sp::StartInfo>();
    si.base = g_base;
    si.presentQpc = &dg::LastPresent;
    sp::Start(si);
    memstats::Start(GameInfo<memstats::StartInfo>(known));
    fhlinger::Start(GameInfo<fhlinger::StartInfo>(known));
    mlprobe::Start(GameInfo<mlprobe::StartInfo>(known));
    fnprobe::Start(GameInfo<fnprobe::StartInfo>(known));
    ossprobe::StartInfo oi = GameInfo<ossprobe::StartInfo>(known);
    oi.gameFrames = &dg::Frames;
    ossprobe::Start(oi);
    dsubcount::Start(GameInfo<dsubcount::StartInfo>(known));
    StartPadLatency(known);
}

// ---- live control: rows, tuning values and shader sets live in the module that feeds ----
int LiveRemote(const char* key, int set, int value, char* reply, size_t n, unsigned ms) {
    const auto f = dg::Feed().live_menu;
    if (f) return f(key, set, value, reply, (uint32_t)n, ms);
    snprintf(reply, n, "menu not available");
    return -1;
}
bool LiveTuning(const char* key, const char* value, char* reply, size_t n) {
    const auto f = dg::Feed().live_tuning;  // asks the sink's own keys too
    return f ? f(key, value, reply, (uint32_t)n) != 0 : dg::OwnTuning(key, value, reply, n);
}
bool LiveHotSet(const char* name, int on, char* reply, size_t n) {
    const auto f = dg::Feed().live_hot_set;
    if (!f) snprintf(reply, n, "ShaderHot not available");
    return f && f(name, on, reply, (uint32_t)n) != 0;
}
int LiveHotGet(const char* name) {
    const auto f = dg::Feed().live_hot_get;
    return f ? f(name) : -1;
}
void StartLiveControl() {
    livectl::StartInfo li = Info<livectl::StartInfo>();
    li.remote = &LiveRemote;
    li.tuning = &LiveTuning;
    li.hotSet = &LiveHotSet;
    li.hotGet = &LiveHotGet;
    livectl::Start(li);
}

void StartFreezeLogs(bool known) {
    bkstats::Start(GameInfo<bkstats::StartInfo>(known));  // [Profiler] Backend; both logs read this and the next
    vfxstats::Start(g_base, known, &Log);
    hitchlog::Start(Info<hitchlog::StartInfo>());  // [Debug] HitchLog
    perfsnap::StartInfo pi = GameInfo<perfsnap::StartInfo>(known);
    pi.feed = &dg::Feed;
    pi.otherSettings = &dg::OtherSettings;
    pi.backendWaitsMs = &bkstats::CumWaitsMs;
    pi.gpuPasses = &gp::StatusLine;
    pi.menuOpen = &dg::ReportWindowHeld;  // the 10 s before the menu stopped the game or the Report box opened
    pi.lastFrameDraws = &bkstats::LastFrameDraws;
    pi.mainTop = &sp::MainTopText;
    pi.vfxSample = &vfxstats::SampleForPerfsnap;
    perfsnap::Start(pi);
    dg::SnapReady();
}

bool PatternUsersOn() {
    return Prof(L"GPUProf") || Prof(L"GPUProf_Markers") || Prof(L"JT") || Prof(L"ReplayProf") || Prof(L"MeshletProbe") ||
           Prof(L"MemStats") || Ini(L"Debug", L"FnProbe", 0) || Ini(L"Patches", L"FileLinger", 0) || ossprobe::Wanted(g_ini) ||
           Prof(L"DrawSubmitCount") == 1;
}

// ---- settings rows: drawn by the mod menu in their old places (shared/abi/sections_abi.h), saved in this mod's ini ----
// All but [Debug] AssetLog wait for the next launch. That one applies at once: a press, or Mod Forge's edit of the ini.
catsec::Section g_rows;
N3CATSEC_PROVIDER(DgRows, g_rows, "Diagnostics", "EngineFix.Cpu")
std::atomic<int> g_assetSaved{0};  // the saved mode that was applied last

bool IsAssetRow(uint32_t key) {
    return key && key <= (uint32_t)ownercat::kRowN && assetrow::Is(ownercat::kRows[key - 1].section, ownercat::kRows[key - 1].key);
}
int SavedAssetMode() { return atoi(g_rows.Value(assetrow::kSection, assetrow::kKey).c_str()); }
void ApplyAssetRow(char* note, uint32_t cap) {
    const int m = SavedAssetMode();
    char reply[256];
    if (g_assetSaved.exchange(m) != m) assetlog::SetMode(m, note && cap ? note : reply, note && cap ? cap : sizeof reply);
}
int RowsRow(uint32_t i, N3SectionRow* o, uint32_t bytes) {
    const int rc = DgRows_row(i, o, bytes);
    if (rc == N3SEC_OK && IsAssetRow(i + 1)) assetrow::Fill(g_rows.Value(assetrow::kSection, assetrow::kKey).c_str(), assetlog::Running(), o);
    return rc;
}
int RowsHelp(uint32_t key, N3SectionHelp* o, uint32_t bytes) {
    const int rc = DgRows_help(key, o, bytes);
    if (rc == N3SEC_OK && IsAssetRow(key)) snprintf(o->effect, sizeof o->effect, "%s", assetrow::kEffect);
    return rc;
}
int RowsChoice(uint32_t key, uint32_t i, char* raw, uint32_t rawCap, char* shown, uint32_t shownCap) {
    char v[16] = "";
    if (!IsAssetRow(key)) return DgRows_choice(key, i, raw, rawCap, shown, shownCap);
    const int rc = DgRows_choice(key, i, v, sizeof v, nullptr, 0);
    if (rc != N3SEC_OK) return rc;
    if (raw && rawCap) snprintf(raw, rawCap, "%s", v);
    if (shown && shownCap) snprintf(shown, shownCap, "%s", assetrow::Name(v));
    return rc;
}
int RowsChange(uint32_t key, int32_t dir, char* note, uint32_t cap) {
    const int rc = DgRows_change(key, dir, note, cap);
    if (rc == N3SEC_OK && IsAssetRow(key)) ApplyAssetRow(note, cap);
    return rc;
}
int RowsSet(uint32_t key, const char* raw, char* note, uint32_t cap) {
    const int rc = DgRows_set(key, raw, note, cap);
    if (rc == N3SEC_OK && IsAssetRow(key)) ApplyAssetRow(note, cap);
    return rc;
}
int RowsReset(char* note, uint32_t cap) {
    const int rc = DgRows_reset(note, cap);
    ApplyAssetRow(nullptr, 0);
    return rc;
}
N3SectionProvider g_rowsTable = DgRows_section;

void PublishRows(const Nioh3CoreApi* api) {
    g_rows.Init(ownercat::kRows, ownercat::kRowN, g_ini);
    g_assetSaved = SavedAssetMode();
    g_rowsTable.row = &RowsRow;
    g_rowsTable.help = &RowsHelp;
    g_rowsTable.choice = &RowsChoice;
    g_rowsTable.change = &RowsChange;
    g_rowsTable.set = &RowsSet;
    g_rowsTable.reset = &RowsReset;
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish) return;
    if (!api->svc_publish("section.EngineFix.Cpu.Diagnostics", N3_SECTIONS_VERSION, &g_rowsTable, (uint32_t)sizeof g_rowsTable, "Diagnostics"))
        Log("could not publish its settings rows");
}

DWORD WINAPI Worker(void*) {
    const bool known = n3kb_classify(g_base) != N3KB_UNKNOWN;
    gamerva::Init(g_base, known, &Log);
    const DWORD t0 = GetTickCount();
    const codeready::Result code = WaitDecrypted();
    const DWORD ms = GetTickCount() - t0;
    assetlog::StartInfo ai = Info<assetlog::StartInfo>();
    ai.base = g_base;
    assetlog::Start(ai);  // before the wait below: the first load of the session counts too
    WaitForFeed();
    if (!code.All())
        Log("DIAGNOSTICS: the game's code did not reach the expected state in %lu s (%d of %d check spots found: %s) - starting anyway, each "
            "feature checks its bytes", ms / 1000, code.found, codeready::kSpotN, code.Why());
    // FileLinger is opt-in: off, none of its addresses may become a report line
    if (Ini(L"Patches", L"FileLinger", 0) != 1) gamerva::QuietFile("fhlinger.cpp");
    if (!ossprobe::Wanted(g_ini)) gamerva::QuietFile("ossprobe.cpp");
    if (Prof(L"DrawSubmitCount") != 1) gamerva::QuietFile("dsubcount.cpp");
    if (PatternUsersOn()) gamerva::Verify();
    StartProfilers(known);
    StartLiveControl();
    StartFreezeLogs(known);
    for (unsigned sec = 1;; ++sec) {
        Sleep(1000);
        g_rows.Poll();
        ApplyAssetRow(nullptr, 0);
        memstats::Tick1s();  // each line is a no-op unless its profiler is on
        if (sec % 30) continue;
        memstats::LogLine();
        gp::LogLine();
        mlprobe::LogLine();
        dsubcount::LogLine();
        vfxstats::LogLine();
    }
}

void FindPaths() {
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&FindPaths), &self))
        GetModuleFileNameW(self, g_dir, MAX_PATH);
    if (wchar_t* s = wcsrchr(g_dir, L'\\')) s[1] = 0;
    _snwprintf_s(g_ini, _TRUNCATE, L"%sNioh3Diagnostics.ini", g_dir);
    wchar_t log[MAX_PATH];
    _snwprintf_s(log, _TRUNCATE, L"%sNioh3Diagnostics.log", g_dir);
    dg::LogInit(log);
}

}  // namespace

static void SayReady(const Nioh3CoreApi* api) {  // to the loader (shared/loader_ctx.h)
    if (NIOH3_CORE_HAS_V4(api) && api->ctx_set) api->ctx_set(N3CTX_LOADER_READY "Diagnostics", 1);
}
extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    dg::BindCore(api);
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    FindPaths();
    N3_START_LOG(dg::LogOwn, api);
    N3Abort_Install(api, "Diagnostics", dg::LogOwn);
    if (NIOH3_CORE_HAS_V3(api) && api->mod_flag) g_flag = api->mod_flag("Diagnostics");
    PublishRows(api);
    if (!On()) return SayReady(api), 7;
    Log("DIAGNOSTICS: Nioh3Diagnostics.dll started (settings: Nioh3Diagnostics.ini)");
    if (const char* why = dg::HoldGameState()) {
        char line[256];
        snprintf(line, sizeof line, "DIAGNOSTICS: %s: hitch lines take the pause state from Engine Fix, or show 0", why);
        dg::LogMissing(line);
    }
    dxgidiag::StartInfo di = Info<dxgidiag::StartInfo>();  // before the overlay's hook install, which it records
    di.wine = WineVersion();
    dxgidiag::Start(di);
    dg::Connect(g_ini, g_flag);
    memstats::Boot(g_base, g_ini, &Log);
    if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h);
    SayReady(api);  // the profilers' hooks are with the tools; Engine Fix (Order= after us) looks for them once, while it starts
    return 7;
}

extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    dg::FramesResume();
    Log("DIAGNOSTICS: turned %s (the frame observers follow the switch; running profilers stay until the game restarts)", on ? "on" : "off");
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}

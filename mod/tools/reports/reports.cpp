// Nioh3Reports.dll - the Reports tool (hidden, Mods\Tools\Reports; service "reports", shared/abi/reports_abi.h). The one owner of crash
// capture, the report text, the player report, every upload and the "Share data" setting. The loader starts it right after Core
// (LoadFirst=1), so a crash or a load fault of any other module is caught; it works with every other module off or missing.
// Files: settings Nioh3Reports.ini beside this DLL; log Nioh3Reports.log beside it (the last session's = -prev); reports, crash records
// and the heartbeat ring in the engine root, under the names Mod Forge and the players know.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <clocale>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include "../../n3engine/src/core_api.h"
#include "../../common/engine_paths.h"
#include "../../common/logprev.h"
#include "../../shared/abi/modules_abi.h"
#include "../../shared/abi/present_abi.h"
#include "../../shared/abi/probe_abi.h"
#include "../../shared/abi/reports_abi.h"
#include "../../shared/known_build.h"
#include "../../shared/start_line.h"
#include "src/crashreport.h"
#include "src/crashupload.h"
#include "src/scrub.h"
#include "src/devremoved.h"
#include "src/reportsend.h"
#include "src/heartbeat.h"
#include "src/sections.h"

namespace {

HMODULE g_self = nullptr;
const Nioh3CoreApi* g_core = nullptr;
wchar_t g_ini[MAX_PATH * 2], g_dir[MAX_PATH * 2], g_root[MAX_PATH * 2];
char g_version[48];
HANDLE g_log = INVALID_HANDLE_VALUE;
SRWLOCK g_logLock = SRWLOCK_INIT;

void Log(const char* fmt, ...) {
    char raw[1024], msg[1024], line[1100];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(raw, sizeof raw, fmt, ap);
    va_end(ap);
    scrub::Mine(raw, msg, sizeof msg);  // our own log goes into reports too
    for (size_t n = strlen(msg); n && (msg[n - 1] == '\n' || msg[n - 1] == '\r'); --n) msg[n - 1] = 0;
    SYSTEMTIME st;
    GetLocalTime(&st);
    const int n = snprintf(line, sizeof line, "[%02u:%02u:%02u.%03u] %s\r\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, msg);
    if (n > 0) crashreport::NoteLog("Reports", line);
    if (g_log == INVALID_HANDLE_VALUE || n <= 0) return;
    bool have = false;  // the crash path logs too: never wait for a thread that will not run again
    for (int i = 0; i < 50 && !(have = TryAcquireSRWLockExclusive(&g_logLock) != 0); ++i) Sleep(1);
    DWORD w = 0;
    WriteFile(g_log, line, (DWORD)(n < (int)sizeof line ? n : (int)sizeof line - 1), &w, nullptr);
    if (have) ReleaseSRWLockExclusive(&g_logLock);
}

template <class T>
const T* Service(const char* name, uint32_t version) { return static_cast<const T*>(N3SvcGet(g_core, name, version)); }

const N3ProbeSink* Sink() {  // the profiler, when one is there (Diagnostics)
    const auto* p = Service<N3ProbeApi>(N3_PROBE_SVC, 1);
    return p ? p->sink() : nullptr;
}
size_t PerfJson(char* out, size_t cap, bool crash) {
    const N3ProbeSink* s = Sink();
    return N3_SVC_HAS(s, N3ProbeSink, perf_json) ? s->perf_json(out, cap, crash) : 0;
}
uint32_t PerfText(void*, char* out, uint32_t cap, uint32_t flags) {
    const N3ProbeSink* s = Sink();
    const size_t n = N3_SVC_HAS(s, N3ProbeSink, perf_text) ? s->perf_text(out, cap, flags & N3RP_WRITE_CRASH) : 0;
    return n ? (uint32_t)n : (uint32_t)snprintf(out, cap, "  (no data)\r\n");
}
uint32_t LoadTimes(void*, char* out, uint32_t cap, uint32_t flags) {
    const N3ProbeSink* s = Sink();
    const size_t n = N3_SVC_HAS(s, N3ProbeSink, load_text) ? s->load_text(out, cap, flags & N3RP_WRITE_CRASH) : 0;
    return n ? (uint32_t)n : (uint32_t)snprintf(out, cap, "  (no data)\r\n");
}
uint32_t Assets(void*, char* out, uint32_t cap, uint32_t flags) {
    const N3ProbeSink* s = Sink();
    const size_t n = N3_SVC_HAS(s, N3ProbeSink, asset_text) ? s->asset_text(out, cap, flags & N3RP_WRITE_CRASH) : 0;
    return n ? (uint32_t)n : (uint32_t)snprintf(out, cap, "  (no data)\r\n");
}
void* GameDevice() {
    const auto* p = Service<N3PresentApi>(N3_PRESENT_SVC, 3);
    return N3_SVC_HAS(p, N3PresentApi, device) ? p->device() : nullptr;
}

// ---- the service -------------------------------------------------------------------------------------------------------------
void NoteLog(const char* module, const char* line) { if (line) crashreport::NoteLog(module, line); }
void StateSet(const char* key, const char* value) {
    crashreport::SetState(key, value);
    if (key && value && !strcmp(key, "game") && !strcmp(value, "closed")) heartbeat::Stop();  // Engine Fix ends the process: no detach
}
int32_t SectionAdd(const N3ReportSection* s) { return sections::Add(s); }
void SectionRemove(int32_t handle) { sections::Remove(handle); }
int32_t LoadFault(const N3ReportFault* f) { return crashreport::LoadFault(f) ? 1 : 0; }
int32_t SubmitCrash(const N3ReportCrash* c) { return crashreport::SubmitCrash(c) ? 1 : 0; }
uint32_t GpuRemovedText(void* device, char* out, uint32_t cap) {
    if (!out || !cap) return 0;
    out[0] = 0;
    if (device) devremoved::DescribeDevice(device, out, cap);
    else devremoved::Describe(out, cap);
    return (uint32_t)strlen(out);
}
int32_t Snapshot(char* path, uint32_t cap) { return crashreport::Snapshot(path, cap) ? 1 : 0; }
int32_t Send(const N3ReportMessage* m, char* msg, uint32_t cap) {
    if (msg && cap) msg[0] = 0;
    if (!m || m->size < sizeof(N3ReportMessage)) return 0;
    return reportsend::Send(m->text, m->via, m->have_anchor != 0, m->anchor_ms, msg, cap) ? 1 : 0;
}
int32_t Status(char* msg, uint32_t cap) {
    static_assert((int)reportsend::State::Idle == N3RP_IDLE && (int)reportsend::State::Sending == N3RP_SENDING &&
                  (int)reportsend::State::Sent == N3RP_SENT && (int)reportsend::State::Failed == N3RP_FAILED, "the same numbers");
    return (int32_t)reportsend::Status(msg, cap);
}
int32_t ShareGet() { crashupload::SyncShareData(1000); return crashupload::ShareData() ? 1 : 0; }
int32_t ShareSet(int32_t on) { return crashupload::SetShareData(on != 0) ? 1 : 0; }
int32_t ShareAsked() { return crashupload::ShareAsked() ? 1 : 0; }
int32_t ShareAsk() { return crashupload::AskShare() ? 1 : 0; }
int32_t SourceSet(int32_t source, N3RpWriteFn write, void* ctx) {
    if (source != N3RP_SOURCE_INPUT) return 0;
    crashupload::SetInputSource(write, ctx);
    return 1;
}
int32_t SiteCopy() { return crashreport::CopyReportUrl() ? 1 : 0; }
uint32_t SentLog(char* out, uint32_t cap) {
    if (!out || !cap) return 0;
    std::string t = reportsend::ReadOwnLog();
    if (t.size() >= cap) {  // the newest whole lines
        t.erase(0, t.size() - (cap - 1));
        const size_t nl = t.find('\n');
        t.erase(0, nl == std::string::npos ? t.size() : nl + 1);
    }
    memcpy(out, t.c_str(), t.size() + 1);
    return (uint32_t)t.size();
}

const N3ReportsApi kApi = {
    N3_SVC_HDR(N3ReportsApi, N3_REPORTS_VERSION),
    &NoteLog, &StateSet, &SectionAdd, &SectionRemove,
    &LoadFault, &SubmitCrash, &GpuRemovedText,
    &Snapshot, &Send, &Status, &reportsend::ClearStatus,
    &ShareGet, &ShareSet,
    &SourceSet, &crashreport::ReportUrl, &SiteCopy, &crashreport::OpenReportUrl, &crashreport::OpenReportFolder, &SentLog,
    &ShareAsked, &ShareAsk, &crashreport::OpenReports};

// ---- start -------------------------------------------------------------------------------------------------------------------
void FolderOf(wchar_t* path) {  // keeps the trailing backslash
    size_t n = wcslen(path);
    while (n && path[n - 1] != L'\\' && path[n - 1] != L'/') --n;
    path[n] = 0;
}
void OpenLog() {
    const std::wstring path = std::wstring(g_dir) + L"Nioh3Reports.log";
    g_log = logprev::Open(path, FILE_SHARE_READ | FILE_SHARE_DELETE);
}
void ReadVersion() {  // of this suite: the one in our own manifest, as the loader read it
    const auto* t = Service<N3ModulesApi>(N3_MODULES_SVC, 1);
    for (int32_t i = 0, n = t ? t->count() : 0; i < n; ++i) {
        const N3ModuleInfo* m = t->get(i, sizeof *m);
        if (m && !_wcsicmp((std::wstring(m->folder) + m->dll).c_str(), (std::wstring(g_dir) + L"Nioh3Reports.dll").c_str()))
            snprintf(g_version, sizeof g_version, "%s", m->version);
    }
}

}  // namespace

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    if (!NIOH3_CORE_HAS_V4(api)) return N3_CANNOT_WORK(api, "Core is too old (version 4 needed)");
    if (g_core) return N3_CANNOT_WORK(api, "already started");
    g_core = api;
    if (!GetModuleFileNameW(g_self, g_dir, MAX_PATH * 2)) return N3_CANNOT_WORK(api, "its own folder cannot be read");
    FolderOf(g_dir);
    swprintf(g_ini, MAX_PATH * 2, L"%sNioh3Reports.ini", g_dir);
    if (N3P_EngineExeW(g_root, MAX_PATH * 2)) FolderOf(g_root);
    if (!g_root[0]) wcscpy_s(g_root, g_dir);
    setlocale(LC_CTYPE, ".UTF8");  // of this DLL alone: %ls fails on a folder or name outside ASCII without it
    scrub::Fill(scrub::Mine(), g_root);  // before the first line is kept
    OpenLog();
    N3_START_LOG(Log, api);
    ReadVersion();
    sections::Start();
    N3ReportSection perf = {sizeof perf, 10, "Reports", "performance (last ~10 s)", &PerfText, nullptr};
    sections::Add(&perf);
    N3ReportSection loads = {sizeof loads, 20, "Reports", "loading times", &LoadTimes, nullptr};
    N3ReportSection assets = {sizeof assets, 30, "Reports", "asset loading", &Assets, nullptr};
    sections::Add(&loads);
    sections::Add(&assets);
    crashupload::SetPerfJson(&PerfJson);
    devremoved::SetDeviceSource(&GameDevice);

    const uintptr_t base = (uintptr_t)GetModuleHandleW(nullptr);
    crashreport::StartInfo ci;
    ci.log = &Log;
    ci.iniPath = g_ini;
    ci.dir = g_root;
    ci.base = base;
    ci.knownBuild = n3kb_classify(base) != N3KB_UNKNOWN;
    ci.modVersion = g_version;
    ci.core = api;
    crashreport::Start(ci);
    heartbeat::StartInfo hi;
    hi.log = &Log;
    hi.iniPath = g_ini;
    hi.dir = g_root;
    hi.core = api;
    heartbeat::Start(hi);
    crashreport::SetHeartbeatText(&heartbeat::Text);
    reportsend::StartInfo ri;
    ri.log = &Log;
    ri.iniPath = g_ini;
    ri.dir = g_root;
    ri.modVersion = g_version;
    reportsend::Start(ri);
    const bool ok = api->svc_publish(N3_REPORTS_SVC, N3_REPORTS_VERSION, &kApi, sizeof kApi, "Reports") != 0;
    Log("Reports %s: service %s", g_version, ok ? "ready" : "NOT published (Core refused it)");
    return 1;
}

BOOL APIENTRY DllMain(HMODULE mod, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = mod;
        DisableThreadLibraryCalls(mod);
    } else if (reason == DLL_PROCESS_DETACH && g_core) {
        heartbeat::Stop();  // marks a clean end in the heartbeat file
    }
    return TRUE;
}

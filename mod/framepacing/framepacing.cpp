// Nioh3FramePacing.dll (TASK #196252; 2.0.28 audit crossmod #1/#3: standalone). CPU pacing (timer resolution TR, render-thread
// priority RTP, file-load priority / poll FLP / FPW / PollFix, thread census), frame overlap (FO), the render-node timer, the
// 120 fps AI timers and the present-mode log / VrrPresent. Everything starts from here: own settings file (Nioh3FramePacing.ini), own log (Nioh3FramePacing.log), own byte-pattern table (rvas.json -> rvas_gen.h).
// Shared capabilities come from tools, never from another mod: Ktgl (the token-table wrapper order with the replay profiler)
// and Present (the present filter; the tool holds the hooks). This DLL calls no other mod.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

#include "../n3engine/src/core_api.h"
#include "../shared/start_line.h"
#include "../common/logprev.h"
#include "../shared/loader_ctx.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/ktgl_abi.h"
#include "../shared/abi/present_abi.h"
#include "../shared/abi/probe_abi.h"
#include "../shared/code_ready.h"
#include "../shared/gamerva.h"
#include "../shared/known_build.h"
#include "../shared/n3modules.h"
#include "../common/catsec.h"
#include "../common/logprev_calc.h"
#include "fp_catalog_gen.h"
#include "fp_rows_calc.h"
#include "fp_scan.h"
#include "ktgl_order.h"
#include "frameoverlap.h"
#include "fo_live.h"
#include "timerres.h"
#include "thrsched.h"
#include "rnt.h"
#include "pmode.h"
#include "pm_probes.h"
#include "ailog_calc.h"
#include "aitimer120.h"
#include "fullrate120.h"
#include "groupthink120.h"
#include "../shared/n3abort.h"
#include "../shared/plugins_wait.h"

namespace {

const Nioh3CoreApi* g_core = nullptr;
volatile long* g_flag = nullptr;  // Core [Mods] FramePacing (null = no v3 Core: on)
wchar_t g_dirW[MAX_PATH] = L"";   // this DLL's folder, trailing backslash
wchar_t g_ini[MAX_PATH] = L"";    // Nioh3FramePacing.ini
HANDLE g_logFile = INVALID_HANDLE_VALUE;
SRWLOCK g_logLock = SRWLOCK_INIT;
uintptr_t g_base = 0;
const N3PresentApi* g_present = nullptr;
bool g_known = true;              // a known game build (row texts)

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

bool On() { return !g_flag || *g_flag != 0; }
int Ini(const wchar_t* sec, const wchar_t* key, int def) { return (int)GetPrivateProfileIntW(sec, key, def, g_ini); }

// its settings for reports (Probe tool)
uint32_t SettingsSection(const wchar_t* section, wchar_t* out, uint32_t cap) { return GetPrivateProfileSectionW(section, out, cap, g_ini); }
const N3ProbePart kReportPart = {N3_SVC_HDR(N3ProbePart, N3_PROBE_PART_VERSION), &SettingsSection, nullptr, nullptr};

// ---- tools -----------------------------------------------------------------------------------------------------------------
template <class T>
const T* Svc(const char* name, uint32_t ver) {
    return static_cast<const T*>(N3SvcGet(g_core, name, ver));
}

int32_t PrFilter(void*, void* sc, uint32_t* sync, uint32_t* flags, const void* caller, int32_t role) {
    unsigned s = *sync, f = *flags;
    const bool rw = pmode::Filter(static_cast<IDXGISwapChain*>(sc), s, f, caller, role);
    *sync = s;
    *flags = f;
    return rw ? 1 : 0;
}
void PrRefused(void*, void* sc, int32_t hr) { pmode::Refused(static_cast<IDXGISwapChain*>(sc), hr); }
unsigned long PresentTid() { return g_present && g_present->present_tid ? g_present->present_tid() : 0; }

const char* WineVersion() {
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    auto f = nt ? reinterpret_cast<const char* (*)()>(GetProcAddress(nt, "wine_get_version")) : nullptr;
    return f ? f() : nullptr;
}

// SteamStub decrypts .text after we load: wait until all of it is there (shared/code_ready.h), then every feature checks its own bytes.
codeready::Result WaitDecrypted() {
    const codeready::Result r = codeready::Wait([](const char* s) { return fpscan::Unique(g_base, s) != 0; },
                                                [] { return (uint32_t)GetTickCount(); }, [](uint32_t ms) { Sleep(ms); });
    gamerva::g_missWhy = r.Why();
    return r;
}

void StartAll() {
    const bool known = n3kb_classify(g_base) != N3KB_UNKNOWN;
    g_known = known;
    gamerva::Init(g_base, known, &Log);
    const DWORD t0 = GetTickCount();
    const codeready::Result code = WaitDecrypted();
    const DWORD ms = GetTickCount() - t0;
    if (code.All())
        Log("code is decrypted (%lu ms)", ms);
    else
        Log("code did not reach the expected state within %lu ms (%d of %d check spots found: %s) - starting anyway, each feature checks its bytes",
            ms, code.found, codeready::kSpotN, code.Why());
    gamerva::Verify();
    N3PluginsWait plugins(g_core, "FramePacing");  // they check the game's own code while they start
    while (plugins.Pending()) Sleep(5);
    if (!On()) {
        Log("turned off in Mod Forge before the start - nothing installed");
        return;
    }
    {  // TR: hold 1 ms once, skip the HID threads' per-loop timeBeginPeriod pairs
        timerres::StartInfo ti;
        ti.log = &Log;
        ti.iniPath = g_ini;
        ti.base = g_base;
        timerres::Start(ti);
    }
    {  // TSTATE census + RTP render-thread priority + FLP / FPW / PollFix
        thrsched::StartInfo ti;
        ti.log = &Log;
        ti.iniPath = g_ini;
        ti.base = g_base;
        ti.presentTid = &PresentTid;
        thrsched::Start(ti);
    }
    {  // render-node timer ([Profiler] NodeTimer = 0 and NodeTimerKey). No code patch.
        rnt::StartInfo ri;
        ri.log = &Log;
        ri.iniPath = g_ini;
        ri.base = g_base;
        ri.knownBuild = known;
        rnt::Start(ri);
    }
    {  // FO frame overlap ([GpuOpt] FrameOverlap = 0)
        frameoverlap::StartInfo fi;
        fi.log = &Log;
        fi.iniPath = g_ini;
        fi.base = g_base;
        fi.knownBuild = known;
        frameoverlap::Start(fi);
    }
    {  // AiTimer120 ([General] AiTimer120 = 1); AiLog shows the rates the Present tool measures
        aitimer120::StartInfo ai;
        ai.log = &Log;
        ai.iniPath = g_ini;
        ai.base = g_base;
        ai.knownBuild = known;
        ai.tgRates = [](ailog::Rates& r) {
            N3PrRates p{};
            if (!N3_SVC_HAS(g_present, N3PresentApi, rates) || !g_present->rates(&p, (uint32_t)sizeof p)) return;
            r.known = true;
            r.ticks = p.ticks;
            r.rendered = p.rendered;
        };
        aitimer120::Start(ai);
    }
    {  // FullRate120 ([General] FullRate120 = 0)
        fullrate120::StartInfo fr;
        fr.log = &Log;
        fr.iniPath = g_ini;
        fr.base = g_base;
        fr.knownBuild = known;
        fullrate120::Start(fr);
    }
    {  // GroupTimer120 ([General] GroupTimer120 = 1)
        groupthink120::StartInfo gt;
        gt.log = &Log;
        gt.iniPath = g_ini;
        gt.base = g_base;
        gt.knownBuild = known;
        groupthink120::Start(gt);
    }
    {  // present-mode log + VrrPresent: the filter is already added (Nioh3Mod_Init); it runs once Start has read the ini
        pmode::StartInfo pi;
        pi.log = &Log;
        pi.iniPath = g_ini;
        pi.base = reinterpret_cast<uint8_t*>(g_base);
        pi.knownBuild = known;
        pi.wine = WineVersion();
        if (Ini(L"Debug", L"PresentModeLog", 1) != 0)
            pmode::SetWriterProbes(pmprobe::Install(g_base, &Log, NIOH3_CORE_HAS_V4(g_core) ? g_core->hook_claim : nullptr));
        pmode::Start(pi);
    }
}

// ---- settings rows -----------------------------------------------------------------------------------------------------------
// Drawn by the mod menu in their old places (shared/abi/sections_abi.h), saved here. A live row applies at once, from a press
// or from another program's edit of the ini (Mod Forge; the worker looks once a second).
catsec::Section g_settings;
folive::Watcher g_foLive;  // frame overlap's live keys without a row (worker thread)
volatile LONG g_started = 0;
SRWLOCK g_applyLock = SRWLOCK_INIT;
std::string g_applied[ownercat::kRowN];  // the saved value each live row was last applied from

volatile uint32_t* LiveSwitch(const char* key) { return !strcmp(key, "TR") ? timerres::Switch() : thrsched::RtpSwitch(); }

// pressed: the value a press chose (it applies even when the ini could not be written); null = the saved value, when it changed
void ApplyRow(int i, const char* pressed = nullptr) {
    const setting_ui::Def& row = ownercat::kRows[i];
    const bool pct = !strcmp(row.section, "Tuning") && !strcmp(row.key, "FO_Pct");
    if (!pct && !fprows::Find(row.section, row.key)) return;  // every other row applies at the next launch
    const std::string saved = g_settings.Value(row.section, row.key), v = pressed ? pressed : saved;
    AcquireSRWLockExclusive(&g_applyLock);
    if (pressed || saved != g_applied[i]) {
        g_applied[i] = saved;
        if (pct) {
            char reply[192];
            frameoverlap::SetTuning(row.key, v.c_str(), reply, sizeof reply);
        } else if (volatile uint32_t* sw = LiveSwitch(row.key)) {
            InterlockedExchange(reinterpret_cast<volatile LONG*>(sw), fprows::Wanted(v.c_str()) ? 1 : 0);
            if (!strcmp(row.key, "TR")) timerres::Sync();
        }
    }
    ReleaseSRWLockExclusive(&g_applyLock);
}
void ApplyRows() {
    for (int i = 0; i < ownercat::kRowN; ++i) ApplyRow(i);
}
void InitSettings() {
    g_settings.Init(ownercat::kRows, ownercat::kRowN, g_ini);
    g_foLive.Begin(g_ini);
    for (int i = 0; i < ownercat::kRowN; ++i) g_applied[i] = g_settings.Value(ownercat::kRows[i].section, ownercat::kRows[i].key);
}

const fprows::Text* SwitchRow(uint32_t index) {
    return index < (uint32_t)ownercat::kRowN ? fprows::Find(ownercat::kRows[index].section, ownercat::kRows[index].key) : nullptr;
}
fprows::State SwitchState(const char* key) {
    fprows::State s;
    s.started = g_started != 0;
    s.knownBuild = g_known;
    if (volatile uint32_t* sw = LiveSwitch(key)) s.installed = true, s.on = *sw != 0;
    return s;
}
int SecCount(uint32_t* n) { return g_settings.Count(n); }
int SecRow(uint32_t index, N3SectionRow* out, uint32_t bytes) {
    const int rc = g_settings.Row(index, out, bytes);
    const fprows::Text* t = rc == N3SEC_OK ? SwitchRow(index) : nullptr;
    if (t) {
        const uint32_t moved = out->flags & N3SEC_ROW_NOT_DEFAULT;  // the file's value, as the plain row says it
        fprows::Fill(*t, index + 1, SwitchState(t->key), g_settings.Value("Patches", t->key).c_str(),
                     g_settings.Launch("Patches", t->key).c_str(), out, bytes);
        out->flags |= moved;
    }
    return rc;
}
int SecChange(uint32_t key, int32_t dir, char* note, uint32_t cap) {
    const fprows::Text* t = key ? SwitchRow(key - 1) : nullptr;
    if (t && dir != N3SEC_DIR_RESET) {
        const char* v = fprows::Pressed(SwitchState(t->key), g_settings.Value("Patches", t->key).c_str());
        const int rc = g_settings.Set(key, v, note, cap);
        if (rc == N3SEC_OK) ApplyRow((int)key - 1, v);
        return rc;
    }
    const int rc = g_settings.Change(key, dir, note, cap);
    if (rc == N3SEC_OK) ApplyRow((int)key - 1);
    return rc;
}
int SecReset(char* note, uint32_t cap) {
    const int rc = g_settings.Reset(note, cap);
    ApplyRows();
    return rc;
}
const N3SectionProvider kSettingsPage = {N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION), "FramePacing", "EngineFix.Game",
                                         0, 0, SecCount, SecRow, SecChange, SecReset};

void StatsTick() {
    struct Row {
        const char* fmt;
        void (*line)(char*, unsigned);
    };
    static const Row kRows[] = {
        {"stats/s %s", [](char* b, unsigned n) { timerres::StatusLine(b, n, 30); }},      // [Patches] TR
        {"stats/s %s", [](char* b, unsigned n) { frameoverlap::StatusLine(b, n, 30); }},  // FrameOverlap
        {"stats %s", [](char* b, unsigned n) { thrsched::RtpStatusLine(b, n); }},         // [Patches] RTP
        {"stats %s", [](char* b, unsigned n) { thrsched::FlpStatusLine(b, n); }},         // FLP / FPW / PollFix
    };
    for (const Row& r : kRows) {
        char b[768];
        b[0] = 0;
        r.line(b, sizeof b);
        if (b[0]) Log(r.fmt, b);
    }
}

DWORD WINAPI Worker(void*) {
    StartAll();
    InterlockedExchange(&g_started, 1);
    for (unsigned sec = 1;; ++sec) {
        Sleep(1000);
        g_settings.Poll();
        ApplyRows();
        g_foLive.Poll([](const char* key, const char* value) {
            char reply[192];
            frameoverlap::SetTuning(key, value, reply, sizeof reply);
        });
        if (sec % 30) continue;
        StatsTick();
        if (sec == 90 && g_present && (Ini(L"Debug", L"PresentModeLog", 1) || Ini(L"Latency", L"VrrPresent", 0)) && !g_present->site())
            Log("Present: no hook site attached (the Present tool installed no hooks, its PRESENT lines say why) - VrrPresent and the present-mode log are "
                "inactive this session");
    }
}

}  // namespace

// The ktgl token-table wrapper order (FO first, then the replay profiler), through the Ktgl tool.
namespace ktgl {
bool StartWrapper(Wrapper w) {
    const N3KtglApi* k = Svc<N3KtglApi>(N3_KTGL_SVC, N3_KTGL_VERSION);
    if (!k || !k->start_wrapper) {
        Log("Ktgl tool not loaded (Mods\\Tools\\Ktgl) - the token-table wrapper is not started");
        return false;
    }
    return k->start_wrapper((int32_t)w, "FramePacing") != 0;
}
}  // namespace ktgl

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    g_core = api;
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&Nioh3Mod_Init), &self))
        GetModuleFileNameW(self, g_dirW, MAX_PATH);
    if (wchar_t* s = wcsrchr(g_dirW, L'\\')) s[1] = 0;
    _snwprintf_s(g_ini, MAX_PATH, _TRUNCATE, L"%sNioh3FramePacing.ini", g_dirW);
    wchar_t logPath[MAX_PATH];
    _snwprintf_s(logPath, MAX_PATH, _TRUNCATE, L"%sNioh3FramePacing.log", g_dirW);
    g_logFile = logprev::Open(logPath);  // the previous session stays as -prev
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "FramePacing", Log);
    if (NIOH3_CORE_HAS_V3(api) && api->mod_flag) g_flag = api->mod_flag("FramePacing");
    Log("Nioh3FramePacing.dll started (Core v%u)", api ? api->version : 0u);
    Log("settings file %ls", g_ini);
    InitSettings();
    if (NIOH3_CORE_HAS_V4(api) && api->svc_publish &&
        !api->svc_publish("section.EngineFix.Game.FramePacing", N3_SECTIONS_VERSION, &kSettingsPage, sizeof kSettingsPage, "FramePacing"))
        Log("Could not publish FramePacing settings");
    const N3ProbeApi* probe = Svc<N3ProbeApi>(N3_PROBE_SVC, 2);
    if (!probe || !probe->part_add(&kReportPart, "FramePacing"))
        Log("Probe tool not loaded (Mods\\Tools\\Probe) - reports do not list these settings this session");
    g_present = Svc<N3PresentApi>(N3_PRESENT_SVC, 1);  // the lowest version with what is used here (filters)
    if (Ini(L"Debug", L"PresentModeLog", 1) != 0 || Ini(L"Latency", L"VrrPresent", 0) != 0) {
        // added now so the hook site (the Present tool) sees wanted() when it decides on its Present hook
        const int h = g_present && g_present->filter_add ? g_present->filter_add(100, &PrFilter, &PrRefused, nullptr, g_flag, "FramePacing") : 0;
        Log(h ? "Present: filter added (present-mode log / VrrPresent run inside the hook site's Present hook)"
              : "Present tool not loaded (Mods\\Tools\\Present) - VrrPresent and the present-mode log are inactive this session");
    }
    if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h);
    if (NIOH3_CORE_HAS_V4(api) && api->ctx_set) {
        // Nothing of ours has to be in before the game starts, but who needs paced frames asks the Present tool once, while it starts
        if (N3_SVC_HAS(g_present, N3PresentApi, paced) && g_present->paced) g_present->paced("FramePacing");
        api->ctx_set(N3CTX_LOADER_READY "FramePacing", 1);
    }
    return 7;
}

extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    Log("turned %s (installed patches stay until the game restarts; the present filter follows the switch)", on ? "on" : "off");
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}

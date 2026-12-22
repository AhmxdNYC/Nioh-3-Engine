// diag_feed.cpp - see diag_feed.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "diag_feed.h"
#include "../../common/menu_link.h"
#include "../../shared/menu_ini.h"
#include "../../perf/bkstats.h"
#include "../../perf/diag_site.h"
#include "../../perf/mirrorhooks.h"
#include "../../perf/vfxstats.h"
#include "../../perf/pso_client.h"
#include "../../perf/psojournal.h"

namespace diagfeed {
namespace {

Wiring g_w;
bool g_noTool = false;
volatile LONG g_published = 0, g_logOpen = 0, g_opened = 0;
N3PbSession g_session{};
volatile LONG g_sessionKnown = 0;
wchar_t g_ini[MAX_PATH] = L"";

int32_t PsoJournal(N3PbPsoJournal* out) {
    pj::Stats s{};
    pj::GetStats(s);
    out->mode = s.mode;
    out->seen = s.seen;
    out->hand_miss = s.handMiss;
    return 1;
}
int32_t Vfx(N3PbVfx* out, int32_t resetPeaks) {
    *out = {};
    if (resetPeaks)  // the regular reader: its samples also make up the 30 s "VFX:" line
        return vfxstats::SampleForPerfsnap(out->live, out->disp, out->nodisp, out->gpu_grp, out->gpu_part, out->emit_calls, out->emit_part);
    vfxstats::Sample s;
    if (!vfxstats::ReadSample(s, false)) return 0;
    *out = {s.live, s.disp, s.nodisp, s.gpuGrp, s.gpuPart, 0, s.emitCalls, s.emitPart};
    return 1;
}
int32_t Session(N3PbSession* out) {
    if (!g_sessionKnown) return 0;
    *out = g_session;
    return 1;
}
// One section's lines for the performance report: Engine Fix's ini, then the menu's (its code is still in this DLL).
uint32_t Settings(const wchar_t* section, wchar_t* out, uint32_t cap) {
    const DWORD n = GetPrivateProfileSectionW(section, out, cap, g_ini);
    wchar_t menuIni[MAX_PATH * 2];
    if (n + 2 >= cap || !N3Menu_IniW(menuIni, MAX_PATH * 2)) return n;
    return n + GetPrivateProfileSectionW(section, out + n, cap - n, menuIni);
}
int32_t LiveMenu(const char* key, int32_t set, int32_t value, char* reply, uint32_t cap, uint32_t ms) {
    return menulink::Remote(key, set, value, reply, cap, ms);
}
int32_t LiveTuning(const char* key, const char* value, char* reply, uint32_t cap) { return g_w.tuning && g_w.tuning(key, value, reply, cap); }
void LogLine(const char* line) { g_w.log("%s", line); }

N3ProbeFeed g_feed = {N3_SVC_HDR(N3ProbeFeed, N3_PROBE_FEED_VERSION)};

void Fill() {
    g_feed.counters = g_w.counters;
    g_feed.backend_waits = [](double out[4]) -> int32_t { return bkstats::CumWaitsMs(out); };
    g_feed.backend_last_frame = [](double out[6]) -> int32_t { return bkstats::LastFrameWaitsMs(out); };
    g_feed.last_frame_draws = [](uint32_t* draws) -> int32_t { return bkstats::LastFrameDraws(*draws); };
    g_feed.pso_journal = &PsoJournal;
    g_feed.vfx = &Vfx;
    g_feed.vfx_emit_calls = &vfxstats::EmitCalls;
    g_feed.game_pause = []() -> int32_t { const int r = menulink::PauseReason(); return r < 0 ? 0 : r; };
    g_feed.report_window_held = []() -> int32_t { return menulink::ReportHeld(); };
    g_feed.session = &Session;
    g_feed.settings = &Settings;
    g_feed.live_menu = &LiveMenu;
    g_feed.live_tuning = &LiveTuning;
    g_feed.live_hot_set = [](const char* name, int32_t on, char* reply, uint32_t cap) -> int32_t { return psotool::HotSet(name, on, reply, cap); };
    g_feed.view_source = [](uint64_t* va) -> int32_t { return mirrorhooks::ViewSource(va); };
    g_feed.live_hot_get = [](const char* name) -> int32_t { return psotool::HotGet(name); };
}

// Publish (the loader's thread) and LogReady (the worker) come in either order: the later one does this, once.
void OpenLog() {
    if (!g_published || !g_logOpen || InterlockedExchange(&g_opened, 1)) return;
    if (g_noTool)
        g_w.log("Probe tool not loaded (Mods\\Tools\\Probe) - Diagnostics cannot measure Engine Fix this session: no GPU profiler, wait "
                "times or performance section in reports");
    InterlockedExchangePointer(reinterpret_cast<void* volatile*>(&g_feed.log), reinterpret_cast<void*>(&LogLine));
}

}  // namespace

void Publish(const Nioh3CoreApi* core, const Wiring& w) {
    const N3ProbeApi* t = diag::Bind(core);
    g_w = w;
    g_noTool = !t;
    InterlockedExchange(&g_published, 1);
    OpenLog();
    if (!t) return;  // no tool: nobody could read it
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&Publish), &self) && GetModuleFileNameW(self, g_ini, MAX_PATH))
        if (wchar_t* dot = wcsrchr(g_ini, L'.')) wcscpy_s(dot, MAX_PATH - (dot - g_ini), L".ini");
    Fill();
    t->feed_set(&g_feed, "EngineFix");
}
void LogReady() {
    InterlockedExchange(&g_logOpen, 1);
    OpenLog();
}
void SetSession(const N3PbSession& s) {
    g_session = s;
    MemoryBarrier();
    InterlockedExchange(&g_sessionKnown, 1);
}

}  // namespace diagfeed

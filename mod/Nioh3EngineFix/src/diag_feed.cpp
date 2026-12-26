// diag_feed.cpp - see diag_feed.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "diag_feed.h"
#include "../../common/menu_link.h"
#include "../../perf/diag_site.h"
#include "../../perf/kicklimit.h"
#include "../../perf/mirrorhooks.h"
#include "../../perf/pso_client.h"
#include "../../perf/psojournal.h"
#include "../../perf/vfxlatch.h"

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
    out->seen = s.seen - s.handed;  // really built: one handed over ready takes no time and must not explain a freeze
    out->hand_miss = s.handMiss;
    return 1;
}
int32_t Vfx(N3PbVfx* out, int32_t resetPeaks) {  // live / disp / nodisp stay 0: the reader takes them from the engine itself
    const vfxlatch::Counts c = vfxlatch::Read(resetPeaks != 0);
    *out = {};
    out->gpu_grp = c.peakGrp;
    out->gpu_part = c.peakPart;
    out->emit_calls = c.emitCalls;
    out->emit_part = c.emitPart;
    return 1;
}
int32_t Session(N3PbSession* out) {
    if (!g_sessionKnown) return 0;
    *out = g_session;
    return 1;
}
// One section's lines for the performance report, from Engine Fix's ini.
uint32_t Settings(const wchar_t* section, wchar_t* out, uint32_t cap) {
    return GetPrivateProfileSectionW(section, out, cap, g_ini);
}
int32_t LiveMenu(const char* key, int32_t set, int32_t value, char* reply, uint32_t cap, uint32_t ms) {
    return menulink::Remote(key, set, value, reply, cap, ms);
}
int32_t LiveTuning(const char* key, const char* value, char* reply, uint32_t cap) { return g_w.tuning && g_w.tuning(key, value, reply, cap); }
void LogLine(const char* line) { g_w.log("%s", line); }

N3ProbeFeed g_feed = {N3_SVC_HDR(N3ProbeFeed, N3_PROBE_FEED_VERSION)};

void Fill() {
    g_feed.counters = g_w.counters;
    g_feed.pso_journal = &PsoJournal;
    g_feed.vfx = &Vfx;
    g_feed.vfx_emit_calls = &vfxlatch::EmitCalls;
    g_feed.game_pause = []() -> int32_t { const int r = menulink::PauseReason(); return r < 0 ? 0 : r; };
    g_feed.report_window_held = []() -> int32_t { return menulink::ReportHeld(); };
    g_feed.session = &Session;
    g_feed.settings = &Settings;
    g_feed.live_menu = &LiveMenu;
    g_feed.live_tuning = &LiveTuning;
    g_feed.live_hot_set = [](const char* name, int32_t on, char* reply, uint32_t cap) -> int32_t { return psotool::HotSet(name, on, reply, cap); };
    g_feed.view_source = [](uint64_t* va) -> int32_t { return mirrorhooks::ViewSource(va); };
    g_feed.kick_limit = [](int32_t* stock, int32_t* divisor) -> int32_t {
        kicklimit::Status(*stock, *divisor);
        return 1;
    };
    g_feed.frame_stamps = g_w.frame_stamps;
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

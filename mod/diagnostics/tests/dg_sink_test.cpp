// dg_sink_test.cpp - Diagnostics switched off and on in the game: the real dg_sink.cpp, dg_feed.cpp and perfsnap.cpp on stand-in
// Probe / Present tools. EngineFix's no-frame watch asks last_frame: while Diagnostics is off it must answer "not known" (an age
// that grows would become a false STALL), and the time off must be neither a frame time nor a freeze. Built and run by build.bat.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dxgi1_4.h>
#include <cstdio>
#include <cstring>

#include "../../shared/abi/menustate_abi.h"
#include "../assetlog.h"
#include "../dg_feed.h"
#include "../dg_log.h"
#include "../dg_sink.h"
#include "../dxgidiag.h"
#include "../gpuprof.h"
#include "../hitchlog.h"
#include "../livectl.h"
#include "../memstats.h"
#include "../padlat.h"
#include "../perfsnap.h"
#include "../perfsnap_test.h"
#include "../replayprof.h"
#include "../sp.h"

static int g_fail = 0, g_hitchResumes = 0, g_hitchFrames = 0;
#define CHECK(c) do { if (!(c)) { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// ---- the profilers, off ----
extern "C" bool RpForwards(const void*, const void*) { return false; }
namespace dg {
void Log(const char*, ...) {}
void LogMissing(const char*) {}
}  // namespace dg
namespace assetlog {
static int g_mode = -1;
bool SetMode(int m, char* reply, size_t n) { g_mode = m; snprintf(reply, n, "on"); return true; }
bool CurrentLoad(uint32_t* number, uint32_t* age) { *number = 3, *age = 1500; return true; }
size_t LoadTimesText(char* out, size_t cap, bool) { return (size_t)snprintf(out, cap, "loads"); }
size_t AssetText(char* out, size_t cap, bool crash) { return (size_t)snprintf(out, cap, crash ? "assets crash" : "assets"); }
}  // namespace assetlog
namespace dxgidiag {
bool Enabled() { return false; }
bool Passthrough() { return false; }
Call Begin(IDXGISwapChain*, Method, UINT, UINT, uint32_t, const void*, const void*, const DXGI_PRESENT_PARAMETERS*) { return {}; }
void Mark(Call&, Stage, UINT, UINT) {}
void Result(Call&, HRESULT, IDXGISwapChain*) {}
void End(Call&) {}
void Note(Method, Stage, const void*, const void*, HRESULT, bool, uint64_t) {}
}  // namespace dxgidiag
namespace gp {
volatile long g_gqHeads = 0, g_mlpBarriers = 0, g_fcCap = 0, g_fcEcl = 0;
bool HooksWanted(const wchar_t*) { return false; }
bool PsoMapWanted(const wchar_t*) { return false; }
void EnableHooks(const N3PbHooks&) {}
void OnListCall(void*, int, int, uintptr_t, uintptr_t, uintptr_t) {}
void OnFrame() {}
void SetExternalWindows(bool) {}
void LogWindow(const char*) {}
const char* StatusLine(char* b, size_t) { return b; }
void OnListHead(void*, int) {}
void OnEcl(void*, unsigned, void* const*, void*, bool) {}
void OnEclDone() {}
void OnBarrier(void*, int, unsigned, const void*, bool, void*) {}
void FcListCall(void*, int, int, uintptr_t, uintptr_t, uintptr_t, uintptr_t*) {}
}  // namespace gp
namespace hitchlog {
volatile long g_on = 1;
bool Enabled() { return true; }
void NoteWaitSlow(int, int64_t, int64_t) {}
void OnGamePresent(int64_t) { ++g_hitchFrames; }
void FramesResume() { ++g_hitchResumes; }
}  // namespace hitchlog
namespace dsubcount { void OnFrame() {} }
namespace livectl { void OnFrame() {} }
namespace memstats { bool Vram(double*, double*, double*, double*) { return false; } }
namespace padlat {
static bool g_wanted = true;
static ID3D12CommandQueue* g_queue = nullptr;
static int64_t g_qpc = 0;
bool Wanted(const wchar_t*) { return g_wanted; }
void OnPresent(ID3D12CommandQueue* q, int64_t qpc) { g_queue = q, g_qpc = qpc; }
}  // namespace padlat
namespace replayprof { bool SetTuning(const char*, const char*, char*, size_t) { return false; } }
namespace sp {
void SetExternalWindows(bool) {}
void BeginWindow() {}
void EndWindow(const char*) {}
}  // namespace sp

// ---- the tools ----
static const N3ProbeSink* g_sink;
static N3PrObserverFn g_observer;
static volatile long* g_observerGate;
static N3ProbeApi g_probe = {N3_SVC_HDR(N3ProbeApi, N3_PROBE_VERSION)};
static N3PresentApi g_present = {N3_SVC_HDR(N3PresentApi, N3_PRESENT_VERSION)};
static int g_menu = 0;
static N3PrFrameClient g_client;
static int32_t g_place = 1;
static uint32_t SecA(const wchar_t*, wchar_t*, uint32_t) { return 11; }
static uint32_t SecB(const wchar_t*, wchar_t*, uint32_t) { return 22; }
static int g_infl = -1;
static const N3ProbePart kParts[3] = {  // settings only, nothing, settings and load counters
    {N3_SVC_HDR(N3ProbePart, 1), &SecB, nullptr, nullptr}, {N3_SVC_HDR(N3ProbePart, 1), nullptr, nullptr, nullptr},
    {N3_SVC_HDR(N3ProbePart, 1), &SecA, [](int32_t a[2], int32_t p[2]) -> int32_t { a[0] = 3, a[1] = 4, p[0] = 5, p[1] = 6; return g_infl >= 0; },
     []() -> int32_t { return g_infl; }}};
static const N3MenuStateApi kState = {N3_SVC_HDR(N3MenuStateApi, 1), 0, 0, nullptr, nullptr, []() -> int { return g_menu; }, nullptr, nullptr, nullptr};
static const void* Get(const char* name, uint32_t, uint32_t* size) {
    if (!strcmp(name, N3_MENUSTATE_SVC)) { if (size) *size = sizeof kState; return &kState; }
    const bool probe = !strcmp(name, N3_PROBE_SVC), present = !strcmp(name, N3_PRESENT_SVC);
    if (size) *size = probe ? sizeof g_probe : sizeof g_present;
    return probe ? (const void*)&g_probe : present ? (const void*)&g_present : nullptr;
}
static void Frame(int64_t qpc) {  // what the Present tool does for one game frame
    if (g_observerGate && !*g_observerGate) return;
    g_observer(nullptr, N3PR_EV_GAME_PRESENT, qpc, 0);
    g_observer(nullptr, N3PR_EV_GAME_FRAME, qpc, 0);
}

int main() {
    static volatile long on = 1;
    static Nioh3CoreApi core{};
    core.version = NIOH3_CORE_API_VERSION;
    core.size = sizeof core;
    core.svc_get = &Get;
    g_probe.feed = []() -> const N3ProbeFeed* { return nullptr; };
    g_probe.sink_set = [](const N3ProbeSink* s, const char*) -> int32_t { g_sink = s; return 1; };
    g_present.observer_add = [](int32_t, N3PrObserverFn fn, void*, volatile long* gate, int32_t, const char*) -> int32_t {
        g_observer = fn, g_observerGate = gate;
        return 1;
    };
    g_present.frame_add = [](const N3PrFrameClient* c, const char*) -> int32_t { g_client = *c; return g_place; };
    dg::BindCore(&core);
    perfsnap::ResetForTest(perfsnap::StartInfo{});
    dg::Connect(L"", &on);
    CHECK(g_sink && g_observer);
    if (g_fail) return 1;
    {  // PadLatency: asks for the frame stamps, gets each game frame with its queue before Engine Fix's client (10), follows the switch
        CHECK(N3_SVC_HAS(g_sink, N3ProbeSink, frame_stamps) && g_sink->frame_stamps == 1);
        CHECK(g_client.fn && g_client.order < 10 && g_client.stages == N3PR_ST_FRAME && g_client.flags == N3PR_CF_HOOK && g_client.gate == &on);
        N3PrFrame f{sizeof f};
        f.stage = N3PR_ST_FRAME, f.queue = &f, f.qpc = 77;
        CHECK(!g_client.fn(g_client.ctx, &f) && (void*)padlat::g_queue == &f && padlat::g_qpc == 77);
        N3PbStamps s{};
        CHECK(!dg::FrameStamps(s));  // nobody feeds
        static N3ProbeFeed feed = {N3_SVC_HDR(N3ProbeFeed, N3_PROBE_FEED_VERSION)};
        static int64_t ring[2];
        static uint64_t next;
        const auto none = g_probe.feed;
        g_probe.feed = []() -> const N3ProbeFeed* { return &feed; };
        CHECK(!dg::FrameStamps(s));  // a feed without stamps
        feed.frame_stamps = [](N3PbStamps* o) -> int32_t { *o = {ring, &next, nullptr, 4096, 0}; return 1; };
        CHECK(dg::FrameStamps(s) && s.ring == ring && s.slots == 4096);
        feed.hdr.size = offsetof(N3ProbeFeed, frame_stamps);  // an older Engine Fix
        CHECK(!dg::FrameStamps(s));
        g_probe.feed = none;
    }
    {  // loading times and the asset log reach the report and live control
        uint32_t no = 0, ms = 0;
        char b[64];
        CHECK(N3_SVC_HAS(g_sink, N3ProbeSink, asset_text) && g_sink->current_load(&no, &ms) == 1 && no == 3 && ms == 1500);
        CHECK(g_sink->load_text(b, sizeof b, 0) == 5 && !strcmp(b, "loads"));
        CHECK(g_sink->asset_text(b, sizeof b, 1) == 12 && !strcmp(b, "assets crash"));
        CHECK(g_sink->tuning("AssetLog", "2", b, sizeof b) == 1 && assetlog::g_mode == 2 && !g_sink->tuning("Other", "1", b, sizeof b));
    }
    {  // the mod menu through Menu State; what other mods report through the Probe tool
        g_menu = 1; CHECK(dg::MenuOpen());
        g_menu = 0; CHECK(!dg::MenuOpen());
        dg::SettingsFn fn[4] = {};
        int a[2], p[2];
        g_probe.part = [](int32_t) -> const N3ProbePart* { return nullptr; };
        CHECK(dg::OtherSettings(fn, 4) == 0 && dg::InflatesNow() == -1 && !dg::LoaderQueues(a, p));
        g_probe.part = [](int32_t i) -> const N3ProbePart* { return i < 3 ? &kParts[i] : nullptr; };
        CHECK(dg::OtherSettings(fn, 4) == 2 && fn[0] == &SecB && fn[1] == &SecA && dg::OtherSettings(fn, 1) == 1);
        CHECK(dg::InflatesNow() == -1 && !dg::LoaderQueues(a, p));
        g_infl = 2;
        CHECK(dg::InflatesNow() == 2 && dg::LoaderQueues(a, p) && a[0] == 3 && a[1] == 4 && p[0] == 5 && p[1] == 6);
    }
    dg::SnapReady();

    LARGE_INTEGER f, q;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&q);
    const int64_t t = q.QuadPart, ms = f.QuadPart / 1000;
    float frame = 0;
    int32_t age = -1;
    CHECK(!g_sink->last_frame(&frame, &age));  // no frame yet
    Frame(t - 60010 * ms);
    Frame(t - 60000 * ms);
    CHECK(g_sink->last_frame(&frame, &age) == 1 && frame > 9 && frame < 11 && age >= 59000);  // on: a real stall is reported

    on = 0;  // switched off: Core sets the switch, then tells the module
    dg::FramesResume();
    CHECK(!g_sink->last_frame(&frame, &age));
    Frame(t - 30000 * ms);
    CHECK(!g_sink->last_frame(&frame, &age));

    on = 1;
    CHECK(!g_sink->last_frame(&frame, &age));  // the old frame does not come back before a new one is seen
    Frame(t - 20 * ms);
    Frame(t - 10 * ms);
    dg::FramesResume();  // Core's call for the switch-on, a moment late
    CHECK(!g_sink->last_frame(&frame, &age));
    Frame(t);
    Frame(t + 12 * ms);
    CHECK(g_sink->last_frame(&frame, &age) == 1 && frame > 11 && frame < 13 && age < 5000);  // not the 60 s in between
    CHECK(g_hitchResumes == 2 && g_hitchFrames == 6);
    printf(g_fail ? "dg_sink: %d FAILED\n" : "dg_sink: ALL OK\n", g_fail);
    return g_fail != 0;
}

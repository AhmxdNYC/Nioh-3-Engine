// dg_sink.cpp - see dg_sink.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dxgi1_4.h>
#include <new>

#include "assetlog.h"
#include "dg_feed.h"
#include "dg_log.h"
#include "dg_sink.h"
#include "dsubcount.h"
#include "dxgidiag.h"
#include "gpuprof.h"
#include "hitchlog.h"
#include "livectl.h"
#include "memstats.h"
#include "padlat.h"
#include "perfsnap.h"
#include "replayprof.h"
#include "sp.h"

extern "C" bool RpForwards(const void* slotValue, const void* want);  // replayprof.cpp

namespace dg {
namespace {

volatile long g_snapReady = 0;
volatile long* g_gate = nullptr;  // Core [Mods] Diagnostics: 0 = the frame observer gets no frames
volatile long g_resume = 0;       // bit per frame reader: its next frame is the first after an off / on switch
constexpr long kSnapResume = 1, kHitchResume = 2;
bool Resumed(long bit) { return g_resume && (InterlockedAnd(&g_resume, ~bit) & bit); }

// ---- Probe tool ----
void HooksReady(const N3PbHooks* h) {
    if (h) gp::EnableHooks(*h);
}
void OnEcl(void* q, uint32_t n, void* const* lists, void* ret, int32_t game) { gp::OnEcl(q, n, lists, ret, game != 0); }
void OnBarrier(void* list, int32_t set, uint32_t n, const void* b, int32_t post, void* ret) {
    gp::OnBarrier(list, set, n, b, post != 0, ret);
}
int32_t SlotForwards(const void* v, const void* want) { return RpForwards(v, want) ? 1 : 0; }
int32_t LastFrame(float* ms, int32_t* age) {
    float m = 0;
    int a = 0;
    // Switched off, no frames arrive here though the game runs: "not known", so the caller uses its own Present time. The same
    // until the first frame after it is switched on again.
    if (!g_snapReady || (g_gate && !*g_gate) || (g_resume & kSnapResume) || !perfsnap::LastFrame(m, a)) return 0;
    *ms = m;
    *age = a;
    return 1;
}
size_t PerfJson(char* out, size_t cap, int32_t crash) { return g_snapReady ? perfsnap::Json(out, cap, crash != 0) : 0; }
size_t PerfText(char* out, size_t cap, int32_t crash) { return g_snapReady ? perfsnap::Text(out, cap, crash != 0) : 0; }
void WindowMode(int32_t on) {
    gp::SetExternalWindows(on != 0);
    sp::SetExternalWindows(on != 0);
}
int32_t Vram(double* lu, double* lb, double* nu, double* nb) { return memstats::Vram(lu, lb, nu, nb) ? 1 : 0; }
int32_t Tuning(const char* key, const char* val, char* reply, size_t n) { return OwnTuning(key, val, reply, n) ? 1 : 0; }

N3ProbeSink g_sink = {N3_SVC_HDR(N3ProbeSink, N3_PROBE_SINK_VERSION)};

void FillSink(const wchar_t* ini) {
    N3ProbeSink& s = g_sink;
    s.wants_hooks = gp::HooksWanted(ini) ? 1 : 0;
    s.pso_map = gp::PsoMapWanted(ini) ? 1 : 0;
    s.live_control = GetPrivateProfileIntW(L"Debug", L"LiveCtl", 0, ini) == 1 ? 1 : 0;
    s.forced_upload = GetPrivateProfileIntW(L"Profiler", L"MemStats", 0, ini) >= 2 ? (int32_t)GetPrivateProfileIntW(L"Profiler", L"VSForceSysUpload", 0, ini) : 0;
    s.frame_stamps = padlat::Wanted(ini) ? 1 : 0;
    s.list_heads = &gp::g_gqHeads;
    s.barriers = &gp::g_mlpBarriers;
    s.capture_lists = &gp::g_fcCap;
    s.capture_queues = &gp::g_fcEcl;
    s.hooks_ready = &HooksReady;
    s.on_list_call = &gp::OnListCall;
    s.on_list_head = &gp::OnListHead;
    s.on_ecl = &OnEcl;
    s.on_ecl_done = &gp::OnEclDone;
    s.on_barrier = &OnBarrier;
    s.capture_list_call = &gp::FcListCall;
    s.gpu_status = &gp::StatusLine;
    s.slot_forwards = &SlotForwards;
    s.waits_on = &hitchlog::g_on;
    s.wait_note = [](int32_t site, int64_t t0, int64_t t1) { hitchlog::NoteWaitSlow(site, t0, t1); };
    s.last_frame = &LastFrame;
    s.perf_json = &PerfJson;
    s.perf_text = &PerfText;
    s.window_mode = &WindowMode;
    s.window_begin = &sp::BeginWindow;
    s.window_end = &sp::EndWindow;
    s.window_log = &gp::LogWindow;
    s.vram = &Vram;
    s.tuning = &Tuning;
    s.current_load = [](uint32_t* number, uint32_t* age) -> int32_t { return assetlog::CurrentLoad(number, age); };
    s.load_text = [](char* out, size_t cap, int32_t crash) { return assetlog::LoadTimesText(out, cap, crash != 0); };
    s.asset_text = [](char* out, size_t cap, int32_t crash) { return assetlog::AssetText(out, cap, crash != 0); };
}

// ---- Present tool ----
void OnPresentEvent(void*, int32_t ev, int64_t a, int64_t b) {
    switch (ev) {
    case N3PR_EV_GAME_PRESENT:
        if (g_snapReady) {
            if (Resumed(kSnapResume)) perfsnap::FramesResume();
            perfsnap::OnGamePresent(a);
        }
        break;
    case N3PR_EV_GAME_FRAME:
        if (hitchlog::Enabled()) {
            if (Resumed(kHitchResume)) hitchlog::FramesResume();
            hitchlog::OnGamePresent(a);
        }
        break;
    case N3PR_EV_FRAME:
        livectl::OnFrame();
        gp::OnFrame();
        dsubcount::OnFrame();
        break;
    case N3PR_EV_BACKBUFFER:
        if (g_snapReady) perfsnap::NoteBackBuffer((unsigned)a, (unsigned)b);
        break;
    }
}

int32_t OnPadFrame(void*, const N3PrFrame* f) {
    padlat::OnPresent(static_cast<ID3D12CommandQueue*>(f->queue), f->qpc);
    return 0;
}
// [Debug] PadLatency: each game frame with its queue, before Engine Fix's client (10) submits anything
void ConnectPadLatency(const N3PresentApi* p, volatile long* gate) {
    N3PrFrameClient c{sizeof c};
    c.order = 5;
    c.fn = &OnPadFrame;
    c.gate = gate;
    c.stages = N3PR_ST_FRAME;
    c.flags = N3PR_CF_HOOK;
    if (p->hdr.version < 3 || p->frame_add(&c, "Diagnostics") <= 0)
        Log("PadLatency: the Present tool is too old or has no free place - presents are taken from Engine Fix's stamps, no GPU-done timing");
}

// Performance reports: the queue the game draws with. Not a reason to hook Present by itself
int32_t OnCardFrame(void*, const N3PrFrame* f) {
    if (g_snapReady) perfsnap::OnGameQueue(f->queue);
    return 0;
}
void ConnectCard(const N3PresentApi* p, volatile long* gate) {
    N3PrFrameClient c{sizeof c};
    c.order = 5;
    c.fn = &OnCardFrame;
    c.gate = gate;
    c.stages = N3PR_ST_FRAME;
    if (p->hdr.version < 3 || p->frame_add(&c, "Diagnostics card") <= 0)
        Log("Present tool: no place for watching the graphics card - reports say \"unclear\" instead of \"gpu\" or \"cpu\"");
}

// The trace's call state lives in the hook site's N3PrCallBuf (q[15] is the tool's), zeroed by the site.
static_assert(sizeof(dxgidiag::Call) <= 15 * sizeof(uint64_t) && alignof(dxgidiag::Call) <= alignof(uint64_t), "N3PrCallBuf too small");
dxgidiag::Call& CallOf(N3PrCallBuf* c) { return *reinterpret_cast<dxgidiag::Call*>(c->q); }
void TrBegin(void*, N3PrCallBuf* c, void* sc, uint32_t method, uint32_t sync, uint32_t flags, uint32_t depth, const void* target,
             const void* caller, const void* params) {
    new (c->q) dxgidiag::Call(dxgidiag::Begin(static_cast<IDXGISwapChain*>(sc), (dxgidiag::Method)method, sync, flags, depth, target, caller,
                                              static_cast<const DXGI_PRESENT_PARAMETERS*>(params)));
}
void TrMark(void*, N3PrCallBuf* c, uint32_t stage, uint32_t sync, uint32_t flags) {
    dxgidiag::Mark(CallOf(c), (dxgidiag::Stage)stage, sync, flags);
}
void TrResult(void*, N3PrCallBuf* c, int32_t hr, void* sc) { dxgidiag::Result(CallOf(c), hr, static_cast<IDXGISwapChain*>(sc)); }
void TrEnd(void*, N3PrCallBuf* c) { dxgidiag::End(CallOf(c)); }
void TrNote(void*, uint32_t method, uint32_t stage, const void* object, const void* target, int32_t hr, int32_t hasHr, uint64_t extra) {
    dxgidiag::Note((dxgidiag::Method)method, (dxgidiag::Stage)stage, object, target, hr, hasHr != 0, extra);
}
static_assert((int)dxgidiag::Hook == N3PR_M_HOOK && (int)dxgidiag::Queue == N3PR_S_QUEUE && (int)dxgidiag::Fault == N3PR_S_FAULT,
              "present_abi.h and the report file use the same numbers");

void ConnectPresent(const wchar_t* ini, volatile long* gate) {
    const N3PresentApi* p = PresentTool();
    if (!p) {
        LogMissing("Present tool not loaded (Mods\\Tools\\Present) - no freeze lines, frame times, PadLatency presents or DXGI call trace this session");
        return;
    }
    const bool hitch = GetPrivateProfileIntW(L"Debug", L"HitchLog", 1, ini) != 0;  // the freeze log alone is a reason to hook Present
    if (p->observer_add(100, &OnPresentEvent, nullptr, gate, hitch ? 1 : 0, "Diagnostics") <= 0)
        Log("Present tool: frame observer refused - no freeze lines or frame times this session");
    ConnectCard(p, gate);
    if (g_sink.frame_stamps) ConnectPadLatency(p, gate);
    if (!dxgidiag::Enabled()) return;
    N3PrTrace t{};
    t.gate = gate;
    t.passthrough = dxgidiag::Passthrough() ? 1 : 0;
    t.begin = &TrBegin;
    t.mark = &TrMark;
    t.result = &TrResult;
    t.end = &TrEnd;
    t.note = &TrNote;
    if (!p->trace_set(&t, "Diagnostics")) Log("Present tool: call trace refused (another module traces) - DxgiDiag records nothing");
}

}  // namespace

void Connect(const wchar_t* ini, volatile long* gate) {
    g_gate = gate;
    FillSink(ini);
    const N3ProbeApi* p = ProbeTool();
    if (!p || !p->sink_set(&g_sink, "Diagnostics"))
        LogMissing("Probe tool not loaded (Mods\\Tools\\Probe) - GPU profiler, wait times and report section are not available this session");
    if (g_sink.pso_map)
        if (const N3PsoApi* t = PsoTool()) t->track("Diagnostics");
    ConnectPresent(ini, gate);
}

bool OwnTuning(const char* key, const char* val, char* reply, size_t n) {
    if (_stricmp(key, "AssetLog")) return replayprof::SetTuning(key, val, reply, n);
    const bool ok = assetlog::SetMode(atoi(val), reply, n);
    Log("LIVE tuning: %s", reply);
    return ok;
}
void FramesResume() { InterlockedOr(&g_resume, kSnapResume | kHitchResume); }
void SnapReady() { InterlockedExchange(&g_snapReady, 1); }

int64_t LastPresent() {
    const N3PresentApi* p = PresentTool();
    return p ? p->last_present() : 0;
}

}  // namespace dg

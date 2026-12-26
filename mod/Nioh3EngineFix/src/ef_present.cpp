// ef_present.cpp - see ef_present.h. One submit client (order 1000, the innermost: it submits under its own locks) and two frame
// clients: 10 before and 200 after Diagnostics' observer (100), which counts the frame in between.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <cstdio>
#include <cwchar>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/present_abi.h"
#include "../../shared/ef_ctx_keys.h"
#include "../../shared/gamerva.h"
#include "../../shared/older_layout.h"
#include "../../common/coremod.h"
#include "patch_defaults.h"
#include "../../common/reports_client.h"
#include "../../perf/diag_site.h"
#include "../../perf/cbvupload.h"
#include "../../perf/fgstamp.h"
#include "../../perf/fwarp.h"
#include "../../perf/gimerge.h"
#include "../../perf/gpuopt.h"
#include "max_latency.h"
#include "../../perf/pso_client.h"
#include "../../perf/samelook.h"
#include "../../perf/scenemirror.h"
#include "../../perf/tilestats.h"
#include "../../perf/upmirror.h"
#include "ef_present.h"

// caves.asm. vrr_scale stays 1.0 when the VRR group is not installed.
extern "C" {
extern float vrr_scale;
extern uint32_t vrr_fpsOut, vrr_tier, vrr_capCur;
extern uint32_t vrr_floorOn, vrr_floorEnters;                                           // Tier120Floor (GitHub #98)
extern uint32_t vrr_ovrFrames, vrr_ovrVal, vrr_teFrames, vrr_clampFrames, vrr_teArm;    // GH #155
extern uint64_t vrr_clampLostNs;
void GovTraceTick();  // perf/vrr.cpp, [VRR] GovTrace
}

namespace efpresent {
namespace {

constexpr uint32_t kRvaFrameMgr = 0x4759910;  // G = [base+4759910]; the fps this frame's dt is made of is a field of it
inline uint32_t OffDtFps() { return gamerva::IsDlc2() ? 0x61C : 0x614; }
const char* const kAnyBuildPresent[] = {"ef_present.cpp", nullptr};
// Before 3.00.01: the game's own code has to say that the field is there (shared/older_layout.h).
constexpr gamerva::FieldAt kFields[] = {
    {0xE34E41, 3, 4, 0x614},  // mov eax, [G+614h]; seconds * fps = a number of frames
};

StartInfo g_i;
int64_t g_qpf = 1;
const N3PresentApi* volatile g_tool = nullptr;
bool g_readouts = false;
#define PLOG(...)                          \
    do {                                   \
        if (g_i.log) g_i.log(__VA_ARGS__); \
    } while (0)

double Secs(int64_t ticks) { return (double)ticks / (double)g_qpf; }

// ---- the queue ----
// What waits for the game's next submission must not start, or must stop, when submissions do not come here.
void StopQueueFeatures(const char* why) {
    const bool any = upmirror::Wanted() || scenemirror::Wanted() || cbvupload::WantsSubmits() || tilestats::WantsHooks();
    upmirror::Stop();
    scenemirror::Stop();
    cbvupload::StopSubmits();
    tilestats::Stop();
    if (any) PLOG("PRESENT: CbvMirror / SceneBufMirror / CBF / TileBatch are off for this session - %s", why);
}

void OnSubmit(void*, const N3PrSubmit* s) {
    auto* const q = static_cast<ID3D12CommandQueue*>(s->queue);
    auto* lists = reinterpret_cast<ID3D12CommandList* const*>(s->lists);
    UINT n = s->count;
    const bool game = (s->flags & N3PR_SF_GAME) != 0;
    const N3PrEclFn next = g_tool->submit;
    // #168393 FGS ([Profiler] FgStamp = 0): GPU timestamps around this submission (our two lists join the caller's)
    fgstamp::Call stamp;
    const bool stamped = fgstamp::g_on != 0 && fgstamp::Before(q, n, lists, const_cast<void*>(s->caller), stamp);
    static volatile LONG tiles = 0;
    if (!tiles && !InterlockedExchange(&tiles, 1) && tilestats::WantsHooks())  // the vtable these calls arrive through
        tilestats::InstallOnQueueVtable(*reinterpret_cast<void***>(q), /*eclViaOsd=*/true);
    tilestats::OnEcl(q, n, game);  // before the submission for EVERY caller (TileBatch correctness)
    const bool heads = diag::ListHeads();
    if (heads || diag::CaptureQueues()) diag::Sink().on_ecl(q, n, (void* const*)lists, const_cast<void*>(s->caller), game);
    if (game) scenemirror::OnEcl(q);  // SBM: this queue waits for the latest scene-buffer copy (once per copy)
    // CBF: staged constants are copied to the VRAM ring first, also in front of a call that another hook passed on (copying early is
    // always safe). CM: mirror copies first. Both may submit the lists themselves (true).
    if (!cbvupload::OnSubmit(q, n, lists, reinterpret_cast<cbvupload::EclFn>(next)) &&
        !(game && upmirror::OnEcl(q, n, lists, reinterpret_cast<upmirror::EclFn>(next))))
        next(q, n, reinterpret_cast<void* const*>(lists));
    if (heads) diag::Sink().on_ecl_done();  // GQ_Submit (#149048)
    if (stamped) fgstamp::After(stamp);
}
void OnSubmitOff(void*, int32_t) { StopQueueFeatures("Engine Fix's queue code failed (see the PRESENT: lines in Nioh3Engine.log)"); }

// ---- VRR readouts ----
struct {
    double sum = 0;
    int n = 0;
} g_dt;  // game seconds advanced per engine frame, over one rates window
bool ReadDtFps(int* fps) {
    __try {
        const uintptr_t g = *reinterpret_cast<const volatile uintptr_t*>(g_i.base + Grva(kRvaFrameMgr));
        if (g < 0x10000) return false;
        *fps = *reinterpret_cast<const volatile int*>(g + OffDtFps());
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void DtFrame() {
    int fps = 0;
    if (g_readouts && ReadDtFps(&fps) && fps > 0 && fps < 100000) {
        g_dt.sum += (double)vrr_scale / (double)fps;
        ++g_dt.n;
    }
}
template <class T>
T Now(const T& v) { return *const_cast<const volatile T*>(&v); }  // the caves write these

void LogFloor(const N3PrRates& r) {  // GitHub #98: proves the 120 tier ran as the 60 tier below the floor
    static uint32_t lastOn = 0, lastEnters = 0;
    const uint32_t on = Now(vrr_floorOn), enters = Now(vrr_floorEnters);
    if (on == lastOn && enters == lastEnters) return;
    PLOG("VRR Tier120Floor: %s (entries %u, rendered %.1f fps, game ticks %.1f/s, vrr tier %u cap %u)",
         on ? "ON - 120 tier runs as the 60 tier" : "off - re-measuring the 120 tier", enters, r.rendered, r.ticks, vrr_tier, vrr_capCur);
    lastOn = on;
    lastEnters = enters;
}
// GH #155: frames the VRR fix left stock because the game overrode the tier (event / time effect), and frames whose interval was
// clamped to the tier's longest. Stock frames below the fps setting run the game in slow motion.
void LogOverrides(const N3PrRates& r, double speed, int64_t now) {
    static uint32_t lastOvr = 0, lastTe = 0, lastClamp = 0;
    static uint64_t lastLost = 0;
    static int64_t lastLine = 0;
    const uint32_t ovr = Now(vrr_ovrFrames), te = Now(vrr_teFrames), cl = Now(vrr_clampFrames), val = Now(vrr_ovrVal);
    const uint64_t lost = Now(vrr_clampLostNs);
    if ((ovr == lastOvr && cl == lastClamp) || (lastLine && Secs(now - lastLine) < 1.0)) return;
    lastLine = now;
    const uint32_t dOvr = ovr - lastOvr, dTe = te - lastTe, dCl = cl - lastClamp;
    const double lostMs = (double)(lost - lastLost) / 1e6;
    if (dOvr)
        PLOG("VRR override: %u frames with the game tier override (G620 %u, tier %u)%s, rendered %.1f fps, speed %.2fx", dOvr, val, vrr_tier,
             dTe ? (dTe == dOvr ? " - kept real-time (TimeEffectArm)" : " - partly kept real-time (TimeEffectArm)")
                 : " - ran stock (slow motion below the fps setting)", r.rendered, speed);
    if (dCl && lostMs >= 50.0) PLOG("VRR clamp: %u long frames clamped to the tier's minimum fps, %.0f ms of game time lost", dCl, lostMs);
    lastOvr = ovr;
    lastTe = te;
    lastClamp = cl;
    lastLost = lost;
    reports::SetStateF("vrr overrides", "override %u (G620 %u, kept %u, arm %u) clamp %u lost %.0f ms", ovr, val, te, vrr_teArm, cl,
                           (double)lost / 1e6);
}
void OnRates(const N3PrFrame& f) {
    const N3PrRates& r = *f.rates;
    if (g_i.onRates) g_i.onRates(r.rendered, r.ticks);
    GovTraceTick();
    const double speed = g_dt.n ? r.ticks * g_dt.sum / g_dt.n : 0.0;  // game seconds per real second
    g_dt = {};
    const Nioh3CoreApi* core = CoreApi();
    if (NIOH3_CORE_HAS_V4(core) && core->ctx_set) core->ctx_set(N3CTX_EF_VRR_SPEED, (int64_t)(speed * 1000.0 + 0.5));
    LogFloor(r);
    LogOverrides(r, speed, f.qpc);
    static int64_t last = 0;
    if (!last) last = f.qpc;
    if (Secs(f.qpc - last) >= 30.0) {
        last = f.qpc;
        PLOG("stats/s VRR: tier %u cap %u armed %u, speed %.2fx", vrr_tier, vrr_capCur, vrr_fpsOut, speed);
    }
}

// ---- frames ----
bool GpuOptInstallSafe() {
    __try {
        return gpuopt::InstallNow();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        PLOG("GPUOPT: exception %08lX while installing - off for this session", GetExceptionCode());
        return false;
    }
}
void OnInstalled(bool ok) {
    if (!ok) StopQueueFeatures("the game's Present and queue calls could not be hooked");
    else if (!(g_tool->delivered() & N3PR_ST_SUBMIT)) StopQueueFeatures("the game's queue calls could not be hooked");
    // GPU barrier batching (gpuopt.cpp): the engine renders now, so its command-list hooks can go in (else it does that itself later)
    if (gpuopt::GetState() != gpuopt::State::Off && !GpuOptInstallSafe())
        PLOG("GPUOPT: hooks not installed (see the GPUOPT: lines) - everything else is unaffected");
    psotool::InstallNow();  // late path: only does something when the IAT hook missed the engine's device
}
// FrameWarp: Mode B (frame generation on: presentCallback install + HUD-less / UI-mask copies on the game's queue) before the proxy's
// Present, Mode A (off: late camera warp) before anything is drawn over the frame.
void OnBeforeDraw(const N3PrFrame& f) {
    if (!fwarp::NeedsProxyTick()) return;
    auto* const dev = static_cast<ID3D12Device*>(f.device);
    if (f.flags & N3PR_FF_PROXY) {
        fwarp::OnProxyPresent(dev, static_cast<ID3D12CommandQueue*>(f.proxy_queue), f.qpc);
    } else if (!(f.flags & (N3PR_FF_FSR | N3PR_FF_FOREIGN))) {
        fwarp::OnBottomPresent();
        if (fwarp::On() && f.swapchain)
            fwarp::Apply(dev, static_cast<ID3D12CommandQueue*>(f.queue), static_cast<IDXGISwapChain3*>(f.swapchain), f.qpc);
    }
}
int32_t OnFrame(void*, const N3PrFrame* f) {
    auto* const dev = static_cast<ID3D12Device*>(f->device);
    const bool gameContext = !(f->flags & N3PR_FF_FG_CONTEXT);  // the presenter's own context is on the same device
    switch (f->stage) {
        case N3PR_ST_INSTALLED: OnInstalled(f->result != 0); break;
        case N3PR_ST_CONTEXT:
            if (gameContext) g_dt = {};
            gpuopt::ObserveVrsDevice(dev);  // capability probe, also with VRS off
            break;
        case N3PR_ST_CONTEXT_LOST:
            if (gameContext) fwarp::Reset();  // its resources belong to this context's device and queue
            break;
        case N3PR_ST_FRAME:
            gpuopt::OnFrame();
            gimerge::OnFrame();
            tilestats::OnFrame();
            samelook::OnPresent();
            DtFrame();
            break;
        case N3PR_ST_RATES: OnRates(*f); break;
        case N3PR_ST_BEFORE_DRAW: OnBeforeDraw(*f); break;
        case N3PR_ST_PRESENTED:
            if (!(f->flags & N3PR_FF_PROXY))  // MaxFrameLatency is for DXGI's own swapchains
                maxlatency::OnPresented(static_cast<IDXGISwapChain*>(f->swapchain), f->context && gameContext, f->qpc);
            break;
    }
    return 0;
}
void OnFrameOff(void*, int32_t) {
    fwarp::SetMode(0);
    if (g_i.onRatesLost) g_i.onRatesLost();
    PLOG("PRESENT: FrameWarp and the tick governor (TG) are off for this session - Engine Fix's frame code failed (see the PRESENT: "
         "lines in Nioh3Engine.log)");
}
int32_t OnStampFrame(void*, const N3PrFrame*) {  // #168566 FGS FgStamp = 3: per-frame call ordinal, after the profilers' frame clock
    fgstamp::OnFrame();
    return 0;
}

// ---- start ----
float IniFloat(const wchar_t* key, float def) {
    wchar_t b[64] = {};
    GetPrivateProfileStringW(L"Latency", key, L"", b, 64, g_i.iniPath);
    wchar_t* e = nullptr;
    const double v = wcstod(b, &e);
    return e == b ? def : (float)v;
}
void StartFrameWarp() {  // [Latency] FrameWarp (fwarp.h): default 0 = off (zero hooks / zero writes / stock behaviour)
    if (!g_i.iniPath) return;
    auto I = [](const wchar_t* key, int def) { return (int)patchdef::SecIniInt(L"Latency", key, def, g_i.iniPath); };
    fwarp::Cfg c;
    c.mode = I(L"FrameWarp", 0);
    c.fgOn = I(L"FrameWarpFgOn", 1);
    c.fgOff = I(L"FrameWarpFgOff", 0);
    c.lag = I(L"FrameWarpLag", 1);
    c.maxDeg = IniFloat(L"FrameWarpMaxDeg", 12.f);
    c.flip = I(L"FrameWarpFlip", 0);
    c.logFrames = I(L"FrameWarpLog", 300);
    c.uiSplit = I(L"FrameWarpUiSplit", 1);
    c.predict = I(L"FrameWarpPredict", 1);
    c.capturePrepare = I(L"FrameWarpCapturePrepare", 0);
    fwarp::Init(g_i.log, c, g_i.base ? (uintptr_t)g_i.base : (uintptr_t)GetModuleHandleW(nullptr));
}
bool Register(const N3PresentApi* t) {
    // with everything of ours off, the tool need not hook for Engine Fix
    const bool hook = upmirror::WantsPresentHook() || scenemirror::Wanted() || cbvupload::WantsSubmits() ||
                      fwarp::On() || maxlatency::Want() != 0;
    N3PrSubmitClient s{sizeof s};
    s.order = 1000;
    s.fn = OnSubmit;
    s.off = OnSubmitOff;
    s.flags = N3PR_CF_NESTED | (hook ? N3PR_CF_HOOK : 0);
    N3PrFrameClient f{sizeof f};
    f.order = 10;
    f.fn = OnFrame;
    f.off = OnFrameOff;
    f.stages = N3PR_ST_INSTALLED | N3PR_ST_CONTEXT | N3PR_ST_CONTEXT_LOST | N3PR_ST_FRAME | N3PR_ST_RATES | N3PR_ST_BEFORE_DRAW |
               N3PR_ST_PRESENTED;
    N3PrFrameClient g{sizeof g};
    g.order = 200;
    g.fn = OnStampFrame;
    g.stages = N3PR_ST_FRAME;
    return t->submit_add(&s, "EngineFix") && t->frame_add(&f, "EngineFix") && t->frame_add(&g, "EngineFix");
}

}  // namespace

void Start(const StartInfo& info) {
    g_i = info;
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g_qpf = f.QuadPart;
    g_readouts = g_i.base && gamerva::LayoutOk((uintptr_t)g_i.base, g_i.knownBuild, kAnyBuildPresent, kFields, sizeof kFields / sizeof kFields[0]);
    StartFrameWarp();
    maxlatency::Start(g_i.iniPath, g_i.wine, g_i.log);
    const auto* t = static_cast<const N3PresentApi*>(N3SvcGet(CoreApi(), N3_PRESENT_SVC, 3));
    if (t && (t->delivered() & N3PR_ST_FRAME)) {  // else one that hooks nothing itself: nobody would ever call
        g_tool = t;
        if (Register(t)) return;
        StopQueueFeatures("the Present tool has no free place");
        return;
    }
    PLOG("PRESENT: the Present tool is missing or too old (Mods\\Tools\\Present) - FrameWarp, MaxFrameLatency, the tick governor (TG) "
         "and the GPU-queue features do nothing this session; every other fix works");
    reports::SetStateF("present tool", "missing or too old: no menu, no overlay, no frame rates");
    StopQueueFeatures("the Present tool is missing");
}

int64_t Frames() { return g_tool ? g_tool->frames() : 0; }
bool Rates(N3PrRates& out) { return g_tool && g_tool->rates(&out, sizeof out) && out.window; }
bool NoGeneratedFrames() {
    N3PrRates r{};
    return Rates(r) && !r.active;
}
int64_t LastPresent() { return g_tool ? g_tool->last_present() : 0; }

}  // namespace efpresent

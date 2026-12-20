// EngineFix side of Nioh3Diagnostics.dll (TASK #196197).
// The profilers are gone from this ASI. These functions call the DLL.
// A missing DLL logs once and leaves every profiler off. Hooks stay here.
#include "../../shared/diag_abi.h"
#include "../../shared/gamerva.h"
#include "../../overlay/bkstats.h"
#include "../../overlay/vfxstats.h"
#include "../../loading/loadstats.h"
#include "menu.h"
#include "../../perf/psojournal.h"
#include "../../perf/pso_client.h"
#include "../../perf/mlprobe.h"
#include "../../perf/mpccheck.h"
#include "ktgl_tokens.h"
#include <d3d12.h>
#include "../../perf/scenemirror.h"
#include "../../perf/upmirror.h"
#include "../../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)

extern void (*N3EngineFix_Log)(const char* fmt, ...);

extern "C" {
extern void* gpuopt_orig0[];
extern void* gpuopt_orig1[];
extern volatile uint64_t jt_waitCv;
extern volatile uint32_t jt_waitTid;
extern uint64_t jt_iatSleepSrw, jt_iatWake, jt_iatWakeAll;
extern volatile uint64_t ep_pamAllCalls;
void JtJobBegin(void* job, void* fn);
void JtJobEnd(void* job);
void JtWaitBegin(void* cv, uint32_t ms);
void JtWaitEnd(void* cv, uint32_t result);
void JtOnWake(void* cv, uint32_t kind);
}

static DiagnosticsApi* g_api = nullptr;
static int g_state = 0;  // 0 unknown, 1 bound, 2 missing or wrong version

static int HostProtect(void* addr, size_t size, unsigned long prot, unsigned long* oldp) {
    return VirtualProtect(addr, size, prot, oldp) ? 1 : 0;
}
static void HostPjGet(void* out) {
    if (out) pj::GetStats(*static_cast<pj::Stats*>(out));
}
static void HostSmOnSrv(void* dev, void* res, const void* desc, uint64_t cpu, void** use) {
    D3D12_CPU_DESCRIPTOR_HANDLE h{};
    h.ptr = (SIZE_T)cpu;
    scenemirror::OnSrv(static_cast<ID3D12Device*>(dev), static_cast<ID3D12Resource*>(res),
                       static_cast<const D3D12_SHADER_RESOURCE_VIEW_DESC*>(desc), h,
                       reinterpret_cast<ID3D12Resource**>(use));
}
static void HostSmSetSrv(void* fn) { scenemirror::SetSrvOriginal(reinterpret_cast<scenemirror::SrvFn>(fn)); }
static bool HostUmStart(const void* info) {
    return info ? upmirror::Start(*static_cast<const upmirror::StartInfo*>(info)) : false;
}
static void HostUmHeap(void* dev, void* heap, const void* desc) {
    if (!desc) return;
    upmirror::OnHeap(static_cast<ID3D12Device*>(dev), static_cast<ID3D12Heap*>(heap),
                     *static_cast<const D3D12_HEAP_DESC*>(desc));
}
static bool HostUmCbv(void* dev, const void* in, void* out, void* retAddr) {
    return upmirror::RedirectCbv(static_cast<ID3D12Device*>(dev),
                                 static_cast<const D3D12_CONSTANT_BUFFER_VIEW_DESC*>(in),
                                 static_cast<D3D12_CONSTANT_BUFFER_VIEW_DESC*>(out), retAddr);
}
static void HostUmAuto(double mb, int uma, int gpu) { upmirror::SetAuto(mb, uma != 0, gpu != 0); }
static uint32_t HostMlCaller(unsigned fn, int k, const void* res, bool* exact) {
    return mlprobe::CallerOf(static_cast<mlprobe::Fn>(fn), k, res, exact);
}
static bool HostMcStart(const void* info) {
    return info ? mpcck::Start(*static_cast<const mpcck::StartInfo*>(info)) : false;
}
static void HostMcRegion(void* list, int set, int begin) { mpcck::OnRegion(list, set, begin != 0); }
static void HostMcDispatch(void* list, int set, uint32_t key, uint32_t x, uint32_t y, uint32_t z, int indirect) {
    mpcck::OnDispatch(list, set, key, x, y, z, indirect != 0);
}
static void HostMcBarrier(void* list, int set, unsigned n, const void* b) {
    mpcck::OnBarrier(list, set, n, static_cast<const D3D12_RESOURCE_BARRIER*>(b));
}
static bool HostKtgl(int w) { return ktgl::StartWrapper(static_cast<ktgl::Wrapper>(w)); }
static bool HostVfxReadSample(void* out, int resetPeaks) {
    return out ? vfxstats::ReadSample(*static_cast<vfxstats::Sample*>(out), resetPeaks != 0) : false;
}

static BOOL CALLBACK BindOnce(PINIT_ONCE, PVOID, PVOID*) {
    HMODULE h = GetModuleHandleW(L"Nioh3Diagnostics.dll");
    if (!h) h = N3ModA("Nioh3Diagnostics");
    using GetFn = DiagnosticsApi* (*)();
    auto get = h ? (GetFn)GetProcAddress(h, "Nioh3Diagnostics_GetApi") : nullptr;
    DiagnosticsApi* api = get ? get() : nullptr;
    if (!api || api->version != N3_DIAGNOSTICS_VERSION || !api->BindHost) {
        g_state = 2;
        if (N3EngineFix_Log)
            N3EngineFix_Log("%s", api ? "DIAGNOSTICS: Nioh3Diagnostics.dll table version differs; profiling stays off"
                                      : "DIAGNOSTICS: Nioh3Diagnostics.dll is not loaded; profiling stays off");
        return TRUE;
    }
    DiagHost host{};
    host.version = N3_DIAG_HOST_VERSION;
    host.grvaKnown = gamerva::g_known ? 1 : 0;
    host.grvaResolve = gamerva::g_resolve;
    host.protect = &HostProtect;
    host.bkCumWaitsMs = &bkstats::CumWaitsMs;
    host.bkLastFrameWaitsMs = &bkstats::LastFrameWaitsMs;
    host.ldLoaderQueues = &loadstats::LoaderQueues;
    host.ldInflatesNow = &loadstats::InflatesNow;
    host.menuIsOpen = &menu::IsOpen;
    host.menuGamePauseReason = &menu::GamePauseReason;
    host.pjGetStats = &HostPjGet;
    host.psTracking = &psotool::Tracking;
    host.psPsoSetId = &psotool::PsoSetId;
    host.psDescribeSet = &psotool::DescribeSet;
    host.smConfigure = &scenemirror::Configure;
    host.smWanted = &scenemirror::Wanted;
    host.smOnSrv = &HostSmOnSrv;
    host.smSetSrvOriginal = &HostSmSetSrv;
    host.smSetSysVaTest = &scenemirror::SetSysVaTest;
    host.umStart = &HostUmStart;
    host.umWanted = &upmirror::Wanted;
    host.umOnHeap = &HostUmHeap;
    host.umOnHeapType = &upmirror::OnHeapType;
    host.umRedirectCbv = &HostUmCbv;
    host.umSetAuto = &HostUmAuto;
    host.umLogLine = &upmirror::LogLine;
    host.mlActive = &mlprobe::Active;
    host.mlCallerOf = &HostMlCaller;
    host.mlOnFrame = &mlprobe::OnFrame;
    host.mcStart = &HostMcStart;
    host.mcWanted = &mpcck::Wanted;
    host.mcOnRegion = &HostMcRegion;
    host.mcOnDispatch = &HostMcDispatch;
    host.mcOnBarrier = &HostMcBarrier;
    host.mcOnClose = &mpcck::OnClose;
    host.mcOnFrame = &mpcck::OnFrame;
    host.mcLogLine = &mpcck::LogLine;
    host.ktglStartWrapper = &HostKtgl;
    host.gpuoptOrig0 = gpuopt_orig0;
    host.gpuoptOrig1 = gpuopt_orig1;
    host.jtWaitCv = &jt_waitCv;
    host.jtWaitTid = &jt_waitTid;
    host.jtIatSleep = &jt_iatSleepSrw;
    host.jtIatWake = &jt_iatWake;
    host.jtIatWakeAll = &jt_iatWakeAll;
    host.vfxReadSample = &HostVfxReadSample;
    host.epPamAllCalls = &ep_pamAllCalls;
    api->BindHost(&host);
    g_api = api;
    g_state = 1;
    return TRUE;
}

static DiagnosticsApi* Ready() {
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    InitOnceExecuteOnce(&once, BindOnce, nullptr, nullptr);
    return g_state == 1 ? g_api : nullptr;
}

namespace ktgl {
namespace {
int g_started = kWrapNone;
}
bool StartWrapper(Wrapper w) {
    if (g_started > (int)w) return false;
    g_started = (int)w;
    return true;
}
}  // namespace ktgl

extern "C" bool RpForwards(const void* slotValue, const void* want) {
    auto* a = Ready();
    return a && a->rpForwards ? a->rpForwards(slotValue, want) : false;
}

namespace gp {
long GqHeads() {
    auto* a = Ready();
    return a && a->gqHeads ? *a->gqHeads : 0;
}
long MlpBarriers() {
    auto* a = Ready();
    return a && a->mlpBarriers ? *a->mlpBarriers : 0;
}
long FcCap() {
    auto* a = Ready();
    return a && a->fcCap ? *a->fcCap : 0;
}
long FcEcl() {
    auto* a = Ready();
    return a && a->fcEcl ? *a->fcEcl : 0;
}
void Start(const StartInfo& info) {
    auto* a = Ready();
    if (a && a->gpStart) a->gpStart(info);
}
bool WantsHooks() {
    auto* a = Ready();
    return a && a->gpWantsHooks ? a->gpWantsHooks() : false;
}
void EnableHooks(const gpuopt::HookCtx& h) {
    auto* a = Ready();
    if (a && a->gpEnableHooks) a->gpEnableHooks(h);
}
void OnListCall(void* list, int set, int slot, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
    auto* a = Ready();
    if (a && a->gpOnListCall) a->gpOnListCall(list, set, slot, a1, a2, a3);
}
void OnFrame() {
    auto* a = Ready();
    if (a && a->gpOnFrame) a->gpOnFrame();
}
void LogLine() {
    auto* a = Ready();
    if (a && a->gpLogLine) a->gpLogLine();
}
void SetExternalWindows(bool on) {
    auto* a = Ready();
    if (a && a->gpSetExternalWindows) a->gpSetExternalWindows(on);
}
void LogWindow(const char* tag) {
    auto* a = Ready();
    if (a && a->gpLogWindow) a->gpLogWindow(tag);
}
const char* StatusLine(char* buf, size_t n) {
    auto* a = Ready();
    if (a && a->gpStatusLine) return a->gpStatusLine(buf, n);
    if (buf && n) buf[0] = 0;
    return buf;
}
void OnListHead(void* list, int set) {
    auto* a = Ready();
    if (a && a->gpOnListHead) a->gpOnListHead(list, set);
}
void OnEcl(void* queue, unsigned n, void* const* lists, void* retAddr, bool gameCaller) {
    auto* a = Ready();
    if (a && a->gpOnEcl) a->gpOnEcl(queue, n, lists, retAddr, gameCaller);
}
void OnEclDone() {
    auto* a = Ready();
    if (a && a->gpOnEclDone) a->gpOnEclDone();
}
void OnBarrier(void* list, int set, unsigned n, const void* barriers, bool post, void* ra) {
    auto* a = Ready();
    if (a && a->gpOnBarrier) a->gpOnBarrier(list, set, n, barriers, post, ra);
}
void FcListCall(void* list, int set, int slot, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t* regs) {
    auto* a = Ready();
    if (a && a->gpFcListCall) a->gpFcListCall(list, set, slot, a1, a2, a3, regs);
}
}  // namespace gp

namespace dxgidiag {
void Start(const osd::StartupInfo& info) {
    auto* a = Ready();
    if (a && a->dxStart) a->dxStart(info);
}
bool Enabled() {
    auto* a = Ready();
    return a && a->dxEnabled ? a->dxEnabled() : false;
}
bool Passthrough() {
    auto* a = Ready();
    return a && a->dxPassthrough ? a->dxPassthrough() : false;
}
Call Begin(IDXGISwapChain* sc, Method method, UINT sync, UINT flags, uint32_t depth, const void* target,
           const void* caller, const DXGI_PRESENT_PARAMETERS* params) {
    auto* a = Ready();
    if (a && a->dxBegin) return a->dxBegin(sc, method, sync, flags, depth, target, caller, params);
    return {};
}
void Mark(Call& call, Stage stage, UINT sync, UINT flags) {
    auto* a = Ready();
    if (a && a->dxMark) a->dxMark(call, stage, sync, flags);
}
void Result(Call& call, HRESULT hr, IDXGISwapChain* sc) {
    auto* a = Ready();
    if (a && a->dxResult) a->dxResult(call, hr, sc);
}
void End(Call& call) {
    auto* a = Ready();
    if (a && a->dxEnd) a->dxEnd(call);
}
void Note(Method method, Stage stage, const void* object, const void* target, HRESULT hr, bool hasHr, uint64_t extra) {
    auto* a = Ready();
    if (a && a->dxNote) a->dxNote(method, stage, object, target, hr, hasHr, extra);
}
void QueueInfo(const void* chain, const void* queue, bool fallback) {
    auto* a = Ready();
    if (a && a->dxQueueInfo) a->dxQueueInfo(chain, queue, fallback);
}
}  // namespace dxgidiag

namespace hitchlog {
void Start(const StartInfo& info) {
    auto* a = Ready();
    if (a && a->hlStart) a->hlStart(info);
}
bool Enabled() {
    auto* a = Ready();
    return a && a->hlEnabled ? a->hlEnabled() : false;
}
void NoteWaitSlow(int stage, int64_t t0, int64_t t1) {
    auto* a = Ready();
    if (a && a->hlNoteWaitSlow) a->hlNoteWaitSlow(stage, t0, t1);
}
void OnGamePresent(int64_t now) {
    auto* a = Ready();
    if (a && a->hlOnGamePresent) a->hlOnGamePresent(now);
}
}  // namespace hitchlog

namespace memstats {
bool Start(const StartInfo& info) {
    auto* a = Ready();
    return a && a->msStart ? a->msStart(info) : false;
}
bool Enabled() {
    auto* a = Ready();
    return a && a->msEnabled ? a->msEnabled() : false;
}
void LogLine() {
    auto* a = Ready();
    if (a && a->msLogLine) a->msLogLine();
}
bool Vram(double* localUsed, double* localBudget, double* nonLocalUsed, double* nonLocalBudget) {
    auto* a = Ready();
    return a && a->msVram ? a->msVram(localUsed, localBudget, nonLocalUsed, nonLocalBudget) : false;
}
void Tick1s() {
    auto* a = Ready();
    if (a && a->msTick1s) a->msTick1s();
}
bool BootIat(uintptr_t base, const wchar_t* iniPath, void (*log)(const char*, ...)) {
    auto* a = Ready();
    if (!a || !a->msBootIat) return true;  // nothing to install; do not hold the boot loop
    return a->msBootIat(base, iniPath, log);
}
}  // namespace memstats

namespace perfsnap {
void Start(const StartInfo& info) {
    auto* a = Ready();
    if (a && a->psStart) a->psStart(info);
}
void OnGamePresent(int64_t now) {
    auto* a = Ready();
    if (a && a->psOnGamePresent) a->psOnGamePresent(now);
}
bool LastFrame(float& ms, int& ageMs) {
    auto* a = Ready();
    return a && a->psLastFrame ? a->psLastFrame(ms, ageMs) : false;
}
void NoteBackBuffer(unsigned w, unsigned h) {
    auto* a = Ready();
    if (a && a->psNoteBackBuffer) a->psNoteBackBuffer(w, h);
}
size_t Json(char* out, size_t cap, bool crashPath) {
    auto* a = Ready();
    return a && a->psJson ? a->psJson(out, cap, crashPath) : 0;
}
size_t Text(char* out, size_t cap, bool crashPath) {
    auto* a = Ready();
    return a && a->psText ? a->psText(out, cap, crashPath) : 0;
}
}  // namespace perfsnap

extern "C" void JtJobBegin(void* job, void* fn) {
    auto* a = Ready();
    if (a && a->jtJobBegin) a->jtJobBegin(job, fn);
}
extern "C" void JtJobEnd(void* job) {
    auto* a = Ready();
    if (a && a->jtJobEnd) a->jtJobEnd(job);
}
extern "C" void JtWaitBegin(void* cv, uint32_t ms) {
    auto* a = Ready();
    if (a && a->jtWaitBegin) a->jtWaitBegin(cv, ms);
}
extern "C" void JtWaitEnd(void* cv, uint32_t result) {
    auto* a = Ready();
    if (a && a->jtWaitEnd) a->jtWaitEnd(cv, result);
}
extern "C" void JtOnWake(void* cv, uint32_t kind) {
    auto* a = Ready();
    if (a && a->jtOnWake) a->jtOnWake(cv, kind);
}

namespace jt {
bool Prepare(const StartInfo& info, uint8_t* siteW, uint8_t* siteX, uint8_t* siteN1, uint8_t* siteN2) {
    auto* a = Ready();
    return a && a->jtPrepare ? a->jtPrepare(info, siteW, siteX, siteN1, siteN2) : false;
}
void Start() {
    auto* a = Ready();
    if (a && a->jtStart) a->jtStart();
}
}  // namespace jt

namespace sp {
void Start(const StartInfo& info) {
    auto* a = Ready();
    if (a && a->spStart) a->spStart(info);
}
void SetExternalWindows(bool on) {
    auto* a = Ready();
    if (a && a->spSetExternalWindows) a->spSetExternalWindows(on);
}
void BeginWindow() {
    auto* a = Ready();
    if (a && a->spBeginWindow) a->spBeginWindow();
}
void EndWindow(const char* tag) {
    auto* a = Ready();
    if (a && a->spEndWindow) a->spEndWindow(tag);
}
size_t MainTopText(char* out, size_t cap) {
    auto* a = Ready();
    return a && a->spMainTopText ? a->spMainTopText(out, cap) : 0;
}
}  // namespace sp

namespace fhlinger {
void Start(const StartInfo& info) {
    auto* a = Ready();
    if (a && a->flStart) a->flStart(info);
}
}  // namespace fhlinger

namespace fnprobe {
bool Start(const StartInfo& info) {
    auto* a = Ready();
    return a && a->fpStart ? a->fpStart(info) : false;
}
}  // namespace fnprobe

namespace livectl {
void Start(const StartInfo& info) {
    auto* a = Ready();
    if (a && a->lcStart) a->lcStart(info);
}
bool Enabled() {
    auto* a = Ready();
    return a && a->lcEnabled ? a->lcEnabled() : false;
}
void OnFrame() {
    auto* a = Ready();
    if (a && a->lcOnFrame) a->lcOnFrame();
}
}  // namespace livectl

namespace replayprof {
void Start(const StartInfo& info) {
    auto* a = Ready();
    if (a && a->rpStart) a->rpStart(info);
}
bool SetTuning(const char* key, const char* val, char* reply, size_t n) {
    auto* a = Ready();
    return a && a->rpSetTuning ? a->rpSetTuning(key, val, reply, n) : false;
}
}  // namespace replayprof

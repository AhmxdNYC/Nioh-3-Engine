// EngineFix side of Nioh3FramePacing.dll (TASK #196252).
// CPU pacing, frame overlap, and the 120 fps AI timers are gone from this ASI. These functions call the DLL.
// A missing DLL logs once and leaves pacing stock. Present, wait, and timer patches stay here.
// The VRR online-disarm body in dllmain is unchanged. pmode.asm stays on this link.
#include "../../shared/fp_abi.h"
#include "../../shared/gamerva.h"
#include "../../shared/pattern_skip.h"
#include "../../perf/frameoverlap.h"
#include "../../perf/timerres.h"
#include "../../perf/thrsched.h"
#include "../../perf/rnt.h"
#include "../../perf/pmode.h"
#include "../../fps120/aitimer120.h"
#include "../../fps120/fullrate120.h"
#include "../../fps120/groupthink120.h"
#include "ktgl_tokens.h"
#include <windows.h>
#include "../../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)

extern void (*N3EngineFix_Log)(const char* fmt, ...);

extern "C" {
extern volatile uint64_t pm_wSeq, pm_wDev, pm_sSeq, pm_sDev, pm_sRet;
extern volatile uint32_t pm_wVal, pm_sVal;
}

static FramePacingApi* g_api = nullptr;
static int g_state = 0;  // 0 unknown, 1 bound, 2 missing or wrong version

static int HostProtect(void* addr, size_t size, unsigned long prot, unsigned long* oldp) {
    return VirtualProtect(addr, size, prot, oldp) ? 1 : 0;
}
static bool HostKtgl(int w) { return ktgl::StartWrapper(static_cast<ktgl::Wrapper>(w)); }

static void Empty(char* buf, unsigned n) {
    if (buf && n) buf[0] = 0;
}

static BOOL CALLBACK BindOnce(PINIT_ONCE, PVOID, PVOID*) {
    HMODULE h = GetModuleHandleW(L"Nioh3FramePacing.dll");
    if (!h) h = N3ModA("Nioh3FramePacing");
    using GetFn = FramePacingApi* (*)();
    auto get = h ? (GetFn)GetProcAddress(h, "Nioh3FramePacing_GetApi") : nullptr;
    FramePacingApi* api = get ? get() : nullptr;
    if (!api || api->version != N3_FRAMEPACING_VERSION || !api->BindHost || !api->FoStart || !api->AtStart ||
        !api->FrStart || !api->GtStart || !api->TrStart || !api->TsStart || !api->RnStart || !api->PmStart ||
        !api->PmFilter) {
        g_state = 2;
        if (N3EngineFix_Log)
            N3EngineFix_Log("%s", api ? "FRAMEPACING: Nioh3FramePacing.dll table version differs; pacing stays stock"
                                      : "FRAMEPACING: Nioh3FramePacing.dll is not loaded; pacing stays stock");
        return TRUE;
    }
    FpHost host{};
    host.version = N3_FP_HOST_VERSION;
    host.grvaKnown = gamerva::g_known ? 1 : 0;
    host.grvaResolve = gamerva::g_resolve;
    host.protect = &HostProtect;
    host.ktglStartWrapper = &HostKtgl;
    host.pskipOff = &PSkip_Off;
    host.pmWSeq = &pm_wSeq;
    host.pmWDev = &pm_wDev;
    host.pmSSeq = &pm_sSeq;
    host.pmSDev = &pm_sDev;
    host.pmSRet = &pm_sRet;
    host.pmWVal = &pm_wVal;
    host.pmSVal = &pm_sVal;
    api->BindHost(&host);
    g_api = api;
    g_state = 1;
    return TRUE;
}

static FramePacingApi* Ready() {
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    InitOnceExecuteOnce(&once, BindOnce, nullptr, nullptr);
    return g_state == 1 ? g_api : nullptr;
}

namespace fp {
bool Bound() { return Ready() != nullptr; }
}

namespace frameoverlap {
void Start(const StartInfo& info) {
    auto* a = Ready();
    if (a && a->FoStart) a->FoStart(&info);
}
bool SetTuning(const char* key, const char* val, char* reply, size_t n) {
    auto* a = Ready();
    return a && a->FoSetTuning ? a->FoSetTuning(key, val, reply, n) : false;
}
void StatusLine(char* buf, unsigned n, unsigned secs) {
    auto* a = Ready();
    if (a && a->FoStatusLine) a->FoStatusLine(buf, n, secs);
    else Empty(buf, n);
}
}  // namespace frameoverlap

namespace aitimer120 {
void Start(const StartInfo& info) {
    auto* a = Ready();
    if (a && a->AtStart) a->AtStart(&info);
}
}  // namespace aitimer120

namespace fullrate120 {
void Start(const StartInfo& info) {
    auto* a = Ready();
    if (a && a->FrStart) a->FrStart(&info);
}
}  // namespace fullrate120

namespace groupthink120 {
void Start(const StartInfo& info) {
    auto* a = Ready();
    if (a && a->GtStart) a->GtStart(&info);
}
}  // namespace groupthink120

namespace timerres {
void Start(const StartInfo& info) {
    auto* a = Ready();
    if (a && a->TrStart) a->TrStart(&info);
}
volatile uint32_t* Switch() {
    auto* a = Ready();
    return a && a->TrSwitch ? a->TrSwitch() : nullptr;
}
void Sync() {
    auto* a = Ready();
    if (a && a->TrSync) a->TrSync();
}
void StatusLine(char* buf, unsigned n, unsigned secs) {
    auto* a = Ready();
    if (a && a->TrStatusLine) a->TrStatusLine(buf, n, secs);
    else Empty(buf, n);
}
}  // namespace timerres

namespace thrsched {
void Start(const StartInfo& info) {
    auto* a = Ready();
    if (a && a->TsStart) a->TsStart(&info);
}
volatile uint32_t* RtpSwitch() {
    auto* a = Ready();
    return a && a->TsRtpSwitch ? a->TsRtpSwitch() : nullptr;
}
void RtpStatusLine(char* buf, unsigned n) {
    auto* a = Ready();
    if (a && a->TsRtpStatusLine) a->TsRtpStatusLine(buf, n);
    else Empty(buf, n);
}
void FlpStatusLine(char* buf, unsigned n) {
    auto* a = Ready();
    if (a && a->TsFlpStatusLine) a->TsFlpStatusLine(buf, n);
    else Empty(buf, n);
}
}  // namespace thrsched

namespace rnt {
void Start(const StartInfo& info) {
    auto* a = Ready();
    if (a && a->RnStart) a->RnStart(&info);
}
}  // namespace rnt

namespace pmode {
void Start(const StartInfo& si) {
    auto* a = Ready();
    if (a && a->PmStart) a->PmStart(&si);
}
void SetWriterProbes(bool installed) {
    auto* a = Ready();
    if (a && a->PmSetWriterProbes) a->PmSetWriterProbes(installed ? 1 : 0);
}
bool WantsPresentHook() {
    auto* a = Ready();
    return a && a->PmWantsPresentHook && a->PmWantsPresentHook();
}
bool Filter(IDXGISwapChain* sc, unsigned& sync, unsigned& flags, const void* caller, int role) {
    auto* a = Ready();
    if (!a || !a->PmFilter) return false;
    return a->PmFilter(sc, &sync, &flags, caller, role);
}
void Refused(IDXGISwapChain* sc, long hr) {
    auto* a = Ready();
    if (a && a->PmRefused) a->PmRefused(sc, hr);
}
}  // namespace pmode

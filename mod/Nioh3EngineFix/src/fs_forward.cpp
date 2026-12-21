// EngineFix side of Nioh3FpsShaders.dll (TASK #196308).
// Shader-file swap, PSO shader swap, and VRS per-PSO capture are gone from this ASI.
// These functions call the DLL. A missing DLL logs once and leaves shaders stock.
// Command-list hooks stay here. Ini keys are not rewritten.
#include "../../shared/fs_abi.h"
#include "../../shared/gamerva.h"
#include "../../shared/pattern_skip.h"
#include "../../perf/shaderfile.h"
#include "../../perf/psoswap.h"
#include <windows.h>
#include "../../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)

extern void (*N3EngineFix_Log)(const char* fmt, ...);
namespace gpuopt { void SetLookBind(bool on); }

static FpsShadersApi* g_api = nullptr;
static int g_state = 0;   // 0 unknown, 1 present, 2 missing or wrong version
static int g_bound = 0;
static int g_logged = 0;
static int g_badVersion = 0;

static int HostProtect(void* addr, size_t size, unsigned long prot, unsigned long* oldp) {
    return VirtualProtect(addr, size, prot, oldp) ? 1 : 0;
}

static void HostSetLookBind(int on) { gpuopt::SetLookBind(on != 0); }

static void LogMissing() {
    if (g_logged) return;
    g_logged = 1;
    if (N3EngineFix_Log)
        N3EngineFix_Log("%s", g_badVersion ? "FPSSHADERS: Nioh3FpsShaders.dll table version differs; shaders stay stock"
                                           : "FPSSHADERS: Nioh3FpsShaders.dll is not loaded; shaders stay stock");
}

static FpsShadersApi* FindApi(bool* version) {
    *version = false;
    HMODULE h = GetModuleHandleW(L"Nioh3FpsShaders.dll");
    if (!h) h = N3ModA("Nioh3FpsShaders");
    using GetFn = FpsShadersApi* (*)();
    auto get = h ? (GetFn)GetProcAddress(h, "Nioh3FpsShaders_GetApi") : nullptr;
    FpsShadersApi* api = get ? get() : nullptr;
    if (!api || api->version != N3_FPSSHADERS_VERSION || !api->BindHost || !api->SfRun || !api->SfCount || !api->SfLine ||
        !api->PsStart || !api->PsInstallNow || !api->PsGetState || !api->PsStateName || !api->PsGetStats ||
        !api->PsStatusLine || !api->PsTracking || !api->PsPsoSetId || !api->PsDescribeSet || !api->PsHotEnabled ||
        !api->PsHotSetCount || !api->PsHotSet || !api->PsHotGet || !api->PsHotMap || !api->PsHotStatus ||
        !api->PsLookArmed || !api->PsLookNeedsBindHook || !api->PsLookApply || !api->PsLookStatus) {
        *version = api != nullptr;
        return nullptr;
    }
    return api;
}

static void EnsureFound() {
    if (g_state) return;
    bool version = false;
    FpsShadersApi* api = FindApi(&version);
    if (!api) {
        g_badVersion = version ? 1 : 0;
        g_state = 2;
        return;
    }
    g_api = api;
    g_state = 1;
}

static FpsShadersApi* Ready() {
    EnsureFound();
    if (g_state != 1) return nullptr;
    if (g_bound) return g_api;
    static FsHost host{};
    host.version = N3_FS_HOST_VERSION;
    host.grvaKnown = gamerva::g_known ? 1 : 0;
    host.grvaResolve = gamerva::g_resolve;
    host.protect = &HostProtect;
    host.pskipOff = &PSkip_Off;
    host.setLookBind = &HostSetLookBind;
    g_api->BindHost(&host);
    g_bound = 1;
    return g_api;
}

namespace fs {
// Present and the right table. Does not bind, so gamerva::Init can still run first.
bool Loaded() {
    EnsureFound();
    if (g_state == 1) return true;
    LogMissing();
    return false;
}
}  // namespace fs

namespace shaderfile {
void RunAtStartup(void* module) {
    EnsureFound();
    if (g_state == 1 && g_api->SfRun) g_api->SfRun(module);
}

const std::vector<Outcome>& Results() {
    static std::vector<Outcome> lines;
    lines.clear();
    EnsureFound();
    if (g_state != 1 || !g_api->SfCount || !g_api->SfLine) return lines;
    int n = g_api->SfCount();
    if (n < 0) n = 0;
    if (n > 64) n = 64;
    for (int i = 0; i < n; ++i) {
        char buf[1024];
        int act = (int)Act::Info;
        g_api->SfLine(i, &act, buf, (int)sizeof buf);
        lines.push_back(Outcome{static_cast<Act>(act), buf});
    }
    return lines;
}
}  // namespace shaderfile

namespace psoswap {
void Start(const StartInfo& info) {
    auto* a = Ready();
    if (a && a->PsStart) a->PsStart(&info);
}
bool InstallNow() {
    auto* a = Ready();
    return a && a->PsInstallNow && a->PsInstallNow();
}
State GetState() {
    auto* a = Ready();
    if (!a || !a->PsGetState) return State::Off;
    return static_cast<State>(a->PsGetState());
}
const char* StateName(State s) {
    auto* a = Ready();
    if (!a || !a->PsStateName) return "off";
    const char* n = a->PsStateName((int)s);
    return n ? n : "off";
}
void GetStats(Stats& out) {
    auto* a = Ready();
    if (a && a->PsGetStats) a->PsGetStats(&out);
    else out = Stats{};
}
const char* StatusLine(char* buf, size_t n) {
    auto* a = Ready();
    if (!a || !a->PsStatusLine || !buf || !n) {
        if (buf && n) buf[0] = 0;
        return buf;
    }
    const char* r = a->PsStatusLine(buf, n);
    return r ? r : buf;
}
bool Tracking() {
    auto* a = Ready();
    return a && a->PsTracking && a->PsTracking();
}
uint32_t PsoSetId(const void* pso) {
    auto* a = Ready();
    return a && a->PsPsoSetId ? a->PsPsoSetId(pso) : 0;
}
int DescribeSet(uint32_t id, char* buf, size_t n) {
    auto* a = Ready();
    return a && a->PsDescribeSet ? a->PsDescribeSet(id, buf, n) : 0;
}
bool HotEnabled() {
    auto* a = Ready();
    return a && a->PsHotEnabled && a->PsHotEnabled();
}
int HotSetCount() {
    auto* a = Ready();
    return a && a->PsHotSetCount ? a->PsHotSetCount() : 0;
}
bool HotSet(const char* name, int on, char* reply, size_t n) {
    auto* a = Ready();
    return a && a->PsHotSet && a->PsHotSet(name, on, reply, n);
}
int HotGet(const char* name) {
    auto* a = Ready();
    return a && a->PsHotGet ? a->PsHotGet(name) : -1;
}
uintptr_t HotMap(uintptr_t pso) {
    auto* a = Ready();
    if (!a || !a->PsHotMap) return pso;
    return a->PsHotMap(pso);
}
const char* HotStatus(char* buf, size_t n) {
    auto* a = Ready();
    if (!a || !a->PsHotStatus || !buf || !n) {
        if (buf && n) buf[0] = 0;
        return buf;
    }
    const char* r = a->PsHotStatus(buf, n);
    return r ? r : buf;
}
bool LookArmed() {
    auto* a = Ready();
    return a && a->PsLookArmed && a->PsLookArmed();
}
bool LookNeedsBindHook() {
    auto* a = Ready();
    return a && a->PsLookNeedsBindHook && a->PsLookNeedsBindHook();
}
void LookApply(int filter, int saturation, int contrast, int brightness, int warmth, int sharpen) {
    auto* a = Ready();
    if (a && a->PsLookApply) a->PsLookApply(filter, saturation, contrast, brightness, warmth, sharpen);
}
// Particle visibility / size: optional plain exports of the shader DLL (an older DLL = not armed)
static HMODULE FsModule() {
    HMODULE h = GetModuleHandleW(L"Nioh3FpsShaders.dll");
    return h ? h : N3ModA("Nioh3FpsShaders");
}
bool PtclArmed() {
    using Fn = int (*)();
    HMODULE h = FsModule();
    auto f = h ? (Fn)GetProcAddress(h, "Nioh3FpsShaders_PtclArmed") : nullptr;
    return f && f();
}
const char* PtclStatus(char* buf, size_t n) {
    using Fn = const char* (*)(char*, size_t);
    if (!buf || !n) return buf;
    buf[0] = 0;
    HMODULE h = FsModule();
    auto f = h ? (Fn)GetProcAddress(h, "Nioh3FpsShaders_PtclStatus") : nullptr;
    const char* r = f ? f(buf, n) : nullptr;
    return r ? r : buf;
}
const char* LookStatus(char* buf, size_t n) {
    auto* a = Ready();
    if (!a || !a->PsLookStatus || !buf || !n) {
        if (buf && n) buf[0] = 0;
        return buf;
    }
    const char* r = a->PsLookStatus(buf, n);
    return r ? r : buf;
}
}  // namespace psoswap

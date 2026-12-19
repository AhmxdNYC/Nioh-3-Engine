// Nioh3FpsShaders.dll (TASK #196308). Shader-file swap, PSO shader swap, and VRS per-PSO capture live here.
// EngineFix keeps the command-list hooks. A missing export is not this file's problem:
// EngineFix logs once and leaves shaders stock.
#include "../shared/fs_abi.h"
#include "../shared/gamerva.h"
#include "../shared/gamerva_sites.h"
#include "../perf/shaderfile.h"
#include "../perf/psoswap.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

static FsHost g_hostStore{};

BOOL FsHostProtect(LPVOID addr, SIZE_T size, DWORD newProt, PDWORD oldProt) {
    if (!g_hostStore.protect || !oldProt) return FALSE;
    return g_hostStore.protect(addr, size, newProt, oldProt) ? TRUE : FALSE;
}

int FsHostPSkipOff(const char* mod, const char* feature, const char* iniName) {
    if (!g_hostStore.pskipOff) return 0;
    return g_hostStore.pskipOff(mod, feature, iniName);
}

void FsHostSetLookBind(int on) {
    if (g_hostStore.setLookBind) g_hostStore.setLookBind(on);
}

static void BindHost(const FsHost* h) {
    if (!h || h->version != N3_FS_HOST_VERSION || !h->protect || !h->pskipOff || !h->setLookBind) return;
    // Copy. The caller's FsHost can be a local. Hooks run after BindHost returns.
    g_hostStore = *h;
    gamerva::g_known = h->grvaKnown != 0;
    gamerva::g_resolve = h->grvaResolve;
    gamerva::g_sitesMissing = &gamerva::SitesMissingHosted;  // #anybuild: SitesOk checks the feature's own addresses here too
    gamerva::g_isDlc2 = false;
    gamerva::g_playerSlot0Off = 0xCDu * 0x18u;
    if (!gamerva::g_known) {
        const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        if (base) {
            const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
            if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
                const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
                if (nt->Signature == IMAGE_NT_SIGNATURE && nt->FileHeader.TimeDateStamp >= 0x6B1FC343u) {
                    gamerva::g_isDlc2 = true;
                    gamerva::g_playerSlot0Off = 0x1360u;
                }
            }
        }
    }
}

static void SfRun(void* asiModule) { shaderfile::RunAtStartup(asiModule); }

static int SfCount() { return (int)shaderfile::Results().size(); }

static int SfLine(int i, int* act, char* buf, int n) {
    const auto& v = shaderfile::Results();
    if (i < 0 || (size_t)i >= v.size() || !buf || n <= 0) return 0;
    if (act) *act = (int)v[i].act;
    return _snprintf_s(buf, (size_t)n, _TRUNCATE, "%s", v[i].line.c_str());
}

static void PsStart(const void* info) {
    if (info) psoswap::Start(*static_cast<const psoswap::StartInfo*>(info));
}
static int PsInstallNow() { return psoswap::InstallNow() ? 1 : 0; }
static int PsGetState() { return (int)psoswap::GetState(); }
static const char* PsStateName(int state) { return psoswap::StateName(static_cast<psoswap::State>(state)); }
static void PsGetStats(void* stats) {
    if (stats) psoswap::GetStats(*static_cast<psoswap::Stats*>(stats));
}
static const char* PsStatusLine(char* buf, size_t n) { return psoswap::StatusLine(buf, n); }
static int PsTracking() { return psoswap::Tracking() ? 1 : 0; }
static unsigned PsPsoSetId(const void* pso) { return psoswap::PsoSetId(pso); }
static int PsDescribeSet(unsigned id, char* buf, size_t n) { return psoswap::DescribeSet(id, buf, n); }
static int PsHotEnabled() { return psoswap::HotEnabled() ? 1 : 0; }
static int PsHotSetCount() { return psoswap::HotSetCount(); }
static int PsHotSet(const char* name, int on, char* reply, size_t n) {
    return psoswap::HotSet(name, on, reply, n) ? 1 : 0;
}
static int PsHotGet(const char* name) { return psoswap::HotGet(name); }
static uintptr_t PsHotMap(uintptr_t pso) { return psoswap::HotMap(pso); }
static const char* PsHotStatus(char* buf, size_t n) { return psoswap::HotStatus(buf, n); }
static int PsLookArmed() { return psoswap::LookArmed() ? 1 : 0; }
static int PsLookNeedsBindHook() { return psoswap::LookNeedsBindHook() ? 1 : 0; }
static void PsLookApply(int filter, int saturation, int contrast, int brightness, int warmth, int sharpen) {
    psoswap::LookApply(filter, saturation, contrast, brightness, warmth, sharpen);
}
static const char* PsLookStatus(char* buf, size_t n) { return psoswap::LookStatus(buf, n); }

static FpsShadersApi g_api;

extern "C" __declspec(dllexport) FpsShadersApi* Nioh3FpsShaders_GetApi(void) {
    g_api.version = N3_FPSSHADERS_VERSION;
    g_api.BindHost = BindHost;
    g_api.SfRun = SfRun;
    g_api.SfCount = SfCount;
    g_api.SfLine = SfLine;
    g_api.PsStart = PsStart;
    g_api.PsInstallNow = PsInstallNow;
    g_api.PsGetState = PsGetState;
    g_api.PsStateName = PsStateName;
    g_api.PsGetStats = PsGetStats;
    g_api.PsStatusLine = PsStatusLine;
    g_api.PsTracking = PsTracking;
    g_api.PsPsoSetId = PsPsoSetId;
    g_api.PsDescribeSet = PsDescribeSet;
    g_api.PsHotEnabled = PsHotEnabled;
    g_api.PsHotSetCount = PsHotSetCount;
    g_api.PsHotSet = PsHotSet;
    g_api.PsHotGet = PsHotGet;
    g_api.PsHotMap = PsHotMap;
    g_api.PsHotStatus = PsHotStatus;
    g_api.PsLookArmed = PsLookArmed;
    g_api.PsLookNeedsBindHook = PsLookNeedsBindHook;
    g_api.PsLookApply = PsLookApply;
    g_api.PsLookStatus = PsLookStatus;
    return &g_api;
}

// Particle visibility / size (psoswap_ptcl.inc): plain exports, so the FpsShadersApi table (and its version) is unchanged
extern "C" __declspec(dllexport) int Nioh3FpsShaders_PtclArmed(void) { return psoswap::PtclArmed() ? 1 : 0; }
extern "C" __declspec(dllexport) const char* Nioh3FpsShaders_PtclStatus(char* buf, size_t n) { return psoswap::PtclStatus(buf, n); }

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    (void)api;
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}

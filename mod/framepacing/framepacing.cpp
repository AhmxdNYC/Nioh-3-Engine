// Nioh3FramePacing.dll (TASK #196252). CPU pacing, frame overlap, and the 120 fps AI timers live here.
// Present, wait, and timer patches stay in EngineFix, including the VRR online disarm and pmode.asm.
// A missing export is not this file's problem: EngineFix logs once and leaves pacing stock.
#include "../shared/fp_abi.h"
#include "../shared/gamerva.h"
#include "../shared/gamerva_sites.h"
#include "fp_state.h"
#include "../Nioh3EngineFix/src/ktgl_tokens.h"
#include "../perf/frameoverlap.h"
#include "../perf/timerres.h"
#include "../perf/thrsched.h"
#include "../perf/rnt.h"
#include "../perf/pmode.h"
#include "../fps120/aitimer120.h"
#include "../fps120/fullrate120.h"
#include "../fps120/groupthink120.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

BOOL FpHostProtect(LPVOID addr, SIZE_T size, DWORD newProt, PDWORD oldProt) {
    if (!g_fpHost.protect || !oldProt) return FALSE;
    return g_fpHost.protect(addr, size, newProt, oldProt) ? TRUE : FALSE;
}

int FpHostPSkipOff(const char* mod, const char* feature, const char* iniName) {
    if (!g_fpHost.pskipOff) return 0;
    return g_fpHost.pskipOff(mod, feature, iniName);
}

namespace ktgl {
bool StartWrapper(Wrapper w) {
    return g_fpHost.ktglStartWrapper ? g_fpHost.ktglStartWrapper((int)w) : false;
}
}  // namespace ktgl

static void BindHost(const FpHost* h) {
    if (!h || h->version != N3_FP_HOST_VERSION || !h->protect || !h->pmWSeq || !h->pmSSeq) return;
    // Copy. The caller's FpHost can be a local. Hooks run after BindHost returns.
    g_fpHost = *h;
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

static void FoStart(const void* info) {
    if (info) frameoverlap::Start(*static_cast<const frameoverlap::StartInfo*>(info));
}
static bool FoSetTuning(const char* key, const char* val, char* reply, size_t n) {
    return frameoverlap::SetTuning(key, val, reply, n);
}
static void FoStatusLine(char* buf, unsigned n, unsigned secs) { frameoverlap::StatusLine(buf, n, secs); }
static void AtStart(const void* info) {
    if (info) aitimer120::Start(*static_cast<const aitimer120::StartInfo*>(info));
}
static void FrStart(const void* info) {
    if (info) fullrate120::Start(*static_cast<const fullrate120::StartInfo*>(info));
}
static void GtStart(const void* info) {
    if (info) groupthink120::Start(*static_cast<const groupthink120::StartInfo*>(info));
}
static void TrStart(const void* info) {
    if (info) timerres::Start(*static_cast<const timerres::StartInfo*>(info));
}
static volatile uint32_t* TrSwitch() { return timerres::Switch(); }
static void TrSync() { timerres::Sync(); }
static void TrStatusLine(char* buf, unsigned n, unsigned secs) { timerres::StatusLine(buf, n, secs); }
static void TsStart(const void* info) {
    if (info) thrsched::Start(*static_cast<const thrsched::StartInfo*>(info));
}
static volatile uint32_t* TsRtpSwitch() { return thrsched::RtpSwitch(); }
static void TsRtpStatusLine(char* buf, unsigned n) { thrsched::RtpStatusLine(buf, n); }
static void TsFlpStatusLine(char* buf, unsigned n) { thrsched::FlpStatusLine(buf, n); }
static void RnStart(const void* info) {
    if (info) rnt::Start(*static_cast<const rnt::StartInfo*>(info));
}
static void PmStart(const void* info) {
    if (info) pmode::Start(*static_cast<const pmode::StartInfo*>(info));
}
static void PmSetWriterProbes(int installed) { pmode::SetWriterProbes(installed != 0); }
static int PmWantsPresentHook() { return pmode::WantsPresentHook() ? 1 : 0; }
static bool PmFilter(void* sc, unsigned* sync, unsigned* flags, const void* caller, int role) {
    if (!sc || !sync || !flags) return false;
    return pmode::Filter(static_cast<IDXGISwapChain*>(sc), *sync, *flags, caller, role);
}
static void PmRefused(void* sc, long hr) {
    if (sc) pmode::Refused(static_cast<IDXGISwapChain*>(sc), hr);
}

static FramePacingApi g_api;

extern "C" __declspec(dllexport) FramePacingApi* Nioh3FramePacing_GetApi(void) {
    g_api.version = N3_FRAMEPACING_VERSION;
    g_api.BindHost = BindHost;
    g_api.FoStart = FoStart;
    g_api.FoSetTuning = FoSetTuning;
    g_api.FoStatusLine = FoStatusLine;
    g_api.AtStart = AtStart;
    g_api.FrStart = FrStart;
    g_api.GtStart = GtStart;
    g_api.TrStart = TrStart;
    g_api.TrSwitch = TrSwitch;
    g_api.TrSync = TrSync;
    g_api.TrStatusLine = TrStatusLine;
    g_api.TsStart = TsStart;
    g_api.TsRtpSwitch = TsRtpSwitch;
    g_api.TsRtpStatusLine = TsRtpStatusLine;
    g_api.TsFlpStatusLine = TsFlpStatusLine;
    g_api.RnStart = RnStart;
    g_api.PmStart = PmStart;
    g_api.PmSetWriterProbes = PmSetWriterProbes;
    g_api.PmWantsPresentHook = PmWantsPresentHook;
    g_api.PmFilter = PmFilter;
    g_api.PmRefused = PmRefused;
    return &g_api;
}

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    (void)api;
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}

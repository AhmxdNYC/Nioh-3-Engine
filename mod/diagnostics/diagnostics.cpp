// Nioh3Diagnostics.dll (TASK #196197). Profilers, perf logs and timing probes live here.
// EngineFix keeps the hooks and passes DiagHost. This file does not patch game code.
#define N3_DIAGNOSTICS_INTERNAL 1
#include "../shared/diag_abi.h"
#include "../shared/gamerva.h"
#include "../shared/gamerva_sites.h"
#include "dg_state.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

extern "C" bool RpForwards(const void* slotValue, const void* want);
extern "C" {
void JtJobBegin(void* job, void* fn);
void JtJobEnd(void* job);
void JtWaitBegin(void* cv, uint32_t ms);
void JtWaitEnd(void* cv, uint32_t result);
void JtOnWake(void* cv, uint32_t kind);
}

static DiagnosticsApi g_api;

static void BindHost(const DiagHost* h) {
    if (!h || h->version != N3_DIAG_HOST_VERSION) return;
    g_diagHost = *h;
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

extern "C" __declspec(dllexport) DiagnosticsApi* Nioh3Diagnostics_GetApi(void) {
    g_api.version = N3_DIAGNOSTICS_VERSION;
    g_api.BindHost = BindHost;
    g_api.gqHeads = &gp::g_gqHeads;
    g_api.mlpBarriers = &gp::g_mlpBarriers;
    g_api.fcCap = &gp::g_fcCap;
    g_api.fcEcl = &gp::g_fcEcl;
    g_api.rpForwards = &RpForwards;

    g_api.dxStart = &dxgidiag::Start;
    g_api.dxEnabled = &dxgidiag::Enabled;
    g_api.dxPassthrough = &dxgidiag::Passthrough;
    g_api.dxBegin = &dxgidiag::Begin;
    g_api.dxMark = &dxgidiag::Mark;
    g_api.dxResult = &dxgidiag::Result;
    g_api.dxEnd = &dxgidiag::End;
    g_api.dxNote = &dxgidiag::Note;
    g_api.dxQueueInfo = &dxgidiag::QueueInfo;

    g_api.hlStart = &hitchlog::Start;
    g_api.hlEnabled = &hitchlog::Enabled;
    g_api.hlNoteWaitSlow = &hitchlog::NoteWaitSlow;
    g_api.hlOnGamePresent = &hitchlog::OnGamePresent;

    g_api.msStart = &memstats::Start;
    g_api.msEnabled = &memstats::Enabled;
    g_api.msLogLine = &memstats::LogLine;
    g_api.msVram = &memstats::Vram;
    g_api.msTick1s = &memstats::Tick1s;
    g_api.msBootIat = &memstats::BootIat;

    g_api.psStart = &perfsnap::Start;
    g_api.psOnGamePresent = &perfsnap::OnGamePresent;
    g_api.psLastFrame = &perfsnap::LastFrame;
    g_api.psNoteBackBuffer = &perfsnap::NoteBackBuffer;
    g_api.psJson = &perfsnap::Json;
    g_api.psText = &perfsnap::Text;

    g_api.gpStart = &gp::Start;
    g_api.gpWantsHooks = &gp::WantsHooks;
    g_api.gpEnableHooks = &gp::EnableHooks;
    g_api.gpOnListCall = &gp::OnListCall;
    g_api.gpOnFrame = &gp::OnFrame;
    g_api.gpLogLine = &gp::LogLine;
    g_api.gpSetExternalWindows = &gp::SetExternalWindows;
    g_api.gpLogWindow = &gp::LogWindow;
    g_api.gpStatusLine = &gp::StatusLine;
    g_api.gpOnListHead = &gp::OnListHead;
    g_api.gpOnEcl = &gp::OnEcl;
    g_api.gpOnEclDone = &gp::OnEclDone;
    g_api.gpOnBarrier = &gp::OnBarrier;
    g_api.gpFcListCall = &gp::FcListCall;

    g_api.jtPrepare = &jt::Prepare;
    g_api.jtStart = &jt::Start;
    g_api.jtJobBegin = &JtJobBegin;
    g_api.jtJobEnd = &JtJobEnd;
    g_api.jtWaitBegin = &JtWaitBegin;
    g_api.jtWaitEnd = &JtWaitEnd;
    g_api.jtOnWake = &JtOnWake;

    g_api.spStart = &sp::Start;
    g_api.spSetExternalWindows = &sp::SetExternalWindows;
    g_api.spBeginWindow = &sp::BeginWindow;
    g_api.spEndWindow = &sp::EndWindow;
    g_api.spMainTopText = &sp::MainTopText;

    g_api.flStart = &fhlinger::Start;
    g_api.fpStart = &fnprobe::Start;

    g_api.lcStart = &livectl::Start;
    g_api.lcEnabled = &livectl::Enabled;
    g_api.lcOnFrame = &livectl::OnFrame;

    g_api.rpStart = &replayprof::Start;
    g_api.rpSetTuning = &replayprof::SetTuning;
    return &g_api;
}

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    (void)api;
    return 7;
}

BOOL DgHostProtect(LPVOID addr, SIZE_T size, DWORD newProt, PDWORD oldProt) {
    if (!g_diagHost.protect) return FALSE;
    return g_diagHost.protect(addr, size, newProt, oldProt) ? TRUE : FALSE;
}

void** DgGpuoptOrig0() { return g_diagHost.gpuoptOrig0; }
void** DgGpuoptOrig1() { return g_diagHost.gpuoptOrig1; }

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}

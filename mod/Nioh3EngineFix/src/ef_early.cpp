// ef_early.cpp - see ef_early.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "ef_early.h"
#include "ef_context.h"
#include "platform.h"
#include "../../perf/diag_site.h"
#include "../../perf/gimerge.h"
#include "../../perf/pso_client.h"
#include "../../perf/psojournal.h"

namespace efearly {
namespace {

using efrt::Log;
using efstart::Ctx;

// 2.0.28: what EngineFix needs from PSO creation (tracking, VRS per-PSO metadata, PJ's device, particle twins) it registers
// with the Pso tool (pso_client.h); early, before the engine creates its device. ShaderSwap / ShaderHot are FpsShaders'.
void StartPso(const Ctx& c) {
    psotool::StartInfo pi;
    pi.log = &Log;
    pi.iniPath = c.iniPath;
    // 1.7.31 PJ (psojournal.h, [Patches] PJ = 1 shipped, 0 = off even with PJH = 1): PSO journal + title-screen prewarm;
    // the Pso tool reports the device
    pj::StartInfo ji;
    ji.log = &Log;
    ji.iniPath = c.iniPath;
    ji.base = reinterpret_cast<uintptr_t>(c.base);
    ji.knownBuild = c.known;
    ji.wine = platform::IsWine();
    ji.shaderSwap = psotool::ShaderSwapOn();
    pj::Start(ji);
    pi.onDevice = &pj::OnDevice;
    pi.pjWanted = pj::Wanted(c.iniPath, platform::IsWine());
    pi.wine = platform::IsWine();
    psotool::Start(pi);
    // 1.7.29 GI gather light-group probe / merge (gimerge.cpp; [Debug] GIProbe = 0, [Patches] GIMerge = 0): does nothing
    // with both keys 0
    gimerge::StartInfo gm;
    gm.log = &Log;
    gm.iniPath = c.iniPath;
    gm.wine = c.wine;
    gimerge::Start(gm);
}

}  // namespace

void Start(const Ctx& c) {
    // PL asks whether a profiler reads the PSO map. The loader thread binds the Probe tool in Nioh3Mod_Init, which this thread may be
    // ahead of; Diagnostics loads before Engine Fix, so its answer is there already.
    diag::Bind(efctx::Core());
    StartPso(c);
}

}  // namespace efearly

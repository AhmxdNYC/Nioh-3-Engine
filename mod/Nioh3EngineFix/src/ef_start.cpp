// ef_start.cpp - see ef_start.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "ef_start.h"
#include "ef_runtime.h"
#include "diag_feed.h"
#include "ef_present.h"
#include "iatshim.h"
#include "../../shared/ef/row_host.h"
#include "patch_defaults.h"
#include "../../loading/loadonly.h"
#include "../../perf/kicklimit.h"
#include "../../perf/diag_site.h"
#include "../../perf/vfxlatch.h"
#include "../../perf/asyncslots.h"
#include "../../perf/cbvupload.h"
#include "../../perf/drawprep.h"
#include "../../perf/fgstamp.h"
#include "../../perf/gimerge.h"
#include "../../perf/gpuopt.h"
#include "../../perf/meshflags.h"
#include "../../perf/gridfast.h"
#include "../../perf/psojournal.h"
#include "../../perf/psomemo.h"
#include "../../perf/samelook.h"
#include "../../perf/scenemirror.h"
#include "../../perf/skipfx.h"
#include "../../perf/tilestats.h"
#include "../../perf/uimirror.h"
#include "../../shared/ef/presentwaits.h"

namespace efstart {
namespace {

using efrt::Log;

// sw = the module's live switch, null = not installed
void Row(efrows::RowHost& h, int row, bool ini, volatile uint32_t* sw) {
    h.exp[row].ini = ini ? 1 : 0;
    h.exp[row].applied = sw != nullptr;
    h.exp[row].enable = sw;
}

// ---- MenuRows --------------------------------------------------------------------------------------------------

// 1.7.32 DQ main-loop retry quantum / P1E7 texture-loop prefetch (drawprep.cpp, [Patches] DQ = P1E7 = 0).
// After the DS group: DS checks the loop bytes DQ overwrites as its dependency.
void StartDrawprep(const Ctx& c, efrows::RowHost*) { drawprep::Start(Info<drawprep::StartInfo>(c)); }

// C419 (meshflags.cpp, [Patches] C419 = 0): after the MA group, whose plain-load bytes it accepts inside 419A8
void StartMeshflags(const Ctx& c, efrows::RowHost*) {
    meshflags::StartInfo mi;
    mi.log = &Log;
    mi.iniPath = c.iniPath;
    mi.base = reinterpret_cast<uintptr_t>(c.base);
    meshflags::Start(mi);
}

// 1.7.39: live menu rows for the drawprep switches (same in-launch A/B as the other experimental rows)
void DrawprepRows(const Ctx& c, efrows::RowHost* h) {
    const struct { int e; const wchar_t* key; volatile uint32_t* sw; } rows[] = {
        {efrows::kExpDQ, L"DQ", drawprep::DqSwitch()}, {efrows::kExpP1E7, L"P1E7", drawprep::P1e7Switch()},
        {efrows::kExpW1B, L"W1B", drawprep::W1bSwitch()}, {efrows::kExpRPA, L"RPA", drawprep::RpaSwitch()}};  // 1.7.42
    for (const auto& r : rows) Row(*h, r.e, patchdef::PatchIniInt(r.key, 0, c.iniPath) != 0, r.sw);
}

// 1.7.44 AS (asyncslots.cpp, [Patches] AS): live producer switch for the async slots added at boot
void StartAsyncslots(const Ctx& c, efrows::RowHost* h) {
    asyncslots::StartInfo ai;
    ai.log = &Log;
    ai.base = reinterpret_cast<uintptr_t>(c.base);
    ai.knownBuild = c.known;
    ai.boot = c.asBoot;
    asyncslots::Start(ai);
    Row(*h, efrows::kExpAS, c.asBoot->mode != 0, asyncslots::Switch());
}

// PJH (psojournal.h, [Patches] PJH = 1): live switch of the PSO hand-over (pj::Start ran with psotool::Start)
void PjhRow(const Ctx& c, efrows::RowHost* h) { Row(*h, efrows::kExpPJH, patchdef::PatchIniInt(L"PJH", 1, c.iniPath) == 1, pj::HandoverSwitch()); }

// 1.7.49 same-look package rows (samelook.cpp): VSMA + the four update-rate knobs
void SamelookRows(const Ctx& c, efrows::RowHost* h) {
    Row(*h, efrows::kExpVSMA, samelook::VsmaIni() == 1, samelook::VsmaSwitch());
    const struct { int e; const wchar_t* key; volatile uint32_t* sw; } rows[] = {
        {efrows::kExpLPVR, L"LPVR", samelook::KnobSwitch(samelook::kLpv)},
        {efrows::kExpSKYR, L"SKYR", samelook::KnobSwitch(samelook::kSky)},
        {efrows::kExpFOGT, L"FOGT", samelook::KnobSwitch(samelook::kFogT)},
        {efrows::kExpCLDR, L"CLDR", samelook::KnobSwitch(samelook::kCloud)},
    };
    for (const auto& r : rows) Row(*h, r.e, patchdef::PatchIniInt(r.key, 0, c.iniPath) == 1, r.sw);
}

// 1.7.58 PCM graphics-PSO lookup memo ([Patches] PCM = 0; psomemo.cpp, live row)
void StartPsomemo(const Ctx& c, efrows::RowHost*) { psomemo::Start(Info<psomemo::StartInfo>(c)); }

// 1.7.58-bk1 KL ([Tuning] KL_Div = 0, live)
void StartKicklimit(const Ctx& c, efrows::RowHost*) { kicklimit::Start(Info<kicklimit::StartInfo>(c)); }

void StartVfxlatch(const Ctx& c, efrows::RowHost*) { vfxlatch::Start(reinterpret_cast<uintptr_t>(c.base), c.known); }

// 1.7.60-cbu1 CBU constant uploads ([Patches] CBS / CBN / CBT = 0; cbvupload.cpp)
void StartCbvupload(const Ctx& c, efrows::RowHost*) { cbvupload::Start(Info<cbvupload::StartInfo>(c)); }

void PcmRow(const Ctx& c, efrows::RowHost* h) { Row(*h, efrows::kExpPCM, patchdef::PatchIniInt(L"PCM", 0, c.iniPath) == 1, psomemo::Switch()); }

// ---- Gpu -------------------------------------------------------------------------------------------------------

void StartFgstamp(const Ctx& c, efrows::RowHost*) { fgstamp::Start(&Log, c.iniPath, c.base); }  // #168393 FGS ([Profiler] FgStamp = 0)

// [Debug] SkipFx diagnostic (cost-vs-looks skip list; default 0 = nothing installed)
void StartSkipfx(const Ctx& c, efrows::RowHost*) {
    skipfx::StartInfo sk;
    sk.log = &Log;
    sk.iniPath = c.iniPath;
    sk.gameFrames = &efpresent::Frames;
    skipfx::Start(sk);
}

// GPU barrier batching (gpuopt.cpp, [GpuOpt]); returns at once, does nothing with Barriers = 0. After FgStamp and SkipFx, which
// it asks what they need.
void StartGpuopt(const Ctx& c, efrows::RowHost*) {
    gpuopt::StartInfo gi;
    gi.log = &Log;
    gi.iniPath = c.iniPath;
    gi.wine = c.wine;
    gi.gpuProf = diag::WantsHooks();     // a GPU profiler rides on gpuopt's command-list thunks (Probe tool sink)
    gi.giMerge = gimerge::WantsHooks();  // 1.7.29: GIProbe / GIMerge ride on gpuopt's command-list thunks
    gi.skipFx = skipfx::WantsHooks();
    gi.fgStamp = fgstamp::WantsHooks();  // #168566 FgStamp = 3: per-list stamps tagged by first PSO
    gpuopt::Start(gi);
}

// tile-mapping / queue-sync census (tilestats.cpp; [Profiler] TileStats = 0, [GpuOpt] TileBatch = 0)
void StartTilestats(const Ctx& c, efrows::RowHost*) {
    tilestats::StartInfo ti;
    ti.log = &Log;
    ti.iniPath = c.iniPath;
    tilestats::Start(ti);
}

// ---- LoadOnly --------------------------------------------------------------------------------------------------

// 1.7.23 LO: GF/W6/RWb only inside the 58A load window (loadonly.cpp; #anybuild: its own SitesOk gate). After W6 and GF.
void StartLoadonly(const Ctx& c, efrows::RowHost*) {
    bool on = false;
    if (c.loadOnly) {
        loadonly::StartInfo oi;
        oi.log = &Log;
        oi.base = reinterpret_cast<uintptr_t>(c.base);
        oi.knownBuild = c.known;
        oi.gf = presentwaits::GfSwitch();
        oi.w6 = presentwaits::W6Switch();
        oi.rwbUser = (uint32_t)(c.rwbUser != 0);
        on = loadonly::Start(oi);
    }
    Log("LoadOnlyCpuFixes = %d (%s); user GF %d W6 %d RWb %d", c.loadOnly,
        c.loadOnly ? (on ? "gate thread started" : "not started, see the LO: line") : "off, GF/W6/RWb follow their own keys",
        presentwaits::set.gfUser, presentwaits::set.w6User, c.rwbUser);
}

// ---- Rest ------------------------------------------------------------------------------------------------------

// 1.7.41: BossLog / RematchLog / InvLog and [Rematch] moved to Nioh3BossRematch.asi (its own ini); say so if the old keys are set
void NoteMovedKeys(const Ctx& c, efrows::RowHost*) {
    const wchar_t* moved[][2] = {{L"Debug", L"BossLog"}, {L"Debug", L"RematchLog"}, {L"Debug", L"InvLog"}, {L"Rematch", L"Enable"}};
    for (auto& k : moved)
        if (GetPrivateProfileIntW(k[0], k[1], 0, c.iniPath))
            Log("[%ls] %ls: moved to Nioh3BossRematch (set it in Nioh3BossRematch.ini; this ASI has no boss hooks since 1.7.41)", k[0], k[1]);
}

// #180786/#914 IATS (iatshim.h, [Perf] IATS = 1 by default, #203269): undo the ASI loader's call shims on a few kernel32 import
// slots. Runs here, after code decryption and the whole install phase, i.e. long after the loader has loaded every ASI.
// With LiveCtl on and IATS = 0 the slots are only recorded, so a one-launch A/B can flip them (Tuning.IATS).
void UndoLoaderShims(const Ctx& c, efrows::RowHost*) {
    if (!c.iats && !diag::LiveControl()) return;
    iatshim::Hooks ih;
    ih.isLoaderCode = &iatshim::RealIsLoaderCode;
    ih.resolve = &iatshim::RealResolve;
    ih.store = &iatshim::RealStore;
    ih.log = &Log;
    const iatshim::Result ir = iatshim::Undo(c.base, ih, c.iats != 0);
    Log("IATS: %d wanted kernel32 imports found, %d pointed into the ASI loader, %d restored, %d not restored", ir.found, ir.shimmed, ir.patched, ir.failed);
}

// 1.7.57 SBM meshlet scene-buffer mirror ([GpuOpt] SceneBufMirror = 0, [Profiler] SceneBufProbe = 0; scenemirror.cpp,
// notes\rebar-fix-v3.md): installs the 5D417 call-site hook only when one of the keys is on
void StartScenemirror(const Ctx& c, efrows::RowHost*) { scenemirror::Start(Info<scenemirror::StartInfo>(c)); }

// grid walk (gridfast.cpp, [Debug] GridFast / GridProbe = 0 by default; #642)
void StartGridfast(const Ctx& c, efrows::RowHost*) {
    auto oi = Info<gridfast::StartInfo>(c);
    oi.gameFrames = &efpresent::Frames;
    gridfast::Start(oi);
}

// UQ UiQuadMirror (uimirror.cpp, [Debug] UiQuadMirror = 0 by default; #170805): UI quad build on a cached vertex copy
void StartUimirror(const Ctx& c, efrows::RowHost*) { uimirror::Start(Info<uimirror::StartInfo>(c)); }

const struct Step {
    Phase phase;
    void (*start)(const Ctx& c, efrows::RowHost* rows);
} kSteps[] = {
    {Phase::MenuRows, &StartDrawprep}, {Phase::MenuRows, &StartMeshflags}, {Phase::MenuRows, &DrawprepRows},
    {Phase::MenuRows, &StartAsyncslots}, {Phase::MenuRows, &PjhRow}, {Phase::MenuRows, &SamelookRows},
    {Phase::MenuRows, &StartPsomemo}, {Phase::MenuRows, &StartKicklimit}, {Phase::MenuRows, &StartVfxlatch},
    {Phase::MenuRows, &StartCbvupload}, {Phase::MenuRows, &PcmRow},
    {Phase::Gpu, &StartFgstamp}, {Phase::Gpu, &StartSkipfx}, {Phase::Gpu, &StartGpuopt}, {Phase::Gpu, &StartTilestats},
    {Phase::LoadOnly, &StartLoadonly},
    {Phase::Rest, &NoteMovedKeys}, {Phase::Rest, &UndoLoaderShims},
    {Phase::Rest, &StartScenemirror}, {Phase::Rest, &StartGridfast}, {Phase::Rest, &StartUimirror},
};

}  // namespace

void Run(Phase p, const Ctx& c, efrows::RowHost* rows) {
    for (const Step& s : kSteps)
        if (s.phase == p) s.start(c, rows);
}

}  // namespace efstart

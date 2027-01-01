// Nioh3EngineFix - native packaging of the Nioh 3 (Steam v2.02) engine patches:
//   W1/W2 (write-combined memory RMW fixes), VRR (variable-dt frame timing v2 + P9), W3 (message pump wait),
//   R1 (render-begin wait), L1 (high-resolution timer frame limiter).
// Every site is located by an AOB pattern from patches.json (via the generated patches_gen.h), its original bytes
// are verified, and all writes of a group happen with every other thread of the process suspended and no thread
// stopped inside a site. Anything unexpected -> the patch (group) is skipped and logged; the game is never touched
// otherwise. The SteamStub DRM is never touched: we only wait until it has decrypted the code.
//
// Logic mirrors the live-tested scripts patcher\cpu_patches.fsx, ft_vrr_patch.fsx, cpu_caves.fsx.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdint>
#include <string>

#include "bootwait.h"   // the wait for unpacked code and the patches written during it
#include "diag_feed.h"
#include "ef_config.h"
#include "ef_context.h"
#include "ef_boot_calc.h"  // which copy may say how far the start is
#include "ef_early.h"   // what starts before the unpacked code and the D3D12 device
#include "ef_features.h"
#include "ef_fewcores.h"
#include "ef_game.h"    // which Nioh 3 this is
#include "ef_guards.h"
#include "ef_install.h" // the patch groups
#include "ef_live.h"
#include "ef_notices.h"
#include "ef_present.h"
#include "ef_rows.h"
#include "ef_rowvalues.h"
#include "ef_runtime.h"
#include "ef_start.h"   // the modules that are complete on their own, in start order
#include "ef_stats.h"
#include "ef_status.h"
#include "platform.h"
#include "../../common/menu_link.h"  // the menu and the overlay, asked through Core's services
#include "../../input/hidpoll.h"
#include "../../perf/extraperf.h"
#include "../../perf/samelook.h"
#include "../../shared/ef_ctx_keys.h"
#include "../../shared/loader_ctx.h"
#include "../../shared/n3abort.h"
#include "../../shared/plugins_wait.h"
#include "../../shared/start_line.h"

#define MOD_NAME "Nioh3EngineFix"
// 1.7.31: psojournal.cpp (PJ, notes\stutter.md 6.1)
// 1.7.29: gimerge.cpp (GIProbe / GIMerge, notes\gi-highest-audit.md s6)
// 1.7.32: drawprep.cpp (DQ retry quantum / P1E7 texture-loop prefetch, notes\mainthread-25.md)
// 1.7.34: fnprobe.cpp (FnProbe live function probe, notes\remaining-work.md 10.1; tools\playsession)
// 1.7.39: MA (main-thread atomic-load idiom -> plain loads, 25 byte sites; notes\pc-cpu-next.md)
// 1.7.40: BPO (BoundsFromPartObbs 71C60: quaternion memo + plain ready loads + forwarding copy; notes\bounds-partobbs.md)
// 1.7.40: rematch.cpp (boss rematch Phase 1 MVP, route R-a, [Rematch] Enable = 0; notes\boss-rematch-build.md)
// 1.7.40: diagnostics: GQ graphics-queue gap census (gpuprof.cpp) + JT job-timing probe (jt.cpp / jt.asm); notes\gq-jt-probes.md
// 1.7.41: the boss logger (BossLog / RematchLog / InvLog) and the boss rematch moved to the separate add-on Nioh3BossRematch.asi
//         (mod\Nioh3BossRematch, notes\boss-rematch-addon.md): this ASI hooks no boss site any more; old ini keys are logged as moved
// 1.7.48: VS probe ([Profiler] MemStats = 2: 1 s VRAM / texture page pool / D3D12 residency line; notes\root-cause-vram-streaming.md)
// 1.7.42: W1B (glyph padding clear 61BAC plain stores) + RPA (RenderParamsAssign 247950 range copy), drawprep.cpp; notes\w1b-rpa.md
// 1.7.43: fix boot hang with 3-4 drawprep groups on (FrozenWrite oldProt[2] overrun by 1.7.42's 4 writes; drawprep.cpp)
// 1.7.44: present mode log ([Debug] PresentModeLog = 1, PM SyncInterval writer probes) + [Latency] VrrPresent (pmode.cpp; notes\vrr-present.md)
// 1.7.44: AS (engine async-compute slots 0 / 11 / 12 at boot + live producer switch, asyncslots.cpp); notes\gpu-async-wins.md
// 1.7.45: PJ journal v2 (runtime PSOs only; the boot list filled v1) + PJH PSO hand-over (live row); notes\stutter-pso.md
// 1.7.45: TR timer-resolution hold (timerres.cpp, live row) + [Debug] SkipDebugString; notes\game-logic-audit.md
// 1.7.46: PL boot pipeline library ([Patches] PL = 1 shipped since 2.0.16, off on Proton; psojournal.cpp) + boot-list timing line; notes\boot-shader-compile.md
// 1.7.47: MLP meshlet front-end probe ([Profiler] MeshletProbe = 0; mlprobe.cpp CPU half + gpuprof.cpp GPU half), MPCS MPC tail skip
//         ([Patches] MPCS = 0; mpcskip.asm, needs the `mpc` shader build) + MpcCheck self-check (mpccheck.cpp); notes\meshlet-frontend.md
// 1.7.49: same-look package (samelook.cpp / .asm, all default off, live rows): VSMA VSM waiting-tile amortisation + the engine
//         update-rate knobs LPVR / SKYR / FOGT / CLDR (render-config overrides); notes\same-look-package.md
// 1.7.50: VS probe: D3D12CreateDevice IAT hook from the decrypt wait (boot heaps counted) + bind census: root CBV/SRV/UAV,
//         VB/IB binds into system-memory heaps per engine marker (needs GPUProf = 2); notesoot-cause-vram-streaming.md
// 1.7.51: VS probe: per-PSO bind attribution (sampled GP2 frames, digests) + CBV/SRV/UAV descriptor census on system memory
// 1.7.52: CM CbvMirror ([GpuOpt] CbvMirror = 0): per-draw CBVs mirrored from the system-memory UPLOAD ring into VRAM (upmirror.cpp)
// 1.7.53: fast testing (notes\fast-testing.md): LiveCtl control file ([Debug] LiveCtl = 0) for one-launch A/B windows + live
//         [Tuning] values; ShaderHot ([ShaderHot] Enabled = 0, diagnostic): twin PSOs for loose-shader A/Bs in one launch
// 1.7.54: CM inline mode (CbvMirrorQueue = 0, default): prologue copy list on the game's own queue in the same ExecuteCommandLists,
//         no cross-queue waits (1.7.52 own-COPY-queue + waits was +15 ms on pc2); CbvMirrorComputeCopy; GPU_UPLOAD / OPTIONS16 guards
// 1.7.55: CM CbvMirrorSites ([GpuOpt], default 1 = per-draw 118F89 only, unchanged): 2 = the compute dispatch constants
//         (495B2E / 117F20, never mirrored before - the meshlet front-end kernels read them over PCIe on no-ReBAR PCs), 3 = both
// 1.7.58: TSTATE thread-state census ([Profiler] ThreadState) + SP Focus + RTP render-thread priority ([Patches] RTP, live
//         row) + PCM graphics-PSO lookup memo on the D3D12 replay thread ([Patches] PCM, live row); notes\cpu-bound-midrange.md
// 1.7.59-fo8: FO PagePool frame begin (B4 PagePoolFrameUpdate / B6 7D9C24) waits for TAIL N by default ([Tuning] FO_PPWait;
//   overlapping it with frame N's replay corrupted / freed data that frame N still replays when the replay lags = pc2 fo2 hang),
//   sub-stream crossing guard, replay-fault report (vectored handler), full thread dump, FO_ReplayDelayUs lag emulator.
// 1.7.59-fo7: FO stock frame end after an FO frame waits for the pending present first (stock GfxDevicePresent reads
//   GetCurrentBackBufferIndex before its own present spin; fo6pc hung on the first FO->stock switch), back-buffer index
//   re-anchored on the last real index every frame (a miss is tolerated, 7 misses in 1000 frames = session OFF), watchdog
//   thread dump + engine frame counter, live Tuning.FO_Test (forced switch / watchdog / self-test 100).
// 1.7.59-fo6: FO splits every sub-stream recorder in two halves and switches at each frame end (stock resets them at Present;
//   without a reset they filled after 260 frames and their never-used wrap path replayed overwritten data -> AV 119B54).
// 1.7.59-fo5: FO no longer resets sub-streams at the barrier (effect workers append before it; PC fo4pc: AV replaying a 0x90
//   sub-stream after 260 overlapped frames). Sub-streams are reset only by their own wrap path.
// 1.7.59-fo4: FO KtglCache frame end back on the TAIL with the frame's own fence (the forward fence deadlocked the GPU on the PC:
//   replay-side tile requests of frame N queued behind the tag, COPY waited GFX(N) while GFX(N) waited for them).
// 1.7.59-fo3: FO record/replay slot split - main advances the frame slot at E (timestamp allocator 6B42B0 records with
//   +4730h on main), TAIL resolves / stores for the frame's own slot; timestamp queries no longer switch FO off.
// 1.7.59-fo2: FO fix - HandleSlotIsNotFreed replacement is now a register-exact stub (LTCG callers keep r9-r11 live across it;
//   the C++ version hung pc2 FO1 at the title), nothing is patched until the switch goes ON, 5 s no-frame watchdog.
// 1.7.59-fo1 (branch frame-overlap): FO frame overlap ([GpuOpt] FrameOverlap = 0, live Tuning.FO / Tuning.FO_Pct):
//   frame N's replay tail + Present run on the replay thread while the main thread records N+1 (frameoverlap.cpp).
// 1.7.58-bk1 (branch renderer-backend): KL kick limit (Tuning.KL_Div, live; the BKS back-end census is in Diagnostics);
//         notes/renderer/backend.md
// 1.7.60-cbu1 (branch cbv-upload): CBU per-draw constant uploads ([Patches] CBS / CBN / CBT = 0, live Tuning.CBS / CBN / CBT;
//   [Profiler] CbvStats / CbvRecord): streaming copy into the UPLOAD ring, skip no-op uploads, CBV table reuse (cbvupload.cpp,
//   notes/renderer/cbv-upload.md)
// 1.7.60-cbu2: CBN + CBT default ON in the ini (pc2 +15.9 %), CBS off; CBN re-uploads its skipped slots after a ring-full
//   list cut inside SynUploadCbvTable (never leaves a slot on a block of the retired list); CBF ([Patches] CBF = 0, test only,
//   live Tuning.CBF / CBF_QUEUE / CBMODE bits 32 + 64): CB ring staged in system memory, one batched copy per game submission
//   into a VRAM ring the CBVs point at (cbvstage.cpp)
#define MOD_VERSION "3.0.0"

using efrt::Log;
using efrt::SelfPathWithExt;

namespace {

// Runtime version from manifest.ini beside this DLL (falls back to compiled MOD_VERSION), so bumping
// the pack's release version never forces Nioh3EngineFix.dll to recompile when EngineFix code did not change.
const char* PackVersion() {
    static char s_ver[48] = {};
    if (!s_ver[0]) {
        const std::wstring self = SelfPathWithExt(L"");
        const size_t sl = self.find_last_of(L"\\/");
        const std::wstring man = (sl != std::wstring::npos ? self.substr(0, sl + 1) : L"") + L"manifest.ini";
        wchar_t wv[48] = {};
        const DWORD n = GetPrivateProfileStringW(L"Mod", L"Version", L"", wv, (DWORD)(sizeof wv / sizeof wv[0]), man.c_str());
        if (n > 0 && n < sizeof s_ver) {
            for (DWORD i = 0; i < n; ++i) s_ver[i] = (wv[i] >= 32 && wv[i] < 127) ? (char)wv[i] : '?';
            s_ver[n] = 0;
        }
        if (!s_ver[0]) snprintf(s_ver, sizeof s_ver, "%s", MOD_VERSION);
    }
    return s_ver;
}

// 1.7.49 same-look package and 1.7.59 Extra performance ([ExtraPerf] levels): ini only here; their groups are installed with the
// experimental patches
void ConfigureLevels() {
    const std::wstring ini = SelfPathWithExt(L".ini");
    samelook::StartInfo sl;
    sl.log = &Log;
    sl.iniPath = ini.c_str();
    samelook::Configure(sl);
    extraperf::StartInfo ep;
    ep.log = &Log;
    ep.iniPath = ini.c_str();
    extraperf::Configure(ep);
}

void OpenLog(bool wanted) {
    std::string prevNote;  // #292: set when the previous session's log could not simply be renamed (logged right after the banner)
    if (wanted) prevNote = efrt::OpenLog();
    diagfeed::LogReady();
    Log(MOD_NAME " %s (built " __DATE__ ") - native port of the live-tested Nioh 3 engine patches", PackVersion());
    N3_START_LOG(Log, efctx::Core());
    N3Abort_Install(efctx::Core(), "EngineFix", Log);
    if (!prevNote.empty()) Log("LOG: %s", prevNote.c_str());
    efconfig::LogNotes();
}

// one thread for everything that runs once a second
void StartStats() {
    if (HANDLE h = CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
            efstats::Begin();
            for (int sec = 1;; ++sec) {
                Sleep(1000);
                efstats::Second(sec, {bootwait::AsyncTableKnown(), bootwait::Slot0On()});
            }
        }, nullptr, 0, nullptr)) CloseHandle(h);
}

// What was installed, for the profilers (Probe tool)
void TellProfilers(const efinstall::Result& done) {
    static const std::string s_skippedNames = done.skippedNames;
    N3PbSession ses{};
    ses.version = PackVersion();
    ses.skipped_names = s_skippedNames.c_str();
    ses.applied = done.applied;
    ses.skipped = done.skipped;
    ses.vrr = vrr::Installed();
    diagfeed::SetSession(ses);
}

// Engine Fix's queue and frame code, as clients of the Present tool
void StartPresent(const efstart::Ctx& c) {
    efpresent::StartInfo pr;
    pr.log = &Log;
    pr.iniPath = c.iniPath;
    pr.base = c.base;
    pr.knownBuild = c.known;
    pr.wine = c.wine;
    if (vrr::Installed()) pr.onRates = &vrr::TgOnRates, pr.onRatesLost = &vrr::TgRatesLost;
    presentwaits::noGeneratedFrames = &efpresent::NoGeneratedFrames;
    efpresent::Start(pr);
}

// What the startup popup and the menu say about Engine Fix
void TellMenu(const efinstall::Result& done) {
    efstatus::Info es;
    es.core = efctx::Core();
    es.version = PackVersion();
    es.log = &Log;
    es.applied = done.applied;
    es.skipped = done.skipped;
    es.skippedNames = done.skippedNames.c_str();
    es.vrr = vrr::Installed();
    efstatus::Publish(es);
}

// ---- main worker: the steps, in order ---------------------------------------------------------------------------
efboot::End Worker() {
    const efconfig::Config cfg = efconfig::Load();
    efrt::SkipDebugString(cfg.skipOds != 0);
    ConfigureLevels();
    OpenLog(cfg.log != 0);
    if (cfg.enabled && !efrt::ClaimInstance()) return efboot::End::kSecondCopy;
    if (cfg.enabled) efctx::Stage(N3START_STARTING);  // again: a disabled copy loaded before this one said DONE
    if (HANDLE h = CreateThread(nullptr, 0, ::efctx::Thread, nullptr, 0, nullptr)) CloseHandle(h);  // audit #25: ef.* Fight Context keys
    if (!cfg.enabled) {
        Log("disabled in ini ([General] Enabled=0)");
        diagfeed::SetSession({PackVersion(), "", 0, 0, 0, 0});  // nothing is installed: a profiler need not wait for it
        return efboot::End::kDisabled;
    }
    const int physCores = effewcores::Apply(cfg.fc, cfg.fcMaxCpus);
    menulink::Start(&Log);  // before the first hook that asks the menu
    const efgame::Game game = efgame::Identify();

    const std::wstring iniPath = SelfPathWithExt(L".ini");
    efstart::Ctx ctx;  // for the modules that are complete on their own
    ctx.iniPath = iniPath.c_str();
    ctx.base = game.base;
    ctx.known = game.known;
    ctx.wine = platform::WineVersion();
    ctx.loadOnly = cfg.loadOnly;
    ctx.rwbUser = cfg.rwbUser;
    ctx.iats = cfg.iats;
    efearly::Start(ctx);

    bootwait::Settings bw;
    bw.p12 = cfg.p12 != 0;
    bw.as0 = cfg.as0 != 0;
    bw.workerCap = cfg.workerCap;
    bw.kidstsCapCpus = cfg.kidstsCapCpus;
    bw.waitSec = cfg.decryptWaitSec;
    bootwait::Run(bw, game.base, game.known);
    ctx.asBoot = &bootwait::AsyncSlots();
    efguards::StartPads(ctx);  // before anything that takes time: the game already uses its pads

    N3PluginsWait plugins(efctx::Core(), "EngineFix");  // they check the game's own code while they start
    while (plugins.Pending()) Sleep(5);
    const efinstall::Result done = efinstall::Run({game.known, ctx.wine, physCores, cfg.fcMaxCpus});
    StartStats();

    efrows::RowHost rows;  // Engine Fix's own menu rows (ef_rows.h)
    efrowvalues::Fill(rows, ctx, cfg.workerCap, cfg.p12);
    efstart::Run(efstart::Phase::MenuRows, ctx, &rows);
    efrows::Start(rows);
    efstart::Run(efstart::Phase::Gpu, ctx);
    efstart::Run(efstart::Phase::LoadOnly, ctx);
    // our load-related patches are in (LC, LW, LO, asset hooks): Streaming may put its hooks on the same code now
    if (const N3StartApi* s = efctx::Start()) s->loader_cap("EngineFix", loaderwaits::g_loaderCap);
    efctx::Stage(N3START_DONE);
    efstart::Run(efstart::Phase::Rest, ctx);
    efguards::Start(ctx);  // crash guards and input fixes
    TellProfilers(done);
    StartPresent(ctx);
    TellMenu(done);
    if (!game.known) efgame::NoteWhatIsMissing();
    efnotices::Start(ctx);  // ReBAR check, incomplete install
    Log("done: %d group(s) applied, %d skipped. Patches live until the game exits (nothing is written to disk).", done.applied, done.skipped);
    return efboot::End::kRan;
}

// That our patches are on their way, said before the loader loads the next mod: by the worker or by Nioh3Mod_Init, whoever comes first. Not in
// DllMain: Core is another module, and the loader lock is held there (mod/tests/dllmain_rules.py). The lock: the one that comes second waits until it
// is said, and never says it again after the worker's DONE.
bool g_worker = false;  // written in DllMain only
void SayLoaded() {
    static SRWLOCK lock = SRWLOCK_INIT;
    static bool said = false;
    AcquireSRWLockExclusive(&lock);
    if (!said && efboot::SayStarting(efctx::ReadKey(N3CTX_START_STAGE, N3START_NONE))) efctx::Stage(N3START_STARTING);
    said = true;
    ReleaseSRWLockExclusive(&lock);
}

// The start, with its stage at DONE on every way out (disabled in the ini, unknown build): Streaming waits for it. A second copy leaves
// that to the copy that patches the game.
DWORD WINAPI WorkerMain(LPVOID) {
    SayLoaded();
    const efboot::End end = Worker();
    if (end != efboot::End::kRan) efctx::Set(N3CTX_LOADER_READY "EngineFix", 1);  // off in its ini, or a second copy: nothing to wait for (else bootwait.cpp says it)
    if (efboot::SayDone(end, efrt::AnyCopyRuns())) efctx::Stage(N3START_DONE);
    return 0;
}

bool HostIsNioh3() {
    wchar_t p[MAX_PATH * 2] = {};
    DWORD n = GetModuleFileNameW(nullptr, p, (DWORD)(sizeof(p) / sizeof(p[0])));
    std::wstring s(p, n);
    size_t sep = s.find_last_of(L"\\/");
    std::wstring name = sep == std::wstring::npos ? s : s.substr(sep + 1);
    return _wcsicmp(name.c_str(), L"Nioh3.exe") == 0;
}

}  // namespace


BOOL APIENTRY DllMain(HMODULE mod, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_DETACH && efrt::Self()) hidpoll::Stop(reserved != nullptr);
    if (reason == DLL_PROCESS_ATTACH) {
        efrt::SetSelf(mod);
        DisableThreadLibraryCalls(mod);
        if (!HostIsNioh3()) return TRUE;  // loaded into something else: do nothing
        if (HANDLE h = CreateThread(nullptr, 0, WorkerMain, nullptr, 0, nullptr)) {
            g_worker = true;
            CloseHandle(h);
        }
    }
    return TRUE;
}

// the TS ring for Diagnostics' PadLatency (diag_feed.h); 0 = the probes are not installed
static int32_t FrameStamps(N3PbStamps* out) {
    if (!latency::TsInstalled()) return 0;
    *out = {reinterpret_cast<const volatile int64_t*>(lat_ring), &lat_ringidx, &lat_ts, 4096, 0};
    return 1;
}
// The loader calls this right after the load, before it loads the next mod.
extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    if (!efrt::Self()) return N3_CANNOT_WORK(api, "this program is not Nioh 3");
    if (g_worker) SayLoaded();
    else efctx::Set(N3CTX_LOADER_READY "EngineFix", 1);  // no thread, so no patches: nobody waits for them
    diagfeed::Wiring w;  // the counters this mod keeps anyway, for a profiler (Probe tool)
    w.counters = {&framewaits::g_w3Count, &framewaits::g_l1Count, &framewaits::g_fgCount, &presentwaits::g_w6Waits, &presentwaits::g_gfWaits, &framewaits::g_dsWaits, &presentwaits::g_w6Ticks, &presentwaits::g_gfTicks, &framewaits::g_dsTicks};
    w.log = &Log;
    w.tuning = &eflive::Tuning;
    w.frame_stamps = &FrameStamps;
    diagfeed::Publish(api, w);
    return 1;
}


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
#include "controller_features_ini.h"  // reads [General] ControllerFeatures (Nioh3Menu.ini) and publishes it (audit #10)
#include "patch_defaults.h"
#include "../../shared/gamerva.h"
#include "patcher.h"
#include "ef_runtime.h"
#include "ef_features.h"  // the fixes that live in their own files, in install order
#include "../../shared/pattern_skip.h"  // #159253: report line per feature skipped for a missing pattern
#include "../../n3engine/src/core_api.h"  // audit #25: Core v4 ctx_set for the ef.* keys
#include "../../shared/ef_ctx_keys.h"
#include "../../shared/fp_ctx_keys.h"
namespace efctx { const Nioh3CoreApi* Core(); DWORD WINAPI Thread(LPVOID); void PublishControllerFeatures(); void Set(const char* key, int64_t v); }  // audit #25 / #10, defined after Nioh3EngineFix_HitStopInfo
#include <tlhelp32.h>
#include "../../shared/codepatch.h"  // FreezeGuard, PageUnlock
#include <intrin.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "../../perf/gimerge.h"
#include "../../perf/skipfx.h"
#include "../../perf/gpuopt.h"
#include "../../perf/vrs_menu.h"  // VRS strength default flip (release dllmain gets it via gpuopt.h)
#include "../../perf/fgstamp.h"
#include "../../perf/diag_site.h"
#include "../../shared/n3abort.h"
#include "diag_feed.h"
#include "../../perf/pso_client.h"
#include "../../perf/psojournal.h"
#include "../../perf/mirrorhooks.h"
#include "../../perf/tilestats.h"
#include "patches_gen.h"
#include "menu.h"
#include "ef_rows.h"
#include "../../overlay/padcard.h"  // HV log (#165609): pad names / family
#include "../../common/pad_list.h"
#include "updatecheck.h"
#include "game_build_note.h"
#include "../../crash_guards/titlegate.h"
#include "ef_overlay.h"
#include "ef_present.h"
#include "install_check_calc.h"  // GH #298 incomplete-install check
#include "install_notice.h"
#include "../../common/menu_link.h"  // the menu and the overlay, asked through Core's services
#include "../../perf/ossprobe.h"
#include "../../perf/uimirror.h"
#include "../../perf/dsubcount.h"
#include "iatshim.h"
#include "pts_seed.h"  // #292: 1A82298 from its PTS-hooked form
#include "../../perf/fewcores.h"  // #185936 few-cores gate for AX/PD/LW2 (+AW); LW2 re-gated #191526 (1% lows -14% at 12 CPUs, GH #225)
#include "../../input/padlat.h"
#include "../../input/unfocused.h"
#include "../../loading/bootnotice.h"
#include "../../crash_guards/padguard.h"
#include "../../input/sonypad.h"
#include "../../input/padmaplock.h"
#include "../../fps120/aichainguard.h"
#include "../../fps120/charhelp.h"
#include "../../crash_guards/motionguard.h"
#include "../../crash_guards/resinfoguard.h"
#include "../../crash_guards/coreguard.h"
#include "../../crash_guards/bannerguard.h"
#include "../../crash_guards/devresetguard.h"
#include "../../input/hidpoll.h"
#include "../../crash_guards/assertguard.h"
#include "../../input/holdkeygap.h"
#include "reports_client.h"  // the Reports tool: log lines, state and sections for its reports
#include "steam_text.h"
#include "../../perf/drawprep.h"
#include "../../perf/meshflags.h"
#include "../../perf/asyncslots.h"
#include "../../loading/loadonly.h"
#include "platform.h"
#include "../../loading/ptstart.h"
#include "../../perf/psomemo.h"
#include "../../perf/bkstats.h"
#include "../../perf/cbvupload.h"
#include "../../perf/samelook.h"
#include "../../perf/extraperf.h"
#include "../../perf/extraperf_install.h"
#include "../../perf/lever.h"

#include "../../perf/rebar.h"
#include "../../perf/scenemirror.h"
#include "../../perf/meshletwait.h"
#include "../../perf/drainwait.h"

#include "../../perf/poolopt.h"
#include "../../perf/dxb_pack.h"
#include "../../perf/gpu_uploadheap.h"
#include "../../perf/vfxstats.h"
#include "../../shared/known_build.h"

#define MOD_NAME "Nioh3EngineFix"
// 1.7.31: psojournal.cpp (PJ, notes\stutter.md 6.1)
// 1.7.29: gimerge.cpp (GIProbe / GIMerge, notes\gi-highest-audit.md s6)
// 1.7.32: drawprep.cpp (DQ retry quantum / P1E7 texture-loop prefetch, notes\mainthread-25.md)
// 1.7.34: fnprobe.cpp (FnProbe live function probe, notes\remaining-work.md 10.1; tools\playsession)
// 1.7.35: padlat.cpp (PadLatency controller input -> Present / GPU-done latency, notes\pad-latency.md)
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
// 1.7.58-fov1 (branch frame-overlap): BKS "fov:" line = frame-overlap viability gate (main-thread handle / sync-point GPU waits,
//   sync-table / slot / sub-stream counts; notes/renderer/frame-overlap.md). Measurement only.
// 1.7.58-bk1 (branch renderer-backend): BKS back-end census ([Profiler] Backend) + KL kick limit (Tuning.KL_Div, live);
//         notes/renderer/backend.md
// 1.7.60-cbu1 (branch cbv-upload): CBU per-draw constant uploads ([Patches] CBS / CBN / CBT = 0, live Tuning.CBS / CBN / CBT;
//   [Profiler] CbvStats / CbvRecord): streaming copy into the UPLOAD ring, skip no-op uploads, CBV table reuse (cbvupload.cpp,
//   notes/renderer/cbv-upload.md)
// 1.7.60-cbu2: CBN + CBT default ON in the ini (pc2 +15.9 %), CBS off; CBN re-uploads its skipped slots after a ring-full
//   list cut inside SynUploadCbvTable (never leaves a slot on a block of the retired list); CBF ([Patches] CBF = 0, test only,
//   live Tuning.CBF / CBF_QUEUE / CBMODE bits 32 + 64): CB ring staged in system memory, one batched copy per game submission
//   into a VRAM ring the CBVs point at (cbvstage.cpp)
#define MOD_VERSION "2.0.28"

// ---- symbols shared with caves.asm -----------------------------------------------------------------------------
extern "C" {
void caveFgQueue();
extern uint64_t fgq_sub;  // #165005 FgQueue: 1 = stock (waitable armed at framesSent-1)
#include "../../perf/fguiwait.h"
static uint64_t g_fguSub = 0;  // #170894 FgUiWait: 0 = stock CompositionFence value, 2 = one Present older
// FGU1 site (0x3774CC7): same rcx = game queue, rdx = CompositionFence, r8 = framesSent as the stock Wait call
static long caveFgUiWait(void* queue, void* fence, uint64_t framesSent) { return fguiwait::CallQueueWait(queue, fence, framesSent, g_fguSub); }
void caveWakeGate();
extern uint32_t wk_enable, wk_skipped, wk_kept, wk_rescued;  // wkgate.asm; wk_rescued = #183411 head re-check keeps
// 1.7.44 FSR FG under Proton (notesg-proton-fix.md): FGC copy-job null guard, FGP FG pause switch
void caveFgcSrc();
void caveFgcDst();
void caveFgp();
extern uint64_t fgc_target, fgp_target;
extern uint32_t fgc_src, fgc_srcNull, fgc_dstNull, fgp_pause, fgp_hits;
// worker wakes (WS counters, ED EffectDisp skip)
void caveWs0();
void caveWs1();
void caveWs2();
void caveWs3();
void caveWs4();
void caveWs5();
void caveWsSleep();
void caveEdKick();
void caveEdJoin();
// GitHub #215/#216 RS: display-reset result probe (pmode.asm)
void caveRs();
extern uint64_t rs_target;
extern uint32_t ws_enable, ed_enable;
extern uint64_t ws_iatSetEvent, ws_iatWait, ws_ret[3], ed_kickFn, ed_joinFn, ed_kicked, ed_skipped;
extern uint64_t ws_set[48], ws_sleeps, ws_sleepPool[64], ws_chk[32];
// 1.6.0: TG tick governor (caveLim), WG wake gate (WS2/WS3/WSs), DS
extern uint32_t wg_installed;
// SPR: runtime PSO create / upload-heap fallback timing (measurement only)
void caveSprG();
void caveSprU();
extern uint64_t spr_gfxFn, spr_ufFn, spr_slow, spr_gN, spr_gSum, spr_gMax, spr_gSlow, spr_uN, spr_uSum, spr_uMax, spr_uSlow;
// 1.7.14: LW (loader managers wait on an event); LC is a byte patch
void caveLdWait();
void caveLdSig();
extern uint64_t lw_event, lw_pWait, lw_pSleep, lw_pSet, lw_resSig;
extern uint32_t lw_waiting, lw_signals, lw_mode, lw_armed;
// Streaming & cache spin-lock fixes (streamspin_caves.asm): MLM, TSQ, TSM, UTM
void caveMlm();
void caveTsqReq();
void caveTsqSync();
void caveTsmStep();
void caveTsmCheck();
void caveUtm();
extern uint32_t mlm_enable, tsq_enable, tsm_enable, utm_enable;
extern uint64_t mlm_pSleep, mlm_loop, mlm_exit, mlm_sleeps, mlm_prog;
extern uint64_t tsq_pSleep, tsq_needsSync, tsq_reqRec, tsq_reqExit, tsq_syncRec, tsq_syncExit;
extern uint64_t tsq_reqSleeps, tsq_reqProg, tsq_syncSleeps, tsq_syncProg;
extern uint64_t tsm_stepRes, tsm_chkFall, tsm_chkSkip, tsm_prog, tsm_noProg, tsm_erased, tsm_urgYield;
extern uint64_t utm_fn, utm_pRelSrw, utm_pSleep, utm_loop, utm_exit, utm_sleeps, utm_prog;
BOOL WgWake(HANDLE ev, uint8_t* slot);
DWORD WgSleep(HANDLE ev, DWORD ms, uint8_t* pool, uint8_t* slot);
// KIDS Job Scheduler Batch 1: J2 (savedPriority plain-load guard) and NS (NoSleepFlag PAUSE/yield backoff)
void caveJ2Prio1();
void caveJ2Prio2();
void caveJ2Prio3();
void caveJ2Prio4();
void caveJ2Prio5();
extern uint64_t j2_res_40E64, j2_skip_40E83, j2_res_3FFFE, j2_skip_40012, j2_res_3F075, j2_skip_3F089;
extern uint64_t j2_res_41659, j2_res_41699;
void caveNoSleepPause();
extern uint32_t ns_pauses, ns_yieldEvery;
extern uint64_t ns_iatSleep, ns_pSwitchToThread;
}

using efrt::Log;
using efrt::SelfPathWithExt;

namespace {

// ---- near page layout (within +-2 GB of Nioh3.exe) ------------------------------------------------------------
using ef::NearData;
constexpr size_t kTrampOff = 0x40;
constexpr size_t kTrampSize = 16;
constexpr size_t kNearSize = 0x1000;

uint8_t* g_base = nullptr;
size_t g_imageSize = 0;
uint8_t* g_near = nullptr;


// ---- WG (1.6.0): wake gate on the wake-one sites (WS2 48C6B, WS3 48D06) -----------------------------------------
// Per worker (pool slot id x worker index) a state word: kWgWaiting while the worker is inside WgSleep (the wrapper
// around its WaitForSingleObject at 1A6BC35), kWgPending once a counted wake has targeted it in that window. Per pool
// `pending` = number of workers in the pool woken by a counted wake that have not yet left their wait. A wake-one is
// skipped while pending >= WG_MaxPending (and the last counted wake is younger than WG_WindowUs). Proof of "no stalled
// job" in README (WG section) and notes: every pending unit is cleared by the woken worker itself right before it runs
// JobWorkerRunUntilIdle over the whole pool, and that clear is ordered after the skipping submitter's push.
constexpr LONG kWgWaiting = 1, kWgPending = 2;
#pragma warning(disable : 4324)  // the per-pool / per-worker states are padded to a cache line on purpose
struct alignas(64) WgPoolState {
    void* volatile owner;          // the pool object this id slot belongs to (first user); another pool -> no gating
    volatile LONG pending;
    LONG pad;
    volatile LONG64 lastTsc;       // rdtsc of the last counted wake
};
struct alignas(64) WgWorkerState {
    volatile LONG st;
};
WgPoolState g_wgPool[64];
WgWorkerState g_wgWorker[64][64];
volatile uint32_t g_wgEnable = 0;
LONG g_wgMax = 1;
uint64_t g_wgWindowTsc = 0;
volatile LONG64 g_wgSkipped = 0, g_wgCounted = 0, g_wgStale = 0, g_wgCalls = 0;

bool g_lwOn = false;              // #163749: LW applied (LoadStats leaves the 3 Sleep sites to it)
int g_loaderCap = 10;            // 1.7.14: resource-load in-flight cap (16 when LC is applied), for LoadStats
int g_lcCapWanted = 16;          // 1.7.30: LC = 1 -> 16, LC = 11..64 -> that cap (BuildRepl rewrites the LCa/LCb immediates)



// v2.02 engine addresses used by the experimental caves (verified by tests/test_patterns.py deps / the live scripts)
constexpr uint32_t kRvaGfxGlobal = 0x45BA588;   // GfxDevice/KtglContext* g (FPC: g+3C60h stream generation)

// ---- GitHub #215/#216 RS: display-reset result (caveRs, pmode.asm) ----------------------------------------------
// DisplaySettingsWatcher 1350210 runs DisplayResetRebuildSwapchain 226D140 (FG / resolution / display-mode / HDR / window
// size change) on the [App]Game thread and ignores its bool: RecreateSwapchainDevice 2EEA690 tears the device down first
// (stream GfxDevice+3C30.. zeroed, swapchain +4278 released) and a failure after that leaves it so; the next
// RenderFrameBegin then faults (Nioh3+4A5335 null swapchain, Nioh3+2526D1 null stream). Logged here, on the game thread,
// before that frame, so the line reaches the log and the crash report. Measurement only.
namespace {
struct RsDevState { uintptr_t dev = 0, sc = 0, stream = 0; int fg = -1, vs = -1; };
RsDevState RsReadState() {
    RsDevState s;
    __try {
        const uint32_t g = Grva(kRvaGfxGlobal), fg = Grva(0x45BB008), vs = Grva(0x45BAF3C);
        if (g) s.dev = *reinterpret_cast<const volatile uintptr_t*>(g_base + g);
        if (s.dev) {
            s.sc = *reinterpret_cast<const volatile uintptr_t*>(s.dev + 0x4278);      // IDXGISwapChain3*
            s.stream = *reinterpret_cast<const volatile uintptr_t*>(s.dev + 0x3C30);  // command stream base
        }
        if (fg) s.fg = *reinterpret_cast<const volatile int*>(g_base + fg);  // FRAME_GENERATION slot
        if (vs) s.vs = *reinterpret_cast<const volatile int*>(g_base + vs);  // VSYNC slot
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return s;
}
volatile LONG g_rsCalls = 0, g_rsFails = 0;
}  // namespace

extern "C" void RsNote(uint32_t result) {
    const LONG n = InterlockedIncrement(&g_rsCalls);
    const RsDevState s = RsReadState();
    if (result & 0xFF) {
        if (n <= 100)
            Log("RESET: swapchain recreate result ok (%ld) - swapchain %p, stream %p, FRAME_GENERATION %d, VSYNC %d", n,
                (void*)s.sc, (void*)s.stream, s.fg, s.vs);
        return;
    }
    const LONG f = InterlockedIncrement(&g_rsFails);
    if (f > 20) return;
    char why[512];
    reports::GpuRemovedText(why, sizeof why);  // GitHub #215/#216: GetDeviceRemovedReason
    for (size_t k = strlen(why); k && (why[k - 1] == 10 || why[k - 1] == 13); --k) why[k - 1] = 0;  // drop the trailing newline
    Log("RESET: swapchain recreate result FAIL (%ld, failure %ld) - the game ignores it: device %p left with swapchain %p, "
        "stream %p (null = torn down; the next frame faults), FRAME_GENERATION %d, VSYNC %d; %s",
        n, f, (void*)s.dev, (void*)s.sc, (void*)s.stream, s.fg, s.vs, why[0] ? why : "GetDeviceRemovedReason n/a");
}

// Nioh3Menu.ini (shared/menu_ini.h): the settings of the menu and overlay code that is still in this DLL
std::wstring MenuIni() {
    wchar_t p[MAX_PATH * 2];
    return std::wstring(p, N3Menu_IniW(p, MAX_PATH * 2));
}

static bool s_asyncKnown = false, s_as0Applied = false;  // AS0 / async-queue stats (stats thread)

// ---- config ----------------------------------------------------------------------------------------------------
drainwait::State g_rd;
bool g_rdInstallUncertain = false;
extern "C" void caveRDWait();
extern "C" void caveRDWake();
extern "C" uint64_t rd_resume;
extern "C" bool RDWait(uint8_t* ring) { return g_rd.Poll(ring); }
extern "C" void RDComplete(uint8_t* ring) { g_rd.Complete(ring); }
meshletwait::State g_mw;
bool g_mwInstallUncertain = false;
extern "C" void caveMW();
extern "C" void caveMWWake();
extern "C" void MWWait(uint8_t* m) { g_mw.Round(m + 0x5F8); }
extern "C" void MWComplete(uint8_t* m) { g_mw.Complete(m + 0x5F8); }
meshletwait::TaskState g_aw;  // #751 KIDS worker-task waits (AsyncSlotJoin 3EB38, WaitReqMap 4A4F1C)
bool g_awInstallUncertain = false;
extern "C" void caveAJ();
extern "C" void caveAR();
extern "C" void caveAWWake();
extern "C" uint64_t aw_setbits;
extern "C" void AWWait(volatile LONG* task) { g_aw.Round(task); }
extern "C" void AWComplete(volatile LONG* task) { g_aw.Complete(task); }
// AX (#185491 items 3+4): SubReqLoad join in MeshletRequestJob (SRJ) + MW cold task path (MWC), readers on AW's writer.
bool g_axInstallUncertain = false;
volatile LONG g_srjWaits = 0, g_srjIdle = 0;
extern "C" void caveSRJ();
extern "C" void caveMWC();
extern "C" void SRJWait(uint8_t* m, uint32_t n) {
    if (volatile LONG* p = meshletwait::FirstBusyTask(m, n)) { InterlockedIncrement(&g_srjWaits); g_aw.Round(p); }
    else InterlockedIncrement(&g_srjIdle);  // none busy: the native round re-checks and exits
}
// PD (#185491 item 2): present-queue drain spin 252730 -> PAUSE backoff + SwitchToThread, native re-check decides.
meshletwait::PresentDrain g_pd;
bool g_pdInstallUncertain = false;
extern "C" void cavePDS();
extern "C" uint64_t pd_resume;
extern "C" void PdsBackoff(const volatile uint8_t* q) { g_pd.Backoff(q); }
#include "../../perf/framewaitpark.h"
extern "C" void caveFwp();
extern "C" uint64_t fwp_resume;
extern "C" void caveHapSleep();  // HV (#165354): haptic stream loop pacing
extern "C" uint64_t hv_loop, hv_exit;
extern "C" uint32_t hv_enable;
volatile LONG g_hvPaces = 0;  // HV: 1 ms sleeps inserted in the haptic stream loop
HANDLE g_hvTimer = nullptr;  // HV: own high-resolution timer (Sleep(1) is 15.6 ms without a 1 ms timer request)
// HV timing (#165630): the real pause per pass and the loop period (pass start to pass start), so a report proves the
// haptic stream keeps its pace, not only the CPU drop. Sums/max are per 30 s window (HvLogTick swaps them to 0).
volatile LONG64 g_hvPauseUs = 0, g_hvPeriodUs = 0;
volatile LONG g_hvPauseMaxUs = 0, g_hvPeriodMaxUs = 0, g_hvPeriods = 0;
static int g_hvState = 0;  // HV log (#165609): 0 = HV=0 in the ini, 1 = installed, 2 = HV=1 but NOT installed (stock loop)

struct Config {
    int mw = 0, rd = 0;
    int aw = 0;  // #751 KIDS worker-task waits (0 stock, 1 wait/wake, 2 = 1 + kick once per round)
    int ax = 0;  // #185491 AW extras SRJ + MWC (needs AW installed)
    int pd = 0;  // #185491 present-queue drain spin backoff
    int fc = 1, fcMaxCpus = 4;  // #185936 FewCoresOnly gate (0 off, 1 AX/PD/LW2, 2 + AW) + FewCores_MaxCpus
    int hv = 1;  // #165354 (report #193): HV sleeps 1 ms per pass of the PlayStation-pad haptic stream loop (stock: spins a core)
    int fwp = 0, fwpSpinUs = 200, fwpSleepUs = 100;  // #101247 frame-wait park (0 stock, 1 park, 2 measure-only)
    int fga = 0;  // #167320 FSR frame generation: FgAsync (frame interpolation on the FI proxy's async compute queue, not after the game frame on the game queue). Opt-in
    int fgu = 0;  // #170894 FSR frame generation: FgUiWait (game queue waits for the composite one Present older). Opt-in diagnostic, needs FgAsync 0
    int fgq = 1;  // #165005 FSR frame generation: FgQueue (extra real frames the game may queue). Default 1 since 1.8.72 (human #172592; was opt-in per #165815; Ally boss A/B #165789)
    int enabled = 1, log = 1, decryptWaitSec = 60;
    int w1 = 1, w2 = 1, p12 = 0, wk = 1, workerCap = 0, kidstsCapCpus = 0, as0 = 0;
    // worker wakes (1.3.0)
    int wakeStats = 0, ed = 0;
    int skipOds = 0;  // 1.7.45 [Debug] SkipDebugString (notes\game-logic-audit.md 4)
    // GitHub #215/#216 [Debug] ResetLog: log the result of every display reset (swapchain/device recreate); measurement only
    int rsLog = 1;
    // 1.6.0 (notes\cpu-hotspots-ally.md, notes\worker-jobs-opt.md): all opt-in, 0 = off / not installed
    int wg = 0, wgMaxPending = 1, wgWindowUs = 2000;
    int rwb = 0, spr = 0;
    // 1.7.23 LO (loadonly.cpp): GF/W6/RWb installed but on only inside 58A; *User = the keys as written in the ini
    int loadOnly = 0, rwbUser = 0;
    int iats = 1;  // #180786/#914 [Perf] IATS (undo the ASI loader IAT shims; default on since #203269); ini only, next launch
    int lc = 0, lw = 0;  // 1.7.14 (loading / game-logic; ini only, next launch)
    int mlm = 1, tsq = 1, tsm = 1, utm = 1;  // v1.9.18 streaming & cache spin-lock fixes (default ON)
    // Legacy FrameGenToggle=3 retains only the independent Proton FGC crash guard.
    int fgc = 0, fgToggle = 0;
    // v1.9.18 KIDS Job Scheduler Batch 1 (WF/J2 default ON; NS/PFG opt-in)
    int wf = 1, j2 = 1, ns = 0, pfg = 0;
    int nsPauses = 8, nsYieldEvery = 32;
};

// OS-auto keys (ini value -1): resolved here, logged right after the version line (the log is not open yet).
static std::string g_autoNote;
static std::string g_migrateNote;  // #155425 "ini migrate: KEY 0->N" lines (patch_defaults.h)
static bool IsWineHost() { return platform::IsWine(); }
Config LoadConfig() {
    Config c;
    std::wstring ini = SelfPathWithExt(L".ini");
    const wchar_t* f = ini.c_str();
    auto I = [&](const wchar_t* sec, const wchar_t* key, int def) { return (int)patchdef::SecIniInt(sec, key, def, f); };
    // -1 = auto by OS (one ini for Windows and Proton): wineV under Wine/Proton, winV on native Windows
    const bool wineHost = IsWineHost();
    auto A = [&](const wchar_t* sec, const wchar_t* key, int def, int wineV, int winV, const char* why) {
        const int raw = I(sec, key, def);
        if (raw >= 0) return raw;
        const int v = wineHost ? wineV : winV;
        char b[400];
        snprintf(b, sizeof(b), "  auto %ls = %d (%s: %s)\n", key, v, wineHost ? "Proton/Wine" : "native Windows", why);
        g_autoNote += b;
        return v;
    };
    ef::LoadCtx lc;
    lc.iniPath = f;
    lc.wine = wineHost;
    lc.controllerFeatures = ControllerFeaturesOn();
    lc.num = I;
    lc.log = &Log;
    lc.autoNum = A;
    lc.padLatency = [](const wchar_t* iniPath) { return padlat::Wanted(iniPath); };
    // a fix in its own file reads its keys at the place its keys have always been read (the reads can write log lines)
    c.enabled = I(L"General", L"Enabled", c.enabled);
    c.log = I(L"General", L"Log", c.log);
    c.decryptWaitSec = std::clamp(I(L"General", L"DecryptWaitSeconds", c.decryptWaitSec), 1, 600);
    c.w1 = I(L"Patches", L"W1", c.w1);
    c.w2 = I(L"Patches", L"W2", c.w2);
    effeatures::Load(lc, {&vrr::kVRR});
    // #169145: R1 / L1OnWine / FGOnWine shipped 0 and now ship -1 (auto); flip an upgraded ini's stale 0 once (patch_defaults.h)
    const std::string spinCutNote = patchdef::MigrateSpinCutDefaults(f);
    // Rewrite v2 one-time red-flag cleanup: turns off risky/experimental switches left ON in old INIs (RedFlagCleanV = 1).
    const std::string redFlagNote = patchdef::MigrateRedFlagOff(f);
    effeatures::Load(lc, {&framewaits::kR1, &framewaits::kL1, &framewaits::kF1, &fgopts::kFGC});
    c.fgc = I(L"Patches", L"FGC", c.fgc);
    c.fgToggle = I(L"Menu", L"FrameGenToggle", c.fgToggle);
    c.p12 = I(L"Patches", L"P12", c.p12);
    effeatures::Load(lc, {&jobwakes::kWK});
    c.wk = I(L"Patches", L"WK", c.wk);
    c.workerCap = I(L"Patches", L"WorkerCap", c.workerCap);
    // Walk-fix defaults (v1.8.19, Ally PASS #105500): KidstsCap defaults to 1 (a no-op on a full-affinity PC). Shipped
    // inis up to v1.8.18 wrote 0; flip an explicit 0 to 1 once and stamp WalkFixDefaultV = 1; with the marker present the key
    // is never touched again (a later manual 0 sticks).
    if (I(L"Patches", L"WalkFixDefaultV", 0) < 1) {
        if (I(L"Patches", L"KidstsCap", 1) == 0) WritePrivateProfileStringW(L"Patches", L"KidstsCap", L"1", f);
        WritePrivateProfileStringW(L"Patches", L"WalkFixDefaultV", L"1", f);
    }
    // MW default on (#185131 4C/4T Main PC +82% fps, flat on 4C/8T/6C/12T; regression #185146). Inis up to v1.8.97 shipped
    // MW = 0 (opt-in experiment); flip that exact 0 once and stamp MWDefaultV = 1; with the marker present a later manual 0 sticks.
    if (I(L"Patches", L"MWDefaultV", 0) < 1) {
        if (I(L"Patches", L"MW", 1) == 0) WritePrivateProfileStringW(L"Patches", L"MW", L"1", f);
        WritePrivateProfileStringW(L"Patches", L"MWDefaultV", L"1", f);
    }
    // AW default on (#185253 4C/4T Main PC +69% fps, 6C/12T +11%; regression GO #185330/#185444). Older inis can
    // hold AW = 0 (pre-v1.8.98 test builds); flip that exact 0 once and stamp AWDefaultV = 1; with the marker present a later manual 0 sticks.
    if (I(L"Patches", L"AWDefaultV", 0) < 1) {
        if (I(L"Patches", L"AW", 1) == 0) WritePrivateProfileStringW(L"Patches", L"AW", L"1", f);
        WritePrivateProfileStringW(L"Patches", L"AWDefaultV", L"1", f);
    }
    // Few-core waits default (#185491/#185936, v1.8.98 few-cores variant): AX, PD and LW = 2 ship on, gated by FewCoresOnly = 1 so
    // they apply only when the game may use at most FewCores_MaxCpus (4) CPUs (4C/4T +13% fps, stalls 55 s -> 12 s; 6+ cores
    // keep stock AX/PD and LW = 1). Inis up to v1.8.98-final held LW = 1 and no AX/PD/FewCoresOnly (test builds: 0); flip those
    // exact values once and stamp WaitsDefaultV = 1; with the marker present a later manual value sticks.
    if (I(L"Patches", L"WaitsDefaultV", 0) < 1) {
        if (I(L"Patches", L"LW", 2) == 1) WritePrivateProfileStringW(L"Patches", L"LW", L"2", f);
        if (I(L"Patches", L"AX", 1) == 0) WritePrivateProfileStringW(L"Patches", L"AX", L"1", f);
        if (I(L"Patches", L"PD", 1) == 0) WritePrivateProfileStringW(L"Patches", L"PD", L"1", f);
        if (I(L"Patches", L"FewCoresOnly", 1) == 0) WritePrivateProfileStringW(L"Patches", L"FewCoresOnly", L"1", f);
        WritePrivateProfileStringW(L"Patches", L"WaitsDefaultV", L"1", f);
    }
    // Handheld World shading default (#150571, human #150565 approved the look on the Ally itself; Ally ABBA #148868 stand
    // 38.7 -> 40.7 fps +5.0 %, move 31.4 -> 32.5 +3.4 %; VRS v3 measured only +1.4 % there, #150481): on a UMA / integrated
    // GPU (APU handhelds) turn World shading on (VrsCeiling 1 + VrsWideExclude 6, the menu's World shading toggle). Same
    // keys, no new setting. Only the shipped VRS-off values (0 / 0) are flipped, once; the marker VrsHandheldDefaultV = 1
    // makes a later manual Off stick. Discrete GPUs: marker only, nothing changes. Unknown GPU class: retried next boot.
    if (I(L"Perf", L"VrsHandheldDefaultV", 0) < 1) {
        const int uma = gpuopt::DefaultAdapterUma();
        if (uma >= 0) {
            const bool flip = uma == 1 && I(L"Perf", L"VrsCeiling", 0) == 0 && I(L"Perf", L"VrsWideExclude", 0) == 0;
            if (flip) {
                WritePrivateProfileStringW(L"Perf", L"VrsWideExclude", L"70", f);  // #151155 guard + characters sharp
                WritePrivateProfileStringW(L"Perf", L"VrsCeiling", L"1", f);
            }
            WritePrivateProfileStringW(L"Perf", L"VrsHandheldDefaultV", L"1", f);
            Log("VRS handheld default (#150571): default GPU %s -> %s", uma ? "UMA/integrated" : "discrete",
                flip ? "World shading ON (VrsCeiling 1, VrsWideExclude 70)" : "ini unchanged");
        } else {
            Log("VRS handheld default (#150571): GPU class unknown (no D3D12 device) - ini unchanged, retry next boot");
        }
    }
    if (I(L"Perf", L"VrsGuardFixV", 0) < 1) {
        const int ceil = I(L"Perf", L"VrsCeiling", 0);
        const int wide = I(L"Perf", L"VrsWideExclude", 0);
        const bool flip = (ceil == 1 || ceil == 2) && (wide == 0 || wide == 6);
        if (flip) WritePrivateProfileStringW(L"Perf", L"VrsWideExclude", L"70", f);
        WritePrivateProfileStringW(L"Perf", L"VrsGuardFixV", L"1", f);
        Log("VRS guard fix (#151155): %s (was %d)", flip ? "VrsWideExclude -> 70 (lights, effects, HUD and characters full rate)" : "ini unchanged", wide);
    }
    // VRS level 2 default (#190505, human #190501): World shading strength 2 (Selective high) on for discrete GPUs, fresh
    // installs and upgrades alike. Runs after the handheld default above so integrated GPUs keep their tested strength 4;
    // rule in vrsmenu::DefaultStrengthFlip. Only VRS-off inis (0 / 0, no Handheld preset) are flipped, once; the marker
    // VrsL2DefaultV = 1 makes a later manual Off stick. Unknown GPU class: retried next boot (same as the handheld default).
    if (I(L"Perf", L"VrsL2DefaultV", 0) < 1 && I(L"Perf", L"VrsHandheldDefaultV", 0) >= 1) {
        const int uma = gpuopt::DefaultAdapterUma();
        if (uma >= 0) {
            const bool flip = vrsmenu::DefaultStrengthFlip(I(L"Perf", L"VrsCeiling", 0), I(L"Perf", L"VrsWideExclude", 0),
                                                           extraperf::PresetWantsWorldShading(I(L"ExtraPerf", L"Preset", 0)), uma);
            if (flip) vrsmenu::SaveValues(vrsmenu::StrengthValues(vrsmenu::kDefaultStrength),
                                          [&](const wchar_t* sec, const wchar_t* key, const wchar_t* val) { WritePrivateProfileStringW(sec, key, val, f); });
            WritePrivateProfileStringW(L"Perf", L"VrsL2DefaultV", L"1", f);
            Log("VRS level 2 default (#190505): default GPU %s -> %s", uma ? "UMA/integrated" : "discrete",
                flip ? "World shading strength 2 ON (VrsCeiling 3, Selective high)" : "ini unchanged");
        } else {
            Log("VRS level 2 default (#190505): GPU class unknown (no D3D12 device) - ini unchanged, retry next boot");
        }
    }
    // Held attack fix default (human #143300): inis since v1.8.24 shipped [General] HoldKeyGap = 0 (opt-in). Mode 3 is live-proven
    // (Main PC keyboard late MA 7/16 -> 0/16, pad 9/16 -> 1/32, notes/hold-re-120730.md). Flip an explicit 0 once and stamp
    // HoldKeyGapDefaultV = 1 (same pattern as WalkFixDefaultV); with the marker present a later manual 0 sticks.
    // Runs here, before holdkeygap reads the key at install.
    if (I(L"Patches", L"HoldKeyGapDefaultV", 0) < 1) {
        if (GetPrivateProfileIntW(L"General", L"HoldKeyGap", 3, f) == 0) WritePrivateProfileStringW(L"General", L"HoldKeyGap", L"3", f);
        WritePrivateProfileStringW(L"Patches", L"HoldKeyGapDefaultV", L"1", f);
    }
    // Shipped-on CPU fixes (#155425, cause #155410): inis from older versions carry explicit AABB/J1/LK/BPO/DQ/MA = 0. Flip those 0s
    // to the shipped value once and stamp CpuFixDefaultV = 1 (same pattern as DSDefaultV); with the marker present a later manual 0
    // sticks. Runs before any of the six keys is read (here and drawprep DQ). Logged after the version line.
    g_migrateNote = patchdef::MigrateCpuFixDefaults(f) + spinCutNote + redFlagNote;
    // v2.0.16: PL ships 1; an upgraded ini's explicit PL = 0 flips once (PLDefaultV stamp; not on Proton). Before pj::Start.
    g_migrateNote += patchdef::MigratePLDefault(f, platform::IsWine());
    // 1.8.72 (#172164): AS, C419 and FgUiWait shipped 0 and now ship 1 (PC2 AS +2.4% #172002, C419 #172019, Ally FG
    // FgUiWait #172075). An ini already stamped CpuFixDefaultV = 1 never re-runs that list, so an upgraded install keeps the
    // stale shipped 0. Flip those explicit 0s once and stamp PerfDefaultV = 1, so a later manual 0 sticks.
    if (I(L"Patches", L"PerfDefaultV", 0) < 1) {
        if (GetPrivateProfileIntW(L"Patches", L"AS", -99999, f) == 0)
            g_migrateNote += patchdef::MigrateWrite(L"Patches", L"AS", L"1", f);
        if (GetPrivateProfileIntW(L"Patches", L"C419", -99999, f) == 0)
            g_migrateNote += patchdef::MigrateWrite(L"Patches", L"C419", L"1", f);
        if (GetPrivateProfileIntW(L"Patches", L"FgUiWait", -99999, f) == 0)
            g_migrateNote += patchdef::MigrateWrite(L"Patches", L"FgUiWait", L"1", f);
    }
    // 1.8.72 (#172601): FgQueue shipped 0 and now ships 1 (human #172592; Ally FG input lag 109 -> 68 ms #165789). Its own step 2,
    // so an ini already stamped PerfDefaultV = 1 by an earlier 1.8.72 candidate still gets it once; a later manual 0 sticks.
    if (I(L"Patches", L"PerfDefaultV", 0) < 2) {
        if (GetPrivateProfileIntW(L"Patches", L"FgQueue", -99999, f) == 0)
            g_migrateNote += patchdef::MigrateWrite(L"Patches", L"FgQueue", L"1", f);
        WritePrivateProfileStringW(L"Patches", L"PerfDefaultV", L"2", f);
    }
    // human #188739: TG switched off once for everyone (GH #256); TGDefaultV stamp keeps a later manual 1. Runs before TG is read.
    g_migrateNote += patchdef::MigrateTGOff(f);
    // GH #258: RD and PrioFix shipped 0 and now ship -1 (auto: on on <= 4 physical cores, off above).
    // GH #269: PoolConsolidate caused 100%-CPU TrySync/slot-3 freezes on 4-core CPUs, so FewCoreOptDefaultV = 2
    // disables it by default (0) and flips legacy -1 -> 0 once; an explicit manual 1 still sticks.
    if (I(L"Patches", L"FewCoreOptDefaultV", 0) < 1) {
        if (GetPrivateProfileIntW(L"Patches", L"RD", -99999, f) == 0)
            g_migrateNote += patchdef::MigrateWrite(L"Patches", L"RD", L"-1", f);
        if (GetPrivateProfileIntW(L"Patches", L"PrioFix", -99999, f) == 0)
            g_migrateNote += patchdef::MigrateWrite(L"Patches", L"PrioFix", L"-1", f);
        WritePrivateProfileStringW(L"Patches", L"FewCoreOptDefaultV", L"1", f);
    }
    if (I(L"Patches", L"FewCoreOptDefaultV", 0) < 2) {
        if (GetPrivateProfileIntW(L"Patches", L"PoolConsolidate", -99999, f) < 0)
            g_migrateNote += patchdef::MigrateWrite(L"Patches", L"PoolConsolidate", L"0", f);
        WritePrivateProfileStringW(L"Patches", L"FewCoreOptDefaultV", L"2", f);
    }
    // #180459: [GpuOpt] Barriers shipped 2 (1.8.2-1.8.90: hooks installed with batching off) and now ships 0 (no idle
    // command-list hooks on the replay thread; Main PC profile 1.8% of it -> 0, the menu row still installs them live).
    // Step 4: an upgraded ini's explicit shipped 2 flips once; a later manual 1 or 2 sticks. Runs before gpuopt::Start.
    if (I(L"Patches", L"PerfDefaultV", 0) < 4) {
        if (GetPrivateProfileIntW(L"GpuOpt", L"Barriers", -99999, f) == 2)
            g_migrateNote += patchdef::MigrateWrite(L"GpuOpt", L"Barriers", L"0", f);
        WritePrivateProfileStringW(L"Patches", L"PerfDefaultV", L"4", f);
    }
    // KidstsCap (#102935, default 1 since v1.8.19): size the job pools for the CPUs the game may actually use. 1 = the process affinity
    // mask at boot, N >= 2 = treat the machine as N CPUs (rigs that set affinity after launch). Only when WorkerCap = 0
    // and the count is below the logical CPU count; becomes WorkerCap = max(6, count) because the engine's own pool base
    // is clamp(logical, 6, 32) (a real 4-core CPU gets base 6). notes/walk-hitch-102842.md.
    {
        const int kc = I(L"Patches", L"KidstsCap", 1);
        if (kc > 0 && c.workerCap == 0) {
            DWORD_PTR pm = 0, sm = 0;
            int n = kc;
            if (kc == 1) {
                n = 0;  // affinity unreadable -> skip (no WorkerCap), logged via kidstsCapCpus = -1
                if (GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm))
                    for (DWORD_PTR m = pm; m; m &= m - 1) ++n;
                else
                    n = -1;
            }
            const int logical = (int)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
            if (n >= 1 && n < logical) c.workerCap = std::clamp(n, 6, 31) < logical ? std::clamp(n, 6, 31) : 0;
            c.kidstsCapCpus = n;
        }
    }
    c.as0 = I(L"Patches", L"AS0", c.as0);
    effeatures::Load(lc, {&framewaits::kW3});
    effeatures::Load(lc, {&cpucaves::kB, &cpucaves::kPP, &cpucaves::kFPC, &cpucaves::kAABB, &cpucaves::kM1, &cpucaves::kM2, &cpucaves::kM2S, &fgopts::kFGQ, &fgopts::kFGA, &fgopts::kFGU});
    c.fgq = std::clamp(I(L"Patches", L"FgQueue", c.fgq), 0, 2);
    c.fga = std::clamp(I(L"Patches", L"FgAsync", 0), 0, 1);
    c.fgu = std::clamp(I(L"Patches", L"FgUiWait", 0), 0, 1);
    effeatures::Load(lc, {&cpucaves::kJ1, &cpucaves::kX1, &cpucaves::kE1});
    effeatures::Load(lc, {&kidswaits::kRD, &kidswaits::kMW, &kidswaits::kAW, &kidswaits::kAX, &kidswaits::kPD, &haptics::kHV, &kidswaits::kFWP});
    c.rd = std::clamp(I(L"Patches", L"RD", -1), -1, 1);  // startup-only paired renderer drain (-1 = auto on <= FewCores_MaxCpus physical cores)
    c.mw = I(L"Patches", L"MW", 1);  // default on (#185146); 0 = stock, never Auto
    c.aw = std::clamp(I(L"Patches", L"AW", 1), 0, 2);  // #751 default on (#185444); 0 = stock, never Auto
    c.ax = std::clamp(I(L"Patches", L"AX", 1), 0, 1);  // #185491; default 1, gated by FewCoresOnly (#185936)
    c.pd = std::clamp(I(L"Patches", L"PD", 1), 0, 1);  // #185491; default 1, gated by FewCoresOnly (#185936)
    c.fc = std::clamp(I(L"Patches", L"FewCoresOnly", 1), 0, 2);  // #185936; default 1 (gated waits only on few cores)
    c.fcMaxCpus = std::clamp(I(L"Tuning", L"FewCores_MaxCpus", 4), 1, 64);
    c.hv = I(L"Patches", L"HV", c.hv) ? 1 : 0;
    c.fwp = I(L"Patches", L"FWP", 0);  // explicit opt-in, never Auto
    c.fwpSpinUs = std::clamp(I(L"Patches", L"FWP_SpinUs", 200), 0, 2000);
    c.fwpSleepUs = std::clamp(I(L"Patches", L"FWP_SleepUs", 100), 20, 1000);
    effeatures::Load(lc, {&presentwaits::kW6, &cpucaves::kS1});
    effeatures::Load(lc, {&latency::kIK, &latency::kTS});
    effeatures::Load(lc, {&jobwakes::kWS, &jobwakes::kED});
    c.wakeStats = I(L"Patches", L"WakeStats", c.wakeStats);
    c.ed = I(L"Patches", L"ED", c.ed);
    effeatures::Load(lc, {&presentwaits::kGF, &presentwaits::kWL});
    c.rsLog = I(L"Debug", L"ResetLog", c.rsLog);
    c.skipOds = I(L"Debug", L"SkipDebugString", c.skipOds);
    effeatures::Load(lc, {&jobwakes::kWG, &vrr::kTG});
    c.wg = I(L"Patches", L"WG", c.wg);
    effeatures::Load(lc, {&framewaits::kDS});
    effeatures::Load(lc, {&objopt::kLK, &objopt::kMA, &objopt::kBPO, &cpucaves::kCP, &cpucaves::kSPF, &cpucaves::kMQ, &cpucaves::kPT1, &cpucaves::kDL});
    effeatures::Load(lc, {&jobwakes::kRWb, &cpucaves::kESM1, &cpucaves::kMPCS, &cpucaves::kGL1});
    c.rwb = I(L"Patches", L"RWb", c.rwb);
    c.spr = I(L"Patches", L"SPR", c.spr);
    c.iats = I(L"Perf", L"IATS", c.iats);
    effeatures::Load(lc, {&loaderwaits::kLC, &loaderwaits::kLW, &loaderwaits::kMLM, &loaderwaits::kTSQ, &loaderwaits::kTSM, &loaderwaits::kUTM});
    c.lc = I(L"Patches", L"LC", c.lc);
    c.lw = std::clamp(I(L"Patches", L"LW", c.lw), 0, 2);  // 2 = signal once per armed wait (#185491)
    c.mlm = I(L"Patches", L"MLM", c.mlm);
    c.tsq = I(L"Patches", L"TSQ", c.tsq);
    c.tsm = I(L"Patches", L"TSM", c.tsm);
    c.utm = I(L"Patches", L"UTM", c.utm);
    c.wgMaxPending = std::clamp(I(L"Tuning", L"WG_MaxPending", c.wgMaxPending), 1, 8);
    c.wgWindowUs = std::clamp(I(L"Tuning", L"WG_WindowUs", c.wgWindowUs), 100, 100000);
    effeatures::Load(lc, {&jobwakes::kWF, &jobwakes::kJ2, &jobwakes::kNS, &jobwakes::kPFG, &objopt::kSFA, &objopt::kSFB, &objopt::kLRL, &objopt::kOPF, &objopt::kOBJN});
    c.wf = I(L"Patches", L"WF", c.wf);
    c.j2 = I(L"Patches", L"J2", c.j2);
    c.ns = I(L"Patches", L"NS", c.ns);
    c.pfg = I(L"Patches", L"PFG", c.pfg);
    c.nsPauses = std::clamp(I(L"Tuning", L"NS_Pauses", c.nsPauses), 0, 256);
    c.nsYieldEvery = std::clamp(I(L"Tuning", L"NS_YieldEvery", c.nsYieldEvery), 0, 4096);
    c.loadOnly = I(L"Patches", L"LoadOnlyCpuFixes", c.loadOnly);
    presentwaits::ApplyLoadOnly(c.loadOnly != 0);
    c.rwbUser = c.rwb;
    if (c.loadOnly) c.rwb = 0;  // RWb goes to loadonly's cave
    if (!ControllerFeaturesOn()) c.hv = 0;  // human 2026-12-13: the game reads its pads at the stock time, on stock code
    return c;
}

// ---- patch-site primitives: patcher.{h,cpp} (rewrite M3 step 2) ------------------------------------------------
using patcher::Nt;
using patcher::Range;
using patcher::Pattern;
using patcher::ParsePattern;
using patcher::FindPattern;
using patcher::Rel32;
std::vector<Range> ExecRanges() { return patcher::ExecRanges(g_base); }

void* TargetFn(gen::Target t) {
    static void* const kFns[gen::kTargetCount] = {
        nullptr,
#define GEN_TARGET_FN(n) (void*)&n,
        GEN_FOR_EACH_TARGET(GEN_TARGET_FN)
#undef GEN_TARGET_FN
    };
    return (size_t)t < (size_t)gen::kTargetCount ? kFns[(size_t)t] : nullptr;
}

constexpr int kLastTarget = gen::kTargetCount - 1;  // trampolines are written for every generated Target (1.7.2 SPR hung when this list stopped early)
static_assert(0x40 + kTrampSize * (kLastTarget + 1) <= kNearSize, "trampolines must fit the near page");

uint8_t* Trampoline(gen::Target t) { return g_near + kTrampOff + kTrampSize * (size_t)t; }

void WriteTrampolines() {
    for (int t = 1; t <= kLastTarget; ++t) {
        uint8_t* p = Trampoline((gen::Target)t);
        const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};  // jmp qword ptr [rip+0]
        memcpy(p, jmp, 6);
        uint64_t a = (uint64_t)(uintptr_t)TargetFn((gen::Target)t);
        memcpy(p + 6, &a, 8);
        p[14] = 0xCC;
        p[15] = 0xCC;
    }
    FlushInstructionCache(GetCurrentProcess(), g_near, kNearSize);
}

// ---- site resolution: patcher.{h,cpp} --------------------------------------------------------------------------
using patcher::Item;
bool Resolve(const gen::Site& s, const std::vector<Range>& ranges, bool known, Item& it) {
    if (!patcher::Resolve(g_base, s, ranges, known, it, Log)) return false;
    it.seen.assign(it.addr, it.addr + s.len);
    return true;
}
// #330: what the out-of-date note still names on another game build: the EngineFix features in <asi>.skipped.txt
// ("skipped, pattern not found: EngineFix <feature> (...)"), comma separated, "" = none
static std::string SkippedFeatureList() {
    std::string out;
    if (!g_pskip.path[0]) return out;
    HANDLE h = CreateFileW(g_pskip.path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return out;
    std::string text(64 * 1024, '\0');
    DWORD got = 0;
    const BOOL ok = ReadFile(h, text.data(), (DWORD)text.size(), &got, nullptr);
    CloseHandle(h);
    if (!ok) return out;
    text.resize(got);
    const std::string pre = PSKIP_PREFIX "EngineFix ";
    std::vector<std::string> seen;
    for (size_t at = text.find(pre); at != std::string::npos; at = text.find(pre, at + 1)) {
        const size_t s = at + pre.size(), e = text.find_first_of("(\r\n", s);
        std::string f = text.substr(s, (e == std::string::npos ? text.size() : e) - s);
        while (!f.empty() && f.back() == ' ') f.pop_back();
        if (f.empty() || f.find(PSKIP_ADDR_TAG) != std::string::npos) continue;
        if (std::find(seen.begin(), seen.end(), f) != seen.end()) continue;
        seen.push_back(f);
        out += out.empty() ? f : ", " + f;
    }
    return out;
}
static bool g_knownBuild = false;  // #330: DepsOk checks fixed RVAs on the known build, patterns elsewhere
bool DepsOk(const char* group) { return patcher::DepsOk(g_base, group, g_knownBuild, Log); }
// #anybuild: set once gamerva::Verify ran (the code is decrypted): a game-address lookup on another build is only made after
// it - before that a lookup can still read 0 on encrypted code (such a miss is not kept, shared/gamerva_impl.h)
static volatile LONG s_rvaReady = 0;
static const char* const kAnyBuildTitlegate[] = {"titlegate.h", "titlegate_core.h", nullptr};  // TITLEGATE's address files
// #anybuild: a boot-time patches.json site (P12 / WC / AS0) on another DLC2 build, found by its pattern in the executable
// sections, scanned directly (never through the gamerva cache: the code may still be encrypted). 0 = not there yet (still
// encrypted: try again), 1 = found (*at = the site), 2 = not unique, -1 = no pattern. The caller still compares the original
// bytes before writing.
static int BootSiteFind(const gen::Site* s, uint8_t** at) {
    Pattern p;
    if (!s || !s->pattern || !ParsePattern(s->pattern, p)) return -1;
    uint8_t* f = nullptr;
    const int n = FindPattern(p, ExecRanges(), &f);
    if (n == 1) *at = f + s->offset;
    return n;
}

// #194914: an address an experimental prep stores for its cave (jump / call / data slot). On a build other than v2.02 Grva() is 0
// when the rvas.json pattern is missing or not unique, and g_base + 0 is the PE header: the cave would jump into or read it.
// Not found -> log + Report line, the group stays off (prep returns false). On v2.02 out = g_base + rva, as before.
bool GameAddr(uint32_t rva, uint64_t& out, const char* group, const char* iniName = nullptr) {
    if (!Grva(rva)) {
        Log("%s: game address %X not found on this game build - group skipped, stock retained", group, rva);
        char f[96];
        snprintf(f, sizeof f, "%s (game address %X)", group, rva);
        PSkip_Off("EngineFix", f, iniName ? iniName : group);
        return false;
    }
    out = (uint64_t)(uintptr_t)(g_base + Grva(rva));
    return true;
}


// ---- WS: 30 s wake summary. Real SetEvents per site, worker sleeps (per pool), wake checks at 40A4C split by the caller
// of JobWorkerPoll 40800, and the waste estimate from notes\worker-power.md: wasted ~= sleeps - checks from 3FE14 (a
// worker that wakes and goes straight back to sleep did one 3FE14 round that found nothing).
double g_sprTicksPerUs = 0.0;
void SprLog() {
    static uint64_t pgN, pgS, puN, puS, pgSl, puSl;
    const uint64_t gN = spr_gN, gS = spr_gSum, gM = spr_gMax, gSl = spr_gSlow, uN = spr_uN, uS = spr_uSum, uM = spr_uMax, uSl = spr_uSlow;
    const double t = g_sprTicksPerUs > 0 ? g_sprTicksPerUs : 1.0;
    auto avg = [&](uint64_t s, uint64_t n) { return n ? (double)s / (double)n / t : 0.0; };
    Log("stats spr: runtime gfx PSO creates %llu (+%llu in 30 s, avg %.0f us, max %.0f us, >=1 ms: %llu) | "
        "upload-heap dedicated fallbacks %llu (+%llu in 30 s, avg %.0f us, max %.0f us, >=1 ms: %llu)",
        (unsigned long long)gN, (unsigned long long)(gN - pgN), avg(gS - pgS, gN - pgN), (double)gM / t, (unsigned long long)gSl,
        (unsigned long long)uN, (unsigned long long)(uN - puN), avg(uS - puS, uN - puN), (double)uM / t, (unsigned long long)uSl);
    pgN = gN; pgS = gS; puN = uN; puS = uS; pgSl = gSl; puSl = uSl;
    (void)pgSl; (void)puSl;
}

void WakeStatsLog() {
    static uint64_t pSet[6], pSleeps, pPool[64], pChk[4], pEdK, pEdS;
    static bool init = false;
    uint64_t set[6], pool[64], chk[4];
    for (int i = 0; i < 6; ++i) set[i] = ws_set[i * 8];
    for (int i = 0; i < 64; ++i) pool[i] = ws_sleepPool[i];
    for (int i = 0; i < 4; ++i) chk[i] = ws_chk[i * 8];
    const uint64_t sleeps = ws_sleeps, edK = ed_kicked, edS = ed_skipped;
    if (init) {
        auto r = [](uint64_t a, uint64_t b) { return (unsigned long long)((a - b) / 30); };
        unsigned long long setAll = 0;
        for (int i = 0; i < 6; ++i) setAll += r(set[i], pSet[i]);
        // the five busiest pools
        int idx[64];
        for (int i = 0; i < 64; ++i) idx[i] = i;
        std::sort(idx, idx + 64, [&](int a, int b) { return pool[a] - pPool[a] > pool[b] - pPool[b]; });
        char pools[160] = "";
        size_t o = 0;
        for (int k = 0; k < 5 && pool[idx[k]] != pPool[idx[k]]; ++k)
            o += (size_t)snprintf(pools + o, sizeof(pools) - o, "%s%d:%llu", k ? " " : "", idx[k], r(pool[idx[k]], pPool[idx[k]]));
        const long long wasted = (long long)r(sleeps, pSleeps) - (long long)r(chk[0], pChk[0]);
        Log("stats wakes/s: SetEvent %llu (pop chain 40B0A %llu, task 40D2F %llu, wake-one 48C6B %llu / 48D06 %llu / 48DEC %llu, "
            "forward 48E3C %llu) | worker sleeps %llu (pools id:n %s) | wake checks by caller 3FE14 %llu, 403A0 %llu, "
            "207200 %llu, other %llu | wasted ~ %lld | ED Disp kicks %llu, skipped %llu",
            setAll, r(set[0], pSet[0]), r(set[1], pSet[1]), r(set[2], pSet[2]), r(set[3], pSet[3]), r(set[4], pSet[4]),
            r(set[5], pSet[5]), r(sleeps, pSleeps), pools, r(chk[0], pChk[0]), r(chk[1], pChk[1]), r(chk[2], pChk[2]),
            r(chk[3], pChk[3]), wasted, r(edK, pEdK), r(edS, pEdS));
    }
    init = true;
    memcpy(pSet, set, sizeof(set));
    memcpy(pPool, pool, sizeof(pool));
    memcpy(pChk, chk, sizeof(chk));
    pSleeps = sleeps;
    pEdK = edK;
    pEdS = edS;
}

// ---- gpuopt status: StatusLine() reports rates since its previous call, so only this thread calls it (every 2 s) and
// the mod menu reads the cached copy.
SRWLOCK g_gpuStatusLock = SRWLOCK_INIT;
char g_gpuStatus[256] = "";
void GpuOptRefresh() {
    if (gpuopt::GetState() == gpuopt::State::Off) return;
    char b[256];
    gpuopt::StatusLine(b, sizeof(b));
    AcquireSRWLockExclusive(&g_gpuStatusLock);
    snprintf(g_gpuStatus, sizeof(g_gpuStatus), "%s", b);
    ReleaseSRWLockExclusive(&g_gpuStatusLock);
}
const char* GpuOptStatus(char* buf, size_t n) {
    AcquireSRWLockShared(&g_gpuStatusLock);
    snprintf(buf, n, "%s", gpuopt::GetState() == gpuopt::State::Off ? "" : g_gpuStatus[0] ? g_gpuStatus : gpuopt::StateName(gpuopt::GetState()));
    ReleaseSRWLockShared(&g_gpuStatusLock);
    return buf;
}


bool BuildRepl(Item& it) {
    const gen::Site& s = *it.s;
    std::vector<uint8_t>& r = it.repl;
    r.clear();
    if (s.kind == gen::Kind::Bytes) {
        r.assign(s.repl, s.repl + s.len);
        // 1.7.30 LC = N: manager A `sbb r15,r15; and r15,imm8; add r15,imm8` -> and -(N-1), add N (boot flag 1 still gives 1,
        // 0 gives N); manager B `mov eax,imm32` -> N. patches.json holds N = 16; test_patterns proves the arithmetic 11..64.
        if (g_lcCapWanted != 16 && g_lcCapWanted >= 11 && g_lcCapWanted <= 64) {
            if (!strcmp(s.id, "LCa") && s.len == 12) {
                r[3] = (uint8_t)(int8_t)(1 - g_lcCapWanted);
                r[11] = (uint8_t)g_lcCapWanted;
            } else if (!strcmp(s.id, "LCb") && s.len == 5) {
                r[1] = (uint8_t)g_lcCapWanted;
            }
        }
        return true;
    }
    if (s.kind == gen::Kind::VPtr) {  // aligned data pointer -> the cave itself (no trampoline needed)
        const uint64_t p = (uint64_t)(uintptr_t)TargetFn(s.target);
        if (!p || s.len != 8) return false;
        for (int k = 0; k < 8; ++k) r.push_back((uint8_t)(p >> (8 * k)));
        return true;
    }
    if (s.kind == gen::Kind::Call || s.kind == gen::Kind::Jmp) {
        const bool jmp = s.kind == gen::Kind::Jmp;
        const int at = jmp ? 0 : s.callAt;
        for (int k = 0; k < at; ++k) r.push_back(0x90);
        int32_t rel;
        if (!Rel32(it.addr + at + 5, Trampoline(s.target), &rel)) return false;
        r.push_back(jmp ? 0xE9 : 0xE8);
        for (int k = 0; k < 4; ++k) r.push_back((uint8_t)(rel >> (8 * k)));
        static const uint8_t pad1[] = {0x90}, pad2[] = {0x66, 0x90}, pad3[] = {0x0F, 0x1F, 0x00},
                             pad5[] = {0x0F, 0x1F, 0x44, 0x00, 0x00};
        int pad = s.len - at - 5;
        const uint8_t* pp = nullptr;
        switch (pad) {
            case 0: break;
            case 1: pp = pad1; break;
            case 2: pp = pad2; break;
            case 3: pp = pad3; break;
            case 4: { static const uint8_t pad4[] = {0x0F,0x1F,0x40,0x00}; pp = pad4; break; }
            case 5: pp = pad5; break;
            default: return false;
        }
        if (pp) r.insert(r.end(), pp, pp + pad);
        return (int)r.size() == s.len;
    }
    if (s.kind == gen::Kind::RipLoad) {
        auto nd = reinterpret_cast<NearData*>(g_near);
        const void* slot = nullptr;
        switch (s.data) {
            case gen::Data::ticks120: slot = (const void*)&nd->ticks120; break;
            case gen::Data::ticks60: slot = (const void*)&nd->ticks60; break;
            case gen::Data::r1Timeout: slot = (const void*)&nd->r1Timeout; break;
            default: return false;
        }
        int32_t rel;
        if (!Rel32(it.addr + 6, slot, &rel)) return false;
        r.push_back(s.opcode[0]);
        r.push_back(s.opcode[1]);
        for (int k = 0; k < 4; ++k) r.push_back((uint8_t)(rel >> (8 * k)));
        return s.len == 6;
    }
    return false;
}

// ---- site writers ----------------------------------------------------------------------------------------------
// A group's sites are written by one of two writers (rewrite M3 D-F3; before, ApplyBatch compared the group name):
// - Frozen: toolhelp thread list, suspend every other thread, retry while any is stopped strictly inside a site (a
//   thread exactly at a site start, or at its end, is at an instruction boundary in both encodings), plain writes,
//   read-back after resume.
// - Census (MW, RD): kernel thread enumeration (NtGetNextThread) for both the retained handles and a bounded census
//   while frozen; any thread it cannot account for rejects the attempt; meshletwait::Publish writes, reads back and
//   rolls back before resume; an uncertain publication is never retried and is reported through *uncertain.
// No heap / CRT / loader use while threads are suspended. Both take the caller's FreezeGuard: no other module may be suspending threads.
enum class Writer { Frozen, Census };

using NextThreadFn = LONG(NTAPI*)(HANDLE, HANDLE, ACCESS_MASK, ULONG, ULONG, PHANDLE);

struct MWInstallDiag {
    unsigned snapshot=0, open=0, owner=0, suspend=0, context=0, rip=0;
    unsigned census=0, censusApi=0, censusUnknown=0, censusBound=0, original=0, rollback=0;
    unsigned terminated=0; DWORD terminatedTid=0;
    DWORD tid=0, error=0; ULONG status=0; uintptr_t ip=0;
    const char* stage="none"; const char* site="none";
};

// One Frozen attempt: true when every item was written. *stop = a store faulted (never retry it). codepatch::FrozenTry resumes every
// thread in that case too.
bool FrozenAttempt(const codepatch::FreezeGuard& freeze, std::vector<Item*>& items, bool* stop) {
    auto clash = [&](uintptr_t rip) {
        for (const Item* it : items)
            if (rip > (uintptr_t)it->addr && rip < (uintptr_t)it->addr + it->s->len) return true;
        return false;
    };
    auto write = [&] {
        for (Item* it : items) {
            if (it->s->kind == gen::Kind::VPtr)  // vtable slot: one aligned 8-byte store
                InterlockedExchange64(reinterpret_cast<volatile LONG64*>(it->addr), *reinterpret_cast<const LONG64*>(it->repl.data()));
            else
                memcpy(it->addr, it->repl.data(), it->repl.size());
        }
        FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    };
    const int r = codepatch::FrozenTry(freeze, clash, write);
    if (r < 0) *stop = true;
    return r > 0;
}

// One Census attempt: true when meshletwait::Publish applied every site. *stop = the publication is uncertain
// (never retry it).
bool CensusAttempt(const codepatch::FreezeGuard&, std::vector<Item*>& items, std::vector<meshletwait::Site>& mwSites, NextThreadFn nextThread,
                   DWORD self, DWORD pid, MWInstallDiag& md, bool* uncertain, bool* stop) {
    std::vector<HANDLE> hs;
    std::vector<DWORD> tids;
    // Use the same kernel enumeration for the initial retained handles
    // and the frozen census. Toolhelp can omit a thread the kernel sees.
    // Retain returned handles directly rather than reopening a reusable TID.
    {
        HANDLE previous = nullptr;
        bool previousRetained = false, complete = false;
        const ULONGLONG snapshotStart = GetTickCount64();
        for (unsigned n = 0; n < 4096 && GetTickCount64() - snapshotStart < 100; ++n) {
            HANDLE current = nullptr;
            const LONG status = nextThread(GetCurrentProcess(), previous,
                SYNCHRONIZE | THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, 0, 0, &current);
            if (previous && !previousRetained) CloseHandle(previous);
            previous = current;
            previousRetained = false;
            if (static_cast<ULONG>(status) == 0x8000001Au) { complete = true; break; }
            if (status != 0 || !current) {
                ++md.open; md.stage="NativeSnapshotApi"; md.status=static_cast<ULONG>(status); break;
            }
            const DWORD tid = GetThreadId(current);
            const DWORD state = WaitForSingleObject(current, 0);
            if (state == WAIT_OBJECT_0) {++md.terminated;md.terminatedTid=tid;continue;}
            if (state != WAIT_TIMEOUT) {++md.open;md.stage="NativeSnapshotWait";md.tid=tid;md.error=GetLastError();break;}
            if (!tid || GetProcessIdOfThread(current) != pid) {
                ++md.owner; md.stage="NativeSnapshotOwner"; md.tid=tid; md.error=GetLastError(); break;
            }
            if (tid == self) continue; // cursor handle closed only after the next query
            hs.push_back(current);
            tids.push_back(tid);
            previousRetained = true;
        }
        if (previous && !previousRetained) CloseHandle(previous);
        if (!complete) {
            ++md.snapshot;
            for (HANDLE h : hs) CloseHandle(h);
            return false;
        }
    }
    std::vector<uint8_t> suspended(hs.size(), 0);
    bool written = false, publishing = false;
    // ---- frozen section: no allocation from here until resume ----
    auto frozen = [&] {
    for (size_t i = 0; i < hs.size(); ++i) {
        const DWORD state=WaitForSingleObject(hs[i],0);
        if(state==WAIT_OBJECT_0){suspended[i]=2;++md.terminated;md.terminatedTid=tids[i];continue;}
        if(state!=WAIT_TIMEOUT){++md.suspend;md.stage="PreSuspendWait";md.error=GetLastError();md.tid=tids[i];continue;}
        suspended[i] = (SuspendThread(hs[i]) != (DWORD)-1);
        if(!suspended[i]){
            const DWORD suspendError=GetLastError();
            if(WaitForSingleObject(hs[i],0)==WAIT_OBJECT_0){suspended[i]=2;++md.terminated;md.terminatedTid=tids[i];}
            else {++md.suspend;md.stage="SuspendThread";md.error=suspendError;md.tid=tids[i];}
        }
    }
    bool clash = std::find(suspended.begin(), suspended.end(), 0) != suspended.end();
    for (size_t i = 0; i < hs.size() && !clash; ++i) {
        if (suspended[i] != 1) continue;
        CONTEXT ctx{};
        ctx.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(hs[i], &ctx)) {clash = true;++md.context;md.stage="GetThreadContext";md.error=GetLastError();md.tid=tids[i];continue;}
        for (Item* it : items) {
            uintptr_t a = (uintptr_t)it->addr;
            if (ctx.Rip > a && ctx.Rip < a + it->s->len) {clash = true;++md.rip;md.stage="RipInsideSite";md.tid=tids[i];md.ip=ctx.Rip;md.site=it->s->id;break;}
        }
    }
    if (!clash) {
        ++md.census;
        // Kernel-only bounded census: detect threads born between the initial
        // native snapshot and suspension. No allocation/loader while frozen.
        HANDLE previous = nullptr;
        bool complete = false, censusRejected = false;
        const ULONGLONG censusStart = GetTickCount64();
        for (unsigned n = 0; n < 4096 && GetTickCount64() - censusStart < 100; ++n) {
            HANDLE current = nullptr;
            const LONG status = nextThread(GetCurrentProcess(), previous,
                SYNCHRONIZE | THREAD_QUERY_LIMITED_INFORMATION, 0, 0, &current);
            if (previous) CloseHandle(previous);
            previous = current;
            if (static_cast<ULONG>(status) == 0x8000001Au) { complete = true; break; } // NO_MORE_ENTRIES
            if (status != 0 || !current) {++md.censusApi;md.stage="CensusApi";md.status=static_cast<ULONG>(status);censusRejected=true;break;}
            const DWORD observedTid=GetThreadId(current);
            const DWORD state=WaitForSingleObject(current,0);
            if(state==WAIT_OBJECT_0){++md.terminated;md.terminatedTid=observedTid;continue;}
            if(state!=WAIT_TIMEOUT){++md.censusApi;md.stage="CensusWait";md.tid=observedTid;md.error=GetLastError();censusRejected=true;break;}
            if (!meshletwait::KnownThread(observedTid, self, tids.data(), tids.size())) {++md.censusUnknown;md.stage="CensusUnknownThread";md.tid=observedTid;md.error=observedTid?0:GetLastError();censusRejected=true;break;}
        }
        if (previous) CloseHandle(previous);
        if (!complete) {clash = true;if(!censusRejected){++md.censusBound;md.stage="CensusTimeOrCountBound";}}
    }
    if (!clash) {
        bool originalMismatch=false;
        for(Item* it:items) if(memcmp(it->addr,it->s->orig,it->repl.size())){originalMismatch=true;++md.original;md.stage="OriginalMismatch";md.site=it->s->id;}
        publishing = true;
        const auto result = meshletwait::Publish(mwSites.data(), mwSites.size(), [&]() {
            return FlushInstructionCache(GetCurrentProcess(), nullptr, 0) != FALSE;
        });
        written = result == meshletwait::Publication::Applied;
        if(!written && !originalMismatch){++md.rollback;md.stage="PublicationRollback";}
        *uncertain = result == meshletwait::Publication::Uncertain;
        if (*uncertain) *stop = true; // never retry an uncertain write
    }
    };
    if (!codepatch::RunCaught(frozen)) {  // a fault in there must not leave the game stopped: the resume below runs either way
        written = false;
        *stop = true;
        *uncertain = publishing;
        md.stage = "Fault";
    }
    for (size_t i = 0; i < hs.size(); ++i)
        if (suspended[i] == 1) ResumeThread(hs[i]);
    // ---- end frozen section ----
    for (HANDLE h : hs) CloseHandle(h);
    return written;
}

// Writes a group's sites with the given writer. Census needs `uncertain` (the group's publication flag).
bool ApplyBatch(const char* name, std::vector<Item*>& items, Writer writer, bool* uncertain) {
    if (items.empty()) return true;
    for (Item* it : items)  // two groups can share a place (AWK / FWP): the second must not write over the first
        if (memcmp(it->addr, it->seen.data(), it->seen.size()) != 0) {
            Log("%s: %s at RVA %X no longer has the bytes it was found with (another option already changed this place) - group skipped, nothing written",
                name, it->s->id, (unsigned)(it->addr - g_base));
            return false;
        }
    const bool census = writer == Writer::Census;
    NextThreadFn nextThread = nullptr;
    if (census) {
        HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        nextThread = nt ? reinterpret_cast<NextThreadFn>(GetProcAddress(nt, "NtGetNextThread")) : nullptr;
        if (!nextThread) { Log("%s: kernel thread census unavailable; stock retained", name); return false; }
    }
    for (Item* it : items)
        if (!BuildRepl(*it)) { Log("%s: cannot encode %s (out of rel32 range?) - group skipped", name, it->s->id); return false; }

    std::vector<meshletwait::Site> mwSites;
    if (census) for (Item* it : items) mwSites.push_back({it->addr, it->s->orig, it->repl.data(), it->repl.size()});
    const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    MWInstallDiag md;
    bool written = false, unlocked = false, stop = false;
    int attempts = 0;
    DWORD err = 0;
    {
        // From before the pages are unlocked until they are locked again: another module's writer on the same page would restore it to
        // read-only in between, and two freezers at once can suspend each other for good. No log line in here: every other patcher
        // waits for this guard, and a disk that stalls would make them give up.
        const codepatch::FreezeGuard freeze;
        std::vector<DWORD> oldProt(items.size());
        const auto range = [&](size_t i) { return codepatch::CodeRange{items[i]->addr, items[i]->s->len}; };
        unlocked = freeze && codepatch::UnlockAll(freeze, range, items.size(), oldProt.data());
        if (!unlocked) err = GetLastError();
        for (; unlocked && attempts < 200 && !written && !stop; ++attempts) {
            written = census ? CensusAttempt(freeze, items, mwSites, nextThread, self, pid, md, uncertain, &stop)
                             : FrozenAttempt(freeze, items, &stop);
            if (!written && !stop) Sleep(1 + attempts % 4);
        }
        if (unlocked) codepatch::RelockAll(freeze, range, items.size(), oldProt.data());  // last first: two sites can share a page
    }
    if (!unlocked) {
        Log("%s: %s (%lu) - group skipped", name,
            err == ERROR_TIMEOUT ? "another mod kept the threads of the game stopped" : "VirtualProtect failed", err);
        return false;
    }
    if(census) Log("%s install diagnostics: snapshot=%u open=%u owner=%u suspend=%u context=%u rip=%u census=%u census_api=%u census_unknown=%u census_bound=%u original=%u rollback=%u last=%s tid=%lu error=%lu status=%08lX site=%s rip=%llX",
        name,md.snapshot,md.open,md.owner,md.suspend,md.context,md.rip,md.census,md.censusApi,md.censusUnknown,md.censusBound,md.original,md.rollback,md.stage,md.tid,md.error,md.status,md.site,static_cast<unsigned long long>(md.ip));
    if(census) Log("%s thread lifetime: positively signaled observations=%u last_terminated_tid=%lu (no exit-code-only exclusion)",name,md.terminated,md.terminatedTid);
    // the group's own publication flag (#161490, behaviour change 7: this read g_mwInstallUncertain for RD too)
    if (!written) {
        Log("%s: not installed after %d attempts; %s", name, attempts,
            census && *uncertain ? "UNRESOLVED rollback/cache flush - do not claim stock"
            : !census && stop    ? "a write FAULTED - do not claim stock"
                                 : "no writes retained");
        return false;
    }
    // Census readback and any rollback happened before resume, not after publication.
    if (!census) for (Item* it : items)
        if (memcmp(it->addr, it->repl.data(), it->repl.size()) != 0) { Log("%s: READ-BACK MISMATCH at %s", name, it->s->id); return false; }
    for (Item* it : items) {
        char hex[3 * 32] = {};
        for (size_t k = 0; k < it->repl.size() && k < 31; ++k) snprintf(hex + 3 * k, 4, "%02X ", it->repl[k]);
        Log("  %-4s RVA %-8X patched: %s", it->s->id, (unsigned)(it->addr - g_base), hex);
    }
    Log("%s: applied (%zu site(s), %d attempt(s))", name, items.size(), attempts);
    return true;
}

// Writer per group. Step 3 moves this into the patches.json group manifest ("writer").
bool ApplyGroup(const char* name, std::vector<Item*>& items) {
    if (!strcmp(name, "RD")) return ApplyBatch(name, items, Writer::Census, &g_rdInstallUncertain);
    if (!strcmp(name, "MW")) return ApplyBatch(name, items, Writer::Census, &g_mwInstallUncertain);
    if (!strcmp(name, "AW")) return ApplyBatch(name, items, Writer::Census, &g_awInstallUncertain);
    if (!strcmp(name, "AX")) return ApplyBatch(name, items, Writer::Census, &g_axInstallUncertain);
    if (!strcmp(name, "PD")) return ApplyBatch(name, items, Writer::Census, &g_pdInstallUncertain);  // RIP strictly inside 252746..25274A (the spin's jne/ret) rejects the freeze
    return ApplyBatch(name, items, Writer::Frozen, nullptr);
}

bool InModule(uintptr_t a) { return a >= (uintptr_t)g_base && a < (uintptr_t)g_base + g_imageSize; }

bool g_wineEarly = false;
bool g_fgcOn = false;  // independent FG copy-job null guard

// fast-testing LiveCtl 'Tuning.<key> = v': [Tuning] values that the installed code reads at use time. PP_Period is the
// PP cave's mask (read on every sweep decision); the same-look values are read per clipmap visit / frame (samelook.cpp).
// Everything else in [Tuning] is consumed at boot (relaunch-required; notes\fast-testing.md has the table).
static bool LiveTuning(const char* key, const char* val, char* reply, size_t n) {
    if (!_stricmp(key, "Look")) {  // 2.0.28: Color Filters owns the look (its page / Nioh3ColorFilters.ini; cf_look.cpp draws it)
        snprintf(reply, n, "Look: the color filter is Color Filters' now (its page or Nioh3ColorFilters.ini [Look])");
        return false;
    }
    if (!_stricmp(key, "NS_Pauses")) {
        const int v = std::clamp(atoi(val), 0, 256);
        InterlockedExchange(reinterpret_cast<volatile LONG*>(&ns_pauses), (LONG)v);
        snprintf(reply, n, "NS_Pauses = %d", v);
        Log("LIVE tuning: %s", reply);
        return true;
    }
    if (!_stricmp(key, "NS_YieldEvery")) {
        const int v = std::clamp(atoi(val), 0, 4096);
        InterlockedExchange(reinterpret_cast<volatile LONG*>(&ns_yieldEvery), (LONG)v);
        snprintf(reply, n, "NS_YieldEvery = %d", v);
        Log("LIVE tuning: %s", reply);
        return true;
    }
    if (!_stricmp(key, "IATS")) {  // #914 IATS live A/B (LiveCtl only): 1 = real kernel32 pointers, 0 = the loader's shims
        const bool on = atoi(val) != 0;
        const int k = iatshim::Live(on, &iatshim::RealStore);
        snprintf(reply, n, "IATS = %d (%d of %d slots)", on ? 1 : 0, k, iatshim::g_nrecs);
        Log("LIVE tuning: %s", reply);
        return iatshim::g_nrecs > 0;
    }
    // M5 F2: the levers' own LiveCtl keys, asked in this order (lever.h); the first one that knows the key answers.
    static const lever::TuningFn kLeverTuning[] = {
        &gpuopt::SetVrsTuning,     // #119730 VrsMode / VrsWideExclude (vrs_ceiling.cpp)
        &bkstats::SetTuning,       // 1.7.58-bk1 KL_Div (bkstats.cpp)
        &diag::Tuning,             // the profilers' own keys (Probe tool sink)
        &cbvupload::SetTuning,     // 1.7.60-cbu1 CBS / CBN / CBT / CBSTATS (cbvupload.cpp)
        &samelook::SetTuning,
        &effeatures::Tuning,       // the fixes in their own files (ef_features.cpp)
    };
    for (lever::TuningFn f : kLeverTuning)
        if (f(key, val, reply, n)) return true;
    return false;
}

// ---- main worker ------------------------------------------------------------------------------------------------
// ---- HV log (#165609, human #165607): proof line for report #193 (a PlayStation pad's haptics thread spinning a core).
// Every 30 s on the stats thread: the HV state, the connected pads (name + family), the CPU use of the game's
// [App]AdvancedVibrationThread over the window (GetThreadTimes delta, % of one core), the HV sleeps, and the session mean and
// peak so the last line is the summary. Read-only; works with HV = 0 too (the before arm). Logged when the thread used
// >= 0.5 % or HV slept in the window, at the first tick, and every 5 min otherwise.
using HvGetDescFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
static void HvLogTick(int sec, HvGetDescFn getDesc) {
    static HANDLE th = nullptr;
    static uint64_t pCpu = 0, pWall = 0, sumCpu = 0, sumWall = 0;
    static double peak = 0.0;
    static LONG pH = 0;
    auto ft = [](const FILETIME& f) { return ((uint64_t)f.dwHighDateTime << 32) | f.dwLowDateTime; };
    if (th) {
        DWORD code = 0;
        if (!GetExitCodeThread(th, &code) || code != STILL_ACTIVE) { CloseHandle(th); th = nullptr; }
    }
    if (!th && getDesc) {  // find the thread by its name (the game sets it); rescanned each tick until found
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snap != INVALID_HANDLE_VALUE) {
            THREADENTRY32 te{};
            te.dwSize = sizeof(te);
            const DWORD pid = GetCurrentProcessId();
            for (BOOL ok = Thread32First(snap, &te); ok && !th; ok = Thread32Next(snap, &te)) {
                if (te.th32OwnerProcessID != pid) continue;
                HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, te.th32ThreadID);
                if (!h) continue;
                PWSTR d = nullptr;
                if (SUCCEEDED(getDesc(h, &d)) && d) {
                    if (wcsstr(d, L"AdvancedVibration")) th = h;
                    LocalFree(d);
                }
                if (h != th) CloseHandle(h);
            }
            CloseHandle(snap);
        }
        pCpu = pWall = 0;
    }
    FILETIME c, e, k, u, now;
    GetSystemTimeAsFileTime(&now);
    double pct = -1.0;
    if (th && GetThreadTimes(th, &c, &e, &k, &u)) {
        const uint64_t cpu = ft(k) + ft(u), wall = ft(now);
        if (pWall && wall > pWall) {
            pct = 100.0 * (double)(cpu - pCpu) / (double)(wall - pWall);
            sumCpu += cpu - pCpu;
            sumWall += wall - pWall;
            peak = std::max(peak, pct);
        }
        pCpu = cpu;
        pWall = wall;
    }
    const LONG h = g_hvPaces;
    const LONG sleeps = h - pH;
    pH = h;
    const LONG64 pu = InterlockedExchange64(&g_hvPauseUs, 0), qu = InterlockedExchange64(&g_hvPeriodUs, 0);
    const LONG pm = InterlockedExchange(&g_hvPauseMaxUs, 0), qm = InterlockedExchange(&g_hvPeriodMaxUs, 0);
    const LONG qn = InterlockedExchange(&g_hvPeriods, 0);
    const bool busy = pct >= 0.5 || sleeps > 0;
    if (!busy && sec != 30 && sec % 300 != 0) return;
    char pads[200] = "none";
    uint16_t vid[8], pidv[8];
    padcard::PadId ids[8];
    const int n = padlist::Connected(ids, 8);
    for (int i = 0; i < n; ++i) { vid[i] = ids[i].vid; pidv[i] = ids[i].pid; }
    int off = 0;
    for (int i = 0; i < n && off < (int)sizeof(pads) - 48; ++i) {
        const char* nm = padcard::Name(vid[i], pidv[i]);
        off += snprintf(pads + off, sizeof(pads) - off, "%s%s %04X:%04X (%s)", i ? ", " : "", nm ? nm : "pad", vid[i], pidv[i],
                        padcard::FamilyName(pad_family::FamilyOfVid(vid[i])));
    }
    static const char* kSt[] = {"off (HV=0)", "ON", "NOT installed (stock loop)"};
    char cur[32] = "thread not started";
    if (th) snprintf(cur, sizeof(cur), pct >= 0 ? "%.1f%%" : "n/a", pct);
    Log("stats/s HV: fix %s, pads %s, [App]AdvancedVibrationThread CPU %s of a core (30 s), session mean %.1f%% peak %.1f%%, "
        "loop sleeps %ld/30s | real pause avg %lld us max %ld us | loop period avg %lld us max %ld us (%ld periods)",
        kSt[g_hvState >= 0 && g_hvState <= 2 ? g_hvState : 0], pads, cur,
        sumWall ? 100.0 * (double)sumCpu / (double)sumWall : 0.0, peak, sleeps,
        sleeps > 0 ? (long long)(pu / sleeps) : 0LL, pm, qn > 0 ? (long long)(qu / qn) : 0LL, qm, qn);
}

DWORD WINAPI Worker(LPVOID) {
    Config cfg = LoadConfig();
    if (HANDLE h = CreateThread(nullptr, 0, ::efctx::Thread, nullptr, 0, nullptr)) CloseHandle(h);  // audit #25: ef.* Fight Context keys
    efrt::SkipDebugString(cfg.skipOds != 0);
    {  // 1.7.49 same-look package: ini only here; the VSMA / RCO groups are installed with the experimental patches
        samelook::StartInfo sl;
        sl.log = &Log;
        const std::wstring slIni = SelfPathWithExt(L".ini");
        sl.iniPath = slIni.c_str();
        samelook::Configure(sl);
        extraperf::StartInfo ep;  // 1.7.59 Extra performance: [ExtraPerf] levels (installed with the experimental groups)
        ep.log = &Log;
        ep.iniPath = slIni.c_str();
        extraperf::Configure(ep);
    }
    const char* prevNote = nullptr;  // #292: what happened to the previous session's log (logged right after the banner)
    if (cfg.log) prevNote = efrt::OpenLog();
    diagfeed::LogReady();
    Log(MOD_NAME " " MOD_VERSION " (built " __DATE__ ") - native port of the live-tested Nioh 3 engine patches");
    if (prevNote) Log("LOG: previous session's log %s", prevNote);
    Log("OS: %s; ini keys set to -1 (auto) resolve by OS%s", IsWineHost() ? "Proton/Wine" : "native Windows", g_autoNote.empty() ? " - none are -1 in this ini" : ":");
    for (size_t p = 0, q; p < g_autoNote.size(); p = q + 1) { q = g_autoNote.find('\n', p); if (q == std::string::npos) q = g_autoNote.size(); Log("%s", g_autoNote.substr(p, q - p).c_str()); }
    for (size_t p = 0, q; p < g_migrateNote.size(); p = q + 1) { q = g_migrateNote.find('\n', p); if (q == std::string::npos) q = g_migrateNote.size(); Log("%s", g_migrateNote.substr(p, q - p).c_str()); }
    if (!cfg.enabled) {
        Log("disabled in ini ([General] Enabled=0)");
        diagfeed::SetSession({MOD_VERSION, "", 0, 0, 0, 0});  // nothing is installed: a profiler need not wait for it
        return 0;
    }
    int logicalCpus = 0;
    const int physCores = fewcores::PhysicalCoresForProcess(&logicalCpus);
    if (cfg.rd < 0) {
        cfg.rd = fewcores::ResolveAuto(cfg.rd, physCores, cfg.fcMaxCpus);
        Log("RD = -1 (auto): %d physical cores (%d logical, cap %d) -> RD %d", physCores, logicalCpus, cfg.fcMaxCpus, cfg.rd);
    }
    if (cfg.fc) {  // #185936 + GH #258: count physical cores (4C/8T = 4 phys, not 8 logical) before any patch installs
        fewcores::Keys k{cfg.aw, cfg.ax, cfg.pd, cfg.lw};
        const fewcores::Result r = fewcores::Apply(cfg.fc, cfg.fcMaxCpus, physCores, k);
        cfg.aw = k.aw; cfg.ax = k.ax; cfg.pd = k.pd; cfg.lw = k.lw;
        Log("FewCoresOnly = %d: %d physical cores (%d logical, cap %d) -> %s | AW %d->%d AX %d->%d PD %d->%d LW %d->%d", cfg.fc, physCores,
            logicalCpus, cfg.fcMaxCpus, r.gated ? "many cores, gated waits stay stock" : "keys apply as set", r.before.aw, k.aw,
            r.before.ax, k.ax, r.before.pd, k.pd, r.before.lw, k.lw);
    }

    if (!efrt::ClaimInstance()) return 0;

    menulink::Start(&Log);  // before the first hook that asks the menu
    g_base = (uint8_t*)GetModuleHandleW(nullptr);
    auto nt = Nt(g_base);
    g_imageSize = nt->OptionalHeader.SizeOfImage;
    // #77: shared check (mod/shared/known_build.h): the Steam exe, or the same v2.02 code without the Steam DRM wrapper
    const int buildKind = n3kb_classify((uintptr_t)g_base);
    const bool known = buildKind != N3KB_UNKNOWN;
    g_knownBuild = known;
    static_assert(N3KB_STAMP == gen::kBuildTimestamp && N3KB_SIZE_STEAM == gen::kBuildSizeOfImage, "known_build.h vs patches.json");
    if (buildKind == N3KB_STRIPPED) Log("known-stripped: v2.02 code without the Steam DRM wrapper (SizeOfImage %zX, 7 sections at the Steam RVAs, .text sha matches)", (size_t)nt->OptionalHeader.SizeOfImage);
    Log("Nioh3.exe at %p: TimeDateStamp %08lX SizeOfImage %zX -> %s", g_base, nt->FileHeader.TimeDateStamp, g_imageSize,
        known ? "known build (3.00.02)" : nt->FileHeader.TimeDateStamp >= 0x6B1FC343ul ? "OTHER BUILD (DLC2 layout: game addresses by pattern)" : "UNKNOWN BUILD (older than 3.00.01)");
    // every fixed game address goes through Grva() (gamerva.h): identity here on v2.02, pattern lookup on another build
    gamerva::Init((uintptr_t)g_base, known, &Log);
    updatecheck::SetGameNote(gamebuild::GameBuildNotice(nt->FileHeader.TimeDateStamp, N3KB_STAMP, known));  // #330: menu note when Nioh 3 is older/newer than the fixes target
    if (!known) Log("game version note: %s", gamebuild::GameBuildNotice(nt->FileHeader.TimeDateStamp, N3KB_STAMP, known));
    if (!known) {
        // #94070: say which kind of variant this is; the safe, byte-verified groups stay on either way
        Log("exe variant: TimeDateStamp %08lX / SizeOfImage %zu (%s); known is %08X / %u", nt->FileHeader.TimeDateStamp, g_imageSize,
            nt->OptionalHeader.SizeOfImage == gen::kBuildSizeOfImage ? "same image size, other build stamp (repack/patch)" : "other image size (new game build)",
            (unsigned)gen::kBuildTimestamp, (unsigned)gen::kBuildSizeOfImage);
        Log("other game build: each patch / feature is installed only when its addresses are found by byte pattern and its own "
            "bytes match%s", gamerva::IsDlc2() ? " (DLC2 layout: 3.00.01 or later)"
                                               : " - this exe is older than 3.00.01 (not the DLC2 layout): most features stay off");
    }

    // Diagnostic only: never feeds save-file admission. #anybuild: on another DLC2 build its addresses are read only after the
    // code is decrypted (s_rvaReady) and when all of them were found by pattern.
    if (known || gamerva::IsDlc2()) {
        if (HANDLE h = CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
            if (!g_knownBuild) {
                while (!s_rvaReady) Sleep(100);
                uint32_t miss = 0;
                int nMiss = 0;
                if (!gamerva::SitesOk(false, kAnyBuildTitlegate, &miss, &nMiss)) {
                    Log("TITLEGATE: off on this game build - %s", gamerva::SitesWhy(false, miss, nMiss));
                    return 0;
                }
                Log("TITLEGATE: other game build - game addresses found by pattern");
            }
            Log("TITLEGATE v1: 100ms polling, stable >=1000ms; Enabled=0 logOnly=1");
            for (;;) { titlegate::Tick((uintptr_t)g_base, &Log); Sleep(100); }
        }, nullptr, 0, nullptr)) CloseHandle(h);
        else Log("TITLEGATE: worker creation failed (%lu); Enabled=0", GetLastError());
    }
    g_wineEarly = platform::IsWine();

    // 2.0.28: what EngineFix needs from PSO creation (tracking, VRS per-PSO metadata, PJ's device, particle twins) it registers
    // with the Pso tool (pso_client.h); early, before the engine creates its device. ShaderSwap / ShaderHot are FpsShaders'.
    {
        psotool::StartInfo pi;
        pi.log = &Log;
        std::wstring psoIni = SelfPathWithExt(L".ini");
        pi.iniPath = psoIni.c_str();
        // 1.7.31 PJ (psojournal.h, [Patches] PJ = 1 shipped, 0 = off even with PJH = 1): PSO journal + title-screen prewarm;
        // the Pso tool reports the device
        pj::StartInfo ji;
        ji.log = &Log;
        ji.iniPath = psoIni.c_str();
        ji.base = (uintptr_t)g_base;
        ji.knownBuild = known;
        ji.wine = g_wineEarly;
        ji.shaderSwap = psotool::ShaderSwapOn();
        pj::Start(ji);
        pi.onDevice = &pj::OnDevice;
        pi.pjWanted = pj::Wanted(psoIni.c_str(), g_wineEarly);
        pi.wine = g_wineEarly;
        const char* wineVer = nullptr;
        if (HMODULE ntd = GetModuleHandleW(L"ntdll.dll"))
            if (auto wgv = reinterpret_cast<const char*(__cdecl*)()>(GetProcAddress(ntd, "wine_get_version"))) wineVer = wgv();
        psotool::Start(pi);
        // 1.7.29 GI gather light-group probe / merge (gimerge.cpp; [Debug] GIProbe = 0, [Patches] GIMerge = 0): does nothing
        // with both keys 0
        gimerge::StartInfo gm;
        gm.log = &Log;
        gm.iniPath = psoIni.c_str();
        gm.wine = wineVer;
        gimerge::Start(gm);
    }

    // ---- wait for SteamStub to decrypt .text (never touch the stub; just poll the bytes)
    // sentinels spread over .text: lowest site (W1), highest (P3g) and two in between
    // #161490 (M3 behaviour change 3): the parse result was ignored and sentinels[0] dereferenced unchecked
    const patcher::Sentinels sent = patcher::DecryptSentinels(gen::kSites, gen::kNumSites, &Log);
    // P12 (worker-pool penalty lift) must land before the engine sizes its pools, which happens once, soon after
    // the code is decrypted - so it is written from inside this wait loop the moment its bytes appear. #anybuild: on another
    // DLC2 build its patches.json pattern is scanned every round until the decrypted site appears (BootSiteFind), then the
    // same original-byte check runs.
    const bool bootAny = known || gamerva::IsDlc2();
    const gen::Site* p12 = nullptr;
    for (int i = 0; i < gen::kNumSites; ++i)
        if (!strcmp(gen::kSites[i].id, "P12")) p12 = &gen::kSites[i];
    bool p12Pending = cfg.p12 && bootAny && p12;
    uint8_t* p12At = known && p12 ? g_base + p12->rva : nullptr;
    if (cfg.p12 && !bootAny) {
        Log("P12: skipped on this game build (exe older than 3.00.01: not the DLC2 layout)");
        PSkip_UnknownBuild("EngineFix", "P12", "P12");  // #169438
    }
    auto tryP12 = [&]() {
        if (!p12At) {
            const int n = BootSiteFind(p12, &p12At);
            if (n == 0) return;  // still encrypted
            if (n != 1) {
                p12At = nullptr;
                p12Pending = false;
                Log("P12: site pattern %s on this game build - skipped", n < 0 ? "unreadable" : "not unique");
                PSkip_Off("EngineFix", "P12", "P12");
                return;
            }
            Log("P12: other game build - site found by pattern at RVA %X", (unsigned)(p12At - g_base));
        }
        uint8_t* a = p12At;
        if (memcmp(a, p12->orig, p12->len) != 0) return;
        codepatch::PageUnlock page(a, p12->len);
        if (!page) { Log("P12: VirtualProtect failed (%lu)", GetLastError()); p12Pending = false; return; }
        memcpy(a, gen::repl_P12, p12->len);
        page.Close();
        FlushInstructionCache(GetCurrentProcess(), a, p12->len);
        p12Pending = false;
        Log("P12: worker-pool penalty lifted (KIDS_RESOURCE/StageUpdate keep 3 more threads on CPUs with <= 12 threads)");
    };
    // WC (WorkerCap, handhelds): lower the worker-pool base clamp 32 -> cap in SizeWorkerPools (1FE300B / 1FE3011),
    // so every weighted pool shrinks (Ally 16 threads: ~127 -> ~78 pool threads at cap 10). Boot-time like P12.
    const gen::Site* wca = nullptr;
    const gen::Site* wcb = nullptr;
    for (int i = 0; i < gen::kNumSites; ++i) {
        if (!strcmp(gen::kSites[i].id, "WCa")) wca = &gen::kSites[i];
        if (!strcmp(gen::kSites[i].id, "WCb")) wcb = &gen::kSites[i];
    }
    const DWORD logical = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    bool wcPending = cfg.workerCap > 0 && bootAny && wca && wcb;
    bool wcApplied = false;
    uint8_t* wcAt[2] = {known && wca ? g_base + wca->rva : nullptr, known && wcb ? g_base + wcb->rva : nullptr};
    if (cfg.workerCap > 0 && !bootAny) {
        Log("WC: skipped on this game build (exe older than 3.00.01: not the DLC2 layout)");
        PSkip_UnknownBuild("EngineFix", "WC", "WorkerCap");
    }
    if (wcPending && (cfg.workerCap < 6 || cfg.workerCap > 31)) { Log("WC: WorkerCap must be 6..31 - skipped"); wcPending = false; }
    if (cfg.kidstsCapCpus < 0) Log("KC: KidstsCap - process affinity unreadable, skipped (no WorkerCap)");
    else if (cfg.kidstsCapCpus) Log("KC: KidstsCap sees %d CPUs (of %lu logical) -> WorkerCap %d", cfg.kidstsCapCpus, logical, cfg.workerCap);
    if (wcPending && logical <= (DWORD)cfg.workerCap) { Log("WC: %lu logical CPUs <= WorkerCap %d - nothing to cap", logical, cfg.workerCap); wcPending = false; }
    auto tryWC = [&]() {
        if (!wcAt[0] || !wcAt[1]) {  // #anybuild: another DLC2 build - both found by pattern, the same distance apart as on v2.02
            uint8_t *fa = nullptr, *fb = nullptr;
            const int na = BootSiteFind(wca, &fa);
            if (na == 0) return;  // still encrypted
            const int nb = BootSiteFind(wcb, &fb);
            if (nb == 0) return;
            if (na != 1 || nb != 1 || fb - fa != (ptrdiff_t)wcb->rva - (ptrdiff_t)wca->rva) {
                wcPending = false;
                Log("WC: sites %s on this game build - skipped", na != 1 || nb != 1 ? "not unique" : "not the v2.02 distance apart");
                PSkip_Off("EngineFix", "WC", "WorkerCap");
                return;
            }
            wcAt[0] = fa;
            wcAt[1] = fb;
            Log("WC: other game build - sites found by pattern at RVA %X / %X", (unsigned)(fa - g_base), (unsigned)(fb - g_base));
        }
        uint8_t* a = wcAt[0];
        uint8_t* b = wcAt[1];
        if (memcmp(a, wca->orig, wca->len) != 0 || memcmp(b, wcb->orig, wcb->len) != 0) return;
        codepatch::PageUnlock page(a, 0x10);
        if (!page) { Log("WC: VirtualProtect failed (%lu)", GetLastError()); wcPending = false; return; }
        b[1] = (uint8_t)cfg.workerCap;  // `mov al,cap` first: a half-written state still behaves like stock
        a[3] = (uint8_t)cfg.workerCap;  // `cmp r11d,cap`
        page.Close();
        FlushInstructionCache(GetCurrentProcess(), a, 0x10);
        wcPending = false;
        wcApplied = true;
        Log("WC: worker-pool base capped at %d (of %lu logical CPUs)", cfg.workerCap, logical);
    };
    // AS0 (opt-in async-compute experiment, notes\gpu-scheduling.md A.4): the renderer init (2269EC4) switches async slot 0
    // (KIDS_ASync_LLCulling_Effect) off on every non-NVIDIA GPU at 226A490 (`cmp [rbp+70h],10DEh ; je`). One byte at 226A497
    // (74 -> EB) keeps it enabled, as on NVIDIA. It only matters if written BEFORE that init: the init copies the table to
    // g_AsyncSlotTableLive (.bss 0x45C0460, zero until init; entry i = {u8 enable, f32, u32 id==i}), so a non-zero id in
    // entry 1 means the init already ran and the patch must not (and cannot usefully) be applied.
    const gen::Site* as0s = nullptr;
    for (int i = 0; i < gen::kNumSites; ++i)
        if (!strcmp(gen::kSites[i].id, "AS0")) as0s = &gen::kSites[i];
    s_asyncKnown = known;  // #anybuild: another build after gamerva::Verify (when the slot table is found)
    bool as0Pending = cfg.as0 && bootAny && as0s;
    // #anybuild: on another DLC2 build AS0 is found by pattern and written right after gamerva::Verify (its renderer-init check
    // reads the slot table, a found-by-pattern address that must not be looked up while the code is still encrypted); if the
    // renderer initialised first, the check below refuses it
    uint8_t* as0At = known && as0s ? g_base + as0s->rva : nullptr;
    if (cfg.as0 && !bootAny) {
        Log("AS0: skipped on this game build (exe older than 3.00.01: not the DLC2 layout)");
        PSkip_UnknownBuild("EngineFix", "AS0", "AS0");  // #169438
    }
    // 1.7.44 AS (asyncslots.cpp): engine async slots added before the renderer init (slot 0 = the AS0 byte + 11 / 12 table bytes)
    static asyncslots::BootCfg asBoot;  // read again by asyncslots::Start after decryption
    // #330: also on another build - gate / table / GetCtx come from Grva (pattern) and are byte-checked before any write
    bool asPending = asyncslots::BootWanted(SelfPathWithExt(L".ini").c_str(), asBoot, &Log);
    if (as0Pending && asPending && (asBoot.want & 1u)) {
        as0Pending = false;
        Log("AS0: superseded by AS (AS_Slots has slot 0)");
    }
    auto tryAS0 = [&]() {
        uint8_t* a = as0At;
        if (!a || memcmp(a, as0s->orig, as0s->len) != 0) return;  // still encrypted / not unpacked yet
        const uint32_t live = Grva(0x45C0460);
        if (!live) {
            Log("AS0: async slot table not found on this game build - skipped");
            PSkip_Off("EngineFix", "AS0", "AS0");
            as0Pending = false; return;
        }
        if (*reinterpret_cast<volatile uint32_t*>(g_base + live + 12 * 1 + 8) != 0) {
            Log("AS0: renderer already initialised (async slot table is live) - NOT applied");
            as0Pending = false; return;
        }
        codepatch::PageUnlock page(a, as0s->len);
        if (!page) { Log("AS0: VirtualProtect failed (%lu)", GetLastError()); as0Pending = false; return; }
        memcpy(a, gen::repl_AS0, as0s->len);
        page.Close();
        FlushInstructionCache(GetCurrentProcess(), a, as0s->len);
        as0Pending = false;
        s_as0Applied = true;
        Log("AS0: slot 0 forced on (async effects queue on a non-NVIDIA GPU; EXPERIMENT - KT disabled it on purpose: faster, slower, one-frame effect lag, corruption or a GPU hang are all possible)");
    };
    // Streaming (a mod of its own) sizes the game's TrySync pool for the worker cap; it reads the cap we are about to write here,
    // and the one really in force below (shared/ef_ctx_keys.h)
    efctx::Set(N3CTX_EF_WORKER_CAP, wcPending ? cfg.workerCap : 0);
    // PTS (crash #86): the Present thread must not start before its wake event exists (ptstart.h); boot-time, before the renderer
    // #anybuild: another DLC2 build - ptstart finds the thread entry by its 39-byte context (scanned until decrypted)
    bool ptsPending = bootAny && ptstart::BootWanted(SelfPathWithExt(L".ini").c_str());
    if (!bootAny && ptstart::BootWanted(SelfPathWithExt(L".ini").c_str())) {
        Log("PTS: skipped on this game build (exe older than 3.00.01: not the DLC2 layout)");
        PSkip_UnknownBuild("EngineFix", "PTS", "PTS");
    }
    auto tryPTS = [&]() { ptsPending = ptstart::BootTry(reinterpret_cast<uintptr_t>(g_base), &Log); };
    const std::wstring vsIni = SelfPathWithExt(L".ini");
    // CbvMirror / SceneBufMirror: device hooks before the engine creates its device (any DLC2 build)
    if (bootAny) mirrorhooks::Boot(reinterpret_cast<uintptr_t>(g_base), vsIni.c_str(), &Log);
    bool poPending = poolopt::BootInit(reinterpret_cast<uintptr_t>(g_base), vsIni.c_str(), known, &Log);
    if (GetPrivateProfileIntW(L"Tuning", L"GpuUpAutoCapV", 0, vsIni.c_str()) < 1) {
        const int curCap = (int)GetPrivateProfileIntW(L"Tuning", L"GpuUploadHeap_MaxMB", 0, vsIni.c_str());
        const bool flip = curCap == 1024;
        if (flip) WritePrivateProfileStringW(L"Tuning", L"GpuUploadHeap_MaxMB", L"0", vsIni.c_str());
        WritePrivateProfileStringW(L"Tuning", L"GpuUpAutoCapV", L"1", vsIni.c_str());
        Log("GPUUP auto-cap migration (v1.9.19): %s (was %d)", flip ? "GpuUploadHeap_MaxMB 1024 -> 0 (auto by VRAM budget)" : "ini unchanged", curCap);
    }
    const bool gpuUpEnable = patchdef::SecIniInt(L"Patches", L"GpuUploadHeap", 1, vsIni.c_str()) != 0;
    const int gpuUpMaxMb = (int)GetPrivateProfileIntW(L"Tuning", L"GpuUploadHeap_MaxMB", 0, vsIni.c_str());
    gpu_uploadheap::Init(gpuUpEnable, gpuUpMaxMb, &Log);
    if (gpuUpEnable) gpu_uploadheap::BootInit(reinterpret_cast<uint8_t*>(g_base), 0);
    dxb::Init(dxb::Config::FromIni(vsIni.c_str()), &Log);
    const DWORD t0 = GetTickCount();
    bool ready = false;
    while (!ready) {
        if (p12Pending) tryP12();
        if (wcPending) tryWC();
        if (as0Pending && known) tryAS0();
        if (asPending) asPending = asyncslots::BootTry(reinterpret_cast<uintptr_t>(g_base), asBoot, &Log);
        if (ptsPending) tryPTS();
        if (poPending) poPending = poolopt::BootTry();
        if (known) {
            ready = true;
            for (const gen::Site* s : sent.site)
                if (!s || memcmp(g_base + s->rva, s->orig, s->len) != 0) ready = false;
        } else {
            uint8_t* f = nullptr;
            ready = sent.patOk && FindPattern(sent.pat, ExecRanges(), &f) == 1;
        }
        if (ready || GetTickCount() - t0 > (DWORD)cfg.decryptWaitSec * 1000) break;
        const bool earlyBoot = (GetTickCount() - t0) < 2000;
        // #anybuild: another build polls P12 / WC / PTS every 20 ms too (they must land before the pools / renderer start)
        Sleep((earlyBoot && (p12Pending || wcPending || (as0Pending && known) || asPending || ptsPending || poPending)) ? 0
              : (known || p12Pending || wcPending || ptsPending) ? 20 : 250);
    }
    if (wcPending) tryWC();
    if (poPending) poPending = poolopt::BootTry();
    if (poPending) poolopt::BootGiveUp();
    efctx::Set(N3CTX_EF_WORKER_CAP, wcApplied ? cfg.workerCap : 0);  // WC's outcome is final now
    efctx::Set(N3CTX_EF_BOOT, N3EF_BOOT_POOLS);
    if (p12Pending) tryP12();
    if (as0Pending && known) tryAS0();
    if (as0Pending && known) { Log("AS0: site not in its original state after decryption - skipped"); PSkip_Off("EngineFix", "AS0", "AS0"); }  // #163749
    if (asPending) asPending = asyncslots::BootTry(reinterpret_cast<uintptr_t>(g_base), asBoot, &Log);
    if (asPending) {
        Log("AS: gate / AsyncSlotGetCtx / slot table not in the v2.02 state after decryption - boot slots skipped");
        PSkip_Off("EngineFix", "AS boot slots", "AS");  // #163749
    }
    if (asBoot.gateWritten) s_as0Applied = true;
    if (wcPending) { Log("WC: sites not found / not in their original state after decryption - skipped"); PSkip_Off("EngineFix", "WC", "WorkerCap"); }  // #163749
    if (p12Pending) { Log("P12: site not found / not in its original state after decryption - skipped"); PSkip_Off("EngineFix", "P12", "P12"); }  // #163749
    if (ptsPending) tryPTS();
    if (ptsPending) { Log("PTS: present thread entry not found / not in its original state after decryption - skipped"); PSkip_Off("EngineFix", "PTS", "PTS"); }  // #163749
    if (ready) Sleep(200);  // let the unpacker finish whatever it does after the last byte
    Log(ready ? "code is decrypted (%lu ms after start)" : "code did not reach the expected state within %lu ms - scanning anyway, each site is still verified",
        GetTickCount() - t0);
    // #292: PTS has just written inside the 1A82298 pattern (entry+9); on another build resolve that entry from the hooked form
    // first, or Verify reports it missing ("game address +1A82298 not found") although PTS found and patched it.
    if (!known && ptstart::Applied() && !gamerva::ResolveAs(pts_seed::kEntryRva, pts_seed::kHookedEntryPattern))
        Log("PTS: present thread entry not found again in its patched form (1A82298 stays unresolved)");
    gamerva::Verify();  // log: every rvas.json entry at its v2.02 place (known build) / resolved by pattern (other build)
    InterlockedExchange(&s_rvaReady, 1);  // #anybuild: game-address lookups are safe from here on (TITLEGATE waits for it)
    if (!known) s_asyncKnown = Grva(0x45C0460) != 0;  // the stats thread's async slot-table line
    if (as0Pending && !known) {  // #anybuild: AS0 on another DLC2 build (see tryAS0)
        const int n = BootSiteFind(as0s, &as0At);
        if (n == 1) {
            Log("AS0: other game build - site found by pattern at RVA %X", (unsigned)(as0At - g_base));
            tryAS0();
        }
        if (as0Pending) {
            Log("AS0: site %s on this game build - skipped", n == 1 ? "not in its original state" : n == 0 ? "not found" : "not unique");
            PSkip_Off("EngineFix", "AS0", "AS0");
            as0Pending = false;
        }
    }

    // ---- resolve every site of the enabled groups
    std::vector<Range> ranges = ExecRanges();
    std::vector<Item> items(gen::kNumSites);
    // M3 D-F1: one row per group in patches.json "groups" (gen_header.py fails the build if a site group has none)
    auto groupOn = [&](const char* g) {
#define GEN_GROUP_ON(name, cond)     if (!strcmp(g, name)) return (bool)(cond);
        GEN_FOR_EACH_GROUP(GEN_GROUP_ON)
#undef GEN_GROUP_ON
        return false;
    };
    Log("resolving sites:");
    for (int i = 0; i < gen::kNumSites; ++i) {
        const gen::Site& s = gen::kSites[i];
        items[i].s = &s;
        if (!groupOn(s.group)) continue;
        if (Resolve(s, ranges, known, items[i])) Log("  %-4s OK at RVA %X", s.id, (unsigned)(items[i].addr - g_base));
    }
    // #292: every enabled group's deps are located NOW, before the first site write below. A dep pattern may span another
    // group's site (WL's 385808 pattern starts at 385800, R1 writes 385802..385807): checked after R1 it never matched again,
    // so WL was refused on every build but the known one. DepsOk(g) answers from this precheck from here on.
    patcher::PrecheckDeps(
        g_base, known, [](const char* g, void* c) { return (*static_cast<decltype(groupOn)*>(c))(g); }, &groupOn, &Log);
    auto collect = [&](const char* g) {
        std::vector<Item*> v;
        for (Item& it : items)
            if (!strcmp(it.s->group, g)) v.push_back(&it);
        return v;
    };
    auto allFound = [](const std::vector<Item*>& v) {
        for (Item* it : v)
            if (!it->found) return false;
        return !v.empty();
    };

    // ---- near page (trampolines + data the game reads RIP-relatively)
    g_near = patcher::AllocNearDownFirst((uintptr_t)g_base, (uintptr_t)g_base + g_imageSize, kNearSize);
    if (!g_near) { Log("could not allocate memory within 2 GB of Nioh3.exe - only in-place patches (W1/W2) will be applied"); }
    else {
        memset(g_near, 0, kNearSize);
        WriteTrampolines();
        Log("near page at %p", g_near);
    }

    int applied = 0, skipped = 0;
    std::string skippedNames;  // OSD popup
    auto run = [&](const char* name, std::vector<Item*> v, bool ok) {
        if (v.empty()) return false;
        if (!ok || !ApplyGroup(name, v)) { ++skipped; skippedNames += name; skippedNames += ' '; Log("%s: SKIPPED", name); return false; }
        ++applied;
        return true;
    };
    auto findItem = [&](const char* id) -> Item* {
        for (Item& it : items)
            if (!strcmp(it.s->id, id)) return &it;
        return nullptr;
    };
    auto calleeOf = [](uint8_t* a) { return (uintptr_t)(a + 5 + *(int32_t*)(a + 1)); };  // E8 rel32 at a
    auto expGroup = [&](const char* g, bool want, const std::function<bool()>& prep) -> bool {
        if (!want) return false;
        auto v = collect(g);
        bool ok = allFound(v) && g_near != nullptr && DepsOk(g);
        if (ok && prep) ok = prep();
        return run(g, v, ok);
    };
    // M3 D-F1: the install switch of a group is its patches.json resolve condition (one place, cannot drift).
    auto expOn = [&](const char* g, const std::function<bool()>& prep) { return expGroup(g, groupOn(g), prep); };
    const char* wine = nullptr;
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll"))
        if (auto wgv = reinterpret_cast<const char*(__cdecl*)()>(GetProcAddress(ntdll, "wine_get_version"))) wine = wgv();
    // the fixes that live in their own files (ef_feature.h) install through this
    ef::InstallCtx fixCtx;
    fixCtx.group = expGroup;
    fixCtx.on = expOn;
    fixCtx.item = findItem;
    fixCtx.run = run;
    fixCtx.sites = collect;
    fixCtx.allFound = allFound;
    fixCtx.depsOk = &DepsOk;
    fixCtx.gameAddr = &GameAddr;
    fixCtx.inModule = &InModule;
    fixCtx.log = &Log;
    fixCtx.base = g_base;
    fixCtx.nearPage = g_near;
    fixCtx.known = known;
    fixCtx.wine = g_wineEarly;
    fixCtx.wineVersion = wine;
    {
        LARGE_INTEGER freq;
        QueryPerformanceFrequency(&freq);
        fixCtx.qpcFreq = freq.QuadPart;
    }

    // W1: in place
    if (cfg.w1) { auto v = collect("W1"); run("W1", v, allFound(v)); }
    // W2a-d: in place, independent
    if (cfg.w2)
        for (Item* it : collect("W2")) {
            std::vector<Item*> one{it};
            run(it->s->id, one, it->found);
        }
    {
        const Nioh3CoreApi* core = efctx::Core();
        fixCtx.framePacingReady = core && core->ctx_get && core->ctx_get(N3CTX_FP_VRR_READY, 0);
    }
    fixCtx.physCores = physCores;
    fixCtx.fewCoresMax = cfg.fcMaxCpus;
    fixCtx.lastPresent = &efpresent::LastPresent;
    effeatures::InstallTo(framewaits::kF1, fixCtx);
    bool wkDone = false;
    // WK: job-system wake gate (skip the futile "wake one more worker" when no queue of the pool holds work)
    {  // WK=0 still installs the gate so the menu can turn it on; wk_enable 0 is the stock wake
        auto v = collect("WK");
        bool ok = allFound(v) && g_near;
        if (ok) wk_enable = cfg.wk ? 1u : 0u;
        wkDone = run("WK", v, ok);
    }

    // ---- EXPERIMENTAL CPU-power patches (ini default 0). The caves use the DLC2 engine offsets (3.00.01 = 3.00.02 layout);
    // on another build a group runs only when its sites and deps are found by pattern (patcher::Resolve / DepsOk).
    // Each group: every site found + original bytes + its patches.json deps, then one frozen write (ApplyBatch).
    bool exDone[efrows::kNumExp] = {};
    if (cfg.rd) {
        HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
        auto wait = kb ? reinterpret_cast<meshletwait::WaitFn>(GetProcAddress(kb, "WaitOnAddress")) : nullptr;
        auto wake = kb ? reinterpret_cast<meshletwait::WakeFn>(GetProcAddress(kb, "WakeByAddressAll")) : nullptr;
        const bool installed = expGroup("RD", wait && wake, [&]() {
            if (!GameAddr(0x1A7C3F5, rd_resume, "RD")) return false;
            g_rd.wait=wait; g_rd.wake=wake; g_rd.enabled=true;
            return true;
        });
        if (!installed && !g_rdInstallUncertain) g_rd.enabled=false;
        Log("RD: %s (paired renderer drain; startup-only; full native predicate retained)",
            installed ? "ON" : g_rdInstallUncertain ? "UNRESOLVED publication; helpers retained" : "stock retained");
    }
    // MW reader + completion writer are ONE atomic group: never timeout-only install.
    if (cfg.mw) {
        HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
        auto wait = kb ? reinterpret_cast<meshletwait::WaitFn>(GetProcAddress(kb, "WaitOnAddress")) : nullptr;
        auto wake = kb ? reinterpret_cast<meshletwait::WakeFn>(GetProcAddress(kb, "WakeByAddressAll")) : nullptr;
        const bool installed = expGroup("MW", wait && wake, [&]() {
            g_mw.wait = wait; g_mw.wake = wake; g_mw.enabled = true;
            return true;
        });
        if (!installed && !g_mwInstallUncertain) g_mw.enabled = false;
        Log("MW: %s (paired meshlet completion wait/wake; startup-only; no job work skipped)",
            installed ? "ON" : g_mwInstallUncertain ? "UNRESOLVED publication; keep paired helpers valid" : "skipped, stock retained");
    }
    // AW (#751): both KIDS task readers + the worker completion writer are ONE atomic group (a reader without the
    // writer would sleep out the 1 ms timeout every round). AW=2 adds AWK (kick once per 256-poll round instead of a
    // SetEvent on every poll), only on top of an installed AW.
    bool awOn = false;
    if (cfg.aw) {
        HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
        auto wait = kb ? reinterpret_cast<meshletwait::WaitFn>(GetProcAddress(kb, "WaitOnAddress")) : nullptr;
        auto wake = kb ? reinterpret_cast<meshletwait::WakeFn>(GetProcAddress(kb, "WakeByAddressAll")) : nullptr;
        const bool installed = expGroup("AW", wait && wake, [&]() {
            Item* w = findItem("AWW");
            if (!w || !w->addr) return false;
            const uintptr_t setbits = calleeOf(w->addr);
            if (setbits != (uintptr_t)(g_base + Grva(0x42050))) { Log("AW: completion callee differs from 42050 - stock retained"); return false; }
            aw_setbits = (uint64_t)setbits;
            g_aw.wait = wait; g_aw.wake = wake; g_aw.enabled = true;
            return true;
        });
        if (!installed && !g_awInstallUncertain) g_aw.enabled = false;
        awOn = installed;
        Log("AW: %s (paired KIDS task wait/wake: LLCulling join 3EB38 + ReqMap 4A4F1C; startup-only; no work skipped)",
            installed ? "ON" : g_awInstallUncertain ? "UNRESOLVED publication; keep paired helpers valid" : "skipped, stock retained");
        if (cfg.aw == 2) {
            const bool kick = installed && expGroup("AWK", true, nullptr);
            Log("AWK: %s (task kick once per 256-poll round instead of every poll)", kick ? "ON" : "skipped, stock kicks retained");
        }
    }
    // AX (#185491 items 3+4): two more readers of AW's KIDS task wait (SubReqLoad join 4A2D0 cold 19285F8, MW cold task
    // path 1927A17). They rely on AW's writer (AWW wakes every task completion), so they install only on top of an
    // installed AW; one strict atomic group like AW.
    if (cfg.ax) {
        if (!awOn) Log("AX: skipped (needs AW = 1 or 2 installed), stock retained");
        else {
            const bool installed = expGroup("AX", true, nullptr);
            Log("AX: %s (AW extras: SubReqLoad join 4A2D0 + MW task path 3FD10 wait on the KIDS task; startup-only; no work skipped)",
                installed ? "ON" : g_axInstallUncertain ? "UNRESOLVED publication; keep paired helpers valid" : "skipped, stock retained");
        }
    }
    // PD (#185491 item 2): present-queue drain leaf 252730 spins on push != pop with no pause. Backoff only (PAUSE x64,
    // then SwitchToThread); the native re-check at 252732 still decides. Strict group: the Game thread may be spinning
    // inside the 5-byte site at install, so the frozen RIP check rejects 252747..25274A.
    if (cfg.pd) {
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        auto yield = k32 ? reinterpret_cast<meshletwait::PresentDrain::YieldFn>(GetProcAddress(k32, "SwitchToThread")) : nullptr;
        const bool installed = expGroup("PD", yield != nullptr, [&]() {
            Item* it = findItem("PDS");
            if (!it || !it->addr) return false;
            const uint8_t* head = it->addr - 0x14;  // 252732: mov eax,[rcx+30h]; cmp [rcx+2Ch],eax (deps checked)
            static const uint8_t kHead[] = {0x8B, 0x41, 0x30, 0x39, 0x41, 0x2C};
            if (memcmp(head, kHead, sizeof(kHead))) {
                Log("PD: loop head differs from 252732 - stock retained");
                PSkip_Off("EngineFix", "PD present drain", "PDS");
                return false;
            }
            pd_resume = (uint64_t)(uintptr_t)head;
            g_pd.yield = yield; g_pd.enabled = true;
            return true;
        });
        if (!installed && !g_pdInstallUncertain) g_pd.enabled = false;
        Log("PD: %s (present-queue drain spin 252730: PAUSE x64 then SwitchToThread; native re-check decides; startup-only)",
            installed ? "ON" : g_pdInstallUncertain ? "UNRESOLVED publication; keep helpers valid" : "skipped, stock retained");
    }
    // HV (#165354, report #193): the PlayStation-pad haptic stream loop of [App]AdvancedVibrationThread (0x2975210) has no
    // wait; HV sleeps 1 ms per pass. Single site on that thread only; the buffers hold far more than 1 ms of audio.
    if (cfg.hv) {
        const bool hvOn = expGroup("HV", true, [&]() {
            Item* it = findItem("HV");
            if (!it || !it->addr) return false;
            const uint8_t* a = it->addr;  // 84 C0 | 0F 85 rel32 (loop head 297536E) | 41 8B DC (exit 29759F0)
            if (a[0] != 0x84 || a[1] != 0xC0 || a[2] != 0x0F || a[3] != 0x85) return false;
            const uintptr_t head = (uintptr_t)(a + 8) + *reinterpret_cast<const int32_t*>(a + 4);
            if (head != (uintptr_t)(g_base + Grva(0x297536E))) {
                Log("HV: loop head differs from 297536E - stock retained");
                PSkip_Off("EngineFix", "HV haptics wait", "HV");  // #168694 fail-soft report
                return false;
            }
            if (!g_hvTimer) g_hvTimer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
            if (!g_hvTimer) { Log("HV: no high-resolution timer - stock retained"); return false; }
            hv_loop = (uint64_t)head;
            hv_exit = (uint64_t)(uintptr_t)(a + 8);
            hv_enable = 1;
            return true;
        });
        g_hvState = hvOn ? 1 : 2;
        Log("HV: %s (haptic stream loop 2975210: 1 ms sleep per pass instead of a spin; #165354)", hvOn ? "installed" : "NOT installed (stock)");
    }
    // FWP (#101247): RenderWaitForFrame job spin 4A4F1C -> kick once + own high-res timer park. Single site, main thread.
    if (cfg.fwp == 1 || cfg.fwp == 2) {
        g_fwpMode = cfg.fwp; g_fwpSpinUs = cfg.fwpSpinUs; g_fwpSleepUs = cfg.fwpSleepUs;
        g_fwpOn = expGroup("FWP", true, [&]() {
            Item* it = findItem("FWP");
            if (!it || !it->addr) return false;
            if (memcmp(it->addr, it->seen.data(), it->seen.size()) != 0) {
                Log("FWP: AW = 2 (AWK) already changed the same place - FWP refused; use AW = 1 to run FWP");
                return false;
            }
            const uint8_t* a = it->addr;  // 48 8B 8F C8 01 00 00 | E8 rel32 (kick) | FF C3 84 DB | 0F 85 rel32 (loop head)
            if (a[7] != 0xE8 || a[16] != 0x0F || a[17] != 0x85) { PSkip_Off("EngineFix", "FWP", "FWP"); return false; }  // #163749
            const uintptr_t kick = (uintptr_t)(a + 12) + *reinterpret_cast<const int32_t*>(a + 8);
            const uintptr_t head = (uintptr_t)(a + 22) + *reinterpret_cast<const int32_t*>(a + 18);
            if (kick != (uintptr_t)(g_base + Grva(0x3EB04)) || head != (uintptr_t)(g_base + Grva(0x4A4F3B))) {
                Log("FWP: kick/loop-head targets differ from 3EB04/4A4F3B - stock retained");
                PSkip_Off("EngineFix", "FWP", "FWP");  // #163749
                return false;
            }
            LARGE_INTEGER q; QueryPerformanceFrequency(&q); g_fwpQpf = q.QuadPart;
            if (g_fwpMode == 1) {
                g_fwpTimer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
                if (!g_fwpTimer) { Log("FWP: no high-resolution timer - stock retained"); return false; }
            }
            g_fwpKick = reinterpret_cast<void (*)(void*)>(kick);
            fwp_resume = (uint64_t)head;
            return true;
        });
        Log("FWP: %s (RenderWaitForFrame job spin 4A4F1C; mode %d = %s, spin %d us, sleep step %d us)",
            g_fwpOn ? "installed" : "NOT installed", g_fwpMode, g_fwpMode == 1 ? "kick once + timer park" : "measure-only stock loop",
            g_fwpSpinUs, g_fwpSleepUs);
    }
    // Independent FG copy-job crash guard; does not change game settings.
    if (cfg.fgc || (g_wineEarly && cfg.fgToggle == 3)) {
        g_fgcOn = expGroup("FGC", true, [&]() {
            Item* i1 = findItem("FGC1");
            Item* i2 = findItem("FGC2");
            const uintptr_t t = i1->expect;
            if (calleeOf(i1->addr) != t || calleeOf(i2->addr) != t) { PSkip_Off("EngineFix", "FGC", "FGC"); return false; }  // #163749
            fgc_target = t;
            return true;
        });
        Log("FGC: frame-generation copy-job null guard %s (%s)", g_fgcOn ? "installed" : "NOT installed",
            cfg.fgc ? "[Patches] FGC = 1" : "[Menu] FrameGenToggle = 3 under Proton");
    }
    LARGE_INTEGER qf;
    QueryPerformanceFrequency(&qf);
    // W6 first (the main thread's present wait - the biggest Ally lever)
    effeatures::InstallTo(presentwaits::kW6, fixCtx);
    effeatures::InstallTo(cpucaves::kS1, fixCtx);
    // #165005 FSR frame generation (docs/dev/fg-re-1-waitable.md). FgQueue: the FG proxy arms the game's frame-latency
    // waitable when the previous pair's generated frame is presented (framesSent-1); N lets the game start N more real
    // frames ahead (framesSent-1-2N). Default 1 since 1.8.72 (#172592; opt-in before, #165815); Ally boss A/B #165789 stock FG 18 real fps /
    // 109 ms input->present -> FgQueue=1 27.5 / 68 ms. Menu: Settings > Frame Gen 'Queue 1 more real frame'. Only runs inside the FSR FG proxy's Present, so FG OFF is untouched. Same picture; 0 = stock bytes. Default 1 since 1.8.72 (human #172592).
    // (FgAsync was dropped: +0 real fps in the same A/B.)
    if (cfg.fgq) {
        const bool on = expGroup("FGQ", true, [&]() { fgq_sub = 1 + 2 * (uint64_t)cfg.fgq; return true; });
        Log("FgQueue: %s (game may queue %d more real frame(s) under FSR frame generation)", on ? "ON" : "not installed", cfg.fgq);
    } else {
        Log("FgQueue: off (stock; [Patches] FgQueue=1 or Settings > Frame Gen to try it)");  // #165815: every log/report names the state
    }
    // #167320 FgAsync (patches.json FGA1/FGA2): the game creates the FSR FG context with async-workload support but
    // passes allowAsyncWorkloads = 0 every frame (ApplyGraphicsSettings 39A7F4 zeroes RS+0x205C/D), so the FI proxy runs
    // the whole interpolation (optical flow + FI, ~5.3 ms per real frame on the Ally, 1.55 ms on the RX 9070) on the game
    // queue, strictly after the game frame and before the next one. 1 = always pass 1: the proxy moves the same dispatch
    // to its own COMPUTE queue (sc+B48), fenced on GameFence/InterpolationFence as before, so it overlaps the next game
    // frame. Same shaders, same inputs, same picture. The proxy flushes once when the value changes (0x3777CB0).
    if (cfg.fga) {
        const bool on = expGroup("FGA", true, nullptr);
        Log("FgAsync: %s (frame-gen interpolation on the async compute queue)", on ? "ON" : "not installed");
    } else {
        Log("FgAsync: off (stock)");
    }
    // #170894 FgUiWait (patches.json FGU1, src/fguiwait.h): the proxy Present's gameQueue->Wait(CompositionFence,
    // framesSent) holds the game queue until the presenter composites the previous REAL frame, which it submits only
    // after pacing the generated one (Ally trace qp167867: game queue thread blocked 8.9 ms per real frame on it).
    // 1 = wait for the composite one Present older. Needs FgAsync 0 (FI on the game queue keeps its inputs ordered).
    if (cfg.fgu && cfg.fga) {
        Log("FgUiWait: NOT installed (needs [Patches] FgAsync = 0; stock wait kept)");
    } else if (cfg.fgu) {
        const bool on = expGroup("FGU", true, [&]() { g_fguSub = 2; return true; });
        Log("FgUiWait: %s (game queue waits for the frame-gen composite one Present older)", on ? "ON" : "not installed");
    } else {
        Log("FgUiWait: off (stock)");
    }
    // RWb (notes\stutter.md 3.5): ResStateWaitSwap's cold spin; the wake moves behind the Sleep(0) wrap test (one futile pool-1
    // wake per 256 spins instead of one per spin). Next launch only; no menu item. The cave of loading/loadonly.cpp, always on.
    if (groupOn("RWb")) {
        if (allFound(collect("RWb")) && DepsOk("RWb") && loadonly::InstallRwb(reinterpret_cast<uintptr_t>(g_base), true, &Log)) {
            ++applied;
            Log("RWb: applied (1 site(s), 1 attempt(s))");
        } else {
            ++skipped;
            skippedNames += "RWb ";
            Log("RWb: SKIPPED");
        }
    }
    effeatures::InstallTo(cpucaves::kGL1, fixCtx);
    // LC (1.7.14, notes\loading.md 3 row 4): resource-load managers keep up to 16 requests in flight instead of 10
    // (the boot-flag value 1 stays 1). Same requests and queue order, only more of them started at once.
    // 1.7.30: LC = 1 -> 16 (as before), LC = 11..64 -> that cap (Ally G8 = manager A draining ~1000 queued requests at cap 10,
    // notes\loading-ally-fixed.md 8.9); 2..10 or > 64 -> refused.
    const bool lcValid = cfg.lc == 1 || (cfg.lc >= 11 && cfg.lc <= 64);
    if (cfg.lc != 0 && !lcValid) Log("LC: %d is not 1 or 11..64 - not applied", cfg.lc);
    g_lcCapWanted = cfg.lc == 1 ? 16 : cfg.lc;
    if (expGroup("LC", cfg.lc != 0 && lcValid, nullptr)) {
        g_loaderCap = g_lcCapWanted;
        Log("LC: resource-load managers A/B in-flight cap 10 -> %d (ini LC = %d)", g_lcCapWanted, cfg.lc);
    }
    // LW (1.7.14, notes\loading.md 3 row 5): the managers' Sleep(1) polls wait on an event that finished ResourceStepJobs
    // set, still with the 1 ms timeout as the upper bound.
    if (expOn("LW", [&]() {
            HMODULE k = GetModuleHandleW(L"kernel32.dll");
            auto pw = k ? GetProcAddress(k, "WaitForSingleObject") : nullptr;
            auto ps = k ? GetProcAddress(k, "Sleep") : nullptr;
            auto pe = k ? GetProcAddress(k, "SetEvent") : nullptr;
            HANDLE ev = (pw && ps && pe) ? CreateEventW(nullptr, FALSE, FALSE, nullptr) : nullptr;
            if (!ev) { Log("LW: kernel32 entry points / event not available"); return false; }
            lw_event = (uint64_t)(uintptr_t)ev;
            lw_pWait = (uint64_t)(uintptr_t)pw;
            lw_pSleep = (uint64_t)(uintptr_t)ps;
            lw_pSet = (uint64_t)(uintptr_t)pe;
            lw_resSig = (uint64_t)(uintptr_t)(findItem("LWs")->addr + 8);  // 1343D3D
            lw_mode = (uint32_t)cfg.lw;  // 2 = signal once per armed wait (#185491 item 1); 1 = every completion while waiting
            return true;
        })) {
        g_lwOn = true;
        if (cfg.lw == 2)
            Log("LW: loader managers wait on an event (1 ms timeout) instead of Sleep(1); ResourceStepJob completion signals it once per armed wait (LW = 2, signal-once)");
        else
            Log("LW: loader managers wait on an event (1 ms timeout) instead of Sleep(1); ResourceStepJob completion signals it");
    }
    // Streaming & cache spin-lock fixes (MLM, TSQ, TSM, UTM) - installed AFTER LW so LW's DepsOk runs on clean bytes.
    static bool s_mlmDone = false, s_tsqDone = false, s_tsmDone = false, s_utmDone = false;
    if (cfg.mlm) {
        s_mlmDone = expGroup("MLM", true, [&]() {
            HMODULE k = GetModuleHandleW(L"kernel32.dll");
            auto ps = k ? GetProcAddress(k, "Sleep") : nullptr;
            uint8_t* a = findItem("MLM1")->addr;  // 0F 85 rel32 (jne 0x1ffb62)
            if (!ps || a[0] != 0x0F || a[1] != 0x85) return false;
            const uintptr_t loop = (uintptr_t)(a + 6) + *reinterpret_cast<const int32_t*>(a + 2);
            if (!InModule(loop)) { PSkip_Off("EngineFix", "MLM", "MLM"); return false; }
            mlm_pSleep = (uint64_t)(uintptr_t)ps;
            mlm_loop = (uint64_t)loop;
            mlm_exit = (uint64_t)(uintptr_t)(a + 6);
            mlm_enable = 1;
            return true;
        });
        Log("MLM: %s ([App]MuscleLoadManager 1FFD0D zero-erase spin -> Sleep(1) after mutex unlock)", s_mlmDone ? "ON" : "NOT installed (stock)");
    }
    if (cfg.tsq) {
        s_tsqDone = expGroup("TSQ", true, [&]() {
            HMODULE k = GetModuleHandleW(L"kernel32.dll");
            auto ps = k ? GetProcAddress(k, "Sleep") : nullptr;
            uint8_t* ar = findItem("TSQr")->addr;  // 1343CDD in RequestLoadJob::Execute
            uint8_t* at = findItem("TSQt")->addr;  // 1343D1E in TrySyncJob::Execute
            if (!ps || at[-0x11] != 0xE8) { PSkip_Off("EngineFix", "TSQ", "TSQ"); return false; }
            const uintptr_t needsSync = calleeOf(at - 0x11);  // 0x1FF1E4
            if (!InModule(needsSync)) { PSkip_Off("EngineFix", "TSQ", "TSQ"); return false; }
            tsq_pSleep = (uint64_t)(uintptr_t)ps;
            tsq_needsSync = (uint64_t)needsSync;
            tsq_reqRec = (uint64_t)(uintptr_t)(ar + 0x0F);    // 1343CEC
            tsq_reqExit = (uint64_t)(uintptr_t)(ar + 0x1B);   // 1343CF8
            tsq_syncRec = (uint64_t)(uintptr_t)(at + 0x0F);   // 1343D2D (flows into LWs at 1343D35 if LW=1)
            tsq_syncExit = (uint64_t)(uintptr_t)(at + 0x57);  // 1343D75
            tsq_enable = 1;
            return true;
        });
        Log("TSQ: %s (RequestLoadJob 1343CDD & TrySyncJob 1343D1E no-progress Sleep(1) + wake skip; LW=%s)",
            s_tsqDone ? "ON" : "NOT installed (stock)", g_lwOn ? "ON" : "off");
    }
    if (cfg.tsm) {
        s_tsmDone = expGroup("TSM", true, [&]() {
            uint8_t* aa = findItem("TSMa")->addr;  // 1FF0D2
            uint8_t* ab = findItem("TSMb")->addr;  // 1FF12E: 40 84 F6 75 5F
            if (ab[0] != 0x40 || ab[1] != 0x84 || ab[2] != 0xF6 || ab[3] != 0x75) { PSkip_Off("EngineFix", "TSM", "TSM"); return false; }
            const uintptr_t skip = (uintptr_t)(ab + 5) + *reinterpret_cast<const int8_t*>(ab + 4);  // 1FF192
            if (!InModule(skip)) { PSkip_Off("EngineFix", "TSM", "TSM"); return false; }
            tsm_stepRes = (uint64_t)(uintptr_t)(aa + 0x19);   // 1FF0EB
            tsm_chkFall = (uint64_t)(uintptr_t)(ab + 5);      // 1FF133
            tsm_chkSkip = (uint64_t)skip;                     // 1FF192
            tsm_enable = 1;
            return true;
        });
        Log("TSM: %s ([App]TrySyncManager 1FF0D2/1FF12E progress-gated Sleep(1) fallthrough; LW=%s)",
            s_tsmDone ? "ON" : "NOT installed (stock)", g_lwOn ? "ON" : "off");
    }
    if (cfg.utm) {
        s_utmDone = expGroup("UTM", true, [&]() {
            HMODULE k = GetModuleHandleW(L"kernel32.dll");
            auto ps = k ? GetProcAddress(k, "Sleep") : nullptr;
            Item* it = findItem("UTM1");
            uint8_t* au = it->addr;  // 126689: E8 rel32 -> 0x290900
            const uintptr_t fn = calleeOf(au);
            if (!ps || fn != it->expect) { PSkip_Off("EngineFix", "UTM", "UTM"); return false; }
            if (au[0x17] != 0xFF || au[0x18] != 0x15 || au[0x29] != 0x75) { PSkip_Off("EngineFix", "UTM", "UTM"); return false; }
            uint8_t* relSlot = au + 0x1D + *reinterpret_cast<const int32_t*>(au + 0x19);  // 1266A0 ReleaseSRWLockExclusive IAT slot
            if (!InModule((uintptr_t)relSlot) || !*reinterpret_cast<void**>(relSlot)) { PSkip_Off("EngineFix", "UTM", "UTM"); return false; }
            const uintptr_t loop = (uintptr_t)(au + 0x2B) + *reinterpret_cast<const int8_t*>(au + 0x2A);  // 126660
            if (loop != (uintptr_t)(au - 0x29)) { PSkip_Off("EngineFix", "UTM", "UTM"); return false; }
            utm_fn = (uint64_t)fn;
            utm_pRelSrw = (uint64_t)(uintptr_t)*reinterpret_cast<void**>(relSlot);
            utm_pSleep = (uint64_t)(uintptr_t)ps;
            utm_loop = (uint64_t)loop;
            utm_exit = (uint64_t)(uintptr_t)(au + 0x2B);  // 1266B4
            utm_enable = 1;
            return true;
        });
        Log("UTM: %s (KTGLGraph.Cache.UpdateTileMapping 126689 ring-full spin -> Sleep(1) after SRWLock release)",
            s_utmDone ? "ON" : "NOT installed (stock)");
    }
    effeatures::InstallTo(objopt::kOPF, fixCtx);
    {  // #anybuild: DXB on the known build and on another DLC2 build whose dxb_pack.cpp addresses are all found by pattern (every
       // hook site is still signature-checked by dxb_pack before it is written)
        uint32_t miss = 0;
        int nMiss = 0;
        if (gamerva::SitesOk(known, "dxb_pack.cpp", &miss, &nMiss)) {
            if (!known) Log("DXB: other game build - game addresses found by pattern");
            dxb::Apply(reinterpret_cast<uint8_t*>(g_base), 0);
        } else {
            Log("DXB: not installed on this game build - %s", gamerva::SitesWhy(known, miss, nMiss));
        }
    }
    // SPR (notes\stutter.md): count/time runtime graphics-PSO creates and upload-heap fallbacks. Measurement only.
    static bool s_sprDone = false;
    s_sprDone = expOn("SPR", [&]() {
        Item* g = findItem("SPg");
        Item* u = findItem("SPu");
        const uintptr_t gf = calleeOf(g->addr), uf = calleeOf(u->addr);
        if (gf != g->expect || uf != u->expect) {
            PSkip_Off("EngineFix", "SPR", "SPR");  // #163749
            return false;
        }
        LARGE_INTEGER q0, q1;  // rdtsc ticks per ms
        QueryPerformanceCounter(&q0);
        const uint64_t t0 = __rdtsc();
        Sleep(20);
        QueryPerformanceCounter(&q1);
        const uint64_t t1 = __rdtsc();
        const double us = (double)(q1.QuadPart - q0.QuadPart) * 1e6 / (double)qf.QuadPart;
        const double perUs = us > 0 ? (double)(t1 - t0) / us : 0.0;
        if (perUs < 100.0 || perUs > 10000.0) { Log("SPR: rdtsc calibration looks wrong (%.1f ticks/us)", perUs); return false; }
        g_sprTicksPerUs = perUs;
        spr_slow = (uint64_t)(perUs * 1000.0);
        spr_gfxFn = (uint64_t)gf;
        spr_ufFn = (uint64_t)uf;
        return true;
    });

    effeatures::InstallTo(latency::kTS, fixCtx);

    // ---- worker wakes (notes\worker-power.md): WS counters (measurement only) and ED EffectDisp empty-list skip
    static bool s_wsDone = false;
    s_wsDone = expOn("WS", [&]() {
        auto slotOf = [&](const char* id) -> uint8_t* {  // FF 15 disp32 at the site
            uint8_t* a = findItem(id)->addr;
            uint8_t* s = a + 6 + *(int32_t*)(a + 2);
            return InModule((uintptr_t)s) && *(void**)s ? s : nullptr;
        };
        uint8_t* se = slotOf("WS0");
        uint8_t* wt = slotOf("WSs");
        if (!se || !wt) {
            Log("WS: IAT slot looks wrong");
            PSkip_Off("EngineFix", "WS", cfg.wakeStats ? "WakeStats" : "WG");  // #163749
            return false;
        }
        for (const char* id : {"WS2", "WS3", "WS4", "WS5"})
            if (slotOf(id) != se) {
                Log("WS: %s does not call the same SetEvent slot", id);
                PSkip_Off("EngineFix", "WS", cfg.wakeStats ? "WakeStats" : "WG");  // #163749
                return false;
            }
        {
            const char* wsKey = cfg.wakeStats ? "WakeStats" : "WG";  // the 40800 calls in 3FE14 / 403A0 / 207200 (deps-checked)
            uint64_t r0, r1, r2;
            if (!GameAddr(0x3FF5E, r0, "WS", wsKey) || !GameAddr(0x403D7, r1, "WS", wsKey) || !GameAddr(0x20723D, r2, "WS", wsKey)) return false;
            ws_ret[0] = r0, ws_ret[1] = r1, ws_ret[2] = r2;
        }
        ws_iatSetEvent = (uint64_t)(uintptr_t)se;
        ws_iatWait = (uint64_t)(uintptr_t)wt;
        ws_enable = cfg.wakeStats ? 1u : 0u;  // installed only for WG: counting off (live switch in the menu)
        if (cfg.wg) {
            // rdtsc ticks per microsecond for WG_WindowUs (the window only ever makes the gate more stock-like)
            LARGE_INTEGER q0, q1;
            QueryPerformanceCounter(&q0);
            const uint64_t t0 = __rdtsc();
            Sleep(20);
            QueryPerformanceCounter(&q1);
            const uint64_t t1 = __rdtsc();
            const double us = (double)(q1.QuadPart - q0.QuadPart) * 1e6 / (double)qf.QuadPart;
            const double perUs = us > 0 ? (double)(t1 - t0) / us : 0.0;
            if (perUs < 100.0 || perUs > 10000.0) { Log("WG: rdtsc calibration looks wrong (%.1f ticks/us) - WG not installed", perUs); }
            else {
                g_wgWindowTsc = (uint64_t)(perUs * cfg.wgWindowUs);
                g_wgMax = cfg.wgMaxPending;
                g_wgEnable = cfg.wg == 1 ? 1u : 0u;  // 2 = installed, switched off (live A/B)
                wg_installed = 1;
            }
        }
        return true;
    });
    if (s_wsDone && !wkDone) Log("WS: the wake-check caller split needs the WK site (40A4C) - not installed, split stays 0");
    if (s_wsDone && wg_installed)
        Log("WG: wake gate on the wake-one sites 48C6B / 48D06 installed (switch %s, MaxPending %ld, window %d us); worker "
            "sleep 1A6BC35 wrapped", g_wgEnable ? "ON" : "off", g_wgMax, cfg.wgWindowUs);
    if (cfg.wg && !s_wsDone) Log("WG: needs the WS sites - not installed");
    exDone[efrows::kExpWS] = s_wsDone;
    exDone[efrows::kExpWG] = s_wsDone && wg_installed;
    exDone[efrows::kExpED] = expOn("ED", [&]() {
        Item* k = findItem("EDk");
        Item* j = findItem("EDj");
        const uintptr_t kick = calleeOf(k->addr), join = calleeOf(j->addr);
        if (kick != k->expect || join != j->expect) {
            PSkip_Off("EngineFix", "ED", "ED");  // #163749
            return false;
        }
        ed_kickFn = kick;
        ed_joinFn = join;
        ed_enable = cfg.ed == 1 ? 1u : 0u;  // 2 = installed with the switch off (live A/B from the menu)
        return true;
    });
    if (exDone[efrows::kExpED]) Log("ED: EffectDisp empty-list skip installed, switch %s", ed_enable ? "ON" : "off");

    effeatures::InstallTo(presentwaits::kWL, fixCtx);

    // ---- 1.6.0 opt-in items ---------------------------------------------------------------------------------------
    effeatures::InstallTo(framewaits::kDS, fixCtx);
    effeatures::InstallTo(objopt::kMA, fixCtx);
    // KIDS Job Scheduler Batch 1 (installed after WS/WG, J1, LK, WK so deps stay clean)
    if (expGroup("WF", cfg.wf != 0, nullptr))
        Log("WF: Wake-Forward installed (JobWakeOneInPool 48B9C + JobWakeOne 48C84 scan 0..N-1; Worker 0 first)");
    if (expGroup("J2", cfg.j2 != 0, [&]() {
        uint8_t* p1 = findItem("J2p1")->addr;
        uint8_t* p2 = findItem("J2p2")->addr;
        uint8_t* p3 = findItem("J2p3")->addr;
        uint8_t* p4 = findItem("J2p4")->addr;
        uint8_t* p5 = findItem("J2p5")->addr;
        j2_res_40E64  = (uint64_t)(uintptr_t)(p1 + 8);
        j2_skip_40E83 = (uint64_t)(uintptr_t)(p1 + (0x40E83 - 0x40E5C));
        j2_res_3FFFE  = (uint64_t)(uintptr_t)(p2 + 8);
        j2_skip_40012 = (uint64_t)(uintptr_t)(p2 + (0x40012 - 0x3FFF6));
        j2_res_3F075  = (uint64_t)(uintptr_t)(p3 + 8);
        j2_skip_3F089 = (uint64_t)(uintptr_t)(p3 + (0x3F089 - 0x3F06D));
        j2_res_41659  = (uint64_t)(uintptr_t)(p4 + 5);
        j2_res_41699  = (uint64_t)(uintptr_t)(p5 + 5);
        return true;
    }))
        Log("J2: savedPriority double-xchg plain-load guard (5 sites) + 10 extended plain-load atomics installed");
    if (expGroup("NS", cfg.ns != 0, [&]() {
        uint8_t* b = findItem("NSb")->addr;  // 33 C9 FF 15 disp32
        if (b[2] != 0xFF || b[3] != 0x15) { PSkip_Off("EngineFix", "NS", "NS"); return false; }
        const uintptr_t iat = (uintptr_t)(b + 8 + *(const int32_t*)(b + 4));
        if (!InModule(iat)) { PSkip_Off("EngineFix", "NS", "NS"); return false; }
        ns_iatSleep = (uint64_t)iat;
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        ns_pSwitchToThread = (uint64_t)(uintptr_t)(k32 ? GetProcAddress(k32, "SwitchToThread") : nullptr);
        ns_pauses = (uint32_t)cfg.nsPauses;
        ns_yieldEvery = (uint32_t)cfg.nsYieldEvery;
        return true;
    }))
        Log("NS: JobHelpStep NoSleepFlag PAUSE/yield backoff installed (NS_Pauses=%u, NS_YieldEvery=%u)", ns_pauses, ns_yieldEvery);
    if (expGroup("PFG", cfg.pfg != 0, nullptr))
        Log("PFG: ObjUpdateJobRoot JobParallelForSplit grainSize 1 -> 16 installed (18296B)");
    effeatures::InstallTo(objopt::kBPO, fixCtx);
    effeatures::InstallTo(cpucaves::kMPCS, fixCtx);
    // 1.7.49 VSMA (samelook.cpp, notes\same-look-package.md): VSM batch-loop draws of waiting tiles past the marked + front tiles
    // on 1 visit out of VSMA_K. Live row; 2 = installed, switch off. Original call targets verified against the expected RVAs.
    if (samelook::VsmaIni()) {
        const bool ok = expGroup("VSMA", true, [&]() {
            Item* a = findItem("VSMA1");
            Item* b = findItem("VSMA2");
            Item* c = findItem("VSMA3");
            const uintptr_t ta = calleeOf(a->addr), tb = calleeOf(b->addr), tc = calleeOf(c->addr);
            if (ta != a->expect || tb != b->expect ||
                tc != c->expect) {
                Log("VSMA: call targets differ from v2.02");
                PSkip_Off("EngineFix", "VSMA", "VSMA");  // #163749
                return false;
            }
            uint64_t vsmaSkip = 0;
            if (!GameAddr(0x8F041C, vsmaSkip, "VSMA")) return false;
            samelook::SetVsmaTargets(ta, tb, tc, (uintptr_t)vsmaSkip);  // 8F041C deps-checked
            return true;
        });
        if (!ok) Log("VSMA: NOT installed");
    }
    // Extra performance installs its own sites (extraperf_install.cpp, M5 F3) through this install step and site lookup.
    extraperf::InstallHost epHost;
    epHost.group = expGroup;
    epHost.item = findItem;
    epHost.log = &Log;
    epHost.base = (uintptr_t)g_base;
    epHost.known = known;
    epHost.inModule = &InModule;
    // 1.7.49 LPVR / SKYR / FOGT / CLDR (samelook.cpp): render-config overrides after ApplyGraphicsSettings. One live row each.
    if (samelook::RcoIni() || extraperf::Wanted()) {
        const bool ok = expGroup("RCO", true, [&]() { return true; });
        if (ok) {
            if (samelook::RcoIni()) samelook::SetRcoInstalled();
            if (extraperf::Wanted()) extraperf::InstallSsr(epHost);
        } else {
            Log("RCO: render-config overrides NOT installed (update-rate knobs / Extra performance render-config options)");
        }
    }
    // 1.7.59 Extra performance (extraperf.cpp, notes\extra-performance-settings.md): GI gather scale, meshlet LOD scale, GPU
    // particle share. All levels 0 = pass-through; the menu rows switch them live. Callees verified against the v2.02 RVAs.
    if (extraperf::Wanted()) extraperf::InstallSites(epHost);
    effeatures::InstallTo(cpucaves::kPT1, fixCtx);
    effeatures::InstallTo(vrr::kTG, fixCtx);
    // ---- GitHub #215/#216 RS: the display-settings watcher ignores DisplayResetRebuildSwapchain's result, so a failed
    // swapchain/device recreate leaves the device torn down and the next RenderFrameBegin faults. caveRs calls the original
    // unchanged and logs the result (RsNote). Measurement only: no frame gate, no retry.
    if (expOn("RS", [&]() {
            Item* it = findItem("RS1");
            if (!it || !it->addr) return false;
            const uintptr_t t = calleeOf(it->addr);
            if (t != it->expect) {
                Log("RS: reset call target differs from DisplayResetRebuildSwapchain (226D140 on v2.02; found by pattern on other builds) - not installed");
                PSkip_Off("EngineFix", "RS reset log", "RS");
                return false;
            }
            rs_target = t;
            return true;
        }))
        Log("RS: display reset result log installed (DisplaySettingsWatcher -> 226D140; grep RESET)");

    effeatures::InstallTo(vrr::kVRRStart, fixCtx);

    // periodic stats so a log from a handheld shows the wake rates and the experimental patches working without a
    // profiler. The same thread finds the [App]Game thread for FPC.
    static bool s_anyExp = false;
    for (bool d : exDone) s_anyExp |= d;
    s_anyExp |= effeatures::AnyRowInstalled();
    if (HANDLE h = CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
            struct Snap {
                uint32_t ks, kk;
            };
            auto take = []() {
                return Snap{wk_skipped, wk_kept};
            };
            LARGE_INTEGER f;
            QueryPerformanceFrequency(&f);
            using GetDescFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
            HMODULE k = GetModuleHandleW(L"kernelbase.dll");
            if (!k) k = GetModuleHandleW(L"kernel32.dll");
            auto getDesc = k ? reinterpret_cast<GetDescFn>(GetProcAddress(k, "GetThreadDescription")) : nullptr;
            Snap p = take();
            framewaits::StatsBegin();
            latency::StatsBegin();
            presentwaits::StatsBegin();
            updatecheck::Configure(MenuIni().c_str());
            updatecheck::LaunchModForgeOnce();
            for (int sec = 1;; ++sec) {
                Sleep(1000);
                updatecheck::Tick(MOD_VERSION, &updatecheck::HttpsGet);
                if (sec % 2 == 0) GpuOptRefresh();
                if (sec % 30 == 0 && gpuopt::GetState() != gpuopt::State::Off) {
                    char b[256];
                    Log("stats/s gpuopt: %s", GpuOptStatus(b, sizeof(b)));
                }
                if (sec % 30 == 0 && gimerge::WantsHooks()) gimerge::LogLine();  // 1.7.29 GIProbe / GIMerge
                if (sec % 30 == 0 && psotool::PtclArmed()) {  // Particle visibility / size: GPU particle kernel twins, binds
                    char pb[200];
                    Log("stats/s particles: %s", psotool::PtclStatus(pb, sizeof pb));
                }
                if (sec % 30 == 0) {  // 1.7.32 DQ / P1E7 (drawprep.cpp); empty when neither is installed
                    char b[160];
                    drawprep::StatusLine(b, sizeof(b));
                    if (b[0]) Log("stats/s %s", b);
                    char c[200];
                    meshflags::StatusLine(c, sizeof(c));  // C419 (meshflags.cpp); empty when not installed
                    if (c[0]) Log("stats/s %s", c);
                }
                if (s_wsDone && ws_enable && sec % 30 == 0) WakeStatsLog();
                if (s_sprDone && sec % 30 == 0) SprLog();
                if (wg_installed && sec % 30 == 0) {
                    static LONG64 pS = 0, pC = 0, pT = 0;
                    const LONG64 s = g_wgSkipped, c = g_wgCounted, t = g_wgStale;
                    long pend = 0, peak = 0;
                    for (const WgPoolState& ps : g_wgPool) {
                        pend += ps.pending > 0 ? ps.pending : 0;
                        peak = std::max(peak, (long)ps.pending);
                    }
                    Log("stats/s WG: wake-one wakes skipped %lld, counted (worker on its way) %lld, stale window -> woke %lld | "
                        "pending now %ld (max per pool %ld), switch %s",
                        (s - pS) / 30, (c - pC) / 30, (t - pT) / 30, pend, peak, g_wgEnable ? "ON" : "off");
                    pS = s; pC = c; pT = t;
                }
                if (sec % 30 == 0) HvLogTick(sec, getDesc);  // HV proof line (#165609, report #193)
                if (g_fwpOn && sec % 30 == 0) {
                    static LONG pC = 0, pP = 0, pK = 0, pB = 0;
                    static LONG64 pT = 0;
                    const LONG c = g_fwpCalls, pk = g_fwpParks, kc = g_fwpKicks, b = g_fwpBounded;
                    const LONG64 t = g_fwpTicks, mx = InterlockedExchange64(&g_fwpMaxTicks, 0);
                    const double ms = (double)(t - pT) * 1e3 / (double)f.QuadPart;
                    Log("stats/s FWP: frame-wait spins %ld/30s, total %.1f ms/30s (avg %.0f us, max %.0f us), timer parks %ld, kicks %ld, "
                        "bounded %ld (mode %d)", c - pC, ms, c > pC ? ms * 1e3 / (double)(c - pC) : 0.0,
                        (double)mx * 1e6 / (double)f.QuadPart, pk - pP, kc - pK, b - pB, g_fwpMode);
                    pC = c; pP = pk; pK = kc; pB = b; pT = t;
                }
                if (s_mlmDone && sec % 30 == 0) {
                    static uint64_t pS = 0, pP = 0;
                    const uint64_t s = mlm_sleeps, pr = mlm_prog;
                    Log("stats/s MLM: sleeps %llu (+%llu/30s), progress %llu (+%llu/30s)",
                        (unsigned long long)s, (unsigned long long)(s - pS),
                        (unsigned long long)pr, (unsigned long long)(pr - pP));
                    pS = s; pP = pr;
                }
                if (s_tsqDone && sec % 30 == 0) {
                    static uint64_t pRS = 0, pRP = 0, pSS = 0, pSP = 0;
                    const uint64_t rs = tsq_reqSleeps, rp = tsq_reqProg, ss = tsq_syncSleeps, sp = tsq_syncProg;
                    Log("stats/s TSQ: ReqLoad sleeps %llu (+%llu/30s) prog %llu (+%llu/30s) | TrySync sleeps+wakeskip %llu (+%llu/30s) prog %llu (+%llu/30s)",
                        (unsigned long long)rs, (unsigned long long)(rs - pRS), (unsigned long long)rp, (unsigned long long)(rp - pRP),
                        (unsigned long long)ss, (unsigned long long)(ss - pSS), (unsigned long long)sp, (unsigned long long)(sp - pSP));
                    pRS = rs; pRP = rp; pSS = ss; pSP = sp;
                }
                if (s_tsmDone && sec % 30 == 0) {
                    static uint64_t pP = 0, pN = 0, pE = 0, pU = 0;
                    const uint64_t pr = tsm_prog, np = tsm_noProg, er = tsm_erased, uy = tsm_urgYield;
                    Log("stats/s TSM: step prog %llu (+%llu/30s), no-prog %llu (+%llu/30s), erased %llu (+%llu/30s), urgent-yield %llu (+%llu/30s)",
                        (unsigned long long)pr, (unsigned long long)(pr - pP), (unsigned long long)np, (unsigned long long)(np - pN),
                        (unsigned long long)er, (unsigned long long)(er - pE), (unsigned long long)uy, (unsigned long long)(uy - pU));
                    pP = pr; pN = np; pE = er; pU = uy;
                }
                if (s_utmDone && sec % 30 == 0) {
                    static uint64_t pS = 0, pP = 0;
                    const uint64_t s = utm_sleeps, pr = utm_prog;
                    Log("stats/s UTM: ring-full sleeps %llu (+%llu/30s), progress %llu (+%llu/30s)",
                        (unsigned long long)s, (unsigned long long)(s - pS),
                        (unsigned long long)pr, (unsigned long long)(pr - pP));
                    pS = s; pP = pr;
                }
                if (s_asyncKnown && sec % 30 == 0) {  // async compute queues the engine created (live slot table, .bss 0x45C0460)
                    const uint8_t* tb = g_base + Grva(0x45C0460);
                    int n = 0; char sl[64] = ""; size_t o = 0;
                    for (int i = 0; i < 13; ++i)
                        if (tb[12 * i] && *reinterpret_cast<const uint32_t*>(tb + 12 * i + 8) == (uint32_t)i) { ++n; o += snprintf(sl + o, sizeof sl - o, " %d", i); }
                    Log("stats/s ASYNC: %d async compute queue(s), slots%s (AS0 %s)", n, n ? sl : " -", s_as0Applied ? "applied" : "off");
                    char ab[400];
                    asyncslots::StatusLine(ab, sizeof ab, reinterpret_cast<uintptr_t>(g_base));
                    if (ab[0]) Log("stats/s %s", ab);
                }
                if (sec % 30 == 0 && ptstart::Applied()) {  // PTS: > 0 = the start race happened and was held off
                    static long s_ptsLogged = -1;
                    const long w = ptstart::WaitRounds();
                    if (w != s_ptsLogged) { Log("PTS: present thread start waits %ld round(s) of 1 ms for its event", w); s_ptsLogged = w; }
                }
                if (sec % 30 == 0) tilestats::LogLine();  // no-op unless TileStats / TileBatch != 0
                if (sec % 30 == 0) { dxb::LogStats(); gpu_uploadheap::LogStats(); }
                mirrorhooks::Tick1s();                   // no-op unless [GpuOpt] CbvMirror != 0
                if (sec % 30 == 0) fgstamp::LogLine();   // no-op unless [Profiler] FgStamp != 0
                if (sec % 30 == 0) dsubcount::LogLine();  // no-op unless [Profiler] DrawSubmitCount = 1
                if (sec % 30 == 0) scenemirror::LogLine();   // no-op unless SceneBufMirror / SceneBufProbe != 0
                if (sec % 30 == 0) pj::LogLine();        // no-op unless [Patches] PJ != 0
                if (sec % 30 == 0) {                     // M5 F2: the levers' 30 s lines, one table (lever.h); each is empty when off
                    static const lever::StatusRow kLeverStats[] = {
                        {"%s", 1024, [](char* b, unsigned n) { samelook::StatusLine(b, n, 30); }},  // 1.7.49 VSMA / LPVR / SKYR / FOGT / CLDR
                        {"%s", 1024, [](char* b, unsigned n) { extraperf::StatusLine(b, n); }},     // 1.7.59 Extra performance levels + counts
                        {"stats/s %s", 512, [](char* b, unsigned n) { psomemo::StatusLine(b, n, 30); }},   // 1.7.58 [Patches] PCM
                        {"stats/s %s", 256, [](char* b, unsigned n) { cbvupload::StatusLine(b, n); }},     // 1.7.60-cbu1 CBU keys
                    };
                    for (const lever::StatusRow& r : kLeverStats) {
                        char b[1024];  // largest row cap; a bigger cap is clamped (cx-ops #158913 nit)
                        r.line(b, r.cap < sizeof b ? r.cap : (unsigned)sizeof b);
                        if (b[0]) Log(r.fmt, b);
                    }
                    vfxstats::LogLine();
                }
                effeatures::Tick((unsigned)sec);
                if (g_fgcOn) {  // 1.7.44: a skipped null texture = a crash the guard prevented; log it within a second
                    static uint32_t s_nullSeen = 0;
                    const uint32_t nn = fgc_srcNull + fgc_dstNull;
                    if (nn != s_nullSeen) {
                        Log("FGC: frame-generation copy job with a NULL texture skipped (source %u, destination %u so far) - the "
                            "stock game reads [0+90h] here and crashes (vkd3d-proton #2845). FG keeps running; if generated "
                            "frames look wrong, turn FG off", fgc_srcNull, fgc_dstNull);
                        s_nullSeen = nn;
                    }
                }
                if (sec % 30) continue;
                if (g_rd.enabled) Log("RD totals: rounds %ld timeouts %ld wakes %ld errors %ld fallback %ld",
                    g_rd.rounds,g_rd.timeouts,g_rd.wakes,g_rd.errors,g_rd.failed);
                if (g_mw.enabled) Log("MW totals: wait rounds %ld timeouts %ld wakes %ld errors %ld",
                    g_mw.rounds, g_mw.timeouts, g_mw.wakes, g_mw.errors);
                if (g_aw.enabled) Log("AW totals: wait rounds %ld timeouts %ld wakes %ld errors %ld",
                    g_aw.rounds, g_aw.timeouts, g_aw.wakes, g_aw.errors);
                if (g_srjWaits || g_srjIdle) Log("AX totals: SRJ waits %ld none-busy %ld", g_srjWaits, g_srjIdle);
                if (g_pd.enabled) Log("PD totals: backoff rounds %ld done-in-spin %ld yields %ld",
                    g_pd.rounds, g_pd.quick, g_pd.yields);
                if (g_lwOn && lw_mode == 2) Log("LW totals: signals %u (signal-once)", lw_signals);
                if (g_fgcOn) {
                    static uint32_t s_pSrc = 0, s_pHits = 0;
                    const uint32_t src = fgc_src, hits = fgp_hits;
                    Log("stats/s FG: copy jobs %u (= frames interpolated/s = real fps while FSR FG runs), NULL textures skipped "
                        "src %u / dst %u (total) | FGP %s, paused frames %u",
                        (src - s_pSrc) / 30, fgc_srcNull, fgc_dstNull, "not installed",
                        (hits - s_pHits) / 30);
                    s_pSrc = src;
                    s_pHits = hits;
                }
                Snap n = take();
                static uint32_t s_pRescued = 0;  // #183411: lost wakes the list-head re-check kept (count per 30 s, not /s)
                const uint32_t rescued = wk_rescued;
                // one fix per part; a fix in its own file hands in its own text (ef_feature.h stats)
                auto part = [](const ef::Feature& fix, const char* fmt, auto... v) {
                    char t[256];
                    snprintf(t, sizeof t, fmt, v...);
                    return effeatures::Rate(fix, t);
                };
                const std::string rates =
                    "stats/s: " + effeatures::Rate(framewaits::kW3) +
                    ", " + effeatures::Rate(framewaits::kL1) +
                    ", " + effeatures::Rate(framewaits::kF1) +
                    ", " + part(jobwakes::kWK, "WK wakes kept %u / skipped %u (head re-check kept %u in 30 s)", (n.kk - p.kk) / 30,
                                (n.ks - p.ks) / 30, rescued - s_pRescued);
                Log("%s", rates.c_str());
                s_pRescued = rescued;
                const std::string exp =
                    "stats/s exp: " + effeatures::Rate(presentwaits::kW6) +
                    " | " + effeatures::Rate(cpucaves::kPP) + " | " + effeatures::Rate(cpucaves::kFPC) + " | " + effeatures::Rate(cpucaves::kM1) +
                    " | " + effeatures::Rate(cpucaves::kX1) + " | " + effeatures::Rate(cpucaves::kE1);
                if (s_anyExp) Log("%s", exp.c_str());
                p = n;
            }
        }, nullptr, 0, nullptr)) CloseHandle(h);
    {  // in-game overlay: FPS counter + startup popup (osd.cpp) + mod menu (menu.cpp)
        std::wstring iniPath = SelfPathWithExt(L".ini");
        const std::wstring menuIni = MenuIni();
        menu::Host mh;
        efrows::RowHost rh;  // Engine Fix's own menu rows (ef_rows.h)
        mh.version = MOD_VERSION;
        mh.tuning = &LiveTuning;
        mh.log = &Log;
        mh.iniPath = iniPath.c_str();
        mh.menuIniPath = menuIni.c_str();
        mh.base = g_base;
        mh.knownBuild = known;
        rh.log = mh.log;
        rh.iniPath = mh.iniPath;
        rh.base = mh.base;
        rh.knownBuild = known;
        rh.wine = wine != nullptr;
        vrr::FillRows(rh);
        framewaits::FillRows(rh);
        if (wkDone) rh.wkEnable = reinterpret_cast<volatile uint32_t*>(&wk_enable);
        rh.wkKept = reinterpret_cast<volatile uint32_t*>(&wk_kept);
        rh.wkSkipped = reinterpret_cast<volatile uint32_t*>(&wk_skipped);
        rh.workerCap = cfg.workerCap;
        rh.p12 = cfg.p12;
        rh.fwp = cfg.fwp;
        rh.fgQueue = cfg.fgq;
        // experimental patches: live switch when installed (M2/J1/S1 are code bytes only: next launch)
        auto U = [](uint32_t& v) { return reinterpret_cast<volatile uint32_t*>(&v); };
        volatile uint32_t* sw[efrows::kNumExp] = {};
        sw[efrows::kExpWS] = U(ws_enable);
        sw[efrows::kExpED] = U(ed_enable);
        sw[efrows::kExpWG] = &g_wgEnable;
        const int iniv[efrows::kNumExp] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                                         0, 0, cfg.wakeStats, cfg.ed, 0, 0,
                                         cfg.wg, 0, 0, 0, 0, 0, 0, 0, 0,
                                         0, 0, 0, 0, 0, 0, 0};  // 0: DQ .. AS are set after drawprep::Start below, the rest by effeatures::FillRows
        for (int i = 0; i < efrows::kNumExp; ++i) {
            rh.exp[i].ini = iniv[i] ? 1 : 0;
            rh.exp[i].applied = exDone[i];
            if (exDone[i]) rh.exp[i].enable = sw[i];
        }
        effeatures::FillRows(rh);
        rh.ppRan = U(pp_ran);
        rh.ppSkipped = U(pp_skipped);
        rh.m1Refresh = U(m1_refresh);
        rh.x1Skip = U(x1_skip);
        rh.e1Skip = reinterpret_cast<volatile uint64_t*>(&e1_skip);
        rh.e1Upd = reinterpret_cast<volatile uint64_t*>(&e1_upd);
        rh.fpcHits = reinterpret_cast<volatile uint64_t*>(&fpc_hits);
        rh.fpcMisses = reinterpret_cast<volatile uint64_t*>(&fpc_misses);
        rh.w6Waits = &presentwaits::g_w6Waits;
        rh.w6Sleeps = &presentwaits::g_w6Sleeps;
        rh.w6Ticks = &presentwaits::g_w6Ticks;
        rh.tsInDispUs = &latency::g_tsInDispUs;
        rh.gpuStatus = &GpuOptStatus;
        rh.gpStatus = &diag::GpuStatus;
        rh.gfWaits = &presentwaits::g_gfWaits;
        rh.gfTicks = &presentwaits::g_gfTicks;
        rh.gfFallbacks = &presentwaits::g_gfFallbacks;
        rh.wgSkipped = &g_wgSkipped;
        {  // 1.7.32 DQ main-loop retry quantum / P1E7 texture-loop prefetch (drawprep.cpp, [Patches] DQ = P1E7 = 0).
           // After the DS group: DS checks the loop bytes DQ overwrites as its dependency.
            drawprep::StartInfo di;
            di.log = &Log;
            di.iniPath = iniPath.c_str();
            di.base = reinterpret_cast<uintptr_t>(g_base);
            di.knownBuild = known;
            drawprep::Start(di);
            // C419 (meshflags.cpp, [Patches] C419 = 0): after the MA group, whose plain-load bytes it accepts inside 419A8
            meshflags::StartInfo mi;
            mi.log = &Log;
            mi.iniPath = iniPath.c_str();
            mi.base = reinterpret_cast<uintptr_t>(g_base);
            meshflags::Start(mi);
            // 1.7.39: live menu rows for the two drawprep switches (same in-launch A/B as the other experimental rows)
            const struct { int e; const wchar_t* key; volatile uint32_t* sw; } dpRows[] = {
                {efrows::kExpDQ, L"DQ", drawprep::DqSwitch()}, {efrows::kExpP1E7, L"P1E7", drawprep::P1e7Switch()},
                {efrows::kExpW1B, L"W1B", drawprep::W1bSwitch()}, {efrows::kExpRPA, L"RPA", drawprep::RpaSwitch()}};  // 1.7.42
            for (const auto& r : dpRows) {
                rh.exp[r.e].ini = patchdef::PatchIniInt(r.key, 0, iniPath.c_str()) ? 1 : 0;
                rh.exp[r.e].applied = r.sw != nullptr;
                rh.exp[r.e].enable = r.sw;
            }
        }
        {  // 1.7.44 AS (asyncslots.cpp, [Patches] AS = 0): live producer switch for the async slots added at boot
            asyncslots::StartInfo ai;
            ai.log = &Log;
            ai.base = reinterpret_cast<uintptr_t>(g_base);
            ai.knownBuild = known;
            ai.boot = &asBoot;
            asyncslots::Start(ai);
            rh.exp[efrows::kExpAS].ini = asBoot.mode ? 1 : 0;
            rh.exp[efrows::kExpAS].applied = asyncslots::Switch() != nullptr;
            rh.exp[efrows::kExpAS].enable = asyncslots::Switch();
        }
        {  // PJH (psojournal.h, [Patches] PJH = 1): live switch of the PSO hand-over (pj::Start ran with psotool::Start, above)
            rh.exp[efrows::kExpPJH].ini = patchdef::PatchIniInt(L"PJH", 1, iniPath.c_str()) == 1 ? 1 : 0;
            rh.exp[efrows::kExpPJH].applied = pj::HandoverSwitch() != nullptr;
            rh.exp[efrows::kExpPJH].enable = pj::HandoverSwitch();
        }
        {  // 1.7.49 same-look package rows (samelook.cpp): VSMA + the four update-rate knobs
            const struct { int e; int ini; volatile uint32_t* sw; } rows[] = {
                {efrows::kExpVSMA, samelook::VsmaIni(), samelook::VsmaSwitch()},
                {efrows::kExpLPVR, (int)patchdef::PatchIniInt(L"LPVR", 0, iniPath.c_str()), samelook::KnobSwitch(samelook::kLpv)},
                {efrows::kExpSKYR, (int)patchdef::PatchIniInt(L"SKYR", 0, iniPath.c_str()), samelook::KnobSwitch(samelook::kSky)},
                {efrows::kExpFOGT, (int)patchdef::PatchIniInt(L"FOGT", 0, iniPath.c_str()), samelook::KnobSwitch(samelook::kFogT)},
                {efrows::kExpCLDR, (int)patchdef::PatchIniInt(L"CLDR", 0, iniPath.c_str()), samelook::KnobSwitch(samelook::kCloud)},
            };
            for (const auto& r : rows) {
                rh.exp[r.e].ini = r.ini == 1 ? 1 : 0;
                rh.exp[r.e].applied = r.sw != nullptr;
                rh.exp[r.e].enable = r.sw;
            }
        }
        {
            psomemo::StartInfo pmi;  // 1.7.58 PCM graphics-PSO lookup memo ([Patches] PCM = 0; psomemo.cpp, live row)
            pmi.log = &Log;
            pmi.iniPath = iniPath.c_str();
            pmi.base = reinterpret_cast<uintptr_t>(g_base);
            pmi.knownBuild = known;
            psomemo::Start(pmi);
            bkstats::StartInfo bki;  // 1.7.58-bk1 BKS back-end census ([Profiler] Backend = 0) + KL ([Tuning] KL_Div = 0, live)
            bki.log = &Log;
            bki.iniPath = iniPath.c_str();
            bki.base = reinterpret_cast<uintptr_t>(g_base);
            bki.knownBuild = known;
            bkstats::Start(bki);
            vfxstats::Start(reinterpret_cast<uintptr_t>(g_base), known, &Log);
            cbvupload::StartInfo cbi;  // 1.7.60-cbu1 CBU constant uploads ([Patches] CBS / CBN / CBT = 0; cbvupload.cpp)
            cbi.log = &Log;
            cbi.iniPath = iniPath.c_str();
            cbi.base = reinterpret_cast<uintptr_t>(g_base);
            cbi.knownBuild = known;
            cbvupload::Start(cbi);
            rh.exp[efrows::kExpPCM].ini = patchdef::PatchIniInt(L"PCM", 0, iniPath.c_str()) == 1 ? 1 : 0;
            rh.exp[efrows::kExpPCM].applied = psomemo::Switch() != nullptr;
            rh.exp[efrows::kExpPCM].enable = psomemo::Switch();
        }
        menu::Configure(mh);  // copies everything; must run before osd::Start (which asks menu::Enabled)
        efrows::Start(rh);
        {  // GPU barrier batching (gpuopt.cpp, [GpuOpt]); returns at once, does nothing with Barriers = 0. Before osd::Start:
           // the osd install thread calls gpuopt::InstallNow() once the engine renders.
            fgstamp::Start(&Log, iniPath.c_str(), g_base);  // #168393 FGS ([Profiler] FgStamp = 0)
            skipfx::StartInfo sk;  // [Debug] SkipFx diagnostic (cost-vs-looks skip list; default 0 = nothing installed)
            sk.log = &Log;
            sk.iniPath = iniPath.c_str();
            sk.gameFrames = &efpresent::Frames;
            skipfx::Start(sk);
            gpuopt::StartInfo gi;
            gi.log = &Log;
            gi.iniPath = iniPath.c_str();
            gi.wine = wine;
            gi.gpuProf = diag::WantsHooks();        // a GPU profiler rides on gpuopt's command-list thunks (Probe tool sink)
            gi.giMerge = gimerge::WantsHooks();  // 1.7.29: GIProbe / GIMerge ride on gpuopt's command-list thunks
            gi.skipFx = skipfx::WantsHooks();
            gi.fgStamp = fgstamp::WantsHooks();     // #168566 FgStamp = 3: per-list stamps tagged by first PSO
            gpuopt::Start(gi);
        }
        {  // tile-mapping / queue-sync census (tilestats.cpp; [Profiler] TileStats = 0, [GpuOpt] TileBatch = 0)
            tilestats::StartInfo ti;
            ti.log = &Log;
            ti.iniPath = iniPath.c_str();
            tilestats::Start(ti);
        }
        bool loOn = false;
        if (cfg.loadOnly) {  // 1.7.23 LO: GF/W6/RWb only inside the 58A load window (loadonly.cpp; #anybuild: its own SitesOk gate)
            loadonly::StartInfo oi;
            oi.log = &Log;
            oi.base = reinterpret_cast<uintptr_t>(g_base);
            oi.knownBuild = known;
            oi.gf = presentwaits::GfSwitch();
            oi.w6 = presentwaits::W6Switch();
            oi.rwbUser = (uint32_t)(cfg.rwbUser != 0);
            loOn = loadonly::Start(oi);
        }
        Log("LoadOnlyCpuFixes = %d (%s); user GF %d W6 %d RWb %d", cfg.loadOnly,
            cfg.loadOnly ? (loOn ? "gate thread started" : "not started, see the LO: line") : "off, GF/W6/RWb follow their own keys", presentwaits::set.gfUser,
            presentwaits::set.w6User, cfg.rwbUser);
        // our load-related patches are in (LC, LW, LO, asset hooks): Streaming may put its hooks on the same code now
        efctx::Set(N3CTX_EF_LOADER_CAP, g_loaderCap);
        efctx::Set(N3CTX_EF_BOOT, N3EF_BOOT_DONE);
        {  // 1.7.41: BossLog / RematchLog / InvLog and [Rematch] moved to Nioh3BossRematch.asi (its own ini); say so if the old keys are set
            const wchar_t* moved[][2] = {{L"Debug", L"BossLog"}, {L"Debug", L"RematchLog"}, {L"Debug", L"InvLog"}, {L"Rematch", L"Enable"}};
            for (auto& k : moved)
                if (GetPrivateProfileIntW(k[0], k[1], 0, iniPath.c_str()))
                    Log("[%ls] %ls: moved to Nioh3BossRematch (set it in Nioh3BossRematch.ini; this ASI has no boss hooks since 1.7.41)", k[0], k[1]);
        }
        if (cfg.iats || diag::LiveControl()) {  // #180786/#914 IATS (iatshim.h, [Perf] IATS = 1 by default, #203269): undo the ASI loader's call shims on a few kernel32 import slots.
            // Runs here, after code decryption and the whole install phase, i.e. long after the loader has loaded every ASI.
            // With LiveCtl on and IATS = 0 the slots are only recorded, so a one-launch A/B can flip them (Tuning.IATS).
            iatshim::Hooks ih;
            ih.isLoaderCode = &iatshim::RealIsLoaderCode;
            ih.resolve = &iatshim::RealResolve;
            ih.store = &iatshim::RealStore;
            ih.log = &Log;
            const iatshim::Result ir = iatshim::Undo(reinterpret_cast<uint8_t*>(g_base), ih, cfg.iats != 0);
            Log("IATS: %d wanted kernel32 imports found, %d pointed into the ASI loader, %d restored, %d not restored", ir.found, ir.shimmed, ir.patched, ir.failed);
        }
        {  // #169579 DSC DrawSubmit counter (dsubcount.cpp, [Profiler] DrawSubmitCount = 0 by default): measurement only
            dsubcount::StartInfo di;
            di.log = &Log;
            di.iniPath = iniPath.c_str();
            di.base = reinterpret_cast<uintptr_t>(g_base);
            di.knownBuild = known;
            dsubcount::Start(di);
        }
        {  // 1.7.57 SBM meshlet scene-buffer mirror ([GpuOpt] SceneBufMirror = 0, [Profiler] SceneBufProbe = 0; scenemirror.cpp,
           // notes\rebar-fix-v3.md): installs the 5D417 call-site hook only when one of the keys is on
            scenemirror::StartInfo si2;
            si2.log = &Log;
            si2.iniPath = iniPath.c_str();
            si2.base = reinterpret_cast<uintptr_t>(g_base);
            si2.knownBuild = known;
            scenemirror::Start(si2);
        }
        {  // OSS probe (ossprobe.cpp, [Debug] OctreeProbe/StreamPumpProbe/SaveSnapProbe = 0 by default; #152382/#152387/#152396)
            ossprobe::StartInfo oi;
            oi.log = &Log;
            oi.iniPath = iniPath.c_str();
            oi.base = reinterpret_cast<uintptr_t>(g_base);
            oi.knownBuild = known;
            oi.gameFrames = &efpresent::Frames;
            ossprobe::Start(oi);
        }
        {  // UQ UiQuadMirror (uimirror.cpp, [Debug] UiQuadMirror = 0 by default; #170805): UI quad build on a cached vertex copy
            uimirror::StartInfo ui;
            ui.log = &Log;
            ui.iniPath = iniPath.c_str();
            ui.base = reinterpret_cast<uintptr_t>(g_base);
            ui.knownBuild = known;
            uimirror::Start(ui);
        }
        {  // KeepRunningUnfocused (unfocused.cpp, [Debug] 0 by default)
            unfocused::StartInfo ui;
            ui.log = &Log;
            ui.iniPath = iniPath.c_str();
            ui.base = g_base;
            ui.knownBuild = known;
            if (ControllerFeaturesOn()) unfocused::Start(ui);
        }
        {  // PadLatency (padlat.cpp, [Debug] PadLatency = 0 by default; notes\pad-latency.md): measurement only
            padlat::StartInfo li;
            li.log = &Log;
            li.iniPath = iniPath.c_str();
            li.base = g_base;
            li.knownBuild = known;
            if (latency::TsInstalled()) {
                li.tsRing = reinterpret_cast<const volatile int64_t*>(lat_ring);
                li.tsRingIdx = &lat_ringidx;
                li.tsOn = &lat_ts;
            }
            if (ControllerFeaturesOn()) padlat::Start(li);  // before efpresent::Start: it asks padlat::WantsPresentHook()
        }
        steamtext::Start(&Log, iniPath.c_str());  // the Report box: typing with a controller
        {  // PadListGuard (padguard.cpp, [General] PadListGuard = 1): a null `next` link in the pad manager's list walks ends
           // the walk for that frame instead of crashing (GitHub #79 / #55; game-side race, see padguard_cave.h)
            padguard::StartInfo pgi;
            pgi.log = &Log;
            pgi.iniPath = iniPath.c_str();
            pgi.base = reinterpret_cast<uintptr_t>(g_base);
            pgi.knownBuild = known;
            padguard::Start(pgi);
        }
        {  // SonyPad (sonypad.cpp, GitHub #223): while the mod menu is open, a PlayStation pad read through the game's own HID path
           // (not XInput) is hidden from the game like the XInput pad; no ini key, it follows the menu
            sonypad::StartInfo spi;
            spi.log = &Log;
            spi.base = reinterpret_cast<uintptr_t>(g_base);
            spi.menuOpen = [] { return menulink::MenuOpen() == 1; };
            spi.owner = "EngineFix";
            if (ControllerFeaturesOn()) sonypad::Start(spi);
        }
        {  // PadMapLock (padmaplock.cpp, [General] PadMapLock = 1): the key-config rebuild of the pad maps (worker thread) and the
           // per-frame pad walks share one lock, so a walk never at()s a half-rebuilt map (GitHub #51 / #87 / #88 root cause)
            padmaplock::StartInfo pmi;
            pmi.log = &Log;
            pmi.iniPath = iniPath.c_str();
            pmi.base = reinterpret_cast<uintptr_t>(g_base);
            pmi.knownBuild = known;
            padmaplock::Start(pmi);
        }
        {  // AiChainGuard (aichainguard.cpp, [General] AiChainGuard = 1): a boss AI chain list that runs into unreadable memory
           // ends the copy at the last readable row instead of crashing (GitHub #95 / #30; game-side, see aichainguard.h)
            aichainguard::StartInfo agi;
            agi.log = &Log;
            agi.iniPath = iniPath.c_str();
            agi.base = reinterpret_cast<uintptr_t>(g_base);
            agi.knownBuild = known;
            aichainguard::Start(agi);
        }
        {  // CharHelpWait (charhelp.cpp, [Perf] CharHelpWait = 0): Scheduler0 help-runs the character phase-6 jobs at the
           // CharacterUpdateEventJoin 90CA90 (same JobHelpStep as the phase-5 join) instead of sleeping (TASK #170620)
            charhelp::StartInfo chi;
            chi.log = &Log;
            chi.iniPath = iniPath.c_str();
            chi.base = reinterpret_cast<uintptr_t>(g_base);
            chi.knownBuild = known;
            charhelp::Start(chi);
        }
        {  // MotionGuard (motionguard.cpp, [General] MotionGuard = 1): missing or freed motion data in the root-motion track
           // lookup / motion key walk reads as "no motion data" instead of crashing (GitHub #143 / #144 / #103; game-side)
            motionguard::StartInfo mgi;
            mgi.log = &Log;
            mgi.iniPath = iniPath.c_str();
            mgi.base = reinterpret_cast<uintptr_t>(g_base);
            mgi.knownBuild = known;
            motionguard::Start(mgi);
        }
        {  // ResInfoGuard (resinfoguard.cpp, [General] ResInfoGuard = 1): a resource header whose sizes do not add up
           // is rejected instead of hitting the game's breakpoint (GitHub #145; the reader's own false return)
            resinfoguard::StartInfo rii;
            rii.log = &Log;
            rii.iniPath = iniPath.c_str();
            rii.base = reinterpret_cast<uintptr_t>(g_base);
            rii.knownBuild = known;
            resinfoguard::Start(rii);
        }
        coreguard::Start(reinterpret_cast<uintptr_t>(g_base), &Log);  // coreguard.h (#307): a soul core with no game data is skipped
        {  // BannerGuard (bannerguard.cpp, [General] BannerGuard = 1): an area-name banner closed by a pause while it starts
           // (key reset to id 0) skips its text instead of reading a missing area record (GitHub #213; game-side)
            bannerguard::StartInfo bgi;
            bgi.log = &Log;
            bgi.iniPath = iniPath.c_str();
            bgi.base = reinterpret_cast<uintptr_t>(g_base);
            bgi.knownBuild = known;
            bannerguard::Start(bgi);
        }
        {  // DeviceResetGuard (devresetguard.cpp, [General] DeviceResetGuard = 1): a display reset that fails after a VSync /
           // Frame Generation change is retried by the game's own watcher while frames are held (GitHub #215 / #216)
            devresetguard::StartInfo dri;
            dri.log = &Log;
            dri.iniPath = iniPath.c_str();
            dri.base = reinterpret_cast<uintptr_t>(g_base);
            dri.knownBuild = known;
            devresetguard::Start(dri);
        }
        {  // HidPollOnChange (hidpoll.cpp, [Perf] HidPollOnChange = 0): the PlayStation pad thread rescans HID on a device
           // plug/unplug instead of every 500 ms (board #747; same look, CPU only; sites by signature, refuses on a miss)
            hidpoll::StartInfo hpi;
            hpi.log = &Log;
            hpi.iniPath = iniPath.c_str();
            hpi.base = reinterpret_cast<uintptr_t>(g_base);
            hidpoll::Start(hpi);
        }
        {  // AssertGuard (assertguard.cpp, [General] AssertGuard = 1): a game assert logs its message and continues past the
           // game's leftover debug break instead of closing (GitHub #153; the call sites' own recovery code runs)
            assertguard::StartInfo agi;
            agi.log = &Log;
            agi.iniPath = iniPath.c_str();
            agi.base = reinterpret_cast<uintptr_t>(g_base);
            agi.knownBuild = known;
            assertguard::Start(agi);
        }
        {  // HoldKeyGap (holdkeygap.cpp, [General] HoldKeyGap = 3 default): a move branch key that falls between two uneven frames
           // (held attack -> martial art at frame 12) is tested instead of skipped (human #120716, notes/hold-re-120730.md)
            holdkeygap::StartInfo hki;
            hki.log = &Log;
            hki.iniPath = iniPath.c_str();
            hki.base = reinterpret_cast<uintptr_t>(g_base);
            hki.knownBuild = known;
            hki.setState = &reports::SetState;  // GH #154 last held presses in the report
            hki.lastRelease = &menulink::LastRelease;  // GH #154 player presses vs AI
            hki.anyDown = &menulink::AnyDown;  // human 2026-12-08: no stall time while no key / button is down (native PS pad)
            if (ControllerFeaturesOn()) holdkeygap::Start(hki);
        }
        {  // 1.7.48 SkipBootNotice (bootnotice.cpp, [Debug] SkipBootNotice, off by default):
           // skips the every-boot autosave notice + the "reset settings?" warning, logs the boot sequencer state
            bootnotice::StartInfo bi;
            bi.log = &Log;
            bi.iniPath = iniPath.c_str();
            bi.base = reinterpret_cast<uintptr_t>(g_base);
            bi.knownBuild = known;
            bootnotice::Start(bi);
        }
        N3PbSession ses{};
        ses.version = MOD_VERSION;
        static const std::string s_skippedNames = skippedNames;
        ses.skipped_names = s_skippedNames.c_str();
        ses.applied = applied;
        ses.skipped = skipped;
        ses.vrr = vrr::Installed();
        diagfeed::SetSession(ses);
        efpresent::StartInfo pr;  // Engine Fix's queue and frame code, as clients of the Present tool
        pr.log = &Log;
        pr.iniPath = iniPath.c_str();
        pr.base = g_base;
        pr.knownBuild = known;
        pr.wine = wine;
        if (vrr::Installed()) pr.onRates = &vrr::TgOnRates, pr.onRatesLost = &vrr::TgRatesLost;
        efpresent::Start(pr);
        efoverlay::StartInfo si;  // the overlay, with the menu in it, and what its startup popup says about Engine Fix
        si.core = efctx::Core();
        si.version = MOD_VERSION;
        si.log = &Log;
        si.iniPath = menuIni.c_str();
        si.base = g_base;
        si.knownBuild = known;
        si.applied = applied;
        si.skipped = skipped;
        si.skippedNames = skippedNames.c_str();
        si.vrr = vrr::Installed();
        efoverlay::Start(si);  // copies everything; returns at once
        if (!known) {  // #330: the out-of-date note names only what still can't run (again later: some features start late)
            static DWORD s_stamp = 0;
            s_stamp = nt->FileHeader.TimeDateStamp;
            updatecheck::SetGameNote(gamebuild::GameBuildNoticeMissing(s_stamp, N3KB_STAMP, false, SkippedFeatureList().c_str()).c_str());
            if (HANDLE h = CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
                    Sleep(90000);
                    const std::string note = gamebuild::GameBuildNoticeMissing(s_stamp, N3KB_STAMP, false, SkippedFeatureList().c_str());
                    updatecheck::SetGameNote(note.c_str());
                    Log("game version note: %s", note.c_str());
                    return 0;
                }, nullptr, 0, nullptr)) CloseHandle(h);
        }
        {  // 1.7.56 RB: Resizable BAR / SAM check + one-time notice ([General] ReBarNotice = 1; rebar.cpp, notes\rebar-fix-v3.md)
            const std::wstring rbMarker = SelfPathWithExt(L".rebarnotice");
            rebar::StartInfo ri;
            ri.log = &Log;
            ri.iniPath = iniPath.c_str();
            ri.markerPath = rbMarker.c_str();
            ri.base = reinterpret_cast<uintptr_t>(g_base);
            ri.knownBuild = known;
            ri.wine = wine;
            ri.lastPresent = &efpresent::LastPresent;
            rebar::Start(ri);  // copies the strings; returns at once
        }
        {  // GH #298: a 2.0 EngineFix that runs as a root .asi with no Nioh3Engine.asi loader and no Mods\ folder (old 1.x updater
           // install): log line, report "install:" line, and one in-game notice per launch (install_check_calc.h)
            wchar_t sp[MAX_PATH * 2] = {}, ep[MAX_PATH * 2] = {};
            const DWORD sn = GetModuleFileNameW(efrt::Self(), sp, MAX_PATH * 2), en = GetModuleFileNameW(nullptr, ep, MAX_PATH * 2);
            if (sn && sn < MAX_PATH * 2 && en && en < MAX_PATH * 2) {
                const installcheck::Facts f = installcheck::Gather(
                    sp, ep, GetModuleHandleW(L"Nioh3Engine.asi") != nullptr,
                    [](const std::wstring& p) {
                        const DWORD a = GetFileAttributesW(p.c_str());
                        return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
                    },
                    [](const std::wstring& p) {
                        const DWORD a = GetFileAttributesW(p.c_str());
                        return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
                    });
                reports::SetState("install", installcheck::ReportValue(f));
                if (installcheck::Incomplete(f)) {
                    Log("%s", installcheck::kLogLine);
                    if (HANDLE h = CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
                            // the toast needs the overlay's Present hook; wait for it (20 min max), then take the notice slot (the
                            // ReBAR notice may hold it: wait for that one to finish)
                            for (int i = 0; i < 1200 && efpresent::LastPresent() == 0; ++i) Sleep(1000);
                            if (efpresent::LastPresent() == 0) {
                                Log("INSTALL: overlay not hooked - the incomplete-install notice stays a log line");
                                return 0;
                            }
                            static const char* const kLines[2] = {installcheck::kNotice1, installcheck::kNotice2};
                            switch (installnotice::Queue(&menulink::NoticeBox, [](DWORD ms) { Sleep(ms); }, kLines, 2, 30.0f)) {
                            case installnotice::End::Queued: Log("INSTALL: incomplete-install notice queued (shows once the startup popup is gone, 30 s)"); break;
                            case installnotice::End::NoOverlay: Log("INSTALL: no overlay that can show notices - the incomplete-install notice stays a log line"); break;
                            case installnotice::End::Busy: break;
                            }
                            return 0;
                        }, nullptr, 0, nullptr)) CloseHandle(h);
                }
            }
        }
    }
    Log("done: %d group(s) applied, %d skipped. Patches live until the game exits (nothing is written to disk).", applied, skipped);
    return 0;
}

// The start, with ef.boot at DONE on every way out (disabled in the ini, second copy, unknown build): Streaming waits for it.
DWORD WINAPI WorkerMain(LPVOID p) {
    const DWORD r = Worker(p);
    efctx::Set(N3CTX_EF_BOOT, N3EF_BOOT_DONE);
    return r;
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

// ---- WG (1.6.0): wake gate. Worker slot layout (v2.02, deps-checked): slot = pool->workers ([pool+10h]) + i*458h,
// [slot] = WorkerThread (+8 event, +10h bit0 "sleeping, wake me"), [slot+440h] = pool, [pool+34h] = pool id.
namespace {
bool WgIndex(uint8_t* slot, uint8_t* pool, int& p, int& i) {
    if (!slot || !pool || *reinterpret_cast<uint8_t* volatile*>(slot + 0x440) != pool) return false;
    uint8_t* base = *reinterpret_cast<uint8_t* volatile*>(pool + 0x10);
    if (!base || slot < base) return false;
    const uintptr_t d = (uintptr_t)(slot - base);
    if (d % 0x458 || d / 0x458 >= 64) return false;
    const int id = *reinterpret_cast<volatile int*>(pool + 0x34) & 63;
    WgPoolState& ps = g_wgPool[id];
    if (ps.owner != pool) {
        if (ps.owner) return false;  // two pools share an id slot: the second one stays stock (never gated, never counted)
        InterlockedCompareExchangePointer(const_cast<PVOID volatile*>(&ps.owner), pool, nullptr);
        if (ps.owner != pool) return false;
    }
    p = id;
    i = (int)(d / 0x458);
    return true;
}
using SetEvent_t = BOOL(WINAPI*)(HANDLE);
using Wfso_t = DWORD(WINAPI*)(HANDLE, DWORD);
}  // namespace

// Replaces SetEvent at the wake-one sites (the game has just cleared the target's bit0 with a lock cmpxchg). Skip =
// give the target its bit0 back (it is still blocked: no SetEvent was issued) and report success, as the callers expect
// from "a worker is on its way" - which is true: a worker of the same pool was woken and has not yet left its wait.
extern "C" BOOL WgWake(HANDLE ev, uint8_t* slot) {
    const SetEvent_t setEvent = *reinterpret_cast<const SetEvent_t*>(ws_iatSetEvent);  // chained hooks stay in the path
    int p, i;
    uint8_t* pool = slot ? *reinterpret_cast<uint8_t* volatile*>(slot + 0x440) : nullptr;
    if (!WgIndex(slot, pool, p, i)) return setEvent(ev);
    WgPoolState& ps = g_wgPool[p];
    if (g_wgEnable) {
        InterlockedIncrement64(&g_wgCalls);
        // plain load, ordered after the game's lock cmpxchg on the target (and so after the caller's job push)
        if (ps.pending >= g_wgMax) {
            if (__rdtsc() - (uint64_t)ps.lastTsc <= g_wgWindowTsc) {
                if (uint8_t* wt = *reinterpret_cast<uint8_t* volatile*>(slot)) {
                    _InterlockedOr(reinterpret_cast<volatile long*>(wt + 0x10), 1);  // still asleep: "sleeping, wake me" again
                    InterlockedIncrement64(&g_wgSkipped);
                    return TRUE;
                }
            } else {
                InterlockedIncrement64(&g_wgStale);  // the last counted wake is old: behave stock
            }
        }
    }
    // counted wake: only when the target is inside its WgSleep window (so its own exit clears the mark, then it scans)
    volatile LONG* st = &g_wgWorker[p][i].st;
    for (LONG s = *st; (s & kWgWaiting) && !(s & kWgPending); s = *st)
        if (InterlockedCompareExchange(st, s | kWgPending, s) == s) {
            InterlockedIncrement(&ps.pending);
            ps.lastTsc = (LONG64)__rdtsc();
            InterlockedIncrement64(&g_wgCounted);
            break;
        }
    return setEvent(ev);
}

// Replaces WaitForSingleObject in the worker sleep (1A6BC35). Marks the worker "waiting" for the duration of the real
// wait; on return it clears its mark atomically and, if a counted wake had targeted it, takes that unit off the pool's
// pending count - before it goes on to JobWorkerRunUntilIdle (1A6BC48 -> 1A6BC5C).
extern "C" DWORD WgSleep(HANDLE ev, DWORD ms, uint8_t* pool, uint8_t* slot) {
    const Wfso_t wait = *reinterpret_cast<const Wfso_t*>(ws_iatWait);
    int p, i;
    if (!WgIndex(slot, pool, p, i)) return wait(ev, ms);
    volatile LONG* st = &g_wgWorker[p][i].st;
    if (InterlockedExchange(st, kWgWaiting) & kWgPending) InterlockedDecrement(&g_wgPool[p].pending);  // defensive
    const DWORD r = wait(ev, ms);
    if (InterlockedExchange(st, 0) & kWgPending) InterlockedDecrement(&g_wgPool[p].pending);
    return r;
}

// ---- HV (#165354): called from caveHapSleep on [App]AdvancedVibrationThread before each further pass of the haptic
// stream loop (XAudio2 GetState + WAV refill). One 1 ms sleep replaces the busy spin; the voice keeps >= 1 buffer queued.
static void HvMax(volatile LONG* m, LONG v) {
    LONG o = *m;
    while (v > o) {
        const LONG r = InterlockedCompareExchange(m, v, o);
        if (r == o) break;
        o = r;
    }
}
extern "C" void HvPace() {
    InterlockedIncrement(&g_hvPaces);
    static LONGLONG s_freq = 0, s_last = 0;  // one caller thread ([App]AdvancedVibrationThread)
    if (!s_freq) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); s_freq = f.QuadPart; }
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    if (s_last) {
        const LONGLONG us = (t0.QuadPart - s_last) * 1000000 / s_freq;
        if (us < 1000000) {  // a gap over 1 s = the loop sat idle between effects, not a period
            InterlockedAdd64(&g_hvPeriodUs, us);
            InterlockedIncrement(&g_hvPeriods);
            HvMax(&g_hvPeriodMaxUs, (LONG)us);
        }
    }
    s_last = t0.QuadPart;
    LARGE_INTEGER due;
    due.QuadPart = -10000;  // 1 ms relative, high-resolution: no 15.6 ms default-tick oversleep that could drain the voice
    if (g_hvTimer && SetWaitableTimer(g_hvTimer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(g_hvTimer, 2);
    else Sleep(1);
    QueryPerformanceCounter(&t1);
    const LONGLONG pu = (t1.QuadPart - t0.QuadPart) * 1000000 / s_freq;
    InterlockedAdd64(&g_hvPauseUs, pu);
    HvMax(&g_hvPauseMaxUs, (LONG)(pu > 0x7FFFFFFF ? 0x7FFFFFFF : pu));
}


BOOL APIENTRY DllMain(HMODULE mod, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_DETACH && efrt::Self()) menu::ReleaseFreeze();
    if (reason == DLL_PROCESS_DETACH && efrt::Self()) hidpoll::Stop(reserved != nullptr);
    if (reason == DLL_PROCESS_ATTACH) {
        efrt::SetSelf(mod);
        DisableThreadLibraryCalls(mod);
        if (!HostIsNioh3()) return TRUE;  // loaded into something else: do nothing
        efctx::PublishControllerFeatures();  // audit #10: before the loader loads any mod that reads it (shared/n3modlist.h order)
        efctx::Set(N3CTX_EF_BOOT, N3EF_BOOT_STARTING);
        if (HANDLE h = CreateThread(nullptr, 0, WorkerMain, nullptr, 0, nullptr)) CloseHandle(h);
        else efctx::Set(N3CTX_EF_BOOT, N3EF_BOOT_DONE);
    }
    return TRUE;
}

// The loader calls this right after the load, before it loads the next mod (shared/n3modlist.h order): the overlay and menustate
// services are in Core's registry before any other mod starts, so none has to look this DLL up (menu's tool_services.h).
namespace toolsvc { bool PublishNow(const Nioh3CoreApi* c); }
extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    if (!efrt::Self()) return 0;
    N3Abort_Install(api, "EngineFix");
    diagfeed::Wiring w;  // the counters this mod keeps anyway, for a profiler (Probe tool)
    w.counters = {&framewaits::g_w3Count, &framewaits::g_l1Count, &framewaits::g_fgCount, &presentwaits::g_w6Waits, &presentwaits::g_gfWaits, &framewaits::g_dsWaits, &presentwaits::g_w6Ticks, &presentwaits::g_gfTicks, &framewaits::g_dsTicks};
    w.log = &Log;
    w.tuning = &LiveTuning;
    diagfeed::Publish(api, w);
    return toolsvc::PublishNow(api) ? 1 : 0;
}

// #135494 (human #135492): hit-stop lines in the Player log. Nioh3Training detects the player's hit-stop (ctrl+0x3CC speed) and asks
// EngineFix for the fix state once per episode. out[0] = HitStopFix live (vrr_hsOn), out[1] = P11 installed, out[2] = VRR armed this frame
// (measured fps, 0 = stock frame), out[3] = VRR tier (30/60/120), out[4] = drain scale x1000 this frame. Read only. Returns 5 (fields written).
// human 2026-11-26: the mod build for Nioh3Training (its best style scores note the build that scored them).
extern "C" __declspec(dllexport) const char* Nioh3EngineFix_Version() { return MOD_VERSION; }
extern "C" float vrr_hsK;
extern "C" __declspec(dllexport) int Nioh3EngineFix_HitStopInfo(int* out, int n) {
    if (!out || n <= 0) return 0;
    const int v[5] = {vrr_hsOn ? 1 : 0, hs_callee ? 1 : 0, (int)vrr_fpsOut, (int)vrr_tier, (int)(vrr_hsK * 1000.0f + 0.5f)};
    const int m = n < 5 ? n : 5;
    for (int i = 0; i < m; ++i) out[i] = v[i];
    return m;
}

// Audit #25 (rule 13): the same values (and the [VRR] MaxFps / [Patches] FG / [Menu] FrameGenToggle the Player Log's SET line shows)
// as Core Fight Context keys (shared/ef_ctx_keys.h), so readers need neither this .asi's exports nor its ini. EngineFix has no Core
// tick: a small thread writes every 100 ms, only the keys whose value changed (a Core v4 lookup each; nothing with no Core v4).
namespace efctx {
const Nioh3CoreApi* Core() {
    static const Nioh3CoreApi* c = nullptr;
    if (!c) {
        HMODULE m = GetModuleHandleW(L"Core.dll");
        auto get = m ? reinterpret_cast<Nioh3Core_GetApi_t>(GetProcAddress(m, "Nioh3Core_GetApi")) : nullptr;
        const Nioh3CoreApi* t = get ? get(NIOH3_CORE_API_VERSION) : nullptr;
        if (NIOH3_CORE_HAS_V4(t) && t->ctx_set) c = t;
    }
    return c;
}
// Audit #10: [General] ControllerFeatures as this session runs it, once, from DllMain (Core.dll is loaded: Core loads us) and again
// from Thread (a Core that came up later). Mods read ef.cfg.controller_features instead of this ini (controller_features.h).
void PublishControllerFeatures() {
    if (const Nioh3CoreApi* c = Core()) c->ctx_set(N3CTX_EF_CTLFEAT, ControllerFeaturesOn() ? 1 : 0);
}
void Set(const char* key, int64_t v) {
    if (const Nioh3CoreApi* c = Core()) c->ctx_set(key, v);
}
// For the Reports tool: its sections and input ring (once), and what its freeze lines ask for: the level load, the boot list,
// the mod menu.
void PublishForReports(const Nioh3CoreApi* c) {
    reports::Register();
    static int64_t lastBoot = 0;
    static int lastMenu = -1;  // -1: publish "closed" once too, no key = nobody can say
    const int menuOpen = menulink::MenuOpen();
    if (menuOpen >= 0 && menuOpen != lastMenu) c->ctx_set(N3CTX_EF_MENU_OPEN, lastMenu = menuOpen);
    static bool bootDone = false;  // nothing changes after the boot gate
    if (bootDone) return;
    pj::Stats ps;
    pj::GetStats(ps);
    if (!ps.mode && !ps.pl) return;
    bootDone = ps.bootDone && ps.listPhase != 1;
    const int64_t boot = (int64_t)(ps.bootN << 8) | 1 | (ps.bootDone ? 2 : 0) | (ps.listPhase == 1 ? 4 : 0);
    if (boot != lastBoot) c->ctx_set(N3CTX_EF_PSO_BOOT, lastBoot = boot);
}
DWORD WINAPI Thread(LPVOID) {
    PublishControllerFeatures();
    static const char* const kKeys[12] = {N3CTX_EF_HS_FIX, N3CTX_EF_HS_P11, N3CTX_EF_VRR_FPS, N3CTX_EF_VRR_TIER, N3CTX_EF_HS_K1000,
                                         N3CTX_EF_MAXFPS, N3CTX_EF_FG, N3CTX_EF_FGTOGGLE,
                                         N3CTX_EF_TG_TICKS, N3CTX_EF_TG_RENDERED, N3CTX_EF_TG_CAP, N3CTX_EF_TG_STATE};
    int64_t last[12], v[12];
    for (auto& x : last) x = N3CTX_EF_NONE;
    const std::wstring ini = SelfPathWithExt(L".ini");
    for (unsigned i = 0;; ++i) {
        const Nioh3CoreApi* c = Core();
        if (!c) {
            if (i >= 1200) { Log("CTX: no Core v4 after 2 min: ef.* Fight Context keys not published"); return 0; }
            Sleep(100);
            continue;
        }
        int hs[5] = {0, 0, 0, 0, 0};
        Nioh3EngineFix_HitStopInfo(hs, 5);
        for (int k = 0; k < 5; ++k) v[k] = hs[k];
        if (last[5] == N3CTX_EF_NONE || i % 10 == 0) {  // the saved ini, once a second (the menu saves to it)
            v[5] = (int)GetPrivateProfileIntW(L"VRR", L"MaxFps", -1, ini.c_str());
            v[6] = (int)GetPrivateProfileIntW(L"Patches", L"FG", -1, ini.c_str());
            v[7] = (int)GetPrivateProfileIntW(L"Menu", L"FrameGenToggle", -1, ini.c_str());
        } else for (int k = 5; k < 8; ++k) v[k] = last[k];
        for (int k = 8; k < 12; ++k) v[k] = last[k];
        if (vrr::g_tgSeen) {  // the governor's rates, for Frame Pacing's AILOG lines
            v[8] = (int64_t)(vrr::g_tgTicks * 1000.0 + 0.5);
            v[9] = (int64_t)(vrr::g_tgRendered * 1000.0 + 0.5);
            v[10] = tg_cap;
            v[11] = vrr::g_tgState;
        }
        for (int k = 0; k < 12; ++k) if (v[k] != last[k]) { c->ctx_set(kKeys[k], v[k]); last[k] = v[k]; }
        PublishForReports(c);
        Sleep(100);
    }
}
}  // namespace efctx

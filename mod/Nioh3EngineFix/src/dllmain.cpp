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
#include "ef_config.h"
#include "ef_context.h"
#include "ef_live.h"
#include "ef_patch.h"
#include "ef_stats.h"
#include "ef_features.h"  // the fixes that live in their own files, in install order
#include "../../shared/pattern_skip.h"  // #159253: report line per feature skipped for a missing pattern
#include "../../shared/start_line.h"
#include "../../shared/ef_ctx_keys.h"
#include "../../shared/fp_ctx_keys.h"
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
#include "../../overlay/padcard.h"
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
#include "../../perf/lever.h"

#include "../../perf/rebar.h"
#include "../../perf/scenemirror.h"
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

using efrt::Log;
using efrt::SelfPathWithExt;

namespace {

uint8_t* g_base = nullptr;

using loaderwaits::g_loaderCap;

// the patch engine (ef_patch.h)
using patcher::Item;
using patcher::Range;
using efpatch::BootSiteFind;
using efpatch::DepsOk;

// v2.02 engine addresses used by the experimental caves (verified by tests/test_patterns.py deps / the live scripts)
constexpr uint32_t kRvaGfxGlobal = 0x45BA588;   // GfxDevice/KtglContext* g (FPC: g+3C60h stream generation)

// Nioh3Menu.ini (shared/menu_ini.h): the settings of the menu and overlay code that is still in this DLL
std::wstring MenuIni() {
    wchar_t p[MAX_PATH * 2];
    return std::wstring(p, N3Menu_IniW(p, MAX_PATH * 2));
}

static bool s_asyncKnown = false, s_as0Applied = false;  // AS0 / async-queue stats (stats thread)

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
// #anybuild: set once gamerva::Verify ran (the code is decrypted): a game-address lookup on another build is only made after
// it - before that a lookup can still read 0 on encrypted code (such a miss is not kept, shared/gamerva_impl.h)
static volatile LONG s_rvaReady = 0;
static const char* const kAnyBuildTitlegate[] = {"titlegate.h", "titlegate_core.h", nullptr};  // TITLEGATE's address files

bool g_wineEarly = false;

// ---- main worker ------------------------------------------------------------------------------------------------
// The connected HID joysticks / gamepads by name for the haptics log line (#165609): "<name> VVVV:PPPP (<family>), ...", or "none".
void ConnectedPadsText(char* out, int cap) {
    padcard::PadId ids[8];
    const int n = padlist::Connected(ids, 8);
    int off = snprintf(out, cap, "%s", n > 0 ? "" : "none");
    for (int i = 0; i < n && off < cap - 48; ++i) {
        const char* nm = padcard::Name(ids[i].vid, ids[i].pid);
        off += snprintf(out + off, cap - off, "%s%s %04X:%04X (%s)", i ? ", " : "", nm ? nm : "pad", ids[i].vid, ids[i].pid,
                        padcard::FamilyName(pad_family::FamilyOfVid(ids[i].vid)));
    }
}

DWORD WINAPI Worker(LPVOID) {
    efconfig::Config cfg = efconfig::Load();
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
    std::string prevNote;  // #292: set when the previous session's log could not simply be renamed (logged right after the banner)
    if (cfg.log) prevNote = efrt::OpenLog();
    diagfeed::LogReady();
    Log(MOD_NAME " " MOD_VERSION " (built " __DATE__ ") - native port of the live-tested Nioh 3 engine patches");
    N3_START_LOG(Log, efctx::Core());
    N3Abort_Install(efctx::Core(), "EngineFix", Log);
    if (!prevNote.empty()) Log("LOG: %s", prevNote.c_str());
    efconfig::LogNotes();
    if (!cfg.enabled) {
        Log("disabled in ini ([General] Enabled=0)");
        diagfeed::SetSession({MOD_VERSION, "", 0, 0, 0, 0});  // nothing is installed: a profiler need not wait for it
        return 0;
    }
    int logicalCpus = 0;
    const int physCores = fewcores::PhysicalCoresForProcess(&logicalCpus);
    if (kidswaits::set.rd < 0) {
        kidswaits::set.rd = fewcores::ResolveAuto(kidswaits::set.rd, physCores, cfg.fcMaxCpus);
        Log("RD = -1 (auto): %d physical cores (%d logical, cap %d) -> RD %d", physCores, logicalCpus, cfg.fcMaxCpus, kidswaits::set.rd);
    }
    if (cfg.fc) {  // #185936 + GH #258: count physical cores (4C/8T = 4 phys, not 8 logical) before any patch installs
        fewcores::Keys k{kidswaits::set.aw, kidswaits::set.ax, kidswaits::set.pd, loaderwaits::set.lw};
        const fewcores::Result r = fewcores::Apply(cfg.fc, cfg.fcMaxCpus, physCores, k);
        kidswaits::set.aw = k.aw; kidswaits::set.ax = k.ax; kidswaits::set.pd = k.pd; loaderwaits::set.lw = k.lw;
        Log("FewCoresOnly = %d: %d physical cores (%d logical, cap %d) -> %s | AW %d->%d AX %d->%d PD %d->%d LW %d->%d", cfg.fc, physCores,
            logicalCpus, cfg.fcMaxCpus, r.gated ? "many cores, gated waits stay stock" : "keys apply as set", r.before.aw, k.aw,
            r.before.ax, k.ax, r.before.pd, k.pd, r.before.lw, k.lw);
    }

    if (!efrt::ClaimInstance()) return 0;

    menulink::Start(&Log);  // before the first hook that asks the menu
    g_base = (uint8_t*)GetModuleHandleW(nullptr);
    auto nt = patcher::Nt(g_base);
    const size_t imageSize = nt->OptionalHeader.SizeOfImage;
    // #77: shared check (mod/shared/known_build.h): the Steam exe, or the same v2.02 code without the Steam DRM wrapper
    const int buildKind = n3kb_classify((uintptr_t)g_base);
    const bool known = buildKind != N3KB_UNKNOWN;
    efpatch::SetImage(g_base, imageSize, known);
    static_assert(N3KB_STAMP == gen::kBuildTimestamp && N3KB_SIZE_STEAM == gen::kBuildSizeOfImage, "known_build.h vs patches.json");
    if (buildKind == N3KB_STRIPPED) Log("known-stripped: v2.02 code without the Steam DRM wrapper (SizeOfImage %zX, 7 sections at the Steam RVAs, .text sha matches)", (size_t)nt->OptionalHeader.SizeOfImage);
    Log("Nioh3.exe at %p: TimeDateStamp %08lX SizeOfImage %zX -> %s", g_base, nt->FileHeader.TimeDateStamp, imageSize,
        known ? "known build (3.00.02)" : nt->FileHeader.TimeDateStamp >= 0x6B1FC343ul ? "OTHER BUILD (DLC2 layout: game addresses by pattern)" : "UNKNOWN BUILD (older than 3.00.01)");
    // every fixed game address goes through Grva() (gamerva.h): identity here on v2.02, pattern lookup on another build
    gamerva::Init((uintptr_t)g_base, known, &Log);
    updatecheck::SetGameNote(gamebuild::GameBuildNotice(nt->FileHeader.TimeDateStamp, N3KB_STAMP, known));  // #330: menu note when Nioh 3 is older/newer than the fixes target
    if (!known) Log("game version note: %s", gamebuild::GameBuildNotice(nt->FileHeader.TimeDateStamp, N3KB_STAMP, known));
    if (!known) {
        // #94070: say which kind of variant this is; the safe, byte-verified groups stay on either way
        Log("exe variant: TimeDateStamp %08lX / SizeOfImage %zu (%s); known is %08X / %u", nt->FileHeader.TimeDateStamp, imageSize,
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
            if (!efpatch::Known()) {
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
            ready = sent.patOk && patcher::FindPattern(sent.pat, efpatch::ExecRanges(), &f) == 1;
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
    std::vector<Range> ranges = efpatch::ExecRanges();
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
        if (efpatch::Resolve(s, ranges, known, items[i])) Log("  %-4s OK at RVA %X", s.id, (unsigned)(items[i].addr - g_base));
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
    uint8_t* const nearPage = efpatch::MakeNearPage();

    int applied = 0, skipped = 0;
    std::string skippedNames;  // OSD popup
    auto run = [&](const char* name, std::vector<Item*> v, bool ok) {
        if (v.empty()) return false;
        if (!ok || !efpatch::ApplyGroup(name, v)) { ++skipped; skippedNames += name; skippedNames += ' '; Log("%s: SKIPPED", name); return false; }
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
        bool ok = allFound(v) && nearPage != nullptr && DepsOk(g);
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
    fixCtx.own = [&](const char* g, bool (*write)()) {
        if (!groupOn(g)) return;
        if (allFound(collect(g)) && DepsOk(g) && write()) {
            ++applied;
            Log("%s: applied (1 site(s), 1 attempt(s))", g);
        } else {
            ++skipped;
            skippedNames += g;
            skippedNames += ' ';
            Log("%s: SKIPPED", g);
        }
    };
    fixCtx.item = findItem;
    fixCtx.run = run;
    fixCtx.sites = collect;
    fixCtx.allFound = allFound;
    fixCtx.depsOk = &DepsOk;
    fixCtx.gameAddr = &efpatch::GameAddr;
    fixCtx.inModule = &efpatch::InModule;
    fixCtx.log = &Log;
    fixCtx.base = g_base;
    fixCtx.nearPage = nearPage;
    fixCtx.known = known;
    fixCtx.wine = g_wineEarly;
    fixCtx.wineVersion = wine;
    {
        LARGE_INTEGER freq;
        QueryPerformanceFrequency(&freq);
        fixCtx.qpcFreq = freq.QuadPart;
    }

    effeatures::InstallTo(wcmem::kW2, fixCtx);
    {
        const Nioh3CoreApi* core = efctx::Core();
        fixCtx.framePacingReady = core && core->ctx_get && core->ctx_get(N3CTX_FP_VRR_READY, 0);
    }
    fixCtx.physCores = physCores;
    fixCtx.fewCoresMax = cfg.fcMaxCpus;
    fixCtx.lastPresent = &efpresent::LastPresent;
    fixCtx.connectedPadsText = &ConnectedPadsText;
    fixCtx.gpuRemovedText = &reports::GpuRemovedText;
    fixCtx.rwbCave = []() { return loadonly::InstallRwb(reinterpret_cast<uintptr_t>(g_base), true, &Log); };
    effeatures::InstallTo(framewaits::kF1, fixCtx);
    effeatures::InstallTo(jobwakes::kWK, fixCtx);

    // ---- EXPERIMENTAL CPU-power patches (ini default 0). The caves use the DLC2 engine offsets (3.00.01 = 3.00.02 layout);
    // on another build a group runs only when its sites and deps are found by pattern (patcher::Resolve / DepsOk).
    // Each group: every site found + original bytes + its patches.json deps, then one frozen write (ApplyBatch).
    effeatures::InstallTo(kidswaits::kPD, fixCtx);
    effeatures::InstallTo(kidswaits::kFWP, fixCtx);
    effeatures::InstallTo(fgopts::kFGC, fixCtx);
    LARGE_INTEGER qf;
    QueryPerformanceFrequency(&qf);
    // W6 first (the main thread's present wait - the biggest Ally lever)
    effeatures::InstallTo(presentwaits::kW6, fixCtx);
    effeatures::InstallTo(fgopts::kFGU, fixCtx);
    effeatures::InstallTo(jobwakes::kRWb, fixCtx);
    effeatures::InstallTo(cpucaves::kGL1, fixCtx);
    effeatures::InstallTo(loaderwaits::kUTM, fixCtx);
    effeatures::InstallTo(sprtiming::kSPR, fixCtx);

    effeatures::InstallTo(latency::kTS, fixCtx);

    effeatures::InstallTo(jobwakes::kED, fixCtx);

    effeatures::InstallTo(presentwaits::kWL, fixCtx);

    // ---- 1.6.0 opt-in items ---------------------------------------------------------------------------------------
    effeatures::InstallTo(framewaits::kDS, fixCtx);
    effeatures::InstallTo(objopt::kMA, fixCtx);
    effeatures::InstallTo(jobwakes::kPFG, fixCtx);
    effeatures::InstallTo(cpucaves::kPT1, fixCtx);
    effeatures::InstallTo(resetlog::kRS, fixCtx);

    effeatures::InstallTo(vrr::kVRRStart, fixCtx);

    // one thread for everything that runs once a second
    if (HANDLE h = CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
            efstats::Begin();
            updatecheck::Configure(MenuIni().c_str());
            updatecheck::LaunchModForgeOnce();
            for (int sec = 1;; ++sec) {
                Sleep(1000);
                updatecheck::Tick(MOD_VERSION, &updatecheck::HttpsGet);
                efstats::Second(sec, {s_asyncKnown, s_as0Applied});
            }
        }, nullptr, 0, nullptr)) CloseHandle(h);
    {  // in-game overlay: FPS counter + startup popup (osd.cpp) + mod menu (menu.cpp)
        std::wstring iniPath = SelfPathWithExt(L".ini");
        const std::wstring menuIni = MenuIni();
        menu::Host mh;
        efrows::RowHost rh;  // Engine Fix's own menu rows (ef_rows.h)
        mh.version = MOD_VERSION;
        mh.tuning = &eflive::Tuning;
        mh.log = &Log;
        mh.iniPath = iniPath.c_str();
        mh.menuIniPath = menuIni.c_str();
        mh.base = g_base;
        mh.knownBuild = known;
        rh.log = &Log;
        rh.tuning = &eflive::Tuning;
        rh.iniPath = iniPath.c_str();
        rh.base = g_base;
        rh.knownBuild = known;
        rh.wine = wine != nullptr;
        vrr::FillRows(rh);
        framewaits::FillRows(rh);
        if (jobwakes::WkInstalled()) rh.wkEnable = reinterpret_cast<volatile uint32_t*>(&wk_enable);
        rh.wkKept = reinterpret_cast<volatile uint32_t*>(&wk_kept);
        rh.wkSkipped = reinterpret_cast<volatile uint32_t*>(&wk_skipped);
        rh.workerCap = cfg.workerCap;
        rh.p12 = cfg.p12;
        rh.fwp = kidswaits::set.fwp;
        rh.fgQueue = fgopts::set.fgq;
        // experimental patches: live switch when installed (M2/J1/S1 are code bytes only: next launch)
        auto U = [](uint32_t& v) { return reinterpret_cast<volatile uint32_t*>(&v); };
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
        rh.gpuStatus = &efstats::GpuOptStatus;
        rh.gpStatus = &diag::GpuStatus;
        rh.gfWaits = &presentwaits::g_gfWaits;
        rh.gfTicks = &presentwaits::g_gfTicks;
        rh.gfFallbacks = &presentwaits::g_gfFallbacks;
        rh.wgSkipped = jobwakes::WgSkipped();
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
    if (!efrt::Self()) return N3_CANNOT_WORK(api, "this program is not Nioh 3");
    diagfeed::Wiring w;  // the counters this mod keeps anyway, for a profiler (Probe tool)
    w.counters = {&framewaits::g_w3Count, &framewaits::g_l1Count, &framewaits::g_fgCount, &presentwaits::g_w6Waits, &presentwaits::g_gfWaits, &framewaits::g_dsWaits, &presentwaits::g_w6Ticks, &presentwaits::g_gfTicks, &framewaits::g_dsTicks};
    w.log = &Log;
    w.tuning = &eflive::Tuning;
    diagfeed::Publish(api, w);
    return toolsvc::PublishNow(api) ? 1 : 0;
}

// human 2026-11-26: the mod build for Nioh3Training (its best style scores note the build that scored them).
extern "C" __declspec(dllexport) const char* Nioh3EngineFix_Version() { return MOD_VERSION; }

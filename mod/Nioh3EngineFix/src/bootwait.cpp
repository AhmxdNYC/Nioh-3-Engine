// bootwait.cpp - see bootwait.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstring>
#include <string>
#include <vector>

#include "bootwait.h"
#include "ef_context.h"
#include "ef_patch.h"
#include "ef_runtime.h"
#include "../../shared/gamerva.h"
#include "patch_defaults.h"
#include "../../controller_features.h"
#include "../../perf/diag_site.h"
#include "../../shared/ef/latency.h"
#include "patcher.h"
#include "pts_seed.h"  // #292: 1A82298 from its PTS-hooked form
#include "../../loading/ptstart.h"
#include "../../perf/asyncslots.h"
#include "../../perf/dxb_pack.h"
#include "../../perf/gpu_uploadheap.h"
#include "../../perf/mirrorhooks.h"
#include "../../perf/poolopt.h"
#include "../../shared/code_ready.h"
#include "../../shared/codepatch.h"  // PageUnlock
#include "../../shared/ef_ctx_keys.h"
#include "../../shared/loader_ctx.h"
#include "../../shared/pattern_skip.h"

namespace bootwait {
namespace {

using efrt::Log;

Settings g_set;
uint8_t* g_base = nullptr;
bool g_known = false;
bool g_bootAny = false;  // the known build or another one with the DLC2 layout
// #anybuild: set once gamerva::Verify ran (the code is decrypted): a game-address lookup on another build is only made after
// it - before that a lookup can still read 0 on encrypted code (such a miss is not kept, shared/gamerva_impl.h)
bool g_asyncKnown = false, g_as0Applied = false;

const gen::Site* SiteOf(const char* id) {
    const gen::Site* found = nullptr;
    for (int i = 0; i < gen::kNumSites; ++i)
        if (!strcmp(gen::kSites[i].id, id)) found = &gen::kSites[i];
    return found;
}
uint8_t* KnownAt(const gen::Site* s) { return g_known && s ? g_base + s->rva : nullptr; }

using efpatch::BootSiteFind;

// ---- P12 (worker-pool penalty lift) must land before the engine sizes its pools, which happens once, soon after the code is
// decrypted - so it is written from inside the wait loop the moment its bytes appear. #anybuild: on another DLC2 build its
// patches.json pattern is scanned every round until the decrypted site appears (BootSiteFind), then the same original-byte
// check runs.
const gen::Site* g_p12 = nullptr;
uint8_t* g_p12At = nullptr;
bool g_p12Pending = false;

void InitP12() {
    g_p12 = SiteOf("P12");
    g_p12Pending = g_set.p12 && g_bootAny && g_p12;
    g_p12At = KnownAt(g_p12);
    if (g_set.p12 && !g_bootAny) {
        Log("P12: skipped on this game build (exe older than 3.00.01: not the DLC2 layout)");
        PSkip_UnknownBuild("EngineFix", "P12", "P12");  // #169438
    }
}

void TryP12() {
    if (!g_p12At) {
        const int n = BootSiteFind(g_p12, &g_p12At);
        if (n == 0) return;  // still encrypted
        if (n != 1) {
            g_p12At = nullptr;
            g_p12Pending = false;
            Log("P12: site pattern %s on this game build - skipped", n < 0 ? "unreadable" : "not unique");
            PSkip_Off("EngineFix", "P12", "P12");
            return;
        }
        Log("P12: other game build - site found by pattern at RVA %X", (unsigned)(g_p12At - g_base));
    }
    uint8_t* a = g_p12At;
    if (memcmp(a, g_p12->orig, g_p12->len) != 0) return;
    codepatch::PageUnlock page(a, g_p12->len);
    if (!page) { Log("P12: VirtualProtect failed (%lu)", GetLastError()); g_p12Pending = false; return; }
    memcpy(a, gen::repl_P12, g_p12->len);
    page.Close();
    FlushInstructionCache(GetCurrentProcess(), a, g_p12->len);
    g_p12Pending = false;
    Log("P12: worker-pool penalty lifted (KIDS_RESOURCE/StageUpdate keep 3 more threads on CPUs with <= 12 threads)");
}

// ---- WC (WorkerCap, handhelds): lower the worker-pool base clamp 32 -> cap in SizeWorkerPools (1FE300B / 1FE3011),
// so every weighted pool shrinks (Ally 16 threads: ~127 -> ~78 pool threads at cap 10). Boot-time like P12.
const gen::Site *g_wca = nullptr, *g_wcb = nullptr;
uint8_t* g_wcAt[2] = {};
bool g_wcPending = false, g_wcApplied = false;
DWORD g_logical = 0;

void InitWC() {
    const int cap = g_set.workerCap;
    g_wca = SiteOf("WCa");
    g_wcb = SiteOf("WCb");
    g_logical = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    g_wcPending = cap > 0 && g_bootAny && g_wca && g_wcb;
    g_wcAt[0] = KnownAt(g_wca);
    g_wcAt[1] = KnownAt(g_wcb);
    if (cap > 0 && !g_bootAny) {
        Log("WC: skipped on this game build (exe older than 3.00.01: not the DLC2 layout)");
        PSkip_UnknownBuild("EngineFix", "WC", "WorkerCap");
    }
    if (g_wcPending && (cap < 6 || cap > 31)) { Log("WC: WorkerCap must be 6..31 - skipped"); g_wcPending = false; }
    if (g_set.kidstsCapCpus < 0) Log("KC: KidstsCap - process affinity unreadable, skipped (no WorkerCap)");
    else if (g_set.kidstsCapCpus) Log("KC: KidstsCap sees %d CPUs (of %lu logical) -> WorkerCap %d", g_set.kidstsCapCpus, g_logical, cap);
    if (g_wcPending && g_logical <= (DWORD)cap) { Log("WC: %lu logical CPUs <= WorkerCap %d - nothing to cap", g_logical, cap); g_wcPending = false; }
}

void TryWC() {
    if (!g_wcAt[0] || !g_wcAt[1]) {  // #anybuild: another DLC2 build - both found by pattern, the same distance apart as on v2.02
        uint8_t *fa = nullptr, *fb = nullptr;
        const int na = BootSiteFind(g_wca, &fa);
        if (na == 0) return;  // still encrypted
        const int nb = BootSiteFind(g_wcb, &fb);
        if (nb == 0) return;
        if (na != 1 || nb != 1 || fb - fa != (ptrdiff_t)g_wcb->rva - (ptrdiff_t)g_wca->rva) {
            g_wcPending = false;
            Log("WC: sites %s on this game build - skipped", na != 1 || nb != 1 ? "not unique" : "not the v2.02 distance apart");
            PSkip_Off("EngineFix", "WC", "WorkerCap");
            return;
        }
        g_wcAt[0] = fa;
        g_wcAt[1] = fb;
        Log("WC: other game build - sites found by pattern at RVA %X / %X", (unsigned)(fa - g_base), (unsigned)(fb - g_base));
    }
    uint8_t* a = g_wcAt[0];
    uint8_t* b = g_wcAt[1];
    if (memcmp(a, g_wca->orig, g_wca->len) != 0 || memcmp(b, g_wcb->orig, g_wcb->len) != 0) return;
    codepatch::PageUnlock page(a, 0x10);
    if (!page) { Log("WC: VirtualProtect failed (%lu)", GetLastError()); g_wcPending = false; return; }
    b[1] = (uint8_t)g_set.workerCap;  // `mov al,cap` first: a half-written state still behaves like stock
    a[3] = (uint8_t)g_set.workerCap;  // `cmp r11d,cap`
    page.Close();
    FlushInstructionCache(GetCurrentProcess(), a, 0x10);
    g_wcPending = false;
    g_wcApplied = true;
    Log("WC: worker-pool base capped at %d (of %lu logical CPUs)", g_set.workerCap, g_logical);
}

// ---- AS0 (opt-in async-compute experiment, notes\gpu-scheduling.md A.4): the renderer init (2269EC4) switches async slot 0
// (KIDS_ASync_LLCulling_Effect) off on every non-NVIDIA GPU at 226A490 (`cmp [rbp+70h],10DEh ; je`). One byte at 226A497
// (74 -> EB) keeps it enabled, as on NVIDIA. It only matters if written BEFORE that init: the init copies the table to
// g_AsyncSlotTableLive (.bss 0x45C0460, zero until init; entry i = {u8 enable, f32, u32 id==i}), so a non-zero id in
// entry 1 means the init already ran and the patch must not (and cannot usefully) be applied.
// #anybuild: on another DLC2 build AS0 is found by pattern and written right after gamerva::Verify (its renderer-init check
// reads the slot table, a found-by-pattern address that must not be looked up while the code is still encrypted); if the
// renderer initialised first, the check below refuses it
const gen::Site* g_as0 = nullptr;
uint8_t* g_as0At = nullptr;
bool g_as0Pending = false;

void InitAS0() {
    g_as0 = SiteOf("AS0");
    g_asyncKnown = g_known;  // #anybuild: another build after gamerva::Verify (when the slot table is found)
    g_as0Pending = g_set.as0 && g_bootAny && g_as0;
    g_as0At = KnownAt(g_as0);
    if (g_set.as0 && !g_bootAny) {
        Log("AS0: skipped on this game build (exe older than 3.00.01: not the DLC2 layout)");
        PSkip_UnknownBuild("EngineFix", "AS0", "AS0");  // #169438
    }
}

void TryAS0() {
    uint8_t* a = g_as0At;
    if (!a || memcmp(a, g_as0->orig, g_as0->len) != 0) return;  // still encrypted / not unpacked yet
    const uint32_t live = Grva(0x45C0460);
    if (!live) {
        Log("AS0: async slot table not found on this game build - skipped");
        PSkip_Off("EngineFix", "AS0", "AS0");
        g_as0Pending = false; return;
    }
    if (*reinterpret_cast<volatile uint32_t*>(g_base + live + 12 * 1 + 8) != 0) {
        Log("AS0: renderer already initialised (async slot table is live) - NOT applied");
        g_as0Pending = false; return;
    }
    codepatch::PageUnlock page(a, g_as0->len);
    if (!page) { Log("AS0: VirtualProtect failed (%lu)", GetLastError()); g_as0Pending = false; return; }
    memcpy(a, gen::repl_AS0, g_as0->len);
    page.Close();
    FlushInstructionCache(GetCurrentProcess(), a, g_as0->len);
    g_as0Pending = false;
    g_as0Applied = true;
    Log("AS0: slot 0 forced on (async effects queue on a non-NVIDIA GPU; EXPERIMENT - KT disabled it on purpose: faster, slower, one-frame effect lag, corruption or a GPU hang are all possible)");
}

// The other build: after gamerva::Verify, see above
void FinishAS0() {
    const int n = BootSiteFind(g_as0, &g_as0At);
    if (n == 1) {
        Log("AS0: other game build - site found by pattern at RVA %X", (unsigned)(g_as0At - g_base));
        TryAS0();
    }
    if (g_as0Pending) {
        Log("AS0: site %s on this game build - skipped", n == 1 ? "not in its original state" : n == 0 ? "not found" : "not unique");
        PSkip_Off("EngineFix", "AS0", "AS0");
        g_as0Pending = false;
    }
}

// ---- 1.7.44 AS (asyncslots.cpp): engine async slots added before the renderer init (slot 0 = the AS0 byte + 11 / 12 table bytes)
// #330: also on another build - gate / table / GetCtx come from Grva (pattern) and are byte-checked before any write
asyncslots::BootCfg g_asBoot;  // read again by asyncslots::Start after decryption
bool g_asPending = false;

void InitAS(const wchar_t* ini) {
    g_asPending = asyncslots::BootWanted(ini, g_asBoot, &Log);
    if (g_as0Pending && g_asPending && (g_asBoot.want & 1u)) {
        g_as0Pending = false;
        Log("AS0: superseded by AS (AS_Slots has slot 0)");
    }
}
void TryAS() { g_asPending = asyncslots::BootTry(reinterpret_cast<uintptr_t>(g_base), g_asBoot, &Log); }

// ---- PTS (crash #86): the Present thread must not start before its wake event exists (ptstart.h); boot-time, before the renderer
// #anybuild: another DLC2 build - ptstart finds the thread entry by its 39-byte context (scanned until decrypted)
bool g_ptsPending = false;

void InitPTS(const wchar_t* ini) {
    const bool want = ptstart::BootWanted(ini);
    g_ptsPending = g_bootAny && want;
    if (!g_bootAny && want) {
        Log("PTS: skipped on this game build (exe older than 3.00.01: not the DLC2 layout)");
        PSkip_UnknownBuild("EngineFix", "PTS", "PTS");
    }
}
void TryPTS() { g_ptsPending = ptstart::BootTry(reinterpret_cast<uintptr_t>(g_base), &Log); }

bool g_poPending = false;  // pool sizes (poolopt.h)

// ---- not patches of the packed code: device hooks and settings that must be there before the engine creates its device
void InitDevice(const wchar_t* ini) {
    if (GetPrivateProfileIntW(L"Tuning", L"GpuUpAutoCapV", 0, ini) < 1) {
        const int curCap = (int)GetPrivateProfileIntW(L"Tuning", L"GpuUploadHeap_MaxMB", 0, ini);
        const bool flip = curCap == 1024;
        if (flip) WritePrivateProfileStringW(L"Tuning", L"GpuUploadHeap_MaxMB", L"0", ini);
        WritePrivateProfileStringW(L"Tuning", L"GpuUpAutoCapV", L"1", ini);
        Log("GPUUP auto-cap migration (v1.9.19): %s (was %d)", flip ? "GpuUploadHeap_MaxMB 1024 -> 0 (auto by VRAM budget)" : "ini unchanged", curCap);
    }
    const bool gpuUpEnable = patchdef::SecIniInt(L"Patches", L"GpuUploadHeap", 1, ini) != 0;
    const int gpuUpMaxMb = (int)GetPrivateProfileIntW(L"Tuning", L"GpuUploadHeap_MaxMB", 0, ini);
    gpu_uploadheap::Init(gpuUpEnable, gpuUpMaxMb, &Log);
    gpu_uploadheap::BootInit(g_base, 0);  // switched off it still notes what fails while the game starts
    dxb::Init(dxb::Config::FromIni(ini), &Log);
}

// ---- wait for SteamStub to decrypt .text (never touch the stub; just look at the bytes)
// The first spot lies below and the last above everything Engine Fix looks up (2935C .. 3A91162 on 3.00.02), so an unpacker that
// works through the code in either direction has passed all of it once both ends read right. No spot is code that a mod changes: a
// changed spot would never match again. The last one is Engine Fix's own, the shared one is too low for it (tests/run_code_ready.py).
constexpr const char* kSpots[] = {
    codeready::kSpots[0],
    codeready::kSpots[1],
    "48 8B 47 10 44 8B C6 48 89 6C 24 30 8B 10 48 8B 07 4C 8B 10 48 8B 47 18 8A 08 48 8B 47 20",  // 3.00.02 / 3.00.01: 3A9A4F9 / 3A98F61
};
constexpr int kSpotN = (int)(sizeof kSpots / sizeof kSpots[0]);

int CountNewSpots(bool (&seen)[kSpotN]) {
    const std::vector<patcher::Range> code = patcher::ExecRanges(g_base);
    int n = 0;
    for (int i = 0; i < kSpotN; ++i) {
        patcher::Pattern p;
        uint8_t* at = nullptr;
        if (!seen[i] && patcher::ParsePattern(kSpots[i], p) && patcher::FindPattern(p, code, &at) == 1) seen[i] = true, ++n;
    }
    return n;
}

// How many spots hold their code; *ready = enough of them. The known build has all three; on another game version one may be gone
// (codeready::CodeReady).
int Wait(DWORD t0, bool* ready) {
    bool seen[kSpotN] = {};
    int found = 0;
    DWORD first = 0;
    bool said = false;
    for (;;) {
        if (g_p12Pending) TryP12();
        if (g_wcPending) TryWC();
        if (g_as0Pending && g_known) TryAS0();
        if (g_asPending) TryAS();
        if (g_ptsPending) TryPTS();
        if (g_poPending) g_poPending = poolopt::BootTry();
        // The device hooks are in, and what the unpacked code holds has had its patch or gets it from this loop: the game may start
        if (!said) efctx::Set(N3CTX_LOADER_READY "EngineFix", 1), said = true;
        const bool pending = g_p12Pending || g_wcPending || (g_as0Pending && g_known) || g_asPending || g_ptsPending || g_poPending;
        // A look at the spots reads all of the code (about 10 ms each). In the first 2 s nothing may hold up what is still pending.
        const bool urgent = pending && GetTickCount() - t0 < 2000;
        if (!urgent) {
            const int n = CountNewSpots(seen);
            if (!found && n) first = GetTickCount();
            found += n;
            *ready = found == kSpotN || (!g_known && codeready::CodeReady(found, kSpotN, GetTickCount() - first));
        }
        if (*ready || GetTickCount() - t0 > (DWORD)g_set.waitSec * 1000) return found;
        // #anybuild: another build polls P12 / WC / PTS every 20 ms too (they must land before the pools / renderer start)
        Sleep(urgent ? 0 : (g_known || g_p12Pending || g_wcPending || g_ptsPending) ? 20 : codeready::kPollMs);
    }
}

// The last try of whatever is still pending, and a line for what did not make it
void Finish() {
    if (g_wcPending) TryWC();
    if (g_poPending) g_poPending = poolopt::BootTry();
    if (g_poPending) poolopt::BootGiveUp();
    if (const N3StartApi* s = efctx::Start()) s->worker_cap("EngineFix", g_wcApplied ? g_set.workerCap : 0);  // WC's outcome is final now
    efctx::Stage(N3START_POOLS);
    if (g_p12Pending) TryP12();
    if (g_as0Pending && g_known) TryAS0();
    if (g_as0Pending && g_known) { Log("AS0: site not in its original state after decryption - skipped"); PSkip_Off("EngineFix", "AS0", "AS0"); }  // #163749
    if (g_asPending) TryAS();
    if (g_asPending) {
        Log("AS: gate / AsyncSlotGetCtx / slot table not in the v2.02 state after decryption - boot slots skipped");
        PSkip_Off("EngineFix", "AS boot slots", "AS");  // #163749
    }
    if (g_asBoot.gateWritten) g_as0Applied = true;
    if (g_wcPending) { Log("WC: sites not found / not in their original state after decryption - skipped"); PSkip_Off("EngineFix", "WC", "WorkerCap"); }  // #163749
    if (g_p12Pending) { Log("P12: site not found / not in its original state after decryption - skipped"); PSkip_Off("EngineFix", "P12", "P12"); }  // #163749
    if (g_ptsPending) TryPTS();
    if (g_ptsPending) { Log("PTS: present thread entry not found / not in its original state after decryption - skipped"); PSkip_Off("EngineFix", "PTS", "PTS"); }  // #163749
}

}  // namespace

const asyncslots::BootCfg& AsyncSlots() { return g_asBoot; }
bool AsyncTableKnown() { return g_asyncKnown; }
bool Slot0On() { return g_as0Applied; }

void Run(const Settings& s, uint8_t* base, bool known) {
    g_set = s;
    g_base = base;
    g_known = known;
    g_bootAny = known || gamerva::IsDlc2();
    const std::wstring ini = efrt::SelfPathWithExt(L".ini");
    InitP12();
    InitWC();
    InitAS0();
    InitAS(ini.c_str());
    // Streaming (a mod of its own) sizes the game's TrySync pool for the worker cap; it reads the cap we are about to write here,
    // and the one really in force below (shared/abi/start_abi.h)
    if (const N3StartApi* st = efctx::Start()) st->worker_cap("EngineFix", g_wcPending ? s.workerCap : 0);
    InitPTS(ini.c_str());
    // CbvMirror / SceneBufMirror: device hooks before the engine creates its device (any DLC2 build)
    if (g_bootAny) mirrorhooks::Boot(reinterpret_cast<uintptr_t>(base), ini.c_str(), &Log);
    g_poPending = poolopt::BootInit(reinterpret_cast<uintptr_t>(base), ini.c_str(), known, &Log);
    InitDevice(ini.c_str());

    const DWORD t0 = GetTickCount();
    bool ready = false;
    const codeready::Result spots{Wait(t0, &ready)};
    static_assert(kSpotN == codeready::kSpotN, "Result counts to codeready::kSpotN");
    Finish();
    if (ready) Sleep(codeready::kSettleMs);
    Log(ready ? "code is decrypted (%lu ms after start)" : "code did not reach the expected state within %lu ms - scanning anyway, each site is still verified",
        GetTickCount() - t0);
    gamerva::g_missWhy = spots.Why();  // the reason a feature gives when one of its addresses is missing
    if (!spots.All()) Log("only %d of %d places in the game's code look as expected (%s)", spots.found, kSpotN, spots.Why());
    // #292: PTS has just written inside the 1A82298 pattern (entry+9); find that entry in its hooked form
    // first, or Verify reports it missing ("game address +1A82298 not found") although PTS found and patched it.
    if (!gamerva::g_known && ptstart::Applied() && !gamerva::ResolveAs(pts_seed::kEntryRva, pts_seed::kHookedEntryPattern))
        Log("PTS: present thread entry not found again in its patched form (1A82298 stays unresolved)");
    // Diagnostics' PadLatency reads the TS ring (C/L/W/P). Asked here, not in LoadConfig: the loader has bound the Probe tool by now
    if (ControllerFeaturesOn() && diag::WantsFrameStamps()) latency::WantStamps();
    gamerva::Verify();  // log: every rvas.json entry at its v2.02 place (known build) / resolved by pattern (other build)
    if (!known) g_asyncKnown = Grva(0x45C0460) != 0;  // the stats thread's async slot-table line
    if (g_as0Pending && !known) FinishAS0();
}

}  // namespace bootwait

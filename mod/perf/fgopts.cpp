// fgopts.cpp - see ../shared/ef/fgopts.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>

#include "../shared/ef/fgopts.h"
#include "../Nioh3EngineFix/src/patcher.h"
#include "../shared/pattern_skip.h"
#include "fguiwait.h"

extern "C" {
extern uint64_t fgq_sub;  // #165005 FgQueue: 1 = stock (waitable armed at framesSent-1)
extern uint64_t fgc_target;
extern uint32_t fgc_src, fgc_srcNull, fgc_dstNull, fgp_hits;
}

namespace fgopts {

Settings set;

namespace {

uint64_t g_fguSub = 0;  // #170894 FgUiWait: 0 = stock CompositionFence value, 2 = one Present older
bool g_fgcOn = false;  // independent FG copy-job null guard

void LoadFGC(const ef::LoadCtx& c) {
    set.fgToggle = c.num(L"Menu", L"FrameGenToggle", set.fgToggle);
    set.fgc = c.num(L"Patches", L"FGC", set.fgc);
}
// Independent FG copy-job crash guard; does not change game settings.
void InstallFGC(const ef::InstallCtx& c) {
    if (set.fgc || (c.wine && set.fgToggle == 3)) {
        g_fgcOn = c.group("FGC", true, [&]() {
            patcher::Item* i1 = c.item("FGC1");
            patcher::Item* i2 = c.item("FGC2");
            const uintptr_t t = i1->expect;
            if (ef::Callee(i1->addr) != t || ef::Callee(i2->addr) != t) { PSkip_Off("EngineFix", "FGC", "FGC"); return false; }  // #163749
            fgc_target = t;
            return true;
        });
        c.log("FGC: frame-generation copy-job null guard %s (%s)", g_fgcOn ? "installed" : "NOT installed",
            set.fgc ? "[Patches] FGC = 1" : "[Menu] FrameGenToggle = 3 under Proton");
    }
}
// 1.7.44: a skipped null texture = a crash the guard prevented; log it within a second
void TickFGC(unsigned sec) {
    if (!g_fgcOn) return;
    static uint32_t s_nullSeen = 0;
    const uint32_t nn = fgc_srcNull + fgc_dstNull;
    if (nn != s_nullSeen) {
        N3EngineFix_Log("FGC: frame-generation copy job with a NULL texture skipped (source %u, destination %u so far) - the "
            "stock game reads [0+90h] here and crashes (vkd3d-proton #2845). FG keeps running; if generated "
            "frames look wrong, turn FG off", fgc_srcNull, fgc_dstNull);
        s_nullSeen = nn;
    }
    if (sec % 30) return;
    static uint32_t s_pSrc = 0, s_pHits = 0;
    const uint32_t src = fgc_src, hits = fgp_hits;
    N3EngineFix_Log("stats/s FG: copy jobs %u (= frames interpolated/s = real fps while FSR FG runs), NULL textures skipped "
        "src %u / dst %u (total) | FGP %s, paused frames %u",
        (src - s_pSrc) / 30, fgc_srcNull, fgc_dstNull, "not installed",
        (hits - s_pHits) / 30);
    s_pSrc = src;
    s_pHits = hits;
}

void LoadFGQ(const ef::LoadCtx& c) {
    set.fgq = std::clamp(c.num(L"Patches", L"FgQueue", set.fgq), 0, 2);
}
// #165005 FSR frame generation (docs/dev/fg-re-1-waitable.md). FgQueue: the FG proxy arms the game's frame-latency
// waitable when the previous pair's generated frame is presented (framesSent-1); N lets the game start N more real
// frames ahead (framesSent-1-2N). Default 1 since 1.8.72 (#172592; opt-in before, #165815); Ally boss A/B #165789 stock FG 18 real fps /
// 109 ms input->present -> FgQueue=1 27.5 / 68 ms. Menu: Settings > Frame Gen 'Queue 1 more real frame'. Only runs inside the FSR FG proxy's Present, so FG OFF is untouched. Same picture; 0 = stock bytes. Default 1 since 1.8.72 (human #172592).
// (FgAsync was dropped: +0 real fps in the same A/B.)
void InstallFGQ(const ef::InstallCtx& c) {
    if (set.fgq) {
        const bool on = c.group("FGQ", true, [&]() { fgq_sub = 1 + 2 * (uint64_t)set.fgq; return true; });
        c.log("FgQueue: %s (game may queue %d more real frame(s) under FSR frame generation)", on ? "ON" : "not installed", set.fgq);
    } else {
        c.log("FgQueue: off (stock; [Patches] FgQueue=1 or Settings > Frame Gen to try it)");  // #165815: every log/report names the state
    }
}

void LoadFGA(const ef::LoadCtx& c) {
    set.fga = std::clamp(c.num(L"Patches", L"FgAsync", 0), 0, 1);
}
// #167320 FgAsync (patches.json FGA1/FGA2): the game creates the FSR FG context with async-workload support but
// passes allowAsyncWorkloads = 0 every frame (ApplyGraphicsSettings 39A7F4 zeroes RS+0x205C/D), so the FI proxy runs
// the whole interpolation (optical flow + FI, ~5.3 ms per real frame on the Ally, 1.55 ms on the RX 9070) on the game
// queue, strictly after the game frame and before the next one. 1 = always pass 1: the proxy moves the same dispatch
// to its own COMPUTE queue (sc+B48), fenced on GameFence/InterpolationFence as before, so it overlaps the next game
// frame. Same shaders, same inputs, same picture. The proxy flushes once when the value changes (0x3777CB0).
void InstallFGA(const ef::InstallCtx& c) {
    if (set.fga) {
        const bool on = c.group("FGA", true, nullptr);
        c.log("FgAsync: %s (frame-gen interpolation on the async compute queue)", on ? "ON" : "not installed");
    } else {
        c.log("FgAsync: off (stock)");
    }
}

void LoadFGU(const ef::LoadCtx& c) {
    set.fgu = std::clamp(c.num(L"Patches", L"FgUiWait", 0), 0, 1);
}
// #170894 FgUiWait (patches.json FGU1, src/fguiwait.h): the proxy Present's gameQueue->Wait(CompositionFence,
// framesSent) holds the game queue until the presenter composites the previous REAL frame, which it submits only
// after pacing the generated one (Ally trace qp167867: game queue thread blocked 8.9 ms per real frame on it).
// 1 = wait for the composite one Present older. Needs FgAsync 0 (FI on the game queue keeps its inputs ordered).
void InstallFGU(const ef::InstallCtx& c) {
    if (set.fgu && set.fga) {
        c.log("FgUiWait: NOT installed (needs [Patches] FgAsync = 0; stock wait kept)");
    } else if (set.fgu) {
        const bool on = c.group("FGU", true, [&]() { g_fguSub = 2; return true; });
        c.log("FgUiWait: %s (game queue waits for the frame-gen composite one Present older)", on ? "ON" : "not installed");
    } else {
        c.log("FgUiWait: off (stock)");
    }
}

}  // namespace

const ef::Feature kFGC = {"FGC", &LoadFGC, &InstallFGC, &TickFGC};
const ef::Feature kFGQ = {"FGQ", &LoadFGQ, &InstallFGQ};
const ef::Feature kFGA = {"FGA", &LoadFGA, &InstallFGA};
const ef::Feature kFGU = {"FGU", &LoadFGU, &InstallFGU};

}  // namespace fgopts

// FGU1 site (0x3774CC7): same rcx = game queue, rdx = CompositionFence, r8 = framesSent as the stock Wait call
long fgopts::UiWait(void* queue, void* fence, uint64_t framesSent) { return fguiwait::CallQueueWait(queue, fence, framesSent, g_fguSub); }

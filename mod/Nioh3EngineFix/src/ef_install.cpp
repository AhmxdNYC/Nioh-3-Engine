// ef_install.cpp - see ef_install.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <functional>
#include <vector>

#include "ef_context.h"
#include "ef_features.h"
#include "ef_install.h"
#include "ef_patch.h"
#include "ef_present.h"
#include "ef_runtime.h"
#include "platform.h"
#include "../../common/reports_client.h"
#include "../../common/pad_list.h"
#include "../../loading/loadonly.h"
#include "../../common/padcard.h"
#include "../../perf/extraperf.h"
#include "../../perf/samelook.h"
#include "../../shared/abi/present_abi.h"

using efpatch::DepsOk;
using efrt::Log;
using patcher::Item;
using patcher::Range;

namespace efinstall {
namespace {

// M3 D-F1: one row per group in patches.json "groups" (gen_header.py fails the build if a site group has none)
bool GroupOn(const char* g) {
#define GEN_GROUP_ON(name, cond)     if (!strcmp(g, name)) return (bool)(cond);
    GEN_FOR_EACH_GROUP(GEN_GROUP_ON)
#undef GEN_GROUP_ON
    return false;
}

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

}  // namespace

Result Run(const Params& p) {
    uint8_t* const base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    // ---- resolve every site of the enabled groups
    std::vector<Range> ranges = efpatch::ExecRanges();
    std::vector<Item> items(gen::kNumSites);
    Log("resolving sites:");
    for (int i = 0; i < gen::kNumSites; ++i) {
        const gen::Site& s = gen::kSites[i];
        items[i].s = &s;
        if (!GroupOn(s.group)) continue;
        if (efpatch::Resolve(s, ranges, p.known, items[i])) Log("  %-4s OK at RVA %X", s.id, (unsigned)(items[i].addr - base));
    }
    // #292: every enabled group's deps are located NOW, before the first site write below. A dep pattern may span another
    // group's site (WL's 385808 pattern starts at 385800, R1 writes 385802..385807): checked after R1 it never matched again,
    // so WL was refused on every build but the known one. DepsOk(g) answers from this precheck from here on.
    patcher::PrecheckDeps(
        base, p.known, [](const char* g, void*) { return GroupOn(g); }, nullptr, &Log);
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

    Result out;
    auto run = [&](const char* name, std::vector<Item*> v, bool ok) {
        if (v.empty()) return false;
        if (!ok || !efpatch::ApplyGroup(name, v)) { ++out.skipped; out.skippedNames += name; out.skippedNames += ' '; Log("%s: SKIPPED", name); return false; }
        ++out.applied;
        return true;
    };
    auto findItem = [&](const char* id) -> Item* {
        for (Item& it : items)
            if (!strcmp(it.s->id, id)) return &it;
        return nullptr;
    };
    auto expGroup = [&](const char* g, bool want, const std::function<bool()>& prep) -> bool {
        if (!want) return false;
        auto v = collect(g);
        bool ok = allFound(v) && nearPage != nullptr && DepsOk(g);
        if (ok && prep) ok = prep();
        return run(g, v, ok);
    };
    // M3 D-F1: the install switch of a group is its patches.json resolve condition (one place, cannot drift).
    auto expOn = [&](const char* g, const std::function<bool()>& prep) { return expGroup(g, GroupOn(g), prep); };
    // the fixes that live in their own files (ef_feature.h) install through this
    ef::InstallCtx fixCtx;
    fixCtx.group = expGroup;
    fixCtx.on = expOn;
    fixCtx.own = [&](const char* g, bool (*write)()) {
        if (!GroupOn(g)) return;
        if (allFound(collect(g)) && DepsOk(g) && write()) {
            ++out.applied;
            Log("%s: applied (1 site(s), 1 attempt(s))", g);
        } else {
            ++out.skipped;
            out.skippedNames += g;
            out.skippedNames += ' ';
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
    fixCtx.base = base;
    fixCtx.nearPage = nearPage;
    fixCtx.known = p.known;
    fixCtx.wine = platform::IsWine();
    fixCtx.wineVersion = p.wineVersion;
    {
        LARGE_INTEGER freq;
        QueryPerformanceFrequency(&freq);
        fixCtx.qpcFreq = freq.QuadPart;
    }

    effeatures::InstallTo(wcmem::kW2, fixCtx);
    {
        const Nioh3CoreApi* core = efctx::Core();
        fixCtx.framePacingReady = core && core->ctx_get && core->ctx_get(N3CTX_PRESENT_PACED, 0);
    }
    fixCtx.physCores = p.physCores;
    fixCtx.fewCoresMax = p.fewCoresMax;
    fixCtx.lastPresent = &efpresent::LastPresent;
    fixCtx.connectedPadsText = &ConnectedPadsText;
    fixCtx.gpuRemovedText = &reports::GpuRemovedText;
    fixCtx.rwbCave = []() { return loadonly::InstallRwb(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)), true, &Log); };

    // The experimental CPU-power groups among them (ini default 0) use the DLC2 engine offsets (3.00.01 = 3.00.02 layout); on another
    // build a group runs only when its sites and deps are found by pattern (patcher::Resolve / DepsOk).
    // Each group: every site found + original bytes + its patches.json deps, then one frozen write (ef_patch.cpp).
    effeatures::InstallTo(vrr::kVRRStart, fixCtx);
    return out;
}

}  // namespace efinstall

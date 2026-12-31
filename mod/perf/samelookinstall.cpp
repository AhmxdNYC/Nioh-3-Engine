// samelookinstall.cpp - see ../shared/ef/samelookinstall.h. The settings are read by samelook::Configure and extraperf::Configure.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "../shared/ef/samelookinstall.h"
#include "../Nioh3EngineFix/src/patcher.h"
#include "../shared/pattern_skip.h"
#include "extraperf.h"
#include "extraperf_install.h"
#include "samelook.h"

namespace samelookinstall {
namespace {

// 1.7.49 VSMA (samelook.cpp, notes\same-look-package.md): VSM batch-loop draws of waiting tiles past the marked + front tiles
// on 1 visit out of VSMA_K. Live row; 2 = installed, switch off. Original call targets verified against the expected RVAs.
void InstallVSMA(const ef::InstallCtx& c) {
    if (samelook::VsmaIni()) {
        const bool ok = c.group("VSMA", true, [&]() {
            patcher::Item* a = c.item("VSMA1");
            patcher::Item* b = c.item("VSMA2");
            patcher::Item* d = c.item("VSMA3");
            const uintptr_t ta = ef::Callee(a->addr), tb = ef::Callee(b->addr), tc = ef::Callee(d->addr);
            if (ta != a->expect || tb != b->expect ||
                tc != d->expect) {
                c.log("VSMA: call targets differ from v2.02");
                PSkip_Off("EngineFix", "VSMA", "VSMA");  // #163749
                return false;
            }
            uint64_t vsmaSkip = 0;
            if (!c.gameAddr(0x8F041C, vsmaSkip, "VSMA", nullptr)) return false;
            samelook::SetVsmaTargets(ta, tb, tc, (uintptr_t)vsmaSkip);  // 8F041C deps-checked
            return true;
        });
        if (!ok) c.log("VSMA: NOT installed");
    }
}

// Extra performance installs its own sites (extraperf_install.cpp, M5 F3) through this install step and site lookup.
extraperf::InstallHost Host(const ef::InstallCtx& c) {
    extraperf::InstallHost h;
    h.group = c.group;
    h.item = c.item;
    h.log = c.log;
    h.base = (uintptr_t)c.base;
    h.known = c.known;
    h.inModule = c.inModule;
    return h;
}

// 1.7.49 LPVR / SKYR / FOGT / CLDR (samelook.cpp): render-config overrides after ApplyGraphicsSettings. One live row each.
void InstallRCO(const ef::InstallCtx& c) {
    if (samelook::RcoIni() || extraperf::Wanted()) {
        const bool ok = c.group("RCO", true, [&]() { return true; });
        if (ok) {
            if (samelook::RcoIni()) samelook::SetRcoInstalled();
            if (extraperf::Wanted()) extraperf::InstallSsr(Host(c));
        } else {
            c.log("RCO: render-config overrides NOT installed (update-rate knobs / Extra performance render-config options)");
        }
    }
}

// 1.7.59 Extra performance (extraperf.cpp, notes\extra-performance-settings.md): GI gather scale, meshlet LOD scale, GPU
// particle share. All levels 0 = pass-through; the menu rows switch them live. Callees verified against the v2.02 RVAs.
void InstallXPERF(const ef::InstallCtx& c) {
    if (extraperf::Wanted()) extraperf::InstallSites(Host(c));
}

}  // namespace

const ef::Feature kVSMA = {"VSMA", nullptr, &InstallVSMA};
const ef::Feature kRCO = {"RCO", nullptr, &InstallRCO};
const ef::Feature kXPERF = {"XPERF", nullptr, &InstallXPERF};

}  // namespace samelookinstall

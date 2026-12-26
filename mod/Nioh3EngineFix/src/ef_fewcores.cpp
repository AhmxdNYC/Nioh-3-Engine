// ef_fewcores.cpp - see ef_fewcores.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "ef_fewcores.h"
#include "ef_runtime.h"
#include "../../perf/fewcores.h"
#include "../../shared/ef/kidswaits.h"
#include "../../shared/ef/loaderwaits.h"

using efrt::Log;

namespace effewcores {

// LW2 re-gated #191526 (1% lows -14% at 12 CPUs, GH #225)
int Apply(int mode, int maxCores) {
    int logicalCpus = 0;
    const int physCores = fewcores::PhysicalCoresForProcess(&logicalCpus);
    if (kidswaits::set.rd < 0) {
        kidswaits::set.rd = fewcores::ResolveAuto(kidswaits::set.rd, physCores, maxCores);
        Log("RD = -1 (auto): %d physical cores (%d logical, cap %d) -> RD %d", physCores, logicalCpus, maxCores, kidswaits::set.rd);
    }
    if (mode) {  // #185936 + GH #258: count physical cores (4C/8T = 4 phys, not 8 logical) before any patch installs
        fewcores::Keys k{kidswaits::set.aw, kidswaits::set.ax, kidswaits::set.pd, loaderwaits::set.lw};
        const fewcores::Result r = fewcores::Apply(mode, maxCores, physCores, k);
        kidswaits::set.aw = k.aw; kidswaits::set.ax = k.ax; kidswaits::set.pd = k.pd; loaderwaits::set.lw = k.lw;
        Log("FewCoresOnly = %d: %d physical cores (%d logical, cap %d) -> %s | AW %d->%d AX %d->%d PD %d->%d LW %d->%d", mode, physCores,
            logicalCpus, maxCores, r.gated ? "many cores, gated waits stay stock" : "keys apply as set", r.before.aw, k.aw,
            r.before.ax, k.ax, r.before.pd, k.pd, r.before.lw, k.lw);
    }
    return physCores;
}

}  // namespace effewcores

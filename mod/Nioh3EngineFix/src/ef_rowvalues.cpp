// ef_rowvalues.cpp - see ef_rowvalues.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "ef_features.h"
#include "ef_live.h"
#include "ef_rowvalues.h"
#include "ef_stats.h"
#include "../../perf/diag_site.h"
#include "../../shared/ef/padslots.h"
#include "../../shared/ef/row_host.h"

namespace efrowvalues {

using efrt::Log;

void Fill(efrows::RowHost& rh, const efstart::Ctx& c, int workerCap, int p12) {
    rh.log = &Log;
    rh.tuning = &eflive::Tuning;
    rh.iniPath = c.iniPath;
    rh.base = c.base;
    rh.knownBuild = c.known;
    rh.wine = c.wine != nullptr;
    vrr::FillRows(rh);
    framewaits::FillRows(rh);
    if (jobwakes::WkInstalled()) rh.wkEnable = reinterpret_cast<volatile uint32_t*>(&wk_enable);
    rh.wkKept = reinterpret_cast<volatile uint32_t*>(&wk_kept);
    rh.wkSkipped = reinterpret_cast<volatile uint32_t*>(&wk_skipped);
    rh.workerCap = workerCap;
    rh.p12 = p12;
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
}

}  // namespace efrowvalues

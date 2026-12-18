// extraperf_install.h - Extra performance installs itself (rewrite M5 F3): its patch-site wiring, moved out of dllmain.
// dllmain lends its install step (expGroup: resolve the group, check deps, run prep, patch) and its site lookup, and calls
// InstallSsr after the shared RCO group installed and InstallSites where the GIS..RDF groups used to be wired.
#pragma once
#include <cstdint>
#include <functional>

namespace patcher { struct Item; }

namespace extraperf {

struct InstallHost {
    std::function<bool(const char* group, bool want, const std::function<bool()>& prep)> group;  // dllmain expGroup
    std::function<patcher::Item*(const char* id)> item;                                          // dllmain findItem
    void (*log)(const char* fmt, ...) = nullptr;                                                // dllmain Log (no prefix)
    uintptr_t base = 0;                                                                         // Nioh3.exe image base
    bool known = false;                                                                         // the v2.02 build
    bool (*inModule)(uintptr_t) = nullptr;                                                      // inside Nioh3.exe
};

// After the RCO group installed with [ExtraPerf] Enabled = 1: the RCO cave flag + the XSSR lookup (byte-checked).
void InstallSsr(const InstallHost& h);
// [ExtraPerf] Enabled = 1: GIS (XGI), EPL (XLOD), EPF (XPRT), XRS (XRES, level > 0 at start), RDD/RDP/RDC/RDF (render
// distance) + the "RenderDistance:" line. Same groups, checks, order and log lines as the dllmain code it replaces.
void InstallSites(const InstallHost& h);

}  // namespace extraperf

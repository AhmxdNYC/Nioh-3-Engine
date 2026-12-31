// pso_client.h - EngineFix's side of the Pso tool (Nioh3Pso.dll, mod/tools/pso; service "pso", shared/abi/pso_abi.h).
// What EngineFix needs from PSO creation it asks the Pso tool for, the way FpsShaders and ColorFilters do:
//   * the PSO -> shader-set map (GP2 / SkipFx / FGS3 / FrameCap, psocfg TrackForProfilers): track("EngineFix");
//   * VRS per-PSO metadata (psocfg VrsCapture): an observer that calls vrscap::OnPsoCreated (vrs_capture.cpp);
//   * the PSO journal's device (pj::Wanted): on_device;
//   * the GPU particle kernel twins (Particle visibility / size, pso_ptcl.cpp): observer + create_raw + bind map.
// No Pso tool (layout 1, an old Core, the tool missing): one log line, every query answers "unknown" and nothing is hooked.
#pragma once
#include <cstddef>
#include <cstdint>
#include "lever.h"

struct N3PsoApi;

namespace psotool {

struct StartInfo : lever::Base {  // log, iniPath (Nioh3EngineFix.ini)
    bool wine = false;            // Proton / Wine (PJ: PL = 1 is off there)
    void (*onDevice)(void* device) = nullptr;  // PJ (psojournal.h): every device the engine creates
    bool pjWanted = false;
};

// Reads psocfg + [ExtraPerf] particle keys from the ini, registers with the tool. Early: before the engine creates its device.
void Start(const StartInfo& info);
const N3PsoApi* Api();  // null = no tool

// ---- the PSO -> shader set map ------------------------------------------------------------------------------------------
bool Tracking();
uint32_t PsoSetId(const void* pso);                 // lock-free; 0 = unknown PSO
int DescribeSet(uint32_t id, char* buf, size_t n);  // "vs=<32 hex> ps=<32 hex>"; returns the length

// ---- what the Pso tool knows about the others' shaders (nobody there: no rewriter, no set) -----------------------------------
bool PsoRewritten();  // somebody rewrites PSOs this session (the Pso tool says so; the mods that do load before EngineFix)
int HotGet(const char* name);  // LiveCtl "Hot.<set>": -1 = no such set
bool HotSet(const char* name, int on, char* reply, size_t n);

// ---- tool state -----------------------------------------------------------------------------------------------------------
bool InstallNow();                 // late path (osd install thread); false = nothing registered / no tool
int State();                       // N3PSO_STATE_* (0 = off / no tool)
const char* StateName(int state);
const char* StatusLine(char* buf, size_t n);
// command-list chain: if fn is one of the tool's command-list hooks, the function it calls on; else nullptr
void* ForwardsTo(void* fn);

// ---- Particle visibility / size (pso_ptcl.cpp) ----------------------------------------------------------------------------
bool PtclArmed();
// "ON: 4 kernel PSO(s), 4 twin(s) made, 0 failed, 12345 binds, alpha sites 16, size sites 2"
const char* PtclStatus(char* buf, size_t n);

}  // namespace psotool

// pso_ptcl.h - Particle visibility / Particle size on the GPU particle path (pso_ptcl.cpp; was psoswap_ptcl.inc in
// Nioh3FpsShaders.dll). EngineFix owns the two rows, so it owns the kernel twins too; PSO creation and the command-list binds
// go through the Pso tool (shared/abi/pso_abi.h).
#pragma once
#include <cstddef>
#include "lever.h"

struct N3PsoApi;

namespace psotool {
// [ExtraPerf] ParticleVisibility / ParticleSize < 100 at launch, or ParticleLive = 1
bool PtclWanted(const wchar_t* ini);
void PtclStart(const N3PsoApi* api, lever::LogFn log, const wchar_t* ini);
}  // namespace psotool

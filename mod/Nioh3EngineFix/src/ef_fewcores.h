// ef_fewcores.h - the wait fixes that only help a processor with few cores follow the number of cores of this PC.
#pragma once

namespace effewcores {

// Once, after the settings are read and before anything is installed: RD = -1 gets its value, and AW, AX, PD and LW are turned down on a
// PC with more cores (perf/fewcores.h). mode = [Patches] FewCoresOnly, maxCores = [Tuning] FewCores_MaxCpus.
// Returns the number of physical cores this process may use.
int Apply(int mode, int maxCores);

}  // namespace effewcores

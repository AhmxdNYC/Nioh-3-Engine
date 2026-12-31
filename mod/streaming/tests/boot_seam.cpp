// boot_seam.cpp - Streaming's side of shared/tests/contract_seams.h: its real start rule, for another module's test.
#include "../st_boot_calc.h"
#include "../../shared/tests/contract_seams.h"
int StreamingHooksMayStart(int64_t efBoot) { return stboot::HooksMayStart(efBoot, true, 0) == stboot::Go::kNow; }

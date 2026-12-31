// reset_fake.h - the Menu tool's "reset" service for a mod's test, without a menu: no manifest rows, and g_run is "a run is on". C++.
#pragma once
#include "../../n3engine/src/core_api.h"  // before n3svc.h
#include "../../shared/reset_svc.h"
namespace fakereset {
inline bool g_run;
inline const N3ResetApi* Api() { resetsvc::g_host.running = [] { return g_run; }; return &resetsvc::kReset; }
}  // namespace fakereset

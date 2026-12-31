// dg_sites.h - the game code two profilers rely on, found by byte pattern on any game version (dg_sites.cpp):
//   GP  the engine's GPU-marker code ([Profiler] GPUProf / GPUProf_Markers): checked, never written.
//   JT  the job call and the condition-variable waits ([Profiler] JT): five call sites go through the caves in jt.asm. Nothing
//       is written unless JT is on and every site and every function jt.cpp reads is found.
#pragma once
#include <cstdint>

namespace dgsites {

using LogFn = void (*)(const char* fmt, ...);
bool MarkerCodeOk(uintptr_t base, LogFn log, const char* key);  // key: the ini key named in the report when it is not
bool InstallJobTimer(uintptr_t base, const wchar_t* ini, LogFn log, int (*hookClaim)(uintptr_t, uint32_t, const char*));

}  // namespace dgsites

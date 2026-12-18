// Forced include for Nioh3Diagnostics.dll only (TASK #196197).
// Profiler sources keep their VirtualProtect calls. This build turns them into DgHostProtect,
// which EngineFix supplies. Unit tests that compile the same cpp do not use this header.
#pragma once
// /FI runs before the cpp's own NOMINMAX, and windows.h's min/max macros break std::min.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

BOOL DgHostProtect(LPVOID addr, SIZE_T size, DWORD newProt, PDWORD oldProt);
void** DgGpuoptOrig0();
void** DgGpuoptOrig1();
#define N3_DIAGNOSTICS_DLL 1
#define VirtualProtect DgHostProtect

// Forced include for Nioh3FramePacing.dll only (TASK #196252).
// Pacing sources keep their VirtualProtect calls. This build turns them into FpHostProtect,
// which EngineFix supplies. Unit tests that compile the same cpp do not use this header.
#pragma once
// /FI runs before the cpp's own NOMINMAX, and windows.h's min/max macros break std::min.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

BOOL FpHostProtect(LPVOID addr, SIZE_T size, DWORD newProt, PDWORD oldProt);
int FpHostPSkipOff(const char* mod, const char* feature, const char* iniName);
#define N3_FRAMEPACING_DLL 1
#define VirtualProtect FpHostProtect

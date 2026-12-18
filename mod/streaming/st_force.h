// Forced include for Nioh3Streaming.dll only (TASK #196279).
// Streaming sources keep their VirtualProtect calls. This build turns them into StHostProtect,
// which EngineFix supplies. Unit tests that compile the same cpp do not use this header.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

BOOL StHostProtect(LPVOID addr, SIZE_T size, DWORD newProt, PDWORD oldProt);
int StHostPSkipOff(const char* mod, const char* feature, const char* iniName);
#define N3_STREAMING_DLL 1
#define VirtualProtect StHostProtect

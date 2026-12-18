// Forced include for Nioh3FpsShaders.dll body compiles only (TASK #196308).
// psoswap keeps its VirtualProtect calls. This build turns them into FsHostProtect,
// which EngineFix supplies. Unit tests that compile the same cpp do not use this header.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

BOOL FsHostProtect(LPVOID addr, SIZE_T size, DWORD newProt, PDWORD oldProt);
int FsHostPSkipOff(const char* mod, const char* feature, const char* iniName);
void FsHostSetLookBind(int on);
#define N3_FPSSHADERS_DLL 1
#define VirtualProtect FsHostProtect

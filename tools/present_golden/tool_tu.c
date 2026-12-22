// tool_tu.c - the real Present tool (mod/tools/present/present.c) for osd_recorder.cpp, in the fake game's Windows.
#include <windows.h>
BOOL ToolQpc(LARGE_INTEGER* t);
BOOL ToolQpf(LARGE_INTEGER* t);
DWORD ToolTick(void);
void ToolSleep(DWORD ms);
HMODULE ToolModule(const wchar_t* n);
HMODULE ToolLoad(const wchar_t* n);
FARPROC ToolProc(HMODULE m, const char* n);
#define QueryPerformanceCounter ToolQpc
#define QueryPerformanceFrequency ToolQpf
#define GetTickCount ToolTick
#define Sleep ToolSleep
#define GetModuleHandleW ToolModule
#define LoadLibraryW ToolLoad
#define GetProcAddress ToolProc
#include "../../mod/tools/present/present.c"
#include "../../mod/tools/present/tests/present_drive.h"

const N3PresentApi* ToolApi(void) { return &g_api; }
void ToolInit(uintptr_t exe_lo, uintptr_t exe_hi, void* present) { DriveInit(exe_lo, exe_hi, present); }
void ToolInstall(int known) { DriveInstall(known); }
void ToolTicks(uint32_t n) { DriveTicks(n); }
void ToolChain(void* sc) { DriveChain(sc); }
void ToolForeign(void) { DriveForeign(); }
void ToolDelivers(uint32_t stages) { PrSiteDelivers(stages); }

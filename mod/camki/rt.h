// rt.h - process-side basics every part of the add-on uses: the log file, fault-safe memory access, files beside the ASI.
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stddef.h>
#include <stdint.h>

extern HMODULE g_mod;  // this ASI (DllMain)

void OpenLog(void);    // Nioh3CamKiProbe.log beside the ASI (working directory if the path is unusable)
void CloseLog(void);
void LogFlushAtDetach(void);
void Log(const char* fmt, ...);

int Rd(uintptr_t a, void* dst, size_t n);  // 1 = copied; 0 = the read faulted
inline int Rd64(uintptr_t a, uint64_t* o) { return Rd(a, o, 8); }
int Wr(uintptr_t a, const void* src, size_t n);

// path of `name` in the ASI's folder; 0 if the module path does not fit MAX_PATH
int BesideAsi(const wchar_t* name, wchar_t (&path)[MAX_PATH]);

// log throttle shared by the per-frame hooks: the first `first` events and event number `nth`
inline int FirstOrNth(long n, long first, long nth) { return n <= first || n == nth; }

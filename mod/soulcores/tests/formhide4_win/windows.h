// formhide4_win/windows.h - the few Windows types/APIs the FormHide=4 cut (and press_queue.h) uses, for the g++ fixture
// (tests/formhide4_offline.py). Not the real header; single-threaded fakes.
#pragma once
#include <cstdint>
typedef uint32_t DWORD; typedef uint16_t WORD; typedef uint8_t BYTE; typedef int16_t SHORT; typedef long LONG;
typedef unsigned long long ULONGLONG; typedef void* PVOID;
union LARGE_INTEGER { struct { DWORD LowPart; LONG HighPart; } u; long long QuadPart; };
struct SRWLOCK { int x; };
#define SRWLOCK_INIT {}
#define WINAPI
#define CALLBACK
#ifndef __forceinline  // zig/clang windows-gnu predefines it (-Werror macro-redefined, #164001)
#define __forceinline inline  // MSVC keyword; BR splits #164023+ cut blocks into __forceinline helpers
#endif
#define __try try
#define __except(filter) catch (...)
inline void AcquireSRWLockExclusive(SRWLOCK*) {} inline void ReleaseSRWLockExclusive(SRWLOCK*) {}
inline void AcquireSRWLockShared(SRWLOCK*) {} inline void ReleaseSRWLockShared(SRWLOCK*) {}
inline int QueryPerformanceFrequency(LARGE_INTEGER* f) { f->QuadPart = 10000000; return 1; }
ULONGLONG GetTickCount64();  // fixture: follows the fake clock
inline DWORD GetTickCount() { return (DWORD)GetTickCount64(); }

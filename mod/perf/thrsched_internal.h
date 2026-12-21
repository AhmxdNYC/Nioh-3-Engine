// thrsched_internal.h - what the thread levers share (rewrite M5 F10): thrsched.cpp (thread naming, TSTATE, Start),
// thrsched_rtp.cpp (RTP), thrsched_flp.cpp (FLP), thrsched_fpw.cpp (FPW + PollFix). Not for other modules.
#pragma once
#include <windows.h>
#include <cstdint>

namespace thrsched {
namespace detail {

extern void (*g_log)(const char*, ...);
#define TLOG(...)                                                    \
    do {                                                             \
        if (::thrsched::detail::g_log) ::thrsched::detail::g_log(__VA_ARGS__); \
    } while (0)

extern uintptr_t g_base, g_imgEnd;  // Nioh3.exe image
extern unsigned long (*g_presentTid)();
using NtQsiFn = LONG(NTAPI*)(ULONG, PVOID, ULONG, PULONG);
using NtQitFn = LONG(NTAPI*)(HANDLE, ULONG, PVOID, ULONG, PULONG);
using GetDescFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
extern NtQsiFn g_ntQsi;
extern NtQitFn g_ntQit;
extern GetDescFn g_getDesc;

// ---- thread names and roles (thrsched.cpp) ----------------------------------------------------------------------------
enum Role : int {
    kGame, kLogic, kDispatch, kEcl, kPresent, kMission, kDrawThr,  // single critical threads (rows always shown)
    kWorkers, kKidsts, kEffect, kAppOther, kOther,                 // groups (summed)
    kNumRoles
};
constexpr int kNumCritical = kWorkers;
extern const char* const kRoleName[kNumRoles];
int RoleOfName(const wchar_t* d);
bool QueryThread(DWORD tid, char* name, size_t n, uintptr_t* start, int* role);  // name (UTF-8), start address, role
int AffinityCpus();  // CPUs in the process affinity mask (FLP and FPW gates)

// ---- the levers, started by thrsched::Start in this order -------------------------------------------------------------
void StartRtp(const wchar_t* iniPath);  // thrsched_rtp.cpp
void StartFlp(const wchar_t* iniPath, bool isWine);  // thrsched_flp.cpp
void StartFpw(const wchar_t* iniPath);  // thrsched_fpw.cpp
int FlpStatus(char* buf, unsigned n);           // FLP part of FlpStatusLine; returns the length written (0 = none)
void FpwStatus(char* buf, unsigned n, int o);  // FPW / PollFix part, appended at o

}  // namespace detail
}  // namespace thrsched

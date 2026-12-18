// platform.h - one host query for EngineFix (M3 I-F5): are we running under Wine/Proton? ntdll exports wine_get_version
// there and never on Windows. The answer cannot change while the process runs, so it is read once and cached.
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace platform {

inline bool IsWine() {
    static const bool wine = [] {
        HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        return nt && GetProcAddress(nt, "wine_get_version") != nullptr;
    }();
    return wine;
}

}  // namespace platform

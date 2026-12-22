// ioctx_make.h - builds the IO module context (ioctx.h). streaming.cpp only; the modules include ioctx.h.
#pragma once
#include "st_ini.h"
#include "ioctx.h"

namespace ioctx {

// The keys more than one IO module decides on, read once (a missing [Patches] key is the shipped value).
inline Ini ReadIni(const wchar_t* iniPath) {
    Ini v;
    if (!iniPath) return v;
    v.loadStats = (int)GetPrivateProfileIntW(L"Profiler", L"LoadStats", 0, iniPath);
    v.readProbe = (int)GetPrivateProfileIntW(L"Profiler", L"ReadProbe", 0, iniPath);
    v.rc = (int)stini::PatchIniInt(L"RC", 2, iniPath);
    v.aq = (int)stini::PatchIniInt(L"AQ", 0, iniPath);
    v.sr = (int)stini::PatchIniInt(L"SR", -1, iniPath);
    v.pf = (int)stini::PatchIniInt(L"PF", 0, iniPath);
    return v;
}

inline bool IsWine() {
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    return nt && GetProcAddress(nt, "wine_get_version") != nullptr;
}

inline Ctx Make(void (*log)(const char* fmt, ...), const wchar_t* iniPath, uintptr_t base, bool knownBuild) {
    Ctx c;
    c.log = log;
    c.iniPath = iniPath;
    c.base = base;
    c.knownBuild = knownBuild;
    c.otherBuildRc = !knownBuild;  // #330: ReadFix finds its sites by pattern on another build
    c.wine = IsWine();
    LARGE_INTEGER fq;
    QueryPerformanceFrequency(&fq);
    c.qpf = fq.QuadPart;
    c.ini = ReadIni(iniPath);
    return c;
}

}  // namespace ioctx

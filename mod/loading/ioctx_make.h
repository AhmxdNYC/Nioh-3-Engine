// ioctx_make.h - builds the IO module context (ioctx.h). dllmain only (and offline drivers); the modules include ioctx.h.
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "ioctx.h"
#include "../Nioh3EngineFix/src/patch_defaults.h"
#include "../Nioh3EngineFix/src/platform.h"

namespace ioctx {

// Same calls, keys and defaults the modules used (readfix SR / RC / AQ and prefetch PF via PatchIniInt: a missing key is the
// shipped value).
inline Ini ReadIni(const wchar_t* iniPath) {
    Ini v;
    if (!iniPath) return v;
    v.loadStats = (int)GetPrivateProfileIntW(L"Profiler", L"LoadStats", 0, iniPath);
    v.readProbe = (int)GetPrivateProfileIntW(L"Profiler", L"ReadProbe", 0, iniPath);
    v.rc = (int)patchdef::PatchIniInt(L"RC", 2, iniPath);
    v.aq = (int)patchdef::PatchIniInt(L"AQ", 0, iniPath);
    v.sr = (int)patchdef::PatchIniInt(L"SR", -1, iniPath);
    v.pf = (int)patchdef::PatchIniInt(L"PF", 0, iniPath);
    return v;
}

// log / iniPath / base / build / Wine / QPC frequency; the ini values stay empty until ReadIni.
inline Ctx Make(void (*log)(const char* fmt, ...), const wchar_t* iniPath, uintptr_t base, bool knownBuild) {
    Ctx c;
    c.log = log;
    c.iniPath = iniPath;
    c.base = base;
    c.knownBuild = knownBuild;
    c.wine = platform::IsWine();
    LARGE_INTEGER fq;
    QueryPerformanceFrequency(&fq);
    c.qpf = fq.QuadPart;
    return c;
}

}  // namespace ioctx

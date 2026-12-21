// differential driver for the crashreport Specs split (cx-pc #161012). run_split_diff_161012.py cuts Utf8() .. Specs() (and the
// split's helpers) out of base / split src/crashreport.cpp into specs_snippet.inc; this file includes it with every OS / DXGI /
// CPUID call redirected to a seeded fake (Wine or not, RtlGetVersion, registry product names, CPUID brand, RAM, adapters, driver
// version, screen size). Prints Specs() for 3000 fake machines; base and split outputs must be byte-identical.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dxgi.h>
#include <intrin.h>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>

namespace fake {
std::mt19937 R;
int seedv;
unsigned U(unsigned n) { return (unsigned)(R() % n); }
const char* WineV() { static const char* v[] = {"9.0", nullptr, "10.1-proton"}; return v[seedv % 3]; }
void WineH(const char** s, const char** r) {
    if (seedv % 5 != 0) *s = "Linux";
    if (seedv % 7 != 0) *r = "6.5.0-valve";
}
LONG WINAPI RtlGV(OSVERSIONINFOW* vi) {
    if (seedv % 7 == 0) return -1;
    vi->dwMajorVersion = 10;
    vi->dwMinorVersion = 0;
    vi->dwBuildNumber = (seedv % 2) ? 22631 : (seedv % 3 ? 19045 : 22000);
    return 0;
}
HMODULE WINAPI GetModuleHandleW(LPCWSTR) { return seedv % 11 == 0 ? nullptr : (HMODULE)0x1000; }
FARPROC WINAPI GetProcAddress(HMODULE m, LPCSTR name) {
    if (m == (HMODULE)0x1000) {
        const bool wine = seedv % 3 == 0;
        if (!strcmp(name, "wine_get_version")) return wine ? (FARPROC)&WineV : nullptr;
        if (!strcmp(name, "wine_get_host_version")) return wine && seedv % 6 ? (FARPROC)&WineH : nullptr;
        if (!strcmp(name, "RtlGetVersion")) return seedv % 13 ? (FARPROC)&RtlGV : nullptr;
    }
    return nullptr;
}
LSTATUS WINAPI RegGetValueW(HKEY, LPCWSTR, LPCWSTR v, DWORD, LPDWORD, PVOID data, LPDWORD cb) {
    static const wchar_t* prods[] = {L"Windows 10 Pro", L"Windows 10 Home", L"", L"Windows 11 Pro", L"Windows Server 2022"};
    static const wchar_t* disps[] = {L"23H2", L"", L"22H2"};
    const wchar_t* s = !wcscmp(v, L"ProductName") ? prods[seedv % 5] : disps[seedv % 3];
    if (seedv % 19 == 0) return 2;
    wcsncpy_s((wchar_t*)data, *cb / 2, s, _TRUNCATE);
    return 0;
}
void Cpuid(int r[4], int leaf) {
    static const char* brands[] = {"AMD Ryzen 7 9800X3D 8-Core Processor           ", "      Intel(R) Core(TM) i5-8400 CPU @ 2.80GHz",
                                   "                                                ", "AMD Custom APU 0405"};
    memset(r, 0, 16);
    if (leaf == (int)0x80000000) { r[0] = seedv % 9 == 0 ? 0x80000001 : 0x80000008; return; }
    char b[49] = {};
    memcpy(b, brands[seedv % 4], strlen(brands[seedv % 4]) < 48 ? strlen(brands[seedv % 4]) : 48);
    if (leaf >= (int)0x80000002 && leaf <= (int)0x80000004) memcpy(r, b + 16 * (leaf - 0x80000002), 16);
}
void WINAPI GetNativeSystemInfo(SYSTEM_INFO* si) { si->dwNumberOfProcessors = 1 + seedv % 32; }
BOOL WINAPI GlobalMemoryStatusEx(MEMORYSTATUSEX* m) {
    if (seedv % 23 == 0) return FALSE;
    m->ullTotalPhys = (1ull << 30) * (4 + seedv % 60) + 12345;
    m->ullAvailPhys = (1ull << 20) * (seedv * 37 % 30000);
    return TRUE;
}
struct Adapter {
    DXGI_ADAPTER_DESC1 d{};
    HRESULT drvHr = S_OK;
    LARGE_INTEGER drv{};
    HRESULT GetDesc1(DXGI_ADAPTER_DESC1* o) { *o = d; return S_OK; }
    HRESULT CheckInterfaceSupport(REFGUID, LARGE_INTEGER* v) { if (SUCCEEDED(drvHr)) *v = drv; return drvHr; }
    ULONG Release() { return 0; }
};
Adapter ads[10];
int nAds;
struct __declspec(uuid("770aae78-f26f-4dba-a829-253c83d1b387")) Factory {
    HRESULT EnumAdapters1(UINT i, Adapter** a) {
        if ((int)i >= nAds) return DXGI_ERROR_NOT_FOUND;
        *a = &ads[i];
        return S_OK;
    }
    ULONG Release() { return 0; }
};
Factory factory;
HRESULT WINAPI CreateFactory(REFIID, void** pp) {
    if (seedv % 29 == 0) return E_FAIL;
    *pp = seedv % 31 == 0 ? nullptr : &factory;
    return S_OK;
}
HMODULE WINAPI LoadLibraryW(LPCWSTR) { return seedv % 37 == 0 ? nullptr : (HMODULE)0x2000; }
FARPROC WINAPI GetProcAddress2(HMODULE m, LPCSTR name) {
    if (m == (HMODULE)0x2000 && !strcmp(name, "CreateDXGIFactory1")) return seedv % 41 == 0 ? nullptr : (FARPROC)&CreateFactory;
    return ::fake::GetProcAddress(m, name);
}
int WINAPI GetSystemMetrics(int i) { return i == SM_CXSCREEN ? 640 + seedv % 3200 : 480 + seedv % 1700; }
void Setup(int seed) {
    seedv = seed;
    R.seed(seed);
    nAds = (int)U(10);
    static const wchar_t* names[] = {L"AMD Radeon RX 9070", L"Microsoft Basic Render Driver", L"NVIDIA GeForce RTX 4070", L"AMD Custom GPU 0405 \x00e9"};
    for (int i = 0; i < nAds; ++i) {
        Adapter& a = ads[i];
        a = Adapter{};
        wcsncpy_s(a.d.Description, names[U(4)], _TRUNCATE);
        a.d.VendorId = U(0x10000);
        a.d.DeviceId = U(0x10000);
        a.d.DedicatedVideoMemory = (SIZE_T)U(1u << 30) << 4;
        a.d.Flags = U(3) == 0 ? DXGI_ADAPTER_FLAG_SOFTWARE : 0;
        a.drvHr = U(5) == 0 ? DXGI_ERROR_UNSUPPORTED : S_OK;
        a.drv.HighPart = (LONG)R();
        a.drv.LowPart = (DWORD)R();
    }
}
}  // namespace fake

#define GetModuleHandleW fake::GetModuleHandleW
#define GetProcAddress fake::GetProcAddress2
#define RegGetValueW fake::RegGetValueW
#define __cpuid fake::Cpuid
#define GetNativeSystemInfo fake::GetNativeSystemInfo
#define GlobalMemoryStatusEx fake::GlobalMemoryStatusEx
#define LoadLibraryW fake::LoadLibraryW
#define GetSystemMetrics fake::GetSystemMetrics
#define IDXGIFactory1 fake::Factory
#define IDXGIAdapter1 fake::Adapter
namespace specs_under_test {
#include "specs_snippet.inc"
}

int main() {
    for (int seed = 1; seed <= 3000; ++seed) {
        fake::Setup(seed);
        const std::string s = specs_under_test::Specs();
        printf("== %d\n%s", seed, s.c_str());
    }
    return 0;
}

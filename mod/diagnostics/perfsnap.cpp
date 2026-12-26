// perfsnap.cpp - performance snapshot for player and crash reports. See perfsnap.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../shared/gamerva.h"
#include <dxgi1_4.h>
#include <intrin.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <winioctl.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>

#include "perfsnap.h"
#include "perfsnap_test.h"
#include "perfsnap_core.h"
#include "../common/ownthreads.h"
#include "../common/gpu_busy.h"
#include "../common/n3logtag.h"
#include "vfx_window_calc.h"
#include "dg_settings_calc.h"
#include "tuning_defaults_gen.h"
#include "../shared/abi/probe_abi.h"

namespace perfsnap {
namespace {

constexpr int kFrames = 4096;        // ~17 s at 240 fps, ~68 s at 60
constexpr int kSamples = 64;         // 16 s at 4 Hz
constexpr double kWindowMs = 10000;  // "last ~10 s"

StartInfo g_si;
wchar_t g_iniPath[MAX_PATH * 2];  // #97850: owned copy; the caller's string (dllmain's local std::wstring) dies after Start
int64_t g_freq = 1;

void KeepInfo(const StartInfo& info) {
    g_si = info;
    g_iniPath[0] = 0;
    if (info.iniPath) wcsncpy_s(g_iniPath, info.iniPath, _TRUNCATE);
    g_si.iniPath = info.iniPath ? g_iniPath : nullptr;
}

// ---- per-frame ring (written only by the game's presenting thread) ----
float g_ms[kFrames];
volatile LONG g_fHead = 0;           // frames written in total
volatile LONGLONG g_lastQpc = 0;
volatile DWORD g_presTid = 0;

struct Sample {
    int64_t qpc = 0;
    LONG frames = 0;
    DWORD tid = 0;
    uint64_t thr = 0, proc = 0;      // 100 ns CPU time: presenting thread, whole process
    long long w6 = 0, gf = 0, ds = 0; // QPC ticks
    long l1 = 0;
    gpubusy::Reading card;           // how long the graphics card worked for the game
    bool bk = false;
    double bkMs[4] = {};
    uint32_t draws = 0;  // #169553: engine draws in the last frame at this sample (0 = unknown)
    bool vfxOk = false;
    uint32_t vfxLive = 0, vfxDisp = 0, vfxNodisp = 0, vfxGpuGrp = 0, vfxGpuPart = 0;
    uint64_t vfxEmitCalls = 0, vfxEmitPart = 0;
};
Sample g_s[kSamples];
volatile LONG g_sHead = 0;
int64_t g_nextSample = 0;
// #98365 / TASK #98471: a player report is written from the mod menu, so its "last 10 s" would be menu frames. When the menu
// opens, the presenting thread copies both rings once (22 KB) and reports use that copy until it closes. g_busy guards the
// copies (and the report's frame copy): the presenter never waits on it, it retries the copy on the next frame.
volatile LONG g_busy = 0;
// A reader (report or crash writer) waits for it: 200 tries 1 ms apart, then goes without the copy (false).
bool TakeBusy() {
    for (int i = 0; i < 200; ++i) {
        if (InterlockedCompareExchange(&g_busy, 1, 0) == 0) return true;
        Sleep(1);
    }
    return false;
}
void FreeBusy() { InterlockedExchange(&g_busy, 0); }
float g_frzMs[kFrames];
LONG g_frzHead = 0;
Sample g_frzS[kSamples];
LONG g_frzSHead = 0;
int64_t g_frzQpc = 0;
volatile LONG g_frz = 0;  // 1 = the menu is open and the copy is valid
bool g_menuWas = false;   // presenting thread only

// ---- cached hardware + settings (background thread; the crash path reads these only) ----
char g_cpu[64] = "";
int g_cores = 0;
char g_gpu[128] = "";
char g_ids[32] = "";
char g_driver[40] = "";
volatile LONGLONG g_vramTotal = 0, g_vramUsed = 0, g_vramBudget = 0, g_ramTotal = 0, g_ramUsed = 0;  // MB
volatile LONG g_bbW = 0, g_bbH = 0;
char g_gameJson[2048] = "{}";
char g_gameText[1536] = "";
volatile LONG g_fpsCap = 0;
char g_upscaler[16] = "";
char g_frameGen[16] = "";
char g_modJson[4096] = "{}";
char g_modText[3072] = "";
IDXGIAdapter3* g_adapter = nullptr;
SRWLOCK g_cacheLock = SRWLOCK_INIT;  // settings strings (never taken on the crash path; it uses TryAcquire)

uint64_t Ft(const FILETIME& f) { return (uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime; }
long long Rd(volatile long long* p) { return p ? *p : 0; }
long Rd(volatile long* p) { return p ? *p : 0; }

void Copy(char* dst, size_t cap, const char* src) { snprintf(dst, cap, "%s", src ? src : ""); }

// ---- hardware --------------------------------------------------------------------------------------------------------
void ReadCpu() {
    int r[4] = {0};
    char brand[49] = {0};
    __cpuid(r, 0x80000000);
    if ((unsigned)r[0] >= 0x80000004u)
        for (int i = 0; i < 3; i++) { __cpuid(r, 0x80000002 + i); memcpy(brand + 16 * i, r, 16); }
    const char* b = brand;
    while (*b == ' ') ++b;
    Copy(g_cpu, sizeof g_cpu, *b ? b : "unknown");
    for (size_t n = strlen(g_cpu); n && g_cpu[n - 1] == ' ';) g_cpu[--n] = 0;
    SYSTEM_INFO si{};
    GetNativeSystemInfo(&si);
    g_cores = (int)si.dwNumberOfProcessors;
}

void ReadRam() {
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof ms;
    if (GlobalMemoryStatusEx(&ms)) {
        g_ramTotal = (LONGLONG)(ms.ullTotalPhys >> 20);
        g_ramUsed = (LONGLONG)((ms.ullTotalPhys - ms.ullAvailPhys) >> 20);
    }
}

// ---- game process RAM + disk (human #193349, TASK #193356) -------------------------------------------------------------
// Worker thread only, every 5 s (never per frame). The crash path reads the cached values below.
volatile LONGLONG g_gPriv = 0, g_gWs = 0, g_gPeakWs = 0, g_gPage = 0, g_commit = 0, g_commitLimit = 0;  // MB
volatile LONGLONG g_dFree = 0, g_dTotal = 0;                                                      // MB, game drive
volatile LONG g_dKind = 0;  // 0 unknown, 1 HDD, 2 SSD, 3 NVMe SSD, 4 network, 5 removable
char g_dRoot[8] = "";        // "C:\"
volatile LONG g_readKBs = 0, g_hardPfs = 0, g_pfs = 0;  // game reads KB/s, hard / all page faults per s (last ~10 s)
volatile LONGLONG g_readTotalMb = 0;                    // game reads since start, MB
volatile LONG g_ioHave = 0;                             // 1 = rates cover at least one interval

const char* DiskKindName(long k) {
    switch (k) { case 1: return "HDD"; case 2: return "SSD"; case 3: return "NVMe SSD"; case 4: return "network"; case 5: return "removable"; }
    return "unknown";
}

void ReadDiskKind() {
    wchar_t exe[MAX_PATH];
    if (!GetModuleFileNameW(nullptr, exe, MAX_PATH) || exe[1] != L':') return;
    const wchar_t letter = exe[0];
    snprintf(g_dRoot, sizeof g_dRoot, "%c:\\", (char)letter);
    wchar_t root[4] = {letter, L':', L'\\', 0};
    const UINT dt = GetDriveTypeW(root);
    if (dt == DRIVE_REMOTE) { g_dKind = 4; return; }
    if (dt == DRIVE_REMOVABLE) { g_dKind = 5; return; }
    wchar_t dev[8] = {L'\\', L'\\', L'.', L'\\', letter, L':', 0};
    HANDLE h = CreateFileW(dev, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);  // 0 access: no admin
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD got = 0;
    STORAGE_PROPERTY_QUERY q{};
    q.QueryType = PropertyStandardQuery;
    q.PropertyId = StorageDeviceSeekPenaltyProperty;
    DEVICE_SEEK_PENALTY_DESCRIPTOR sp{};
    long kind = 0;
    if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, &sp, sizeof sp, &got, nullptr) && got >= sizeof sp)
        kind = sp.IncursSeekPenalty ? 1 : 2;
    q.PropertyId = StorageAdapterProperty;
    BYTE ab[512] = {};
    if (kind != 1 && DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, ab, sizeof ab, &got, nullptr) &&
        got >= offsetof(STORAGE_ADAPTER_DESCRIPTOR, BusType) + sizeof(BYTE) &&
        ((STORAGE_ADAPTER_DESCRIPTOR*)ab)->BusType == BusTypeNvme)
        kind = 3;
    CloseHandle(h);
    g_dKind = kind;
}

void ReadDiskFree() {
    if (!g_dRoot[0]) return;
    ULARGE_INTEGER avail{}, total{}, freeAll{};
    if (GetDiskFreeSpaceExA(g_dRoot, &avail, &total, &freeAll)) {
        g_dFree = (LONGLONG)(avail.QuadPart >> 20);
        g_dTotal = (LONGLONG)(total.QuadPart >> 20);
    }
}

// hard faults of this process: SYSTEM_PROCESS_INFORMATION (x64: HardFaultCount at +0x10, UniqueProcessId at +0x50)
using NtQsi = LONG(NTAPI*)(ULONG, PVOID, ULONG, PULONG);
NtQsi g_ntQsi = nullptr;
BYTE* g_spiBuf = nullptr;
ULONG g_spiCap = 0;
bool ReadHardFaults(ULONG& out) {
    if (!g_ntQsi) {
        if (HMODULE nt = GetModuleHandleW(L"ntdll.dll")) g_ntQsi = (NtQsi)GetProcAddress(nt, "NtQuerySystemInformation");
        if (!g_ntQsi) return false;
    }
    for (int tries = 0; tries < 3; ++tries) {
        ULONG need = 0;
        if (g_spiBuf) {
            const LONG st = g_ntQsi(5 /*SystemProcessInformation*/, g_spiBuf, g_spiCap, &need);
            if (st >= 0) break;
            if (st != (LONG)0xC0000004 /*STATUS_INFO_LENGTH_MISMATCH*/) return false;
        } else {
            g_ntQsi(5, nullptr, 0, &need);
        }
        if (g_spiBuf) VirtualFree(g_spiBuf, 0, MEM_RELEASE);
        g_spiCap = (need ? need : 1u << 18) + (64u << 10);
        g_spiBuf = (BYTE*)VirtualAlloc(nullptr, g_spiCap, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!g_spiBuf) { g_spiCap = 0; return false; }
        if (tries == 2) return false;
    }
    const ULONG_PTR me = GetCurrentProcessId();
    for (BYTE* p = g_spiBuf;;) {
        if (*(ULONG_PTR*)(p + 0x50) == me) { out = *(ULONG*)(p + 0x10); return true; }
        const ULONG next = *(ULONG*)p;
        if (!next) return false;
        p += next;
        if (p < g_spiBuf || p >= g_spiBuf + g_spiCap) return false;
    }
}

// rates over the last 2 worker intervals (~10 s, the report window)
struct IoPt { ULONGLONG qpc = 0, read = 0; ULONG hard = 0, pf = 0; bool hardOk = false; };
IoPt g_io[3];
int g_ioN = 0;

void ReadProcMem() {
    PROCESS_MEMORY_COUNTERS_EX pm{};
    pm.cb = sizeof pm;
    HANDLE me = GetCurrentProcess();
    if (K32GetProcessMemoryInfo(me, (PROCESS_MEMORY_COUNTERS*)&pm, sizeof pm)) {
        g_gPriv = (LONGLONG)(pm.PrivateUsage >> 20);
        g_gWs = (LONGLONG)(pm.WorkingSetSize >> 20);
        g_gPeakWs = (LONGLONG)(pm.PeakWorkingSetSize >> 20);
        g_gPage = (LONGLONG)(pm.PagefileUsage >> 20);
    }
    PERFORMANCE_INFORMATION pi{};
    pi.cb = sizeof pi;
    if (K32GetPerformanceInfo(&pi, sizeof pi)) {
        g_commit = (LONGLONG)(((unsigned long long)pi.CommitTotal * pi.PageSize) >> 20);
        g_commitLimit = (LONGLONG)(((unsigned long long)pi.CommitLimit * pi.PageSize) >> 20);
    }
    IoPt p;
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    p.qpc = (ULONGLONG)q.QuadPart;
    IO_COUNTERS io{};
    if (GetProcessIoCounters(me, &io)) {
        p.read = io.ReadTransferCount;
        g_readTotalMb = (LONGLONG)(io.ReadTransferCount >> 20);
    }
    p.pf = pm.PageFaultCount;
    p.hardOk = ReadHardFaults(p.hard);
    if (g_ioN < 3) g_io[g_ioN++] = p;
    else { g_io[0] = g_io[1]; g_io[1] = g_io[2]; g_io[2] = p; }
    if (g_ioN >= 2 && g_freq > 1) {
        const IoPt& a = g_io[0];
        const double s = (double)(p.qpc - a.qpc) / (double)g_freq;
        if (s > 0.5) {
            g_readKBs = (LONG)((double)(p.read - a.read) / 1024.0 / s);
            g_pfs = (LONG)((double)(p.pf - a.pf) / s);
            g_hardPfs = (p.hardOk && a.hardOk) ? (LONG)((double)(p.hard - a.hard) / s) : -1;
            g_ioHave = 1;
        }
    }
}

// the system dxgi.dll (skips OptiScaler / Streamline proxies), hardware adapter with the most dedicated VRAM (= the game's GPU on
// every machine we ship to; same rule as hitchlog / crashreport)
void OpenAdapter() {
    wchar_t path[MAX_PATH];
    const UINT n = GetSystemDirectoryW(path, MAX_PATH);
    if (!n || n + 10 >= MAX_PATH) return;
    wcscat_s(path, L"\\dxgi.dll");
    HMODULE m = GetModuleHandleW(path);
    if (!m) m = LoadLibraryW(path);
    using CF = HRESULT(WINAPI*)(REFIID, void**);
    CF create = m ? (CF)GetProcAddress(m, "CreateDXGIFactory1") : nullptr;
    IDXGIFactory1* f = nullptr;
    if (!create || FAILED(create(__uuidof(IDXGIFactory1), (void**)&f)) || !f) return;
    IDXGIAdapter1* best = nullptr;
    SIZE_T bestMem = 0;
    DXGI_ADAPTER_DESC1 bestD{};
    IDXGIAdapter1* ad = nullptr;
    for (UINT i = 0; i < 8 && f->EnumAdapters1(i, &ad) == S_OK; ++i) {
        DXGI_ADAPTER_DESC1 d{};
        ad->GetDesc1(&d);
        if (!(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && d.DedicatedVideoMemory >= bestMem) {
            if (best) best->Release();
            best = ad, bestMem = d.DedicatedVideoMemory, bestD = d;
        } else {
            ad->Release();
        }
    }
    f->Release();
    if (!best) return;
    char name[128];
    WideCharToMultiByte(CP_UTF8, 0, bestD.Description, -1, name, sizeof name, nullptr, nullptr);
    Copy(g_gpu, sizeof g_gpu, name);
    snprintf(g_ids, sizeof g_ids, "%04X:%04X", bestD.VendorId, bestD.DeviceId);
    LARGE_INTEGER drv{};
    if (SUCCEEDED(best->CheckInterfaceSupport(__uuidof(IDXGIDevice), &drv)))
        snprintf(g_driver, sizeof g_driver, "%u.%u.%u.%u", HIWORD(drv.HighPart), LOWORD(drv.HighPart), HIWORD(drv.LowPart),
                 LOWORD(drv.LowPart));
    g_vramTotal = (LONGLONG)(bestD.DedicatedVideoMemory >> 20);
    IDXGIAdapter3* a3 = nullptr;
    if (SUCCEEDED(best->QueryInterface(__uuidof(IDXGIAdapter3), (void**)&a3))) g_adapter = a3;
    best->Release();
}

void ReadVram() {
    if (!g_adapter) return;
    DXGI_QUERY_VIDEO_MEMORY_INFO mi{};
    if (SUCCEEDED(g_adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &mi))) {
        g_vramUsed = (LONGLONG)(mi.CurrentUsage >> 20);
        g_vramBudget = (LONGLONG)(mi.Budget >> 20);
    }
}

// ---- the game's settings table (Nioh 3 v2.02; notes\settings.md section 1) ---------------------------------------------
constexpr uint32_t kRvaDesc = 0x45C8570;   // 60 x 0x30: +0 name*, +8 values**, +0x24 value count
constexpr uint32_t kRvaLive = 0x45BAF30;   // int[60]: enum index per key
constexpr int kKeys = 60;
const char* const kWanted[] = {"DISP_MODE", "VSYNC", "SCR_REZ", "REN_RAT", "REN_FPS", "DYNAMIC_FPS", "PRESET", "SHADOW_QUAL",
                               "AMBIENT_OCCLUSION", "GI", "SSR", "MODEL_QUAL", "MODEL_DRAW", "VOLUMETRIC", "VISUAL_EFFECT",
                               "MOTION_QUALITY", "LANDSCAPE_QUALITY", "MESHLET_QUALITY", "GRASS_DENSITY",
                               "POSTEFFECT_RESOLUTION", "DYNAMIC_RESOLUTION", "RESOLUTION_SCALING", "FRAME_GENERATION",
                               "DLSS_FRAME_GEN_MULI", "CPU_SPEC_CLASS"};

bool InImage(uintptr_t p, uintptr_t lo, uintptr_t hi) { return p >= lo && p + 8 <= hi; }
bool SafeName(const char* s) {  // short printable ASCII inside the image
    for (int i = 0; i < 48; ++i) {
        if (!s[i]) return i > 0;
        if (s[i] < 0x20 || s[i] > 0x7E) return false;
    }
    return false;
}

void DecodeSettings(uintptr_t base, uintptr_t end, Buf& j, Buf& t, int& fpsCap, char* ups, char* fg) {
    j.raw("{");
    int w = 0;
    for (int i = 0; i < kKeys; ++i) {
        const uintptr_t e = base + Grva(kRvaDesc) + (uintptr_t)i * 0x30;
        const uintptr_t namep = *(const uintptr_t*)e;
        if (!InImage(namep, base, end) || !SafeName((const char*)namep)) continue;
        const char* name = (const char*)namep;
        bool want = false;
        for (const char* k : kWanted) want = want || !strcmp(k, name);
        if (!want) continue;
        const int idx = *(const int*)(base + Grva(kRvaLive) + 4u * (unsigned)i);
        const uintptr_t vals = *(const uintptr_t*)(e + 8);
        const int count = *(const int*)(e + 0x24);
        char v[48];
        snprintf(v, sizeof v, "%d", idx);
        if (InImage(vals, base, end) && count > 0 && count < 256 && idx >= 0 && idx < count) {
            const uintptr_t sp = ((const uintptr_t*)vals)[idx];
            if (InImage(sp, base, end) && SafeName((const char*)sp)) Copy(v, sizeof v, (const char*)sp);
        }
        if (w++) j.raw(",");
        j.str(name, 40);
        j.raw(":");
        j.str(v, 40);
        t.f("%s=%s ", name, v);
        if (!strcmp(name, "REN_FPS")) fpsCap = atoi(v);
        if (!strcmp(name, "RESOLUTION_SCALING")) Copy(ups, 16, v);
        if (!strcmp(name, "FRAME_GENERATION")) Copy(fg, 16, v);
    }
    j.raw("}");
}

int DecodeSettingsSeh(uintptr_t base, uintptr_t end, Buf& j, Buf& t, int& fpsCap, char* ups, char* fg) {
    __try {
        DecodeSettings(base, end, j, t, fpsCap, ups, fg);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// #98375 hash-free gate: another exe of the same game version (Steam DRM wrapper stripped, another store's packaging)
// keeps the table at the same place but fails the TimeDateStamp + SizeOfImage match. Check the table itself instead:
// at least 20 of the 25 wanted key names must sit at kRvaDesc with in-range live indexes. Read-only, SEH-guarded.
int CountTableKeys(uintptr_t base, uintptr_t end) {
    int hits = 0;
    for (int i = 0; i < kKeys; ++i) {
        const uintptr_t e = base + Grva(kRvaDesc) + (uintptr_t)i * 0x30;
        if (!InImage(e + 0x28, base, end) || !InImage(base + Grva(kRvaLive) + 4u * (unsigned)i, base, end)) return 0;
        const uintptr_t namep = *(const uintptr_t*)e;
        if (!InImage(namep, base, end) || !SafeName((const char*)namep)) continue;
        bool want = false;
        for (const char* k : kWanted) want = want || !strcmp(k, (const char*)namep);
        const int idx = *(const int*)(base + Grva(kRvaLive) + 4u * (unsigned)i), count = *(const int*)(e + 0x24);
        if (!want || count <= 0 || count >= 256 || idx < 0 || idx >= count) continue;
        // #98560: the value list must be in the image and its entry for this index a real name (idx 0 is a valid setting)
        const uintptr_t vals = *(const uintptr_t*)(e + 8);
        if (!InImage(vals, base, end) || !InImage(vals + 8u * (unsigned)idx, base, end)) continue;
        const uintptr_t sp = ((const uintptr_t*)vals)[idx];
        if (InImage(sp, base, end) && SafeName((const char*)sp)) ++hits;
    }
    return hits;
}
// #98560: can the live index array be trusted on an exe we cannot identify? Every wanted key's index must be in range,
// and an all-zero array only counts when the table's own defaults (+0x20) are all zero too: a zeroed or moved array
// otherwise reads as "every setting at its first value". 1 = verified, 0 = not.
int CheckLiveIndexes(uintptr_t base, uintptr_t end) {
    int found = 0, nonzero = 0, defNonzero = 0;
    for (int i = 0; i < kKeys; ++i) {
        const uintptr_t e = base + Grva(kRvaDesc) + (uintptr_t)i * 0x30;
        if (!InImage(e + 0x28, base, end) || !InImage(base + Grva(kRvaLive) + 4u * (unsigned)i, base, end)) return 0;
        const uintptr_t namep = *(const uintptr_t*)e;
        if (!InImage(namep, base, end) || !SafeName((const char*)namep)) continue;
        bool want = false;
        for (const char* k : kWanted) want = want || !strcmp(k, (const char*)namep);
        if (!want) continue;
        const int idx = *(const int*)(base + Grva(kRvaLive) + 4u * (unsigned)i), count = *(const int*)(e + 0x24);
        const int def = *(const int*)(e + 0x20);
        if (count <= 0 || count >= 256 || idx < 0 || idx >= count) return 0;
        ++found;
        nonzero += idx != 0;
        defNonzero += def > 0 && def < count;
    }
    if (found < 20) return 0;
    return nonzero > 0 || defNonzero == 0;
}
bool LiveIndexesVerified(uintptr_t base, uintptr_t end) {
    __try {
        return CheckLiveIndexes(base, end) == 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool TableLooksRight(uintptr_t base, uintptr_t end) {
    __try {
        return CountTableKeys(base, end) >= 20;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool g_layoutOk = false;  // build without the table's addresses: table verified at the v2.02 place (a miss is re-checked; the table may fill late)

void RefreshGame() {
    if (!g_si.base) return;
    const auto* dos = (const IMAGE_DOS_HEADER*)g_si.base;
    const auto* nt = (const IMAGE_NT_HEADERS*)(g_si.base + dos->e_lfanew);
    const uintptr_t end = g_si.base + nt->OptionalHeader.SizeOfImage;
    if (!g_si.knownBuild) {
        if (!g_layoutOk) g_layoutOk = TableLooksRight(g_si.base, end);
        if (!g_layoutOk) return;
    }
    char j[sizeof g_gameJson], t[sizeof g_gameText];  // stack: the worker and a report thread may both refresh
    Buf bj(j, sizeof j), bt(t, sizeof t);
    int cap = 0;
    char ups[16] = "", fg[16] = "";
    if (!g_si.knownBuild && !LiveIndexesVerified(g_si.base, end)) {  // #98560: names found, values not trustworthy
        bj.raw("{\"status\":\"unverified\"}");
        bt.f("unverified (settings table found on this exe, but its live values could not be confirmed)");
    } else if (!DecodeSettingsSeh(g_si.base, end, bj, bt, cap, ups, fg) || bj.over) {
        return;  // cut JSON is never published
    }
    AcquireSRWLockExclusive(&g_cacheLock);
    Copy(g_gameJson, sizeof g_gameJson, j);
    Copy(g_gameText, sizeof g_gameText, t);
    Copy(g_upscaler, sizeof g_upscaler, ups);
    Copy(g_frameGen, sizeof g_frameGen, fg);
    g_fpsCap = cap;
    ReleaseSRWLockExclusive(&g_cacheLock);
}

// ---- the mod's performance settings ----------------------------------------------------------------------------------
void Trim(wchar_t*& s, wchar_t* e) {
    while (*s == L' ' || *s == L'\t') ++s;
    while (e > s && (e[-1] == L' ' || e[-1] == L'\t')) *--e = 0;
}

// Frame Pacing's and Streaming's settings used to live in Nioh3EngineFix.ini. An ini kept from then still holds them, and nothing reads them there:
// a report must not show those values, with those mods loaded or not. History, so the list does not grow with them.
struct MovedKey { const wchar_t *section, *key; };
constexpr MovedKey kMoved[] = {
    {L"Latency", L"VrrPresent"}, {L"Tuning", L"FileLoadPoll_MaxCpus"}, {L"Tuning", L"FileLoadPoll_SpinUs"},
    {L"Tuning", L"FileLoadPoll_YieldUs"}, {L"Tuning", L"FileLoadPoll_SleepUs"}, {L"Tuning", L"FileLoadPrio_MaxCpus"},
    {L"Tuning", L"FileLoadPrio_Stream"}, {L"Tuning", L"FO_Pct"}, {L"Tuning", L"FO"}, {L"Tuning", L"FO_Test"},
    {L"Tuning", L"FO_PPWait"}, {L"Tuning", L"FO_ReplayDelayUs"}, {L"Tuning", L"RTP_Level"}, {L"GpuOpt", L"FrameOverlap"},
    {L"General", L"AiTimer120"}, {L"General", L"FullRate120"}, {L"General", L"AiStepReal"}, {L"General", L"AiStepTime"},
    {L"General", L"AiApproachReal"}, {L"General", L"AiClock120"}, {L"General", L"GroupTimer120"},
    {L"Patches", L"FileLoadPrio"}, {L"Patches", L"FileLoadPoll"}, {L"Patches", L"PollFix"}, {L"Patches", L"TR"},
    {L"Patches", L"RTP"},
    // Streaming's
    {L"Patches", L"Inflate"}, {L"Patches", L"EP"}, {L"Patches", L"SR"}, {L"Patches", L"RC"}, {L"Patches", L"RCMB"},
    {L"Patches", L"RCKB"}, {L"Patches", L"RCMaxReadKB"}, {L"Patches", L"AQ"}, {L"Patches", L"AQThreads"}, {L"Patches", L"TSY"},
    {L"Patches", L"SH"}, {L"Patches", L"PF"}, {L"Patches", L"PFThreads"}, {L"Patches", L"PFLeadMB"}, {L"Patches", L"PFTraces"},
    {L"Patches", L"PFMatchPct"}, {L"Memory", L"LM"}, {L"Memory", L"LM_Force"}, {L"Memory", L"LM_PeriodMs"},
    {L"Memory", L"LM_MinKB"}, {L"Memory", L"LM_BudgetUs"}, {L"Memory", L"LM_SliceMB"},
};
bool Holds(const wchar_t* ini, const wchar_t* section, const wchar_t* key) {
    wchar_t v[4];
    GetPrivateProfileStringW(section, key, L"\x01", v, 4, ini);
    return v[0] != L'\x01';
}
// Was this line of EngineFix's ini another mod's before the split?
bool MovedAway(const wchar_t* section, const wchar_t* key) {
    for (const MovedKey& m : kMoved)
        if (!_wcsicmp(m.section, section) && !_wcsicmp(m.key, key)) return true;
    return false;
}

// [Tuning] key at its default (tuning_defaults_gen.h, from the settings catalog)? A key without a known default never is.
bool SameValue(const wchar_t* a, const wchar_t* b) {
    if (!_wcsicmp(a, b)) return true;
    wchar_t *ea, *eb;
    const double x = wcstod(a, &ea), y = wcstod(b, &eb);
    return ea != a && eb != b && !*ea && !*eb && x == y;  // 4 = 4.0
}
bool AtDefault(const wchar_t* key, const wchar_t* value) {
    for (const tuningdef::Row& r : tuningdef::kRows)
        if (!_wcsicmp(r.key, key)) return SameValue(r.value, value);
    return false;
}

// One section of the report. Every line is seen twice: first counted, then written, so the last entry can say how many did not fit.
constexpr int kLevelMax = 48;  // site limit: 48 keys per level
struct RmSection {
    Buf &bj, &bt;
    const bool patches, tuning;
    bool write = false;
    int fits = 0;       // reported lines
    int atDefault = 0;  // [Tuning] lines left out
    int room = 0, wk = 0;
    void Entry(const char* key, const char* value) {  // value nullptr = a list entry
        if (wk++) bj.raw(",");
        bj.str(key, 60);
        if (value) { bj.raw(":"); bj.str(value, 90); }
    }
    void StartWriting() {
        write = true;
        const int max = kLevelMax - (tuning ? 1 : 0);  // the note
        room = fits > max ? max - 1 : fits;
    }
    void Finish() {
        char m[90];
        if (tuning) {
            snprintf(m, sizeof m, "only changed values are listed; %d left out as default", atDefault);
            Entry("_note", m);
            bt.f(" (%s)", m);
        }
        if (fits > room) {
            snprintf(m, sizeof m, "%d more not shown", fits - room);
            if (patches) Entry(m, nullptr);
            else Entry("_missing", m);
            bt.f(" (%s)", m);
        }
    }
};

// RefreshMod part: one ini section's key=value lines -> JSON members + text (patches: only the ones turned off; tuning: only the changed ones).
// skip(key) = true: not a setting of this ini's mod.
template <class Skip>
void RmKeys(RmSection& out, const wchar_t* sec, Skip skip) {
    for (const wchar_t* line = sec; *line; line += wcslen(line) + 1) {
        wchar_t buf[512];
        wcsncpy_s(buf, line, _TRUNCATE);
        wchar_t* k = buf;
        Trim(k, k + wcslen(k));
        if (!*k || *k == L';' || *k == L'#') continue;
        wchar_t* eq = wcschr(k, L'=');
        if (!eq) continue;
        *eq = 0;
        wchar_t* v = eq + 1;
        Trim(k, eq);
        if (skip(k)) continue;
        Trim(v, v + wcslen(v));
        if (wchar_t* c = wcschr(v, L';')) { *c = 0; Trim(v, c); }
        if (out.patches && wcscmp(v, L"0")) continue;  // only the patches the player turned off
        if (out.tuning && AtDefault(k, v)) {
            if (!out.write) ++out.atDefault;
            continue;
        }
        if (!out.write) { ++out.fits; continue; }
        if (out.wk >= out.room) continue;
        char ka[64], va[96];
        WideCharToMultiByte(CP_UTF8, 0, k, -1, ka, sizeof ka, nullptr, nullptr);
        WideCharToMultiByte(CP_UTF8, 0, v, -1, va, sizeof va, nullptr, nullptr);
        out.Entry(ka, out.patches ? nullptr : va);
        if (out.patches) out.bt.f(" %s", ka);
        else out.bt.f(" %s=%s", ka, va);
    }
}

void RefreshMod() {
    if (!g_si.iniPath) return;
    char j[sizeof g_modJson], t[sizeof g_modText];  // stack (worker / report thread; never the crash path)
    Buf bj(j, sizeof j), bt(t, sizeof t);
    wchar_t sec[8192];
    const wchar_t* const kSections[] = {L"Perf", L"ExtraPerf", L"VRR", L"Latency", L"Tuning", L"GpuOpt", L"Memory", L"Overlay", L"General", L"Patches"};  // #97775: the real ini has no [Perf]/[ExtraPerf]
    // Mods that keep their settings in their own inis (Frame Pacing, Streaming): same sections, listed after EngineFix's keys (absent = none)
    constexpr int kOthers = 8;
    uint32_t (*other[kOthers])(const wchar_t*, wchar_t*, uint32_t) = {};
    const int others = g_si.otherSettings ? g_si.otherSettings(other, kOthers) : 0;
    std::wstring otherText[kOthers];
    const auto settings = g_si.feed ? g_si.feed().settings : nullptr;
    bj.raw("{");
    int ws = 0;
    for (const wchar_t* name : kSections) {
        const bool patches = !wcscmp(name, L"Patches");
        constexpr DWORD kCap = (DWORD)(sizeof sec / sizeof sec[0]);
        // EngineFix's keys (its feed), then the ones Diagnostics owns, then the other mods'
        const wchar_t* const own = settings ? g_si.iniPath : nullptr;
        bool anyOther = false;
        for (int i = 0; i < others; ++i) {
            const uint32_t got = other[i](name, sec, kCap);
            otherText[i].assign(sec, got ? got + 1 : 0);  // with the second end mark
            anyOther |= got != 0;
        }
        std::wstring ownText;  // FileLinger
        if (own && patches) {
            const DWORD got = GetPrivateProfileSectionW(name, sec, kCap, own);
            ownText.assign(sec, got ? got + 1 : 0);
        }
        const bool haveOwn = !ownText.empty();
        const DWORD n = settings ? settings(name, sec, kCap) : GetPrivateProfileSectionW(name, sec, kCap, g_si.iniPath);
        if (!n && !haveOwn && !anyOther) continue;
        char sn[32];
        WideCharToMultiByte(CP_UTF8, 0, patches ? L"patches_off" : name, -1, sn, sizeof sn, nullptr, nullptr);
        if (ws++) bj.raw(",");
        bj.str(sn, 30);
        bj.raw(patches ? ":[" : ":{");
        bt.f("%s:", sn);
        RmSection out{bj, bt, patches, !wcscmp(name, L"Tuning")};
        const auto all = [](const wchar_t*) { return false; };
        // not EngineFix's: a key that moved, or one that a loaded mod holds in its own ini
        const auto moved = [&](const wchar_t* k) {
            if (MovedAway(name, k) || (haveOwn && Holds(own, name, k))) return true;
            for (int i = 0; i < others; ++i)
                if (dgset::Find(otherText[i].c_str(), k)) return true;
            return false;
        };
        const auto each = [&] {
            if (n) RmKeys(out, sec, moved);
            if (!ownText.empty()) RmKeys(out, ownText.c_str(), all);
            for (int i = 0; i < others; ++i)
                if (!otherText[i].empty()) RmKeys(out, otherText[i].c_str(), all);
        };
        each();
        out.StartWriting();
        each();
        out.Finish();
        if (patches && !out.wk) bt.raw(" (none)");
        bj.raw(patches ? "]" : "}");
        bt.raw("\r\n    ");
    }
    bj.raw("}");
    if (bj.over) Copy(j, sizeof j, "{\"cut\":true}");  // cut JSON is never published
    AcquireSRWLockExclusive(&g_cacheLock);
    Copy(g_modJson, sizeof g_modJson, j);
    Copy(g_modText, sizeof g_modText, t);
    ReleaseSRWLockExclusive(&g_cacheLock);
}

DWORD WINAPI Worker(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    Sleep(20000);  // well after the game made its device; never from the Present hook
    OpenAdapter();
    ReadRam();
    ReadVram();
    ReadDiskKind();
    ReadDiskFree();
    ReadProcMem();
    RefreshGame();
    RefreshMod();
    LONG seen = g_fHead;
    for (int tick = 1;; ++tick) {
        Sleep(5000);
        const LONG now = g_fHead;
        if (now == seen) continue;  // no frames: nothing to refresh
        seen = now;
        ReadRam();
        ReadVram();
        ReadProcMem();
        RefreshGame();
        if (tick % 6 == 0) { RefreshMod(); ReadDiskFree(); }  // the ini changes only from the menu: every 30 s is enough
    }
}

// ---- per-thread CPU over a rolling 30 s (human #97659, TASK #97673) -------------------------------------------------------
// Own low-priority thread, one tick per second: GetThreadTimes on every thread of the game process (handles kept open; the
// thread list and names are refreshed every 5 s from a Toolhelp snapshot). Nothing runs per frame. The ranked top 5 is
// published into static storage under g_thrLock; the crash path only TryAcquires it.
constexpr int kThr = 512;          // thread slots (high-core CPUs can run 350-400+ threads)
constexpr int kHist = 32;          // ticks of history per slot (> the 30 s window)
constexpr int kThrWindow = 30;     // seconds
constexpr int kTop = 5;
struct ThrSlot {
    DWORD tid = 0;
    HANDLE h = nullptr;
    int first = -1;                // tick of the first sample
    bool seen = false;             // still in the latest Toolhelp list
    uint64_t t[kHist] = {};        // kernel + user, 100 ns
    bool ok[kHist] = {};           // this tick's GetThreadTimes succeeded (false = hole, never used for a delta)
    bool presMarked = false;       // the name already carries "present"
    bool described = false;        // base came from GetThreadDescription (else the start module, which never changes)
    char base[48] = "";            // name without the "present" tag
    char name[48] = "";
};
ThrSlot g_thr[kThr];
int64_t g_thrQ[kHist];             // QPC per tick
int g_thrTick = 0;                 // ticks done
using GetDescFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
using NtQitFn = LONG(WINAPI*)(HANDLE, int, PVOID, ULONG, PULONG);
GetDescFn g_getDesc = nullptr;
NtQitFn g_ntQit = nullptr;
DWORD g_thrSelfTid = 0;
// published result (sampler thread writes; reports and the crash path read)
SRWLOCK g_thrLock = SRWLOCK_INIT;
ThreadUse g_thrTop[kTop + 1];  // top 5 + the presenting thread when it is not among them (#97775)
int g_thrTopN = 0, g_thrCount = 0;
double g_thrWinS = 0;
double g_fxThrPct = 0;         // sum of CorePct across all [App]EffectUpdate* worker threads
int g_fxThrCnt = 0;

// #97817: called on every enumerate (5 s). The description is re-read each time (a thread named after it started, or renamed,
// is picked up); the start-module fallback is computed only while there is no description. The "present" tag follows the
// presenting TID: added when this thread becomes it, dropped when another thread does.
void ThreadName(ThrSlot& s) {
    char d8[48] = "";
    if (g_getDesc) {
        PWSTR d = nullptr;
        if (SUCCEEDED(g_getDesc(s.h, &d)) && d) {
            if (d[0]) WideCharToMultiByte(CP_UTF8, 0, d, -1, d8, sizeof d8 - 1, nullptr, nullptr);
            LocalFree(d);
        }
    }
    bool dirty = !s.name[0];
    if (d8[0]) {
        if (!s.described || strcmp(s.base, d8)) Copy(s.base, sizeof s.base, d8), s.described = true, dirty = true;
    } else if (s.described || !s.base[0]) {  // no description (or it was cleared): the module its start address is in
        s.described = false, s.base[0] = 0, dirty = true;
        PVOID start = nullptr;
        if (g_ntQit && g_ntQit(s.h, 9 /*ThreadQuerySetWin32StartAddress*/, &start, sizeof start, nullptr) == 0 && start) {
            HMODULE m = nullptr;
            wchar_t path[MAX_PATH];
            if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   (LPCWSTR)start, &m) && m && GetModuleFileNameW(m, path, MAX_PATH)) {
                const wchar_t* b = wcsrchr(path, L'\\');
                char mod[32] = "";
                WideCharToMultiByte(CP_UTF8, 0, b ? b + 1 : path, -1, mod, sizeof mod - 1, nullptr, nullptr);
                snprintf(s.base, sizeof s.base, "%s+0x%llx", mod, (unsigned long long)((uintptr_t)start - (uintptr_t)m));
            }
        }
    }
    const bool pres = g_presTid && s.tid == g_presTid && s.tid != g_thrSelfTid;
    if (pres != s.presMarked) dirty = true;
    if (!dirty) return;
    s.presMarked = pres;
    char n[48] = "";
    if (s.tid == g_thrSelfTid) Copy(n, sizeof n, "mod perf snapshot");
    else if (pres) snprintf(n, sizeof n, "%s%spresent", s.base, s.base[0] ? " / " : "");
    else Copy(n, sizeof n, s.base);
    if (!n[0]) snprintf(n, sizeof n, "thread %lu", s.tid);
    Copy(s.name, sizeof s.name, n);
}

void ThreadEnumerate() {
    for (ThrSlot& s : g_thr) s.seen = false;
    // #913: own-process walk (ownthreads.h) instead of a system-wide Toolhelp snapshot every 5 s. Same thread set.
    const bool complete = ownthreads::ForEach([](DWORD tid, HANDLE) {
        ThrSlot* hit = nullptr;
        ThrSlot* freeS = nullptr;
        for (ThrSlot& s : g_thr) {
            if (s.h && s.tid == tid) { hit = &s; break; }
            if (!s.h && !freeS) freeS = &s;
        }
        if (!hit && freeS) {
            HANDLE h = OpenThread(THREAD_QUERY_INFORMATION | THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid);
            if (!h) h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid);
            if (h) {
                hit = freeS;
                *hit = ThrSlot{};
                hit->tid = tid, hit->h = h;
            }
        }
        if (hit) {
            hit->seen = true;
            ThreadName(*hit);  // cached per TID (#97734); refreshes only a changed description or "present" tag (#97817)
        }
    });
    if (!complete) return;  // partial list: keep every slot rather than close live threads
    for (ThrSlot& s : g_thr)
        if (s.h && !s.seen) { CloseHandle(s.h); s = ThrSlot{}; }  // gone
}

// ---- every freeze (human #98443/#98445, TASK #98471) -------------------------------------------------------------------
// The presenting thread adds one record per HITCH (NoteHitch, one short exclusive lock). Totals per cause cover the whole
// session (never dropped); the newest kHitchKeep keep their details. The sampler thread fills in the busiest threads over each
// gap on its first tick after the gap ended (per-thread CPU between the newest tick at or before the gap start and now).
constexpr int kHitchKeep = 64;
struct HitchRec {
    HitchIn in;
    int cause = kHStall;
    long seq = 0;          // 1-based freeze number; 0 = empty slot
    bool thrDone = false;
    char thr[100] = "";    // "name 95%; name 80%; name 40%" ("-" = before the sampler's history)
};
struct HitchTot { long n = 0; double ms = 0, max = 0; };
SRWLOCK g_hLock = SRWLOCK_INIT;
HitchRec g_hr[kHitchKeep];
long g_hSeq = 0;
HitchTot g_hAll, g_hCause[kHCauses];
long g_hOver[3] = {};      // over 200 ms, 500 ms, 1 s
volatile LONG g_hThreshMs = 0;  // 0 = HitchLog off (never told)

void HitchFillThreads(int tick, int64_t qpc) {
    struct Pend { long seq; int64_t start; } pend[kHitchKeep];
    int np = 0;
    AcquireSRWLockShared(&g_hLock);
    for (const HitchRec& r : g_hr)
        if (r.seq && !r.thrDone && r.in.qpcEnd <= qpc) pend[np++] = {r.seq, r.in.qpcStart};
    ReleaseSRWLockShared(&g_hLock);
    static ThreadUse use[kThr];  // sampler thread only
    for (int i = 0; i < np; ++i) {
        int a = -1;
        for (int k = tick - 1; k >= 0 && k > tick - kHist; --k)
            if (g_thrQ[k % kHist] <= pend[i].start) { a = k; break; }
        char out[100] = "-";
        if (a >= 0) {
            const double wall = (double)(qpc - g_thrQ[a % kHist]) / (double)g_freq;
            int n = 0;
            for (const ThrSlot& sl : g_thr) {
                if (!sl.h || sl.first < 0 || sl.first > a || !sl.ok[tick % kHist] || !sl.ok[a % kHist]) continue;
                const uint64_t t0 = sl.t[a % kHist], t1 = sl.t[tick % kHist];
                if (t1 < t0) continue;
                ThreadUse& x = use[n++];
                x.tid = sl.tid;
                x.pct = CorePct(t1 - t0, wall);
                Copy(x.name, sizeof x.name, sl.name);
            }
            ThreadUse top[3];
            const int tn = RankThreads(use, n, top, 3);
            Buf b(out, sizeof out);
            for (int k = 0; k < tn; ++k) b.f("%s%.26s %.0f%%", k ? "; " : "", top[k].name, top[k].pct);
            if (!tn) Copy(out, sizeof out, "-");
        }
        AcquireSRWLockExclusive(&g_hLock);
        HitchRec& r = g_hr[(pend[i].seq - 1) % kHitchKeep];
        if (r.seq == pend[i].seq) Copy(r.thr, sizeof r.thr, out), r.thrDone = true;
        ReleaseSRWLockExclusive(&g_hLock);
    }
}

struct HitchView {
    long seq = 0;
    HitchTot all, cause[kHCauses];
    long over[3] = {};
    HitchRec r[kHitchKeep];  // newest first
    int n = 0;
};
bool ReadHitches(HitchView& v, bool crashPath) {
    if (crashPath) {
        if (!TryAcquireSRWLockShared(&g_hLock)) return false;
    } else {
        AcquireSRWLockShared(&g_hLock);
    }
    v.seq = g_hSeq, v.all = g_hAll;
    for (int c = 0; c < kHCauses; ++c) v.cause[c] = g_hCause[c];
    for (int k = 0; k < 3; ++k) v.over[k] = g_hOver[k];
    v.n = 0;
    for (long q = g_hSeq; q > 0 && q > g_hSeq - kHitchKeep; --q) v.r[v.n++] = g_hr[(q - 1) % kHitchKeep];
    ReleaseSRWLockShared(&g_hLock);
    return true;
}

void ThreadTick(int64_t qpc) {
    const int tick = g_thrTick;
    if (tick % 5 == 0) ThreadEnumerate();
    g_thrQ[tick % kHist] = qpc;
    static ThreadUse use[kThr];  // only the sampler thread (or the test) runs this
    int n = 0, live = 0;
    double winS = 0;
    for (ThrSlot& s : g_thr) {
        if (!s.h) continue;
        FILETIME c, e, k, u;
        if (!GetThreadTimes(s.h, &c, &e, &k, &u)) {  // #97734: invalid sample, skipped (no stale ring value enters a delta)
            s.ok[tick % kHist] = false;
            continue;
        }
        ++live;
        s.t[tick % kHist] = Ft(k) + Ft(u);
        s.ok[tick % kHist] = true;
        if (s.first < 0) s.first = tick;
        int old = 0;
        uint64_t d = 0;
        if (!WindowDelta(s.t, s.ok, kHist, tick, s.first, kThrWindow, old, d)) continue;
        const double wall = (double)(qpc - g_thrQ[old % kHist]) / (double)g_freq;
        ThreadUse& x = use[n++];
        x.tid = s.tid;
        x.pct = CorePct(d, wall);
        Copy(x.name, sizeof x.name, s.name);
        if (wall > winS) winS = wall;
    }
    ThreadUse top[kTop + 1];
    int tn = RankThreads(use, n, top, kTop);
    double fxPct = 0;
    int fxCnt = 0;
    for (int i = 0; i < n; ++i) {
        if (strncmp(use[i].name, "[App]EffectUpdate", 17) == 0) {
            fxPct += use[i].pct;
            ++fxCnt;
        }
    }
    if (g_presTid) {  // #97775: the presenting thread is always listed (tag "present"), as a 6th entry when it is outside the top 5
        bool in = false;
        for (int i = 0; i < tn; ++i) in = in || top[i].tid == g_presTid;
        if (!in)
            for (int i = 0; i < n; ++i)
                if (use[i].tid == g_presTid) { top[tn++] = use[i]; break; }
    }
    AcquireSRWLockExclusive(&g_thrLock);
    for (int i = 0; i < tn; ++i) g_thrTop[i] = top[i];
    g_thrTopN = tn, g_thrCount = live, g_thrWinS = winS;
    g_fxThrPct = fxPct, g_fxThrCnt = fxCnt;
    ReleaseSRWLockExclusive(&g_thrLock);
    HitchFillThreads(tick, qpc);  // #98471
    g_thrTick = tick + 1;
}

void ThreadInit() {
    HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    g_getDesc = kb ? reinterpret_cast<GetDescFn>(GetProcAddress(kb, "GetThreadDescription")) : nullptr;
    if (!g_getDesc && k32) g_getDesc = reinterpret_cast<GetDescFn>(GetProcAddress(k32, "GetThreadDescription"));
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    g_ntQit = nt ? reinterpret_cast<NtQitFn>(GetProcAddress(nt, "NtQueryInformationThread")) : nullptr;
}

DWORD WINAPI ThreadWorker(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    g_thrSelfTid = GetCurrentThreadId();
    using SetDescFn = HRESULT(WINAPI*)(HANDLE, PCWSTR);
    if (auto sd = reinterpret_cast<SetDescFn>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription")))
        sd(GetCurrentThread(), L"Nioh3EF perfsnap threads");
    Sleep(20000);  // same start delay as the hardware worker
    for (;;) {
        LARGE_INTEGER q;
        QueryPerformanceCounter(&q);
        ThreadTick(q.QuadPart);
        Sleep(1000);
    }
}

struct ThreadView {
    ThreadUse top[kTop + 1];
    int n = 0, count = 0;
    double winS = 0;
    double fxPct = 0;
    int fxCnt = 0;
};
ThreadView g_frzThr;  // the busiest threads when the menu opened (written with the ring copies, under g_busy)
bool ReadThreads(ThreadView& v, bool crashPath) {
    if (crashPath) {
        if (!TryAcquireSRWLockShared(&g_thrLock)) return false;
    } else {
        AcquireSRWLockShared(&g_thrLock);
    }
    for (int i = 0; i < g_thrTopN; ++i) v.top[i] = g_thrTop[i];
    v.n = g_thrTopN, v.count = g_thrCount, v.winS = g_thrWinS;
    v.fxPct = g_fxThrPct, v.fxCnt = g_fxThrCnt;
    ReleaseSRWLockShared(&g_thrLock);
    return v.n > 0;
}

// ---- snapshot --------------------------------------------------------------------------------------------------------
struct Snap {
    FrameStats f;
    WindowCost w;
    bool haveWindow = false;
    int bound = kUnknown;
    char why[200] = "";
    double ageS = -1;  // seconds since the newest frame
    int fpsCap = 0;
    char gpuPasses[256] = "";
    bool frozen = false;  // #98365: the window ends where the mod menu opened
    double menuS = 0;     // seconds the menu has been open
    ThreadView tv;
    bool haveThr = false;
    int drawsN = 0;              // #169553: samples with a draw count in the window
    double drawsAvg = 0;
    uint32_t drawsMax = 0;
    vfxstats::WindowSummary vfx;
    char mainTop[320] = "";      // #169553: [App]Game top 5 (sp::MainTopText)
};

void Build(Snap& s, bool crashPath) {
    // frames, chronological. Static copies (32 KB; the crash writer's stack is 256 KB) behind a busy flag: a report and a
    // crash at the same moment wait up to 200 ms, then the later one goes without the frame summary.
    static float ms[kFrames], scratch[kFrames];
    static Sample smp[kSamples];
    const bool got = TakeBusy();
    // a player report (not a crash) taken while the menu is open describes the 10 s before it opened (#98365)
    s.frozen = got && !crashPath && g_frz && (!g_si.menuOpen || g_si.menuOpen());
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    LONG sh = 0;
    if (got) {
        const float* src = s.frozen ? g_frzMs : g_ms;
        const LONG head = s.frozen ? g_frzHead : g_fHead;
        const int n = head < kFrames ? (int)head : kFrames;
        for (int i = 0; i < n; ++i) ms[i] = src[(head - n + i) % kFrames];
        s.f = Summarize(ms, n, kWindowMs, scratch);
        sh = s.frozen ? g_frzSHead : g_sHead;
        memcpy(smp, s.frozen ? g_frzS : g_s, sizeof smp);
        if (s.frozen) {
            s.tv = g_frzThr, s.haveThr = g_frzThr.n > 0;
            s.menuS = (double)(q.QuadPart - g_frzQpc) / (double)g_freq;
        }
    }
    if (s.frozen) s.ageS = 0;
    else if (g_lastQpc) s.ageS = (double)(q.QuadPart - g_lastQpc) / (double)g_freq;
    if (!s.frozen) s.haveThr = ReadThreads(s.tv, crashPath);
    // counter window: newest sample vs the oldest one within 10 s
    if (sh >= 2) {
        const Sample b = smp[(sh - 1) % kSamples];
        Sample a = smp[(sh - 2) % kSamples];
        const int back = sh < kSamples ? (int)sh : kSamples - 1;
        for (int k = 2; k <= back; ++k) {
            const Sample& c = smp[(sh - k) % kSamples];
            if ((double)(b.qpc - c.qpc) / (double)g_freq > kWindowMs / 1000.0 + 0.01) break;
            a = c;
        }
        const double spanS = (double)(b.qpc - a.qpc) / (double)g_freq;
        const double fr = (double)(b.frames - a.frames);
        if (spanS > 0 && fr > 0) {
            const double tk = 1000.0 / (double)g_freq / fr;  // QPC ticks -> ms per frame
            s.w.spanS = spanS;
            s.w.frames = fr;
            s.w.gameThreadMs = a.tid == b.tid ? (double)(b.thr - a.thr) / 1e4 / fr : -1;
            s.w.procCores = (double)(b.proc - a.proc) / 1e7 / spanS;
            s.w.gpuBusy = gpubusy::Share(a.card, b.card, 50);
            s.w.gpuFenceMs = (double)(b.gf - a.gf) * tk;
            s.w.presentWaitMs = (double)(b.w6 - a.w6) * tk;
            s.w.dsRetryMs = (double)(b.ds - a.ds) * tk;
            s.w.limiterPerFrame = (double)(b.l1 - a.l1) / fr;
            s.w.bk = a.bk && b.bk;
            for (int i = 0; i < 4; ++i) s.w.bkMs[i] = s.w.bk ? (b.bkMs[i] - a.bkMs[i]) / fr : 0;
            s.haveWindow = true;
        }
        for (int k = 1; k <= back + 1 && k <= (int)sh; ++k) {  // #169553: draws per frame over the same window (one per 250 ms sample)
            const Sample& c = smp[(sh - k) % kSamples];
            if (c.qpc < a.qpc) break;
            if (!c.draws) continue;
            ++s.drawsN;
            s.drawsAvg += c.draws;
            if (c.draws > s.drawsMax) s.drawsMax = c.draws;
        }
        if (s.drawsN) s.drawsAvg /= s.drawsN;
        // VFX window summary + slow-vs-normal frame correlation (chronological 250 ms intervals)
        vfxstats::IntervalPoint vpts[kSamples];
        int vn = 0;
        const int count = sh < kSamples ? (int)sh : kSamples;
        for (int idx = 1; idx < count && vn < kSamples; ++idx) {
            const Sample& p0 = smp[(sh - count + idx - 1) % kSamples];
            const Sample& p1 = smp[(sh - count + idx) % kSamples];
            if (p1.qpc <= a.qpc || !p1.vfxOk) continue;
            const double dMs = (double)(p1.qpc - p0.qpc) * 1000.0 / (double)g_freq;
            const LONG dFr = p1.frames - p0.frames;
            if (dMs <= 0.0 || dFr <= 0) continue;
            vfxstats::IntervalPoint& vp = vpts[vn++];
            vp.avgMs = dMs / (double)dFr;
            vp.live = p1.vfxLive;
            vp.disp = p1.vfxDisp;
            vp.nodisp = p1.vfxNodisp;
            vp.gpuGrp = p1.vfxGpuGrp;
            vp.gpuPart = p1.vfxGpuPart;
            if (p0.vfxOk && p1.vfxEmitCalls >= p0.vfxEmitCalls)
                vp.emitPerFrame = (double)(p1.vfxEmitCalls - p0.vfxEmitCalls) / (double)dFr;
        }
        if (vn > 0) s.vfx = vfxstats::SummarizeWindow(vpts, vn, s.f.avgMs);
    }
    if (g_si.mainTop) g_si.mainTop(s.mainTop, sizeof s.mainTop);
    if (got) FreeBusy();  // the static frame / sample copies are free again
    s.fpsCap = g_fpsCap;
    s.bound = Classify(s.f, s.w, s.fpsCap, s.why, sizeof s.why, s.haveThr ? s.tv.top[0].name : nullptr, s.haveThr ? s.tv.top[0].pct : -1);
    if (!crashPath && g_si.gpuPasses) g_si.gpuPasses(s.gpuPasses, sizeof s.gpuPasses);
}

struct Part { const char* name; double ms; };
int Parts(const Snap& s, Part* p) {
    int n = 0;
    if (!s.haveWindow) return 0;
    if (s.w.gameThreadMs >= 0) p[n++] = {"present thread CPU", s.w.gameThreadMs};
    p[n++] = {"GPU fence wait (GF)", s.w.gpuFenceMs};
    p[n++] = {"present wait (W6)", s.w.presentWaitMs};
    p[n++] = {"DS retry sleep", s.w.dsRetryMs};
    if (s.w.bk) {
        p[n++] = {"engine ECL ring full", s.w.bkMs[0]};
        p[n++] = {"engine submit idle spin", s.w.bkMs[1]};
        p[n++] = {"engine list recycle fence wait", s.w.bkMs[2]};
        p[n++] = {"engine cache upload (tok 0x95)", s.w.bkMs[3]};
    }
    int k = 0;  // drop parts under 0.01 ms (noise; keeps the list short)
    for (int i = 0; i < n; ++i)
        if (p[i].ms >= 0.01) p[k++] = p[i];
    n = k;
    for (int i = 1; i < n; ++i)  // descending by ms
        for (int j = i; j > 0 && p[j].ms > p[j - 1].ms; --j) { const Part t = p[j]; p[j] = p[j - 1]; p[j - 1] = t; }
    return n;
}

// settings strings: the crash path must not wait on the cache lock (the writer may be the crashed thread)
template <typename F>
void WithCache(bool crashPath, F fn) {
    if (crashPath) {
        if (TryAcquireSRWLockShared(&g_cacheLock)) { fn(true); ReleaseSRWLockShared(&g_cacheLock); }
        else fn(false);
        return;
    }
    AcquireSRWLockShared(&g_cacheLock);
    fn(true);
    ReleaseSRWLockShared(&g_cacheLock);
}

void FreshIfAllowed(bool crashPath) {
    if (crashPath) return;
    ReadRam();
    ReadVram();
    RefreshGame();
    RefreshMod();
}

// #98471: Python's json.dumps size of the whole perf block must stay under the site's 8192 (site/api/crash.py PERF_MAX; the report
// API checks the same); json.dumps adds a space after each ',' and ':'. The summary and per-cause totals always fit; the newest
// detailed freezes go in, newest first, while they fit (short keys: n freeze number, t seconds since start, ms gap, c cause,
// gt game-thread CPU % of the gap, cores process cores, rd MB read, ops reads, pf page faults, gf / w6 GPU / present wait ms,
// pso pipeline creates, ld loader active/pending, infl inflates, ram RAM %, thr busiest threads). The report's snapshot text
// carries all kept freezes in full (HitchText).
constexpr size_t kSiteBudget = 7900;

void LdText(const HitchIn& h, char* o, size_t n) {
    if (h.ldAct < 0 && h.ldPend < 0) snprintf(o, n, "-");
    else snprintf(o, n, "%d/%d", h.ldAct, h.ldPend);
}

// hitch_summary (totals + over_* counts) and hitch_causes (per cause [n, total ms, max ms]).
void HitchTotalsJson(Buf& j, const HitchView& v, int th) {
    j.f(",\"hitch_summary\":{\"threshold_ms\":%d,\"count\":%ld,\"total_ms\":%.0f,\"max_ms\":%.1f,\"over_200ms\":%ld,\"over_500ms\":%ld,"
        "\"over_1s\":%ld,\"kept\":%d}",
        th, v.all.n, v.all.ms, v.all.max, v.over[0], v.over[1], v.over[2], v.n);
    j.raw(",\"hitch_causes\":{");
    int w = 0;
    for (int c = 0; c < kHCauses; ++c)
        if (v.cause[c].n) j.f("%s\"%s\":[%ld,%.0f,%.1f]", w++ ? "," : "", HitchCauseName(c), v.cause[c].n, v.cause[c].ms, v.cause[c].max);
    j.raw("}");
}

// One kept freeze as a JSON object into o. false = it did not fit in o.
bool HitchRecJson(const HitchRec& r, Buf& o) {
    const HitchIn& h = r.in;
    char ld[24];
    LdText(h, ld, sizeof ld);
    o.f("{\"n\":%ld,\"t\":%.1f,\"ms\":%.1f,\"c\":\"%s\",\"gt\":%.0f,\"cores\":%.2f,\"rd\":%.1f,\"ops\":%llu,"
        "\"pf\":%llu,\"gf\":%.1f,\"w6\":%.1f,\"pso\":%d,\"ld\":\"%s\",\"infl\":%d,\"ram\":%d,\"thr\":",
        r.seq, h.tS, h.gapMs, HitchCauseName(r.cause), h.gapMs > 0 ? h.gtCpuMs * 100.0 / h.gapMs : 0.0, h.procCores, h.rdMb,
        (unsigned long long)h.rdOps, (unsigned long long)h.pf, h.gfMs, h.w6Ms, h.pso, ld, h.infl, h.ramLoad);
    o.str(r.thrDone ? r.thr : "pending", 80);
    o.raw("}");
    return !o.over;
}

// The kept freezes, newest first as ReadHitches ordered them, while the dumped size stays inside kSiteBudget.
// Returns how many went in.
int HitchListJson(Buf& j, const HitchView& v, size_t used) {
    j.raw(",\"hitches\":[");
    used += 13;
    int put = 0;
    for (int i = 0; i < v.n; ++i) {
        char one[520];
        Buf o(one, sizeof one);
        if (!HitchRecJson(v.r[i], o)) continue;
        const size_t add = DumpsSize(one, o.n) + 2;
        if (used + add + 40 > kSiteBudget) break;
        if (put) j.raw(",");
        j.raw(one);
        used += add;
        ++put;
    }
    return put;
}

void HitchJson(Buf& j, bool crashPath) {
    const int th = (int)g_hThreshMs;
    if (!th) { j.raw(",\"hitch_log\":\"off\""); return; }
    static HitchView vs;  // 17 KB: off the crash writer's stack; guarded like the frame copy
    const bool got = TakeBusy();
    if (!got) { j.raw(",\"hitch_log\":\"busy\""); return; }
    HitchView& v = vs;
    if (!ReadHitches(v, crashPath)) { FreeBusy(); j.raw(",\"hitch_log\":\"busy\""); return; }
    const size_t mark = j.n;
    HitchTotalsJson(j, v, th);
    const size_t used = DumpsSize(j.b, j.n);
    if (j.over || used + 40 > kSiteBudget) {  // no room even for the totals: say so, never a cut block
        j.n = mark, j.b[mark] = 0, j.over = false;
        j.raw(",\"hitch_log\":\"no room\"");
        FreeBusy();
        return;
    }
    const int put = HitchListJson(j, v, used);
    j.f("],\"hitches_in_report\":%d", put);
    FreeBusy();
}

void HitchText(Buf& t, bool crashPath) {
    const int th = (int)g_hThreshMs;
    if (!th) { t.raw("  freezes: not recorded ([Debug] HitchLog = 0)\r\n"); return; }
    static HitchView vs;  // see HitchJson
    const bool got = TakeBusy();
    if (!got || !ReadHitches(vs, crashPath)) {
        if (got) FreeBusy();
        t.raw("  freezes: (busy)\r\n");
        return;
    }
    const HitchView& v = vs;
    t.f("  freezes this session (frame gap over %d ms): %ld, %.1f s in total, longest %.0f ms; over 200 ms %ld, over 500 ms %ld, "
        "over 1 s %ld\r\n", th, v.all.n, v.all.ms / 1000.0, v.all.max, v.over[0], v.over[1], v.over[2]);
    if (v.all.n) {
        t.raw("  freeze causes:");
        for (int c = 0; c < kHCauses; ++c)
            if (v.cause[c].n)
                t.f(" %s %ld (%.1f s, longest %.0f ms);", HitchCauseName(c), v.cause[c].n, v.cause[c].ms / 1000.0, v.cause[c].max);
        t.f("\r\n  newest %d freezes (newest first):\r\n", crashPath ? (v.n < 10 ? v.n : 10) : v.n);
    }
    for (int i = 0; i < v.n && (!crashPath || i < 10); ++i) {  // a player report: all kept; a crash: the newest 10
        const HitchRec& r = v.r[i];
        const HitchIn& h = r.in;
        char ld[24];
        LdText(h, ld, sizeof ld);
        t.f("    #%ld t %.1f s %.0f ms %s: present thread CPU %.0f%%, process %.2f cores, read %.1f MB %llu ops, page faults %llu, "
            "GPU wait %.1f ms, present wait %.1f ms, pso %d, loader %s inflating %d, RAM %d%%; threads %s\r\n",
            r.seq, h.tS, h.gapMs, HitchCauseName(r.cause), h.gapMs > 0 ? h.gtCpuMs * 100.0 / h.gapMs : 0.0, h.procCores, h.rdMb,
            (unsigned long long)h.rdOps, (unsigned long long)h.pf, h.gfMs, h.w6Ms, h.pso, ld, h.infl, h.ramLoad,
            r.thrDone ? r.thr : "pending");
    }
    FreeBusy();
}

}  // namespace

void NoteHitch(const HitchIn& h) {
    const int c = ClassifyHitch(h, g_cores);
    AcquireSRWLockExclusive(&g_hLock);
    const long seq = ++g_hSeq;
    HitchRec& r = g_hr[(seq - 1) % kHitchKeep];
    r.in = h, r.cause = c, r.seq = seq, r.thrDone = false, r.thr[0] = 0;
    HitchTot* const tots[2] = {&g_hAll, &g_hCause[c]};
    for (HitchTot* t : tots) {
        ++t->n;
        t->ms += h.gapMs;
        if (h.gapMs > t->max) t->max = h.gapMs;
    }
    if (h.gapMs > 200) ++g_hOver[0];
    if (h.gapMs > 500) ++g_hOver[1];
    if (h.gapMs > 1000) ++g_hOver[2];
    ReleaseSRWLockExclusive(&g_hLock);
}

void SetHitchThresholdMs(int ms) { InterlockedExchange(&g_hThreshMs, ms > 0 ? ms : 0); }

void Start(const StartInfo& info) {
    KeepInfo(info);
    // #anybuild: the settings table is decoded directly on the known build and on any other DLC2 build whose perfsnap.cpp
    // addresses are all found by pattern; otherwise the #98560 check of the table at its v2.02 place stays in charge
    uint32_t miss = 0;
    int nMiss = 0;
    g_si.knownBuild = gamerva::SitesOk(info.knownBuild, "perfsnap.cpp", &miss, &nMiss);
    if (!info.knownBuild && g_si.log) {
        if (g_si.knownBuild) g_si.log("PERFSNAP: other game build - settings table found by pattern");
        else g_si.log("PERFSNAP: settings table not read directly on this game build - %s", gamerva::SitesWhy(info.knownBuild, miss, nMiss));
    }
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g_freq = f.QuadPart > 0 ? f.QuadPart : 1;
    ReadCpu();
    gpubusy::Watch(25);
    if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h);
    ThreadInit();
    if (HANDLE h = CreateThread(nullptr, 0, ThreadWorker, nullptr, 0, nullptr)) CloseHandle(h);
    if (g_si.log) g_si.log(N3L_LEVEL("info") "PERFSNAP: armed (last 10 s fps / 1%% low / CPU-GPU bound in every report and crash record)");
}

bool LastFrame(float& ms, int& ageMs) {
    const int64_t last = g_lastQpc;
    const LONG head = g_fHead;
    if (!last || head <= 0 || g_freq <= 1) return false;
    ms = g_ms[(head - 1) % kFrames];
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    const double age = (double)(q.QuadPart - last) * 1000.0 / (double)g_freq;
    ageMs = age < 0 ? 0 : age > 2e9 ? 2000000000 : (int)age;
    return true;
}

void FramesResume() { g_lastQpc = 0; }

void OnGameQueue(void* queue) { gpubusy::OnPresent(queue); }

void OnGamePresent(int64_t now) {
    const DWORD tid = GetCurrentThreadId();
    const int64_t prev = g_lastQpc;
    if (prev && tid == g_presTid) {
        const LONG h = g_fHead;
        g_ms[h % kFrames] = (float)((double)(now - prev) * 1000.0 / (double)g_freq);
        InterlockedExchange(&g_fHead, h + 1);
    }
    g_presTid = tid;
    g_lastQpc = now;
    if (g_si.menuOpen) {  // #98365: copy the rings once when the mod menu opens (the report box lives in it)
        const bool mo = g_si.menuOpen();
        if (!mo && g_menuWas) {
            InterlockedExchange(&g_frz, 0);
            g_menuWas = false;
        } else if (mo && !g_menuWas && InterlockedCompareExchange(&g_busy, 1, 0) == 0) {  // busy: a report is reading; next frame
            memcpy(g_frzMs, g_ms, sizeof g_ms);
            g_frzHead = g_fHead;
            memcpy(g_frzS, g_s, sizeof g_s);
            g_frzSHead = g_sHead;
            g_frzQpc = now;
            g_frzThr = ThreadView{};
            if (TryAcquireSRWLockShared(&g_thrLock)) {
                for (int i = 0; i < g_thrTopN; ++i) g_frzThr.top[i] = g_thrTop[i];
                g_frzThr.n = g_thrTopN, g_frzThr.count = g_thrCount, g_frzThr.winS = g_thrWinS;
                g_frzThr.fxPct = g_fxThrPct, g_frzThr.fxCnt = g_fxThrCnt;
                ReleaseSRWLockShared(&g_thrLock);
            }
            InterlockedExchange(&g_frz, 1);
            FreeBusy();
            g_menuWas = true;
        }
    }
    if (now < g_nextSample) return;
    g_nextSample = now + g_freq / 4;
    const LONG sh = g_sHead;
    Sample& s = g_s[sh % kSamples];
    s.qpc = now;
    s.frames = g_fHead;
    s.tid = tid;
    FILETIME c, e, k, u;
    s.thr = GetThreadTimes(GetCurrentThread(), &c, &e, &k, &u) ? Ft(k) + Ft(u) : 0;
    s.proc = GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u) ? Ft(k) + Ft(u) : 0;
    const N3PbCounters n = g_si.feed ? g_si.feed().counters : N3PbCounters{};
    s.w6 = Rd(n.w6_ticks);
    s.gf = Rd(n.gf_ticks);
    s.ds = Rd(n.ds_ticks);
    s.l1 = Rd(n.l1);
    s.card = gpubusy::Now();
    s.bk = g_si.backendWaitsMs && g_si.backendWaitsMs(s.bkMs);
    uint32_t d = 0;
    s.draws = g_si.lastFrameDraws && g_si.lastFrameDraws(d) ? d : 0;
    s.vfxOk = g_si.vfxSample ? g_si.vfxSample(s.vfxLive, s.vfxDisp, s.vfxNodisp, s.vfxGpuGrp, s.vfxGpuPart,
                                              s.vfxEmitCalls, s.vfxEmitPart)
                             : false;
    InterlockedExchange(&g_sHead, sh + 1);
}

void NoteBackBuffer(unsigned w, unsigned h) {
    if ((unsigned)g_bbW != w) InterlockedExchange(&g_bbW, (LONG)w);
    if ((unsigned)g_bbH != h) InterlockedExchange(&g_bbH, (LONG)h);
}

size_t Json(char* out, size_t cap, bool crashPath) {
    Buf j(out, cap);
    if (!cap) return 0;
    FreshIfAllowed(crashPath);
    Snap s;
    Build(s, crashPath);
    j.f("{\"window_s\":%.1f,\"frames\":%d,\"avg_fps\":%.1f,\"low1_fps\":%.1f,\"avg_ms\":%.2f,\"p99_ms\":%.2f,\"max_ms\":%.2f",
        s.f.spanMs / 1000.0, s.f.frames, s.f.avgFps, s.f.low1Fps, s.f.avgMs, s.f.p99Ms, s.f.maxMs);
    j.f(",\"last_frame_age_s\":%.1f,\"bound\":\"%s\",\"bound_why\":", s.ageS, BoundName(s.bound));
    j.str(s.why, 190);
    if (s.frozen) j.f(",\"window\":\"before_menu_open\",\"menu_open_s\":%.1f", s.menuS);  // #98365 (after bound_why's value, #98578)
    if (s.haveWindow)
        j.f(",\"game_thread_ms\":%.2f,\"process_cores\":%.2f,\"gpu_fence_wait_ms\":%.2f,\"present_wait_ms\":%.2f,\"limiter_per_frame\":%.2f",
            s.w.gameThreadMs, s.w.procCores, s.w.gpuFenceMs, s.w.presentWaitMs, s.w.limiterPerFrame);
    if (s.haveWindow && s.w.gpuBusy >= 0) j.f(",\"gpu_busy_pct\":%.0f", s.w.gpuBusy * 100);
    j.raw(",\"cpu\":");
    j.str(g_cpu, 63);
    j.f(",\"cpu_threads\":%d,\"gpu\":", g_cores);
    j.str(g_gpu, 127);
    j.raw(",\"gpu_ids\":");
    j.str(g_ids, 31);
    j.raw(",\"driver\":");
    j.str(g_driver, 39);
    j.f(",\"ram_mb\":{\"total\":%lld,\"used\":%lld},\"vram_mb\":{\"total\":%lld,\"used\":%lld,\"budget\":%lld}", g_ramTotal, g_ramUsed,
        g_vramTotal, g_vramUsed, g_vramBudget);
    j.f(",\"game_mem_mb\":{\"private\":%lld,\"working_set\":%lld,\"peak_working_set\":%lld,\"pagefile\":%lld},"
        "\"commit_mb\":{\"used\":%lld,\"limit\":%lld}", g_gPriv, g_gWs, g_gPeakWs, g_gPage, g_commit, g_commitLimit);
    j.f(",\"disk\":{\"drive\":\"%c:\",\"type\":\"%s\",\"free_mb\":%lld,\"total_mb\":%lld,\"game_read_total_mb\":%lld",
        g_dRoot[0] ? g_dRoot[0] : '?', DiskKindName(g_dKind), g_dFree, g_dTotal, g_readTotalMb);
    if (g_ioHave) j.f(",\"game_read_kb_s\":%ld,\"hard_faults_s\":%ld,\"page_faults_s\":%ld", g_readKBs, g_hardPfs, g_pfs);
    j.raw("}");
    j.f(",\"backbuffer\":\"%ldx%ld\",\"fps_cap\":%d", g_bbW, g_bbH, s.fpsCap);
    WithCache(crashPath, [&](bool ok) {
        j.raw(",\"upscaler\":");
        j.str(ok ? g_upscaler : "", 15);
        j.raw(",\"frame_gen\":");
        j.str(ok ? g_frameGen : "", 15);
        j.raw(",\"game_settings\":");
        j.raw(ok ? g_gameJson : "{}");
        if (ok && strcmp(g_modJson, "{}")) {  // #97775: an empty object says nothing: the key is left out
            j.raw(",\"mod_settings\":");
            j.raw(g_modJson);
        }
    });
    j.raw(",\"parts\":[");
    Part p[8];
    const int np = Parts(s, p);
    for (int i = 0; i < np; ++i) {
        if (i) j.raw(",");
        j.raw("{\"name\":");
        j.str(p[i].name, 60);
        j.f(",\"ms\":%.2f}", p[i].ms);
    }
    j.raw("]");
    const ThreadView& tv = s.tv;
    if (s.haveThr) {  // #97673: busiest game threads over the last 30 s, % of one core (#98365: at menu open)
        j.f(",\"threads_window_s\":%.1f,\"thread_count\":%d,\"busiest_thread\":{\"name\":", tv.winS, tv.count);
        j.str(tv.top[0].name, 47);
        j.f(",\"tid\":%u,\"core_pct\":%.1f},\"threads\":[", tv.top[0].tid, tv.top[0].pct);
        for (int i = 0; i < tv.n; ++i) {
            if (i) j.raw(",");
            j.raw("{\"name\":");
            j.str(tv.top[i].name, 47);
            j.f(",\"tid\":%u,\"core_pct\":%.1f}", tv.top[i].tid, tv.top[i].pct);
        }
        j.raw("]");
    }
    if (s.gpuPasses[0]) { j.raw(",\"gpu_passes\":"); j.str(s.gpuPasses, 250); }
    if (s.drawsN) j.f(",\"draws_per_frame\":{\"avg\":%.0f,\"max\":%u,\"samples\":%d}", s.drawsAvg, s.drawsMax, s.drawsN);  // #169553
    if (s.vfx.valid) {
        j.f(",\"vfx\":{\"live\":%u,\"disp_avg\":%u,\"disp_max\":%u,\"nodisp\":%u,\"emit_f\":%.1f,\"emit_max\":%.1f,"
            "\"gpu_grp\":%u,\"gpu_grp_max\":%u,\"gpu_part\":%u,\"gpu_part_max\":%u,"
            "\"slow_gpu_part\":%u,\"norm_gpu_part\":%u,\"slow_disp\":%u,\"norm_disp\":%u,\"fx_thr_pct\":%.1f}",
            s.vfx.liveAvg, s.vfx.dispAvg, s.vfx.dispMax, s.vfx.nodispAvg, s.vfx.emitPerFrame, s.vfx.emitMaxPerFrame,
            s.vfx.gpuGrpAvg, s.vfx.gpuGrpMax, s.vfx.gpuPartAvg, s.vfx.gpuPartMax,
            s.vfx.slowGpuPart, s.vfx.normGpuPart, s.vfx.slowDisp, s.vfx.normDisp, s.haveThr ? s.tv.fxPct : 0.0);
    }
    if (s.mainTop[0]) { j.raw(",\"main_top5\":"); j.str(s.mainTop, 290); }
    if (!j.over) HitchJson(j, crashPath);  // #98471: every freeze of the session (totals) + the newest in detail
    j.raw("}");
    if (j.over) { out[0] = 0; return 0; }  // cut JSON would make the site reject the whole record
    return j.n;
}

size_t Text(char* out, size_t cap, bool crashPath) {
    Buf t(out, cap);
    if (!cap) return 0;
    FreshIfAllowed(crashPath);
    Snap s;
    Build(s, crashPath);
    t.f("  last %.1f s: %d frames, avg %.1f fps, 1%% low %.1f fps, frame %.2f ms avg / %.2f p99 / %.2f max, newest frame %.1f s ago\r\n",
        s.f.spanMs / 1000.0, s.f.frames, s.f.avgFps, s.f.low1Fps, s.f.avgMs, s.f.p99Ms, s.f.maxMs, s.ageS);
    if (s.frozen) t.f("  (window = the 10 s before the mod menu opened, %.0f s ago: before it stopped the game, or before the Report box opened while the game kept running; GH #238)\r\n", s.menuS);
    t.f("  bound: %s (%s)\r\n", BoundName(s.bound), s.why);
    if (s.haveWindow)
        t.f("  per frame: present thread CPU %.2f ms, GPU fence wait %.2f ms, present wait %.2f ms, limiter %.2f; process %.2f cores\r\n",
            s.w.gameThreadMs, s.w.gpuFenceMs, s.w.presentWaitMs, s.w.limiterPerFrame, s.w.procCores);
    t.f("  CPU %s (%d threads); GPU %s [%s] driver %s\r\n", g_cpu[0] ? g_cpu : "?", g_cores, g_gpu[0] ? g_gpu : "?", g_ids, g_driver);
    t.f("  RAM %lld / %lld MB used; VRAM %lld / %lld MB used (budget %lld)\r\n", g_ramUsed, g_ramTotal, g_vramUsed, g_vramTotal, g_vramBudget);
    t.f("  game RAM %lld MB private, %lld MB working set (peak %lld); commit %lld / %lld MB\r\n", g_gPriv, g_gWs, g_gPeakWs,
        g_commit, g_commitLimit);
    t.f("  disk %s %s, %lld / %lld MB free; game read %lld MB total", g_dRoot[0] ? g_dRoot : "?", DiskKindName(g_dKind), g_dFree,
        g_dTotal, g_readTotalMb);
    if (g_ioHave) {
        t.f(", %.1f MB/s now, page faults %ld/s (hard ", g_readKBs / 1024.0, g_pfs);
        if (g_hardPfs >= 0) t.f("%ld/s)", g_hardPfs); else t.raw("?)");
    }
    t.raw("\r\n");
    t.f("  back buffer %ldx%ld, fps cap %d", g_bbW, g_bbH, s.fpsCap);
    WithCache(crashPath, [&](bool ok) {
        if (!ok) { t.raw("\r\n  (settings busy)\r\n"); return; }
        t.f(", upscaler %s, frame generation %s\r\n", g_upscaler[0] ? g_upscaler : "?", g_frameGen[0] ? g_frameGen : "?");
        t.f("  game: %s\r\n", g_gameText[0] ? g_gameText : "(not read: settings table not found on this exe, or not started)");
        t.f("  mod: %s\r\n", g_modText[0] ? g_modText : "(not read)");
    });
    Part p[8];
    const int np = Parts(s, p);
    if (np) {
        t.raw("  top frame costs (ms per frame):");
        for (int i = 0; i < np && i < 5; ++i) t.f(" %s %.2f;", p[i].name, p[i].ms);
        t.raw("\r\n");
    }
    if (s.gpuPasses[0]) t.f("  GPU passes: %s\r\n", s.gpuPasses);
    if (s.drawsN) t.f("  draws per frame (engine count): avg %.0f, max %u over %d samples\r\n", s.drawsAvg, s.drawsMax, s.drawsN);  // #169553
    else t.raw("  draws per frame: (not read: unknown game build or no frames)\r\n");
    if (s.vfx.valid) {
        t.f("  VFX (last 10 s): live %u, disp avg %u / max %u, nodisp %u, cpu emits %.1f/f (max %.1f/f), "
            "gpu grp %u (max %u), gpu part %u (max %u), EffectUpdate threads %.0f%% (%d thr)",
            s.vfx.liveAvg, s.vfx.dispAvg, s.vfx.dispMax, s.vfx.nodispAvg, s.vfx.emitPerFrame, s.vfx.emitMaxPerFrame,
            s.vfx.gpuGrpAvg, s.vfx.gpuGrpMax, s.vfx.gpuPartAvg, s.vfx.gpuPartMax,
            s.haveThr ? s.tv.fxPct : 0.0, s.haveThr ? s.tv.fxCnt : 0);
        if (s.vfx.slowSamples > 0)
            t.f("; slow vs norm: gpu part %u vs %u, disp %u vs %u, emit %.1f vs %.1f/f",
                s.vfx.slowGpuPart, s.vfx.normGpuPart, s.vfx.slowDisp, s.vfx.normDisp,
                s.vfx.slowEmitPerFrame, s.vfx.normEmitPerFrame);
        t.raw("\r\n");
    }
    t.f("  top 5 functions on [App]Game: %s\r\n", s.mainTop[0] ? s.mainTop : "(not sampled yet, or [Profiler] ReportTop = 0)");
    const ThreadView& tv = s.tv;
    if (s.haveThr) {  // #97673
        t.f("  threads (last %.0f s, %d threads, %% of one core): busiest %s %.0f%%; top:", tv.winS, tv.count, tv.top[0].name,
            tv.top[0].pct);
        for (int i = 0; i < tv.n; ++i) t.f(" %s %.0f%%;", tv.top[i].name, tv.top[i].pct);
        t.raw("\r\n");
    }
    HitchText(t, crashPath);  // #98471
    return t.n;
}

void ResetForTest(const StartInfo& info) {
    KeepInfo(info);
    InterlockedExchange(&g_fHead, 0);
    InterlockedExchange(&g_sHead, 0);
    g_lastQpc = 0;
    g_presTid = 0;
    g_nextSample = 0;
    g_frz = 0, g_menuWas = false;
    AcquireSRWLockExclusive(&g_hLock);
    for (HitchRec& r : g_hr) r = HitchRec{};
    g_hSeq = 0, g_hAll = HitchTot{};
    for (HitchTot& c : g_hCause) c = HitchTot{};
    g_hOver[0] = g_hOver[1] = g_hOver[2] = 0;
    ReleaseSRWLockExclusive(&g_hLock);
    g_hThreshMs = 0;
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g_freq = f.QuadPart > 0 ? f.QuadPart : 1;
}

void ThreadTickForTest() {
    if (!g_thrTick) ThreadInit();
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    ThreadTick(q.QuadPart);
}

void SetHardwareForTest(const char* cpu, int cores, const char* gpu, const char* ids, const char* driver, uint64_t vramTotalMb,
                        uint64_t vramUsedMb, uint64_t vramBudgetMb, uint64_t ramTotalMb, uint64_t ramUsedMb) {
    Copy(g_cpu, sizeof g_cpu, cpu);
    g_cores = cores;
    Copy(g_gpu, sizeof g_gpu, gpu);
    Copy(g_ids, sizeof g_ids, ids);
    Copy(g_driver, sizeof g_driver, driver);
    g_vramTotal = (LONGLONG)vramTotalMb, g_vramUsed = (LONGLONG)vramUsedMb, g_vramBudget = (LONGLONG)vramBudgetMb;
    g_ramTotal = (LONGLONG)ramTotalMb, g_ramUsed = (LONGLONG)ramUsedMb;
}

void ProcMemNowForTest() {
    ReadDiskKind();
    ReadDiskFree();
    ReadProcMem();
}

void RefreshModForTest() { RefreshMod(); }

const char* ThreadNameForTest(unsigned long tid) {
    for (const ThrSlot& s : g_thr)
        if (s.h && s.tid == tid) return s.name;
    return "";
}

void SetSettingsForTest(const char* gameJson, const char* modJson, int fpsCap, const char* upscaler, const char* frameGen) {
    Copy(g_gameJson, sizeof g_gameJson, gameJson);
    Copy(g_modJson, sizeof g_modJson, modJson);
    g_fpsCap = fpsCap;
    Copy(g_upscaler, sizeof g_upscaler, upscaler);
    Copy(g_frameGen, sizeof g_frameGen, frameGen);
}

bool SettingsTableFoundForTest(uintptr_t base, uintptr_t end) { return TableLooksRight(base, end); }
bool SettingsValuesVerifiedForTest(uintptr_t base, uintptr_t end) { return LiveIndexesVerified(base, end); }

int HitchKeptForTest() { return g_hSeq < kHitchKeep ? (int)g_hSeq : kHitchKeep; }
const char* HitchThreadsForTest(int newest) {
    const long q = g_hSeq - newest;
    if (q <= 0 || newest >= kHitchKeep) return "";
    const HitchRec& r = g_hr[(q - 1) % kHitchKeep];
    return r.thrDone ? r.thr : "";
}

}  // namespace perfsnap

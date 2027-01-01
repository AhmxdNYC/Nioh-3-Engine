// crashreport.cpp - see crashreport.h.
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "advapi32.lib")
#include "crashreport.h"
#include "crashupload.h"
#include "crashblame.h"
#include "crashcapture.h"
#include "scrub.h"
#include "build_name_calc.h"  // GH #293: the build the exe base line names
#include "supported_calc.h"  // report #300: "supported:" follows the pattern checks, not the build table
#include "roster.h"  // our modules, their settings files and DLLs, from Core's table
#include "devremoved.h"
#include "../../../shared/own_box.h"  // our own message boxes are no error
#include "../../../shared/single_instance_calc.h"  // report #303: the loader's per-process page (which Nioh3Engine.asi runs)

#include <windows.h>
#include <bcrypt.h>
#include <psapi.h>
#include <shellapi.h>
#include <dxgi.h>
#include <intrin.h>
#include <algorithm>
#include <cwchar>
#include <stdlib.h>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>
#include "../../../shared/freeze_guard.h"
#include "../../../common/shellopen.h"
#include "../../../shared/pattern_skip.h"  // report #300: the skipped lines behind "supported:"
#include "../../../shared/loader_ctx.h"
#include "crash_budget_calc.h"
#include "filter_chain_calc.h"
#include "loadfaults.h"
#include "report_files.h"
#include "sections.h"
#include "logtag_strip.h"
#include "../../../n3engine/src/core_api.h"  // ctx_get of the report keys (ReportCtxThread)
#include "report_state_calc.h"  // the Training / Boss Rematch section from shared/report_ctx.h keys

namespace crashreport {
namespace {

constexpr int kStateSlots = 32, kKeyLen = 24, kValLen = 96, kLogLines = 48, kLogLen = 240;  // +40: 2.0.28 "[mod][level][area] " log tags

struct StateSlot { char key[kKeyLen]; char val[kValLen]; };
StateSlot g_state[kStateSlots];
volatile LONG g_stateUsed = 0;
struct LogLine { char mod[32]; char text[kLogLen]; };
LogLine g_logRing[kLogLines];
volatile LONG g_logHead = 0;

void (*g_log)(const char*, ...) = nullptr;
const Nioh3CoreApi* g_core = nullptr;
uintptr_t g_base = 0;
bool g_known = false, g_dump = false;
wchar_t g_dir[MAX_PATH * 2];  // engine root: the reports go here
struct ShaRow { const N3ModuleInfo* row; char text[200]; };  // "  Nioh3X.dll  sha256 ...  (n bytes)", computed off the game's threads
constexpr int kShaMax = 40;
ShaRow g_sha[kShaMax];
volatile LONG g_shaN = 0;
SRWLOCK g_shaLock = SRWLOCK_INIT;  // the writers; a crash only reads
DWORD g_startTick = 0;
char g_fatalTitle[160];
char g_url[300] = "https://nioh3-mod-feedback.vercel.app";  // [Report] Url (placeholder: the feedback site)
char g_lastSnapshot[MAX_PATH * 6];  // UTF-8
// #171640: newest crash report that holds an exception record + stack. The popup watcher reports the same crash ~1 s later
// with no exception pointers; it used to reuse the same <date>-<time> file name (CREATE_ALWAYS) and so erased the stack of
// the C++ throw behind the "Fatal error" box (MPCS title crash on PC2, 12-03). Now every report gets its own file, the
// popup report names the earlier one, and -latest keeps the one with the stack.
wchar_t g_excReport[MAX_PATH * 2];
DWORD g_excTick = 0;

// hand-off to the helper thread (own stack): filled by the faulting thread, consumed by Writer()
HANDLE g_evGo = nullptr, g_evDone = nullptr;
enum class Kind { Crash, Snapshot, LoadFault };  // a crash; the Report box; a module that faulted while it was loaded (the game goes on)
struct Req {
    char reason[160];
    EXCEPTION_POINTERS ep;      // pointers only valid while the faulting thread waits
    bool hasEp = false;
    Kind kind = Kind::Crash;
    int fault = -1;             // Kind::LoadFault: which of loadfaults::g_fault
    DWORD tid = 0;
    EXCEPTION_RECORD erCopy;
    CONTEXT ctxCopy;
} g_req;
volatile LONG g_inReport = 0;    // 0 nothing runs, 1 a crash is written, 2 something that can wait
volatile LONG g_wrote = 0;       // reports finished
DWORD g_writerTid = 0;
filter_chain::Chain<LPTOP_LEVEL_EXCEPTION_FILTER> g_chain;

// Game-caught access violations (#170698): the engine's own __except catches an AV in game code and shows its "Fatal error!"
// box, so neither the unhandled filter nor the popup report sees registers or a stack (73A2DE reports, 12-03). A last-in-chain
// VEH keeps the newest AV inside Nioh3.exe (record, context, 32 unwound frames, taken at once: the faulting frames are
// overwritten once the handler runs). No heap, no log inside the handler; the report prints it.
constexpr int kGavFrames = 32;
struct GameAv {
    DWORD tid;
    DWORD tick;
    EXCEPTION_RECORD er;
    CONTEXT ctx;
    DWORD64 frames[kGavFrames];
    int nFrames;
};
GameAv g_gav;
volatile LONG g_gavSeq = 0;    // captures stored
volatile LONG g_gavCount = 0;  // AVs seen in game code (stored or not)
volatile LONG g_gavBusy = 0;
uintptr_t g_imgEnd = 0;

int UnwindFrames(CONTEXT c, DWORD64* out, int cap) {
    int n = 0;
    __try {
        for (; n < cap && c.Rip >= 0x10000; ++n) {
            out[n] = c.Rip;
            DWORD64 imgBase = 0;
            RUNTIME_FUNCTION* rf = RtlLookupFunctionEntry(c.Rip, &imgBase, nullptr);
            if (!rf) {
                if (!c.Rsp) { ++n; break; }
                c.Rip = *(DWORD64*)c.Rsp;  // leaf frame
                c.Rsp += 8;
            } else {
                void* hd = nullptr;
                DWORD64 ef = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, imgBase, c.Rip, rf, &c, &hd, &ef, nullptr);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return n;
}

LONG CALLBACK GameAvVeh(EXCEPTION_POINTERS* ep) {
    if (!ep || !ep->ExceptionRecord || !ep->ContextRecord) return EXCEPTION_CONTINUE_SEARCH;
    const EXCEPTION_RECORD* er = ep->ExceptionRecord;
    if (er->ExceptionCode != 0xC0000005u) return EXCEPTION_CONTINUE_SEARCH;
    const uintptr_t a = (uintptr_t)er->ExceptionAddress;
    if (!g_base || a < g_base || a >= g_imgEnd) return EXCEPTION_CONTINUE_SEARCH;
    InterlockedIncrement(&g_gavCount);
    if (InterlockedCompareExchange(&g_gavBusy, 1, 0) != 0) return EXCEPTION_CONTINUE_SEARCH;
    g_gav.tid = GetCurrentThreadId();
    g_gav.tick = GetTickCount();
    g_gav.er = *er;
    g_gav.er.ExceptionRecord = nullptr;
    g_gav.ctx = *ep->ContextRecord;
    g_gav.nFrames = UnwindFrames(*ep->ContextRecord, g_gav.frames, kGavFrames);
    InterlockedIncrement(&g_gavSeq);
    InterlockedExchange(&g_gavBusy, 0);
    return EXCEPTION_CONTINUE_SEARCH;
}

// #171640 CxxExceptionText helper: walks the MSVC x64 throw info (image-relative offsets) under __try. Returns true when one
// of the types is std::exception (then `what` holds _Data._What of the thrown object).
bool CxxTypes(uintptr_t ti, uintptr_t img, uintptr_t obj, char* types, size_t tcap, char* what, size_t wcap) {
    bool isStd = false;
    size_t n = 0;
    types[0] = 0;
    __try {
        if (!ti || !img) {
            strncpy_s(types, tcap, "(no throw info: rethrow)", _TRUNCATE);
            return false;
        }
        const int cta = *reinterpret_cast<const int*>(ti + 12);  // ThrowInfo.pCatchableTypeArray
        const int cnt = *reinterpret_cast<const int*>(img + cta);
        for (int i = 0; i < cnt && i < 6; ++i) {
            const int ct = *reinterpret_cast<const int*>(img + cta + 4 + 4 * i);
            const int td = *reinterpret_cast<const int*>(img + ct + 4);    // CatchableType.pType
            const char* nm = reinterpret_cast<const char*>(img + td + 16);  // TypeDescriptor.name
            if (i && n + 3 < tcap) { memcpy(types + n, " : ", 3); n += 3; types[n] = 0; }
            for (size_t k = 0; nm[k] && k < 90 && n + 1 < tcap; ++k) types[n++] = nm[k] < 32 ? '?' : nm[k];
            types[n] = 0;
            if (!strcmp(nm, ".?AVexception@std@@")) isStd = true;
        }
        if (isStd && obj && wcap) {
            what[0] = 0;
            const char* w = *reinterpret_cast<const char* const*>(obj + 8);  // std::exception::_Data._What
            size_t k = 0;
            for (; w && w[k] && k + 1 < wcap; ++k) what[k] = w[k] < 32 ? ' ' : w[k];
            what[k] = 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        types[n < tcap ? n : tcap - 1] = 0;  // the fault can land mid-name, before the terminator is written
        if (n + 14 < tcap) strcat_s(types, tcap, " (unreadable)");
    }
    return isStd;
}

uintptr_t ImageEnd(uintptr_t base) {
    __try {
        auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
        auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
        return base + nt->OptionalHeader.SizeOfImage;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void CopyTrunc(char* dst, size_t cap, const char* src) {
    size_t i = 0;
    for (; src && src[i] && i + 1 < cap; ++i) dst[i] = src[i] == '\n' || src[i] == '\r' ? ' ' : src[i];
    dst[i] = 0;
}

std::string Sha256File(const wchar_t* path, unsigned long long* sizeOut) {
    std::string out;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return out;
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    unsigned long long total = 0;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 && BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) >= 0) {
        std::string mem(1 << 16, 0);  // not static: two threads hash (the exe, the Report box); never the crash path
        unsigned char* const buf = reinterpret_cast<unsigned char*>(&mem[0]);
        DWORD n = 0;
        while (ReadFile(f, buf, (DWORD)mem.size(), &n, nullptr) && n) { BCryptHashData(h, buf, n, 0); total += n; }
        unsigned char dig[32];
        if (BCryptFinishHash(h, dig, 32, 0) >= 0) {
            char hex[65];
            for (int i = 0; i < 32; ++i) snprintf(hex + i * 2, 3, "%02x", dig[i]);
            out = hex;
        }
    }
    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    CloseHandle(f);
    if (sizeOut) *sizeOut = total;
    return out;
}

// ---- #94070: module load/unload history (ring buffer) so a module that is already gone at crash time (the #33 case) is named ----
struct ModEvt { DWORD tick; LONG loaded; uint64_t base; DWORD size; wchar_t name[40]; };
constexpr int kModEvts = 160;
ModEvt g_modEvt[kModEvts];
volatile LONG g_modHead = 0;
struct LdrUStr { USHORT Length, MaximumLength; PWSTR Buffer; };
struct LdrNotifData { ULONG Flags; const LdrUStr* FullDllName; const LdrUStr* BaseDllName; PVOID DllBase; ULONG SizeOfImage; };
typedef VOID(CALLBACK* LdrNotifFn)(ULONG reason, const LdrNotifData* data, PVOID ctx);
VOID CALLBACK OnModEvent(ULONG reason, const LdrNotifData* d, PVOID) {  // runs under the loader lock: no allocation, no locks
    if (!d || (reason != 1 && reason != 2)) return;
    const LONG i = (InterlockedIncrement(&g_modHead) - 1) % kModEvts;
    ModEvt& e = g_modEvt[i];
    e.tick = GetTickCount();
    e.loaded = reason == 1;
    e.base = (uint64_t)(uintptr_t)d->DllBase;
    e.size = d->SizeOfImage;
    e.name[0] = 0;
    if (d->BaseDllName && d->BaseDllName->Buffer) {
        const size_t n = std::min<size_t>(d->BaseDllName->Length / sizeof(wchar_t), 39);
        memcpy(e.name, d->BaseDllName->Buffer, n * sizeof(wchar_t));
        e.name[n] = 0;
    }
}
void RegisterModHistory() {
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    if (!nt) return;
    typedef LONG(NTAPI * Reg)(ULONG, LdrNotifFn, PVOID, PVOID*);
    Reg reg = (Reg)GetProcAddress(nt, "LdrRegisterDllNotification");
    PVOID cookie = nullptr;
    // Never unregistered: safe only because this DLL is never FreeLibrary'd (the callback must live as long as the process).
    // History starts here (Start): unloads before Start are not recorded; earlier loads still show in "loaded modules".
    if (reg && reg(0, OnModEvent, nullptr, &cookie) >= 0 && g_log) g_log("CRASHREPORT: module load/unload history armed");
}

// Nioh3.exe size + sha256, hashed once on a low-priority thread (not at Start: the file is ~100 MB)
void ComputeShas();
char g_exeText[512];
volatile LONG g_exeDone = 0;
DWORD WINAPI ExeShaThread(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    ComputeShas();
    wchar_t w[MAX_PATH * 2] = {};
    if (GetModuleFileNameW(nullptr, w, MAX_PATH * 2)) {
        unsigned long long sz = 0;
        const std::string sha = Sha256File(w, &sz);
        const wchar_t* b = w;
        for (const wchar_t* q = w; *q; ++q) if (*q == L'\\' || *q == L'/') b = q + 1;
        char tmp[sizeof g_exeText];  // format off to the side; WriteReport reads g_exeText only after g_exeDone is set
        if (!sha.empty() && snprintf(tmp, sizeof tmp, "  %ls  sha256 %s  (%llu bytes)\r\n", b, sha.c_str(), sz) > 0) memcpy(g_exeText, tmp, sizeof tmp);
    }
    InterlockedExchange(&g_exeDone, 1);
    return 0;
}

void ShaLine(const N3ModuleInfo* row, const wchar_t* path) {
    if (g_shaN >= kShaMax) return;
    unsigned long long sz = 0;
    const std::string sha = Sha256File(path, &sz);
    if (sha.empty()) return;
    ShaRow& r = g_sha[g_shaN];
    r.row = row;
    if (snprintf(r.text, sizeof r.text, "  %ls  sha256 %s  (%llu bytes)", roster::NameOf(path), sha.c_str(), sz) > 0) InterlockedIncrement(&g_shaN);
}
// The mods that share their settings, in load order. Mods load later, so a line says at print time if its mod is off.
void ComputeShas() {  // a background thread, and the Report box; never the crash path
    AcquireSRWLockExclusive(&g_shaLock);
    g_shaN = 0;
    roster::Seed();
    wchar_t p[MAX_PATH * 2];
    for (int32_t i = 0, c = roster::Count(); i < c; ++i) {
        const roster::Entry e = roster::At(i);
        if (roster::SharesIni(e) && roster_path::Join(e.files->folder, e.files->dll, p, MAX_PATH * 2)) ShaLine(e.files, p);
    }
    ReleaseSRWLockExclusive(&g_shaLock);
}

const char* ModuleOf(void* addr, uintptr_t* offOut, char* name, size_t cap) {
    HMODULE m = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)addr, &m) && m) {
        wchar_t w[MAX_PATH];
        DWORD n = GetModuleFileNameW(m, w, MAX_PATH);
        const wchar_t* b = w;
        for (DWORD i = 0; i < n; ++i) if (w[i] == L'\\' || w[i] == L'/') b = w + i + 1;
        snprintf(name, cap, "%ls", b);
        *offOut = (uintptr_t)addr - (uintptr_t)m;
        return name;
    }
    snprintf(name, cap, "?");
    *offOut = (uintptr_t)addr;
    return name;
}

struct Out {
    HANDLE f = INVALID_HANDLE_VALUE;
    void P(const char* fmt, ...) {
        char b[1024];
        va_list ap;
        va_start(ap, fmt);
        int n = vsnprintf(b, sizeof(b), fmt, ap);
        va_end(ap);
        if (n <= 0) return;
        if (n >= (int)sizeof(b)) n = sizeof(b) - 1;
        DWORD w = 0;
        WriteFile(f, b, (DWORD)n, &w, nullptr);
    }
    void W(const char* d, size_t n) { DWORD w = 0; if (n) WriteFile(f, d, (DWORD)n, &w, nullptr); }
    // Text from another module: names, folders, mail addresses and Steam ids out, before it is on the disk. No heap.
    void Clean(const char* d) {
        static char c[sections::kText + 4096];  // only the writer thread writes reports
        crashupload::ScrubText(d, c, sizeof c);
        W(c, strlen(c));
    }
    // A file: "<game>\\..." below the game folder, elsewhere without the names in it.
    void Path(const char* before, const wchar_t* path) {
        static char u[MAX_PATH * 6];
        if (WideCharToMultiByte(CP_UTF8, 0, path, -1, u, sizeof u, nullptr, nullptr) <= 0) u[0] = 0;
        W(before, strlen(before));
        Clean(u);
    }
};

const char* ExcName(DWORD c) { return crashcap::ExcName(c, crashcap::NameStyle::Report); }

// ---- report extras (Linux test #ab2e42d4): system specs, mod / Training / Boss Rematch settings, summoned bosses -------------
// Specs port the Boss Rematch specs.txt (pc/report-specs 96611268): no user/computer name, paths, serials or network ids.
wchar_t g_iniPath[MAX_PATH * 2];
size_t (*g_hbText)(char*, size_t, bool) = nullptr;    // #192866 heartbeat::Text
char g_specs[4096];
volatile LONG g_specsReady = 0;

std::string Utf8(const wchar_t* w) {
    char b[1024];
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, b, sizeof(b), nullptr, nullptr);
    return n > 0 ? std::string(b) : std::string();
}
// Specs parts (rewrite split of Specs): each appends its lines to o in the original order.
void SpecsOs(std::string& o, HMODULE nt) {  // OS family / Wine, Windows build, product name
    using WineVer = const char*(__cdecl*)();
    using WineHost = void(__cdecl*)(const char**, const char**);
    WineVer wv = nt ? (WineVer)GetProcAddress(nt, "wine_get_version") : nullptr;
    WineHost wh = nt ? (WineHost)GetProcAddress(nt, "wine_get_host_version") : nullptr;
    if (wv) {
        const char* v = wv();
        o += "  OS family:     Linux / SteamOS (Wine/Proton)\r\n  Wine version:  " + std::string(v ? v : "unknown") + "\r\n";
        if (wh) { const char* sys = nullptr; const char* rel = nullptr; wh(&sys, &rel); o += "  Host kernel:   " + std::string(sys ? sys : "?") + " " + (rel ? rel : "?") + "\r\n"; }
    } else {
        o += "  OS family:     Windows\r\n";
    }
    using RtlGV = LONG(WINAPI*)(OSVERSIONINFOW*);
    RtlGV rgv = nt ? (RtlGV)GetProcAddress(nt, "RtlGetVersion") : nullptr;
    OSVERSIONINFOW vi{};
    vi.dwOSVersionInfoSize = sizeof(vi);
    if (rgv && rgv(&vi) == 0) o += "  Windows build: " + std::to_string(vi.dwMajorVersion) + "." + std::to_string(vi.dwMinorVersion) + "." + std::to_string(vi.dwBuildNumber) + " (reported)\r\n";
    {
        wchar_t prod[128] = {}, disp[64] = {};
        DWORD n1 = sizeof(prod), n2 = sizeof(disp);
        RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"ProductName", RRF_RT_REG_SZ, nullptr, prod, &n1);
        RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"DisplayVersion", RRF_RT_REG_SZ, nullptr, disp, &n2);
        std::string pn = Utf8(prod);
        const size_t w10 = pn.find("Windows 10");
        if (w10 != std::string::npos && vi.dwBuildNumber >= 22000) pn.replace(w10, 10, "Windows 11");  // registry still says 10 on 11
        if (prod[0]) o += "  Product:       " + pn + (disp[0] ? " " + Utf8(disp) : std::string()) + "\r\n";
    }
}
void SpecsCpuRam(std::string& o) {  // CPU brand + logical cores, RAM
    int r[4] = {0};
    char brand[49] = {0};
    __cpuid(r, 0x80000000);
    if ((unsigned)r[0] >= 0x80000004u) for (int i = 0; i < 3; i++) { __cpuid(r, 0x80000002 + i); memcpy(brand + 16 * i, r, 16); }
    std::string b(brand);
    size_t a = b.find_first_not_of(' ');
    b = a == std::string::npos ? "unknown" : b.substr(a);
    while (!b.empty() && b.back() == ' ') b.pop_back();
    SYSTEM_INFO si{};
    GetNativeSystemInfo(&si);
    o += "  CPU:           " + b + " (" + std::to_string(si.dwNumberOfProcessors) + " logical cores)\r\n";
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) o += "  RAM:           " + std::to_string(ms.ullTotalPhys >> 20) + " MiB total, " + std::to_string(ms.ullAvailPhys >> 20) + " MiB available\r\n";
}
void SpecsGpus(std::string& o) {  // hardware adapters (name, ids, VRAM, driver); "unavailable" when none
    int gpus = 0;
    if (HMODULE dx = LoadLibraryW(L"dxgi.dll")) {
        using CF = HRESULT(WINAPI*)(REFIID, void**);
        CF cf = (CF)GetProcAddress(dx, "CreateDXGIFactory1");
        IDXGIFactory1* f = nullptr;
        if (cf && SUCCEEDED(cf(__uuidof(IDXGIFactory1), (void**)&f)) && f) {
            IDXGIAdapter1* ad = nullptr;
            for (UINT i = 0; i < 8 && f->EnumAdapters1(i, &ad) == S_OK; i++) {
                DXGI_ADAPTER_DESC1 d{};
                ad->GetDesc1(&d);
                if (!(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
                    char ids[64];
                    snprintf(ids, sizeof(ids), "vendor 0x%04X device 0x%04X", d.VendorId, d.DeviceId);
                    o += "  GPU " + std::to_string(++gpus) + ":         " + Utf8(d.Description) + " (" + ids + "), " + std::to_string((unsigned long long)d.DedicatedVideoMemory >> 20) + " MiB VRAM\r\n";
                    LARGE_INTEGER drv{};
                    if (SUCCEEDED(ad->CheckInterfaceSupport(__uuidof(IDXGIDevice), &drv)))
                        o += "    driver:      " + std::to_string(HIWORD(drv.HighPart)) + "." + std::to_string(LOWORD(drv.HighPart)) + "." + std::to_string(HIWORD(drv.LowPart)) + "." + std::to_string(LOWORD(drv.LowPart)) + "\r\n";
                }
                ad->Release();
            }
            f->Release();
        }
        // dxgi.dll stays loaded (the game uses it anyway); no FreeLibrary from a report thread
    }
    if (!gpus) o += "  GPU:           unavailable\r\n";
}
std::string Specs() {
    std::string o;
    SpecsOs(o, GetModuleHandleW(L"ntdll.dll"));
    SpecsCpuRam(o);
    SpecsGpus(o);
    o += "  Display:       " + std::to_string(GetSystemMetrics(SM_CXSCREEN)) + "x" + std::to_string(GetSystemMetrics(SM_CYSCREEN)) + "\r\n";
    return o;
}
DWORD WINAPI SpecsThread(LPVOID) {  // cache for crash reports (never enumerate DXGI from a crash path)
    Sleep(20000);
    const std::string s = Specs();
    snprintf(g_specs, sizeof(g_specs), "%s", s.c_str());
    InterlockedExchange(&g_specsReady, 1);
    return 0;
}

// 2.0.28 layers audit: the Training / Boss Rematch section comes from the Core ctx keys those mods publish (shared/report_ctx.h,
// report_state_calc.h), never their exports. ReportCtxThread copies the keys once a second, so neither the crash path nor a
// snapshot takes Core's ctx lock (a crash inside ctx_set must not hang the report). The fight list is Training's own log.
volatile LONG64 g_rctx[report_state::kCount];
DWORD WINAPI ReportCtxThread(LPVOID) {
    char keys[report_state::kCount][48];
    for (int i = 0; i < report_state::kCount; ++i) report_state::KeyOf(i, keys[i], sizeof keys[i]);
    for (;;) {
        roster::Seed();
        for (int i = 0; i < report_state::kCount && g_core; ++i) InterlockedExchange64(&g_rctx[i], g_core->ctx_get(keys[i], 0));
        Sleep(N3_REPORT_REFRESH_MS);
    }
}
}  // namespace (reopened below)
bool ReportCtxVersion(const char* key, bool dotted, char* out, size_t cap) {
    if (!out || !cap) return false;
    out[0] = 0;
    const int i = report_state::IndexOf(key);
    if (i < 0 || !report_state::Fresh(g_rctx[report_state::BeatOf(i)], GetTickCount64())) return false;
    report_state::VersionText(g_rctx[i], dotted, out, cap);
    return out[0] != 0;
}
namespace {
void TrainingState(char* out, size_t cap) {
    int64_t v[report_state::kCount];
    for (int i = 0; i < report_state::kCount; ++i) v[i] = g_rctx[i];
    report_state::Format(v, g_core != nullptr, GetTickCount64(), out, cap);
}

// Keys that never leave the PC (Mod Forge: ForgeScrub.DropSecrets).
bool SecretKey(const char* line) {
    for (const char* key : {"InstallId", "ReportBypass", "CrashBypass"}) {
        if (!scrub::Starts(line, key)) continue;
        const char* p = line + strlen(key);
        while (*p == ' ' || *p == '\t') ++p;
        if (*p == '=') return true;
    }
    return false;
}
// Settings file without comments / blank lines, scrubbed like everything else. Static memory: a crash may have broken the heap.
void SettingsText(Out& o, const wchar_t* path) {
    static char raw[512 * 1024 + 2], u8[512 * 1024 + 1];
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) { o.P("  (missing)\r\n"); return; }
    DWORD n = 0;
    if (!ReadFile(f, raw, sizeof raw - 2, &n, nullptr)) n = 0;
    CloseHandle(f);
    raw[n] = raw[n + 1] = 0;
    char* p = raw;
    if (n >= 2 && (unsigned char)raw[0] == 0xFF && (unsigned char)raw[1] == 0xFE) {  // UTF-16 ini
        const int m = WideCharToMultiByte(CP_UTF8, 0, reinterpret_cast<const wchar_t*>(raw + 2), (int)((n - 2) / 2), u8, sizeof u8 - 1, nullptr, nullptr);
        u8[m > 0 ? m : 0] = 0;
        p = u8;
    } else if (n >= 3 && !memcmp(raw, "\xEF\xBB\xBF", 3)) {
        p += 3;
    }
    int lines = 0;
    while (*p) {
        char* const e = strchr(p, '\n');
        if (e) *e = 0;
        size_t len = strlen(p);
        while (len && (p[len - 1] == '\r' || p[len - 1] == ' ' || p[len - 1] == '\t')) p[--len] = 0;
        while (*p == ' ' || *p == '\t') ++p;
        if (*p && *p != ';' && *p != '#' && !SecretKey(p)) {
            o.W("  ", 2);
            o.Clean(p);
            o.W("\r\n", 2);
            if (++lines >= 4000) { o.P("  (truncated)\r\n"); break; }
        }
        if (!e) break;
        p = e + 1;
    }
    if (!lines) o.P("  (empty)\r\n");
}
// Our own settings first: reportsend.cpp puts its parts in front of the first "-- mod settings (", with or without other mods. Then
// every mod of ours that shares its settings, in load order.
void WriteSettings(Out& o) {
    auto section = [&](const char* title, const wchar_t* file) {
        o.P("\r\n-- %s, comments removed --\r\n", title);
        SettingsText(o, file);
    };
    char title[200];
    snprintf(title, sizeof title, "mod settings (%ls)", roster::NameOf(g_iniPath));
    section(title, g_iniPath);
    for (int32_t i = 0, n = roster::Count(); i < n; ++i) {
        const roster::Entry e = roster::At(i);
        wchar_t p[MAX_PATH * 2];
        if (!roster::SharesIni(e) || !roster::Find(e.files->ini, g_dir, p, MAX_PATH * 2) || !_wcsicmp(p, g_iniPath)) continue;
        roster::SettingsTitle(*e.m, roster::NameOf(p), title, sizeof title);
        section(title, p);
    }
}

}  // namespace

// #171640: what a C++ throw (0xE06D7363) carried: the thrown type and its bases (MSVC ThrowInfo -> CatchableTypeArray ->
// TypeDescriptor names), the module that owns the ThrowInfo, and std::exception::what() when the type derives from it. The
// thrower itself is in the stack below (RaiseException <- _CxxThrowException <- thrower). Reads under __try only.
bool CxxExceptionText(const void* erv, char* out, size_t cap) {
    const EXCEPTION_RECORD* er = static_cast<const EXCEPTION_RECORD*>(erv);
    if (!er || !out || cap < 64 || er->ExceptionCode != 0xE06D7363u || er->NumberParameters < 4) return false;
    const ULONG_PTR magic = er->ExceptionInformation[0];
    if (magic != 0x19930520 && magic != 0x19930521 && magic != 0x19930522) return false;
    const uintptr_t obj = er->ExceptionInformation[1], ti = er->ExceptionInformation[2], img = er->ExceptionInformation[3];
    char types[400] = "";
    char what[160] = "";
    const bool isStd = CxxTypes(ti, img, obj, types, sizeof types, what, sizeof what);
    char mod[64] = "?";
    uintptr_t off = 0;
    if (img) ModuleOf((void*)img, &off, mod, sizeof mod);
    int w = snprintf(out, cap, "c++ type:  %s  [throw info in %s]\r\n", types, mod);
    if (isStd && w > 0 && (size_t)w < cap) snprintf(out + w, cap - w, "what():    %s\r\n", what);
    return true;
}

namespace {

// report #300: what our modules skipped because its code was not found, from the note each one writes beside its DLL (pattern_skip.h).
// Plain reads into static memory: also on the crash path.
void SkippedByUs(int* features, int* addresses) {
    static char text[32 * 1024], lines[32 * 1024];
    *features = *addresses = 0;
    for (int32_t i = 0, n = roster::Count(); i < n; ++i) {
        const roster::Entry e = roster::At(i);
        wchar_t p[MAX_PATH * 2];
        if (!e.m || !roster_path::Join(e.files->folder, e.files->dll, p, MAX_PATH * 2 - 16)) continue;
        wchar_t* dot = wcsrchr(p, L'.');
        if (!dot) continue;
        wcscpy_s(dot, MAX_PATH * 2 - (dot - p), L".skipped.txt");
        HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE) continue;
        DWORD got = 0;
        if (!ReadFile(f, text, sizeof text - 1, &got, nullptr)) got = 0;
        CloseHandle(f);
        text[got] = 0;
        lines[0] = 0;
        *features += PSkip_TakeLines(text, GetCurrentProcessId(), lines, sizeof lines, PSKIP_NAMED);
        lines[0] = 0;
        *addresses += PSkip_TakeLines(text, GetCurrentProcessId(), lines, sizeof lines, PSKIP_ADDR);
    }
}

void WriteLoadFaults(Out& o) {
    bool any = false;
    for (const loadfaults::Fault& f : loadfaults::g_fault) {
        if (f.state != 2 && f.state != 3) continue;
        if (!any) o.P("\r\n-- modules that faulted while they were loaded (the game went on without them) --\r\n");
        any = true;
        o.P("  %s: 0x%08lX %s in %s, +%lu ms\r\n", f.module, f.code, ExcName(f.code), loadfaults::PhaseName(f.phase),
            (unsigned long)(f.tick - g_startTick));
        for (int k = 0; k < f.nFrames && k < 6; ++k) {
            char nm[64];
            uintptr_t off = 0;
            ModuleOf((void*)f.frames[k], &off, nm, sizeof nm);
            o.P("    #%02d %s+0x%llx\r\n", k, nm, (unsigned long long)off);
        }
    }
}

// The parts other modules write (reports_abi.h section_add), and why one is missing.
void WriteSections(Out& o, bool snapshot) {
    sections::Each(snapshot ? 0 : N3RP_WRITE_CRASH, [&](const N3ReportSection& s, sections::Ran ran, const char* text, uint32_t, DWORD fault) {
        if (ran == sections::Ran::Nothing) return;
        o.P("\r\n-- %s --\r\n", s.title);
        if (ran == sections::Ran::Text) o.Clean(text);
        else if (ran == sections::Ran::Faulted) o.P("  (%s could not write this part: fault 0x%08lX)\r\n", s.owner, fault);
        else if (ran == sections::Ran::TooLong) o.P("  (%s took too long to write this part)\r\n", s.owner);
        else o.P("  (not written: no free thread for the part of %s)\r\n", s.owner);
    });
}

bool WriteReport(const Req& q) {  // false: no file could be made
    const bool snapshot = q.kind == Kind::Snapshot;
    const loadfaults::Fault* const lf = q.kind == Kind::LoadFault ? &loadfaults::g_fault[q.fault] : nullptr;
    const char* const reason = q.reason;
    const EXCEPTION_RECORD* const er = lf ? (lf->haveRecord ? &lf->er : nullptr) : q.hasEp ? &q.erCopy : nullptr;
    const CONTEXT* const ctx = lf ? (lf->haveContext ? &lf->ctx : nullptr) : q.hasEp ? &q.ctxCopy : nullptr;
    const DWORD faultTid = lf ? lf->tid : q.tid;
    const wchar_t* kind = snapshot ? L"report" : lf ? L"loadfault" : L"crash";
    if (snapshot) ComputeShas();  // GH #293: files may have changed since the start; a crash keeps the first list
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t path[MAX_PATH * 2], latest[MAX_PATH * 2];
    swprintf(path, MAX_PATH * 2, L"%s" N3RP_FILES L"%s-%04u%02u%02u-%02u%02u%02u.txt", g_dir, kind, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    swprintf(latest, MAX_PATH * 2, L"%s" N3RP_FILES L"%s-latest.txt", g_dir, kind);
    Out o;
    o.f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    for (int k = 2; o.f == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_EXISTS && k <= 999; ++k) {  // #171640: never overwrite
        swprintf(path, MAX_PATH * 2, L"%s" N3RP_FILES L"%s-%04u%02u%02u-%02u%02u%02u-%d.txt", g_dir, kind, st.wYear, st.wMonth, st.wDay,
                 st.wHour, st.wMinute, st.wSecond, k);
        o.f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    }
    if (o.f == INVALID_HANDLE_VALUE) return false;
    // A report without exception pointers (popup watcher) soon after one with them is the same crash seen again.
    const bool laterSight = q.kind == Kind::Crash && !er && g_excReport[0] && GetTickCount() - g_excTick < 60000;

    o.P(snapshot ? "Nioh 3 mod state snapshot (menu Report)\r\n======================================\r\n"
        : lf ? "Nioh 3: a mod faulted while it was loaded (the game went on without it)\r\n=======================================================================\r\n"
             : "Nioh 3 mod crash report\r\n=======================\r\n");
    o.P("time:      %04u-%02u-%02u %02u:%02u:%02u (local)\r\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    o.P("reason:    %s\r\n", reason);
    if (laterSight) {
        const wchar_t* nm = wcsrchr(g_excReport, L'\\');
        o.P("see also:  %ls (written %lu ms earlier: the exception, registers and stack of this crash)\r\n", nm ? nm + 1 : g_excReport,
            (unsigned long)(GetTickCount() - g_excTick));
    }
    o.P("uptime:    %lu s since mod start\r\n", (unsigned long)((GetTickCount() - g_startTick) / 1000));
    o.P("process:   pid %lu, %s thread %lu\r\n", GetCurrentProcessId(), lf ? "faulting" : "crashing", faultTid);
    {  // GH #293: name the detected build (the old "known build (v2.02)" label read as an old game on every supported exe)
        char bn[64];
        const IMAGE_NT_HEADERS* nh = nullptr;
        if (g_base && ((const IMAGE_DOS_HEADER*)g_base)->e_magic == IMAGE_DOS_SIGNATURE)
            nh = (const IMAGE_NT_HEADERS*)(g_base + ((const IMAGE_DOS_HEADER*)g_base)->e_lfanew);
        build_name::Format(nh != nullptr, nh ? nh->FileHeader.TimeDateStamp : 0, nh ? nh->OptionalHeader.SizeOfImage : 0, bn, sizeof bn);
        // report #300: g_known only says the exe is the patch table's exact build; every feature finds its code by pattern on any
        // build, so "supported" follows the pattern checks of all our modules
        int features = 0, addresses = 0;
        SkippedByUs(&features, &addresses);
        char sup[96];
        supported::Format(nh != nullptr, g_known, features, addresses, sup, sizeof sup);
        o.P("exe base:  0x%llx, game build %s, supported: %s\r\n", (unsigned long long)g_base, bn, sup);
    }
    {  // report #303: every Nioh3Engine.asi the ASI loader mapped, and which one runs (single_instance_calc.h). Read-only, no heap.
        int copies = 0;
        crashcap::ForEachModule([&](HMODULE m) {
            wchar_t w[MAX_PATH];
            if (!GetModuleFileNameW(m, w, MAX_PATH)) return;
            const wchar_t* b = wcsrchr(w, L'\\');
            if (!_wcsicmp(b ? b + 1 : w, L"Nioh3Engine.asi")) ++copies;
        });
        wchar_t nm[64];
        n3single::TableName(GetCurrentProcessId(), nm, 64);
        HANDLE hm = OpenFileMappingW(FILE_MAP_READ, FALSE, nm);
        const n3single::Table* t = hm ? (const n3single::Table*)MapViewOfFile(hm, FILE_MAP_READ, 0, 0, sizeof(n3single::Table)) : nullptr;
        if (t && t->magic == n3single::kMagic) {
            const long cnt = t->count < n3single::kMaxCopies ? t->count : n3single::kMaxCopies, own = t->owner;
            o.P("loader:    %ld cop%s of Nioh3Engine.asi registered (%d mapped)", t->count, t->count == 1 ? "y" : "ies", copies);
            if (own >= 1 && own <= cnt) o.Path(", active ", t->path[own - 1]);
            for (long i = 0; i < cnt; ++i)
                if (i + 1 != own) o.Path("; inert duplicate ", t->path[i]);
            if (copies > t->count) o.P("; %ld older cop%s without the guard", copies - t->count, copies - t->count == 1 ? "y" : "ies");
            o.P("\r\n");
        } else if (copies > 1) {
            o.P("loader:    %d copies of Nioh3Engine.asi mapped, no single-instance guard (loader before report #303)\r\n", copies);
        }
        if (t) UnmapViewOfFile(t);
        if (hm) CloseHandle(hm);
    }
    o.P("\r\n-- mod build --\r\n");
    for (int i = 0; i < g_shaN; ++i) o.P("%s%s\r\n", g_sha[i].text, g_sha[i].row && g_sha[i].row->state == N3MOD_OFF ? "  (switched off)" : "");
    if (!g_shaN) o.P("  (no sha available)\r\n");
    {
        // #96825: why the GPU was removed (the game's own 0xE0000001 box only repeats 0x887A0005); #192866 DRED page fault /
        // breadcrumb detail can pass 1 KB, so it is written with W (P truncates at 1 KB)
        static char dr[2048];
        devremoved::Describe(dr, sizeof dr);
        o.P("\r\n-- gpu device --\r\n  ");
        o.W(dr, strlen(dr));
    }
    WriteSections(o, snapshot);
    WriteLoadFaults(o);
    {
        o.P("\r\n-- game exe --\r\n");
        const IMAGE_NT_HEADERS* nth = nullptr;
        if (g_base) {
            const auto* dos = (const IMAGE_DOS_HEADER*)g_base;
            if (dos->e_magic == IMAGE_DOS_SIGNATURE) nth = (const IMAGE_NT_HEADERS*)(g_base + dos->e_lfanew);
        }
        if (nth)
            o.P("  TimeDateStamp %08lX, SizeOfImage %lu (0x%lX)%s\r\n", nth->FileHeader.TimeDateStamp, nth->OptionalHeader.SizeOfImage,
                nth->OptionalHeader.SizeOfImage, g_known ? ", the build the patch table was made for" : ", another build than the patch table's (game code found by pattern)");
        if (nth) {  // #98375: a Steam exe carries the DRM wrapper in a last '.bind' section; a stripped copy lacks it
            bool bind = false;
            const IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nth);
            for (unsigned i = 0; i < nth->FileHeader.NumberOfSections && i < 96; ++i)
                bind = bind || !memcmp(sh[i].Name, ".bind", 6);
            o.P("  %u sections, Steam DRM section .bind %s\r\n", (unsigned)nth->FileHeader.NumberOfSections,
                bind ? "present" : "ABSENT (wrapper stripped or another store build)");
        }
        const bool exeDone = InterlockedCompareExchange(&g_exeDone, 0, 0) != 0;  // check done first: never print a half-written line
        o.P("%s", !exeDone ? "  (exe sha256 still being computed)\r\n" : g_exeText[0] ? g_exeText : "  (exe sha256 unavailable)\r\n");
    }
    {
        o.P("\r\n-- system --\r\n");
        // Snapshot (menu Report): fresh specs on this helper thread. Crash: only the cached copy (no DXGI from a crash path).
        if (snapshot) {
            const std::string s = Specs();
            o.W(s.data(), s.size());
        } else if (g_specsReady) {  // crash path: the cached text directly, no heap before registers/stack (#94704)
            o.W(g_specs, strlen(g_specs));
        } else {
            o.P("  (not collected yet)\r\n");
        }
        char tr[2048];
        TrainingState(tr, sizeof(tr));
        o.P("\r\n-- Training session / summoned bosses --\r\n");
        o.W(tr, strlen(tr));
    }

    if (er) {
        char nm[64];
        uintptr_t off = 0;
        ModuleOf(er->ExceptionAddress, &off, nm, sizeof(nm));
        o.P("\r\n-- exception --\r\ncode:      0x%08lX %s\r\n", er->ExceptionCode, ExcName(er->ExceptionCode));
        o.P("address:   0x%llx = %s+0x%llx\r\n", (unsigned long long)(uintptr_t)er->ExceptionAddress, nm, (unsigned long long)off);
        if (crashcap::IsAccessFault(er))
            o.P("access:    %s of 0x%llx\r\n", crashcap::AccessKind(er), (unsigned long long)er->ExceptionInformation[1]);
        o.P("flags:     0x%lX, %lu parameters\r\n", er->ExceptionFlags, er->NumberParameters);
        char cx[512];
        if (CxxExceptionText(er, cx, sizeof cx)) o.Clean(cx);
    }
    if (ctx) {
        o.P("\r\n-- registers --\r\n");
        const struct { const char* name; DWORD64 v; } regs[] = {{"RIP", ctx->Rip}, {"RSP", ctx->Rsp}, {"RBP", ctx->Rbp}, {"RAX", ctx->Rax},
            {"RBX", ctx->Rbx}, {"RCX", ctx->Rcx}, {"RDX", ctx->Rdx}, {"RSI", ctx->Rsi}, {"RDI", ctx->Rdi}, {"R8 ", ctx->R8}, {"R9 ", ctx->R9},
            {"R10", ctx->R10}, {"R11", ctx->R11}, {"R12", ctx->R12}, {"R13", ctx->R13}, {"R14", ctx->R14}, {"R15", ctx->R15}};
        for (int i = 0; i < 17; ++i) {
            const char* end = i == 2 ? "" : i == 6 || i == 10 || i == 14 || i == 16 ? "\r\n" : " ";
            if (crashupload::TextWord(regs[i].v)) o.P("%s (text)          %s", regs[i].name, end);  // Mod Forge puts this file into its reports
            else o.P("%s %016llx%s", regs[i].name, regs[i].v, end);
            if (i == 2) o.P(" EFLAGS %08lx\r\n", ctx->EFlags);
        }

        o.P("\r\n-- stack (module+offset; unwound with RtlVirtualUnwind) --\r\n");
        auto frame = [&](int i, DWORD64 rip) {
            char nm[64];
            uintptr_t off = 0;
            ModuleOf((void*)rip, &off, nm, sizeof(nm));
            o.P("#%02d 0x%016llx %s+0x%llx\r\n", i, rip, nm, (unsigned long long)off);
        };
        if (lf)  // walked at the fault: that stack is gone by now
            for (int i = 0; i < lf->nFrames; ++i) frame(i, lf->frames[i]);
        else crashcap::WalkStack(*ctx, 40, crashcap::Guard::Guarded, frame);
    }

    if (g_gavSeq) {  // #170698: newest AV in game code, caught by the game's own handler (popup path has no ep)
        GameAv g = g_gav;  // copy: a later AV may overwrite the slot while we print
        o.P("\r\n-- newest access violation in game code (first-chance, %ld seen this session; %lu ms before this report) --\r\n",
            (long)g_gavCount, (unsigned long)(GetTickCount() - g.tick));
        char tn[96] = "-";
        using GTD = HRESULT(WINAPI*)(HANDLE, PWSTR*);
        if (GTD gtd = (GTD)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription")) {
            if (HANDLE th = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, g.tid)) {
                PWSTR w = nullptr;
                if (SUCCEEDED(gtd(th, &w)) && w) {
                    if (w[0]) snprintf(tn, sizeof(tn), "%ls", w);
                    LocalFree(w);
                }
                CloseHandle(th);
            }
        }
        char nm[64];
        uintptr_t off = 0;
        ModuleOf(g.er.ExceptionAddress, &off, nm, sizeof(nm));
        o.P("thread:    %lu (%s)\r\naddress:   0x%llx = %s+0x%llx\r\n", (unsigned long)g.tid, tn,
            (unsigned long long)(uintptr_t)g.er.ExceptionAddress, nm, (unsigned long long)off);
        if (g.er.NumberParameters >= 2) {
            const char* k = g.er.ExceptionInformation[0] == 0 ? "read" : g.er.ExceptionInformation[0] == 1 ? "write" : "execute";
            o.P("access:    %s of 0x%llx\r\n", k, (unsigned long long)g.er.ExceptionInformation[1]);
        }
        const CONTEXT* x = &g.ctx;
        o.P("RIP %016llx RSP %016llx RBP %016llx EFLAGS %08lx\r\n", x->Rip, x->Rsp, x->Rbp, x->EFlags);
        o.P("RAX %016llx RBX %016llx RCX %016llx RDX %016llx\r\n", x->Rax, x->Rbx, x->Rcx, x->Rdx);
        o.P("RSI %016llx RDI %016llx R8  %016llx R9  %016llx\r\n", x->Rsi, x->Rdi, x->R8, x->R9);
        o.P("R10 %016llx R11 %016llx R12 %016llx R13 %016llx\r\n", x->R10, x->R11, x->R12, x->R13);
        o.P("R14 %016llx R15 %016llx\r\n", x->R14, x->R15);
        o.P("stack (unwound at the fault):\r\n");
        for (int i = 0; i < g.nFrames && i < kGavFrames; ++i) {
            char fm[64];
            uintptr_t fo = 0;
            ModuleOf((void*)g.frames[i], &fo, fm, sizeof(fm));
            o.P("#%02d 0x%016llx %s+0x%llx\r\n", i, g.frames[i], fm, (unsigned long long)fo);
        }
    }

    if (g_hbText) {  // #192866 freeze heartbeat: 1 line/s (CPU, busiest threads, memory, last frame); static data only
        static char hb[24 * 1024];
        size_t n = g_hbText(hb, sizeof hb, false);
        o.P("\r\n-- heartbeat (1 line/s, oldest first; Nioh3EngineFix-heartbeat.txt) --\r\n");
        if (n) o.W(hb, n);
        else o.P("  (no lines yet)\r\n");
        if (snapshot) {  // menu Report after a hang / hard reset: the last lines the previous session wrote (GH #272)
            n = g_hbText(hb, sizeof hb, true);
            if (n) {
                o.P("\r\n-- previous session heartbeat (its last lines; Nioh3EngineFix-heartbeat-prev.txt) --\r\n");
                o.W(hb, n);
            }
        }
    }

    o.P("\r\n-- last mod state --\r\n");
    LONG used = g_stateUsed;
    if (used > kStateSlots) used = kStateSlots;
    for (LONG i = 0; i < used; ++i)
        if (g_state[i].key[0]) {
            char line[kKeyLen + kValLen + 8];
            snprintf(line, sizeof line, "  %-24s %s\r\n", g_state[i].key, g_state[i].val);
            o.Clean(line);
        }
    if (!used) o.P("  (none published)\r\n");

    o.P("\r\n-- last log lines (oldest first) --\r\n");
    const LONG logHead = g_logHead;
    for (int i = 0; i < kLogLines; ++i) {
        const LogLine& l = g_logRing[(logHead + i) % kLogLines];
        if (!l.text[0]) continue;
        char bare[kLogLen], line[kLogLen + 48];
        const bool tagged = StripLogTags(l.text, bare, sizeof bare) != l.text;  // its own tag says whose it is
        snprintf(line, sizeof line, tagged || !l.mod[0] ? "  %s\r\n" : "  %s  (%s)\r\n", l.text, l.mod);
        o.Clean(line);
    }

    // A player's report has them here (a report that is too long loses its end: the module lists go first). A crash has them last.
    if (snapshot) WriteSettings(o);

    {
        o.P("\r\n-- module load/unload history (oldest first, ms since mod start; a module already gone appears only here; unloads before mod start not recorded) --\r\n");
        const LONG head = g_modHead;
        const LONG n = head < kModEvts ? head : kModEvts;
        if (!n) o.P("  (none recorded)\r\n");
        for (LONG k = 0; k < n; ++k) {
            const ModEvt& e = g_modEvt[(head - n + k) % kModEvts];
            o.P("  +%8lu %-6s 0x%016llx %8lx  %ls\r\n", (unsigned long)(e.tick - g_startTick), e.loaded ? "load" : "UNLOAD", (unsigned long long)e.base,
                (unsigned long)e.size, e.name);
        }
    }
    o.P("\r\n-- loaded modules --\r\n");
    crashcap::ForEachModule([&](HMODULE m) {
        wchar_t w[MAX_PATH];
        MODULEINFO mi{};
        if (!GetModuleFileNameW(m, w, MAX_PATH)) return;
        K32GetModuleInformation(GetCurrentProcess(), m, &mi, sizeof(mi));
        o.P("  0x%016llx %8lx", (unsigned long long)(uintptr_t)mi.lpBaseOfDll, mi.SizeOfImage);
        o.Path("  ", w);
        o.W("\r\n", 2);
    });
    // name what crashed. After everything it does not need (#94704): if the crash holds a lock this
    // needs, all of that is already on disk. Analyze itself is heap-free.
    if (er || ctx) {
        static char blame[16384];
        o.P("\r\n-- who crashed (best guess) --\r\n");
        crashblame::Analyze(er, ctx, blame, sizeof blame, nullptr, 0);
        o.Clean(blame);
    }
    if (!snapshot) {  // many files and the longest part: nothing that explains the crash waits for it
        FlushFileBuffers(o.f);
        WriteSettings(o);
    }
    o.P("\r\n(end of report)\r\n");
    FlushFileBuffers(o.f);
    CloseHandle(o.f);
    if (!laterSight) CopyFileW(path, latest, FALSE);  // -latest keeps the report with the stack
    if (q.kind == Kind::Crash && er) {
        wcsncpy_s(g_excReport, path, _TRUNCATE);
        g_excTick = GetTickCount();
    }

    bool dumpSkipped = false;
    if (g_dump && er && ctx && !lf) {  // opt-in minidump of the crashed state
        wchar_t dmp[MAX_PATH * 2];  // same name as its report (incl. the -N suffix), so two crashes in one second keep both dumps
        wcsncpy_s(dmp, path, _TRUNCATE);
        if (wchar_t* ext = wcsrchr(dmp, L'.')) wcscpy_s(ext, MAX_PATH * 2 - (ext - dmp), L".dmp");
        if (HMODULE dh = LoadLibraryW(L"dbghelp.dll")) {
            using MDW = BOOL(WINAPI*)(HANDLE, DWORD, HANDLE, int, void*, void*, void*);
            if (const MDW MiniDumpWriteDump = (MDW)GetProcAddress(dh, "MiniDumpWriteDump")) {
                // It suspends every other thread inside dbghelp: not while a patcher has threads stopped (freeze_guard.h). One second
                // only: the crash may have hit the thread that holds the guard, and a report never waits for that.
                const codepatch::FreezeGuard freeze(1000);
                HANDLE df = !freeze ? INVALID_HANDLE_VALUE : CreateFileW(dmp, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (!freeze) dumpSkipped = true;
                if (df != INVALID_HANDLE_VALUE) {
                    struct { DWORD ThreadId; EXCEPTION_POINTERS* ExceptionPointers; BOOL ClientPointers; } mei = {faultTid, &g_req.ep, FALSE};
                    MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), df, 0x00000001 /*MiniDumpWithDataSegs*/ | 0x00000004 /*WithHandleData*/ | 0x00001000 /*WithThreadInfo*/, &mei, nullptr, nullptr);
                    CloseHandle(df);
                }
            }
        }
    }
    if (snapshot) WideCharToMultiByte(CP_UTF8, 0, path, -1, g_lastSnapshot, sizeof g_lastSnapshot, nullptr, nullptr);
    if (g_log) g_log("CRASHREPORT: wrote %ls (%s)", path, reason);
    if (dumpSkipped && g_log) g_log("CRASHREPORT: no minidump: a patch was being written when the game crashed (code guard not free within 1 s)");
    return true;
}

bool IsPopup(const Req& q) { return !q.hasEp && strncmp(q.reason, "error popup shown", 17) == 0; }

// Writes a crash unless this start has it already or has written enough (crash_budget_calc.h). False: skipped, so nothing to upload either.
bool WriteCrash(const Req& q) {
    static crash_budget::Budget budget;
    static bool said = false;
    const crash_budget::Kind kind = q.hasEp ? crash_budget::Kind::Exception : IsPopup(q) ? crash_budget::Kind::Popup : crash_budget::Kind::Other;
    const auto id = [&]() -> uint64_t {
        if (kind == crash_budget::Kind::Popup) return crash_budget::PopupId(q.reason);
        if (kind == crash_budget::Kind::Other) return 0;
        DWORD64 frames[kGavFrames];
        const int n = UnwindFrames(q.ctxCopy, frames, kGavFrames);
        return crash_budget::ExceptionId(q.erCopy.ExceptionCode, (uint64_t)(uintptr_t)q.erCopy.ExceptionAddress, frames, n);
    };
    if (budget.First()) {  // its file before anything else, the stack walk for the id included
        const bool written = WriteReport(q);
        budget.Done(kind, id(), written);
        return true;
    }
    const uint64_t me = id();
    const crash_budget::Verdict v = budget.Ask(kind, me);
    if (v == crash_budget::Verdict::Write) {
        budget.Done(kind, me, WriteReport(q));
        return true;
    }
    if (!said && g_log)
        g_log("CRASHREPORT: not written: %s (%s; %d crash files since the game started). More skipped ones are not logged.", q.reason,
              v == crash_budget::Verdict::Same ? "the same crash is on the disk already" : "enough for one start", budget.Tried());
    said = true;
    return false;
}

// The states about the start (perf/startwatch.cpp) go into the record too: start_* while the game may still be starting, alloc_* always.
void StartFacts() {
    static char text[6][kKeyLen + kValLen + 8];  // the crash path: no allocation
    const char* line[6];
    int n = 0;
    LONG used = g_stateUsed;
    if (used > kStateSlots) used = kStateSlots;
    for (LONG i = 0; i < used && n < 6; ++i) {
        const StateSlot& s = g_state[i];
        if (strncmp(s.key, "alloc_", 6) != 0 && (strncmp(s.key, "start_", 6) != 0 || GetTickCount() - g_startTick > 180000)) continue;
        snprintf(text[n], sizeof text[n], "%s: %s", s.key, s.val);
        line[n] = text[n];
        ++n;
    }
    crashupload::SetFacts(line, n);
}

DWORD WINAPI Writer(LPVOID) {  // fresh stack: survives a stack overflow in the faulting thread
    for (;;) {
        if (WaitForSingleObject(g_evGo, INFINITE) != WAIT_OBJECT_0) return 0;
        const bool crash = g_req.kind == Kind::Crash && WriteCrash(g_req);
        if (g_req.kind != Kind::Crash) WriteReport(g_req);
        if (crash) {  // automatic crash upload (crashupload.cpp, #64881): JSON record to pending\, then one short send
            crashupload::RingLine ring[kLogLines];
            const LONG head = g_logHead;
            for (int i = 0; i < kLogLines; ++i) {
                const LogLine& l = g_logRing[(head + i) % kLogLines];
                ring[i] = {l.mod, l.text};
            }
            // GH #234: the engine's "Fatal error" box comes from its own handler, so a popup report has no exception of its own and
            // the upload had no module+offset, registers or stack (the local report already prints the caught AV, #170698). When the
            // game caught an access violation in its code just before the box, upload that fault: the record then gets the real
            // signature (module+offset+code, so it groups with unhandled crashes at the same spot), registers and an unwound stack.
            const EXCEPTION_RECORD* uer = g_req.hasEp ? &g_req.erCopy : nullptr;
            const CONTEXT* uctx = g_req.hasEp ? &g_req.ctxCopy : nullptr;
            static GameAv s_up;  // static: CONTEXT is large and this thread must survive a stack-overflow report
            char ureason[sizeof g_req.reason];
            CopyTrunc(ureason, sizeof ureason, g_req.reason);
            // Not after a record that already had an exception (the unhandled-AV path: Filter uploads it, then the engine/WER box
            // appears): that popup is its follow-up and crashupload drops it only while it carries no exception (#192567).
            if (IsPopup(g_req) && !crashupload::ExceptionRecordedRecently() &&
                PopupUsesGameAv(GetTickCount(), g_gav.tick, g_gavSeq)) {
                s_up = g_gav;
                uer = &s_up.er;
                uctx = &s_up.ctx;
                snprintf(ureason, sizeof ureason, "%.*s (AV the game caught %lu ms before)", (int)(sizeof ureason - 48), g_req.reason,
                         (unsigned long)(GetTickCount() - s_up.tick));
            }
            StartFacts();
            crashupload::OnCrash(ureason, uer, uctx, ring, kLogLines, 4000);
        }
        InterlockedIncrement(&g_wrote);
        SetEvent(g_evDone);
        InterlockedExchange(&g_inReport, 0);  // here, not by the caller: one that gave up waiting must not let the next one change g_req
    }
}

// Hands one report to the helper thread and waits for it (max waitMs). A crash waits for a snapshot that is being written; a second crash
// waits until the first is written (its thread would end the process) and is not reported. True = written in time.
bool Submit(const char* reason, const EXCEPTION_POINTERS* ep, DWORD waitMs, Kind kind = Kind::Crash, int fault = -1) {
    if (!g_evGo || GetCurrentThreadId() == g_writerTid) return false;
    const DWORD t0 = GetTickCount();
    for (;;) {
        const LONG was = InterlockedCompareExchange(&g_inReport, kind == Kind::Crash ? 1 : 2, 0);
        if (was == 0) break;
        if (kind != Kind::Crash) return false;
        while (g_inReport == was && GetTickCount() - t0 < waitMs) Sleep(5);
        if (was == 1 || GetTickCount() - t0 >= waitMs) return false;
    }
    scrub::Mine(reason, g_req.reason, sizeof g_req.reason);
    CopyTrunc(g_req.reason, sizeof g_req.reason, g_req.reason);  // one line
    g_req.kind = kind;
    g_req.fault = fault;
    g_req.tid = GetCurrentThreadId();
    g_req.hasEp = ep && ep->ExceptionRecord && ep->ContextRecord;
    if (g_req.hasEp) {
        g_req.ep = *ep;
        g_req.erCopy = *ep->ExceptionRecord;
        g_req.ctxCopy = *ep->ContextRecord;
        g_req.ep.ExceptionRecord = &g_req.erCopy;
        g_req.ep.ContextRecord = &g_req.ctxCopy;
    }
    const LONG before = g_wrote;
    ResetEvent(g_evDone);  // of a caller that gave up waiting
    SetEvent(g_evGo);
    const DWORD t1 = GetTickCount();
    while (g_wrote == before && GetTickCount() - t1 < waitMs) WaitForSingleObject(g_evDone, 50);  // the count decides, not the event
    return g_wrote != before;
}

// The game may set a filter of its own after ours, which would then be the only one that runs: Arm again puts ours in front (filter_chain_calc.h).
LONG WINAPI Filter(EXCEPTION_POINTERS* ep) {
    char why[160];
    DWORD c = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0;
    snprintf(why, sizeof(why), "unhandled exception 0x%08lX %s", c, ExcName(c));
    return g_chain.Run(GetCurrentThreadId(), [&] { Submit(why, ep, 8000); }, [&](LPTOP_LEVEL_EXCEPTION_FILTER older) { return older(ep); });
}
void ArmFilter() {
    if (g_chain.Arm(&Filter, [](LPTOP_LEVEL_EXCEPTION_FILTER f) { return SetUnhandledExceptionFilter(f); }) && g_log)
        g_log("CRASHREPORT: crash filter set, %d other in line behind it", g_chain.Older());
}
// Once when all mods are loaded, then once a minute for the first ten minutes: the game's own start is over by then.
void RearmFilter() {
    static DWORD last = 0;
    static bool loaded = false;
    const DWORD now = GetTickCount();
    if (!loaded && g_core && g_core->ctx_get(N3CTX_LOADER_DONE, 0) != 0) loaded = true;
    else if (now - g_startTick > 600000 || now - last < 60000) return;
    last = now;
    ArmFilter();
}

// The files for modules that faulted while they were loaded: nobody waits for them, and they are never uploaded.
DWORD WINAPI LoadFaultThread(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    for (;;) {
        WaitForSingleObject(loadfaults::g_event, INFINITE);
        for (int i = 0; i < loadfaults::kKeep; ++i) {
            loadfaults::Fault& f = loadfaults::g_fault[i];
            if (f.state != 2) continue;
            char why[160];
            snprintf(why, sizeof why, "%s faulted in %s: 0x%08lX %s", f.module, loadfaults::PhaseName(f.phase), f.code, ExcName(f.code));
            for (int t = 0; t < 100 && !Submit(why, nullptr, 10000, Kind::LoadFault, i); ++t) Sleep(200);  // behind whatever is being written
            InterlockedExchange(&f.state, 3);
        }
    }
}

void __cdecl OnSignalAbort(int) {
    Submit("abort() / SIGABRT (CRT abort path)", nullptr, 8000);
    TerminateProcess(GetCurrentProcess(), 3);
}
void __cdecl OnTerminate() {
    Submit("std::terminate (unhandled C++ exception / noexcept violation)", nullptr, 8000);
    TerminateProcess(GetCurrentProcess(), 3);
}
void __cdecl OnInvalidParam(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t) {
    Submit("CRT invalid parameter handler", nullptr, 8000);
    TerminateProcess(GetCurrentProcess(), 0xC000000D);
}
void __cdecl OnPurecall() {
    Submit("CRT pure virtual call", nullptr, 8000);
    TerminateProcess(GetCurrentProcess(), 3);
}

// "Fatal error" popup path: the engine's fatal handler (18956D0) and the crash box sit in a MODAL dialog on the main thread, so
// the process is alive and no exception reaches the filter. A watcher thread looks for a visible message box of this process
// once a second and writes one report per distinct dialog title, quoting the title and the static text (UTF-8).
// GH #214: only a MESSAGE BOX counts (a #32770 whose children are all Static/Button: icon, text, buttons). Other #32770
// dialogs in the game process - the shell "Select Folder" / file pickers another mod or overlay opens (Edit, ComboBoxEx32,
// DirectUIHWND, SysTreeView32, ...) - are not errors; a Turkish "Klasor Sec" folder picker was uploaded as a crash.
}  // namespace

// GH #234: a popup report uploads the game-caught AV only when it is fresh (the engine shows its box right after the fault; an
// older AV the game handled and survived is not this crash). seq = captures stored so far (0 = none).
bool PopupUsesGameAv(unsigned long nowTick, unsigned long avTick, long seq) {
    return seq > 0 && nowTick - avTick <= kPopupAvMaxAgeMs;
}

bool PopupLine(void* hwnd, char* out, size_t cap) {
    HWND w = (HWND)hwnd;
    if (!out || cap == 0) return false;
    out[0] = 0;
    wchar_t cls[64] = {};
    GetClassNameW(w, cls, 64);
    if (wcscmp(cls, L"#32770") != 0) return false;
    wchar_t title[160] = {}, text[256] = {};
    GetWindowTextW(w, title, 160);
    if (wcscmp(title, n3box::kTitle) == 0) return false;  // ours ("a file is missing"), not the game's
    int buttons = 0;
    for (HWND ch = GetWindow(w, GW_CHILD); ch; ch = GetWindow(ch, GW_HWNDNEXT)) {
        wchar_t cc[32] = {};
        GetClassNameW(ch, cc, 32);
        if (wcscmp(cc, L"Button") == 0) { ++buttons; continue; }
        if (wcscmp(cc, L"Static") != 0) return false;  // not a message box (folder/file picker, property sheet, ...)
        wchar_t t[200] = {};
        GetWindowTextW(ch, t, 200);
        if (t[0] && !text[0]) wcsncpy_s(text, t, _TRUNCATE);
    }
    if (buttons == 0) return false;
    char t8[480] = {}, x8[768] = {};
    WideCharToMultiByte(CP_UTF8, 0, title, -1, t8, (int)sizeof t8 - 1, nullptr, nullptr);
    WideCharToMultiByte(CP_UTF8, 0, text, -1, x8, (int)sizeof x8 - 1, nullptr, nullptr);
    snprintf(out, cap, "%s | %s", t8, x8);
    // One line, here and not in the callers: NextPopup kept a one-line copy but compared it with the raw text, so the game's box (it has
    // line breaks) was a new one every second.
    for (char* p = out; *p; ++p) if ((unsigned char)*p < 32) *p = ' ';  // control chars only; UTF-8 bytes stay (#214)
    return true;
}

namespace {

struct PopupScan { PopupsSeen* seen; char* line; size_t cap; };
BOOL CALLBACK EnumWnd(HWND w, LPARAM lp) {
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(w)) return TRUE;
    PopupScan* ps = (PopupScan*)lp;
    if (!PopupLine(w, ps->line, ps->cap)) return TRUE;
    for (const char* s : ps->seen->line)
        if (strncmp(s, ps->line, sizeof ps->seen->line[0] - 1) == 0) { ps->line[0] = 0; return TRUE; }  // reported: one behind it may be new
    return FALSE;
}

}  // namespace

bool NextPopup(PopupsSeen& seen, char* line, size_t cap) {
    line[0] = 0;
    PopupScan ps = {&seen, line, cap};
    EnumWindows(EnumWnd, (LPARAM)&ps);
    if (!line[0]) return false;
    CopyTrunc(seen.line[seen.next], sizeof seen.line[0], line);
    seen.next = (seen.next + 1) % PopupsSeen::kMax;
    return true;
}

namespace {

DWORD WINAPI PopupWatcher(LPVOID) {
    static PopupsSeen seen;
    char cur[400];
    for (;;) {
        Sleep(1000);
        RearmFilter();
        if (!NextPopup(seen, cur, sizeof cur)) continue;
        char why[480];
        snprintf(why, sizeof(why), "error popup shown: %s", cur);
        CopyTrunc(g_fatalTitle, sizeof(g_fatalTitle), cur);
        SetState("last_popup", g_fatalTitle);
        // False while the exception behind this box is still being written: the box is seen only once, so its record waits for that.
        for (int t = 0; t < 5 && !Submit(why, nullptr, 8000); ++t) Sleep(200);
    }
}

// ---- forced-crash hook (pc tests the three report paths with this) ---------------------------------------------------------
volatile int g_testSink = 0;
#pragma warning(push)
#pragma warning(disable : 4717)  // recursive on all paths: intended
int __declspec(noinline) Recurse(int n) {
    volatile char pad[1024];
    pad[0] = (char)n;
    return Recurse(n + 1) + pad[0];
}
#pragma warning(pop)

struct TestArgs { int mode; int delaySec; };
DWORD WINAPI TestThread(LPVOID p) {
    TestArgs a = *(TestArgs*)p;
    delete (TestArgs*)p;
    Sleep((DWORD)a.delaySec * 1000);
    if (g_log) g_log("CRASHREPORT: CrashTest=%d firing now", a.mode);
    SetState("crash_test", "firing");
    switch (a.mode) {
        case 1: *(volatile int*)nullptr = 1; break;                                      // access violation (write to 0)
        case 2: g_testSink = Recurse(0); break;                                          // stack overflow
        case 3: abort(); break;                                                          // abort() path
        case 4: MessageBoxW(nullptr, L"Fatal error (CrashTest 4: simulated engine fatal popup)", L"Nioh 3", MB_OK | MB_ICONERROR); break;
        case 5: throw 42;                                                                // no handler on this thread: std::terminate
        case 6: { wchar_t b[2]; wcscpy_s(b, 2, L"too long"); } break;                    // invalid parameter handler
    }
    return 0;
}

}  // namespace

bool LoadFault(const N3ReportFault* f) {
    return loadfaults::Keep(f, [](const CONTEXT& c, DWORD64* out, int cap) { return UnwindFrames(c, out, cap); });
}
bool SubmitCrash(const N3ReportCrash* c) {
    if (!c || c->size < sizeof(N3ReportCrash)) return false;
    char why[160];
    snprintf(why, sizeof why, "%s in %s", c->reason ? c->reason : "stopped itself", c->module ? c->module : "a mod");
    EXCEPTION_POINTERS ep = {static_cast<EXCEPTION_RECORD*>(const_cast<void*>(c->record)), static_cast<CONTEXT*>(const_cast<void*>(c->context))};
    // An abort() raises no exception (shared/n3abort.h sends its place in the code only): give it a record, so that the report has the module,
    // the registers and the stack. Not right after a reported exception: then it is the end of that crash, which the first report explains.
    EXCEPTION_RECORD made{};
    if (!ep.ExceptionRecord && ep.ContextRecord && !crashupload::ExceptionRecordedRecently() && !(g_excReport[0] && GetTickCount() - g_excTick < 60000)) {
        made.ExceptionCode = 0x40000015;  // STATUS_FATAL_APP_EXIT
        made.ExceptionFlags = EXCEPTION_NONCONTINUABLE;
        made.ExceptionAddress = (void*)ep.ContextRecord->Rip;
        ep.ExceptionRecord = &made;
    }
    return Submit(why, ep.ExceptionRecord && ep.ContextRecord ? &ep : nullptr, c->wait_ms < 8000 ? c->wait_ms : 8000);
}

bool Snapshot(char* pathOut, unsigned cap) {
    if (pathOut && cap) pathOut[0] = 0;
    if (!g_evGo) return false;
    g_lastSnapshot[0] = 0;
    if (!Submit("manual snapshot (menu Report row)", nullptr, 10000, Kind::Snapshot)) return false;
    if (!g_lastSnapshot[0]) return false;
    if (pathOut && cap) snprintf(pathOut, cap, "%s", g_lastSnapshot);
    return true;
}
const char* ReportUrl() { return g_url; }
bool CopyReportUrl() {
    const size_t n = strlen(g_url) + 1;
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n);
    if (!h) return false;
    if (void* p = GlobalLock(h)) { memcpy(p, g_url, n); GlobalUnlock(h); } else { GlobalFree(h); return false; }
    bool ok = false;
    if (OpenClipboard(nullptr)) {
        EmptyClipboard();
        ok = SetClipboardData(CF_TEXT, h) != nullptr;
        CloseClipboard();
    }
    if (!ok) GlobalFree(h);
    return ok;
}
void OpenReportUrl() {
    wchar_t w[320];
    MultiByteToWideChar(CP_UTF8, 0, g_url, -1, w, 320);
    shellopen::Open(w);  // not ShellExecute: a browser started from the game keeps Steam's game id (Steam: "already running")
}
void OpenReports() { shellopen::Open(L"https://" N3_REPORTS_PUBLIC); }
void OpenReportFolder(const char* path) {
    wchar_t target[MAX_PATH * 2]{};
    if (path && path[0]) MultiByteToWideChar(CP_UTF8, 0, path, -1, target, MAX_PATH * 2);
    if (!target[0] && g_dir[0]) wcsncpy_s(target, g_dir, _TRUNCATE);
    if (!target[0]) return;
    const DWORD attr = GetFileAttributesW(target);
    const bool folder = attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
    shellopen::Open(target, !folder);  // clean environment, see shellopen.h
}

void SetState(const char* key, const char* value) {
    if (!key) return;
    char k[kKeyLen], v[kValLen];
    CopyTrunc(k, sizeof(k), key);
    scrub::Mine(value, v, sizeof v);  // before the cut
    LONG n = g_stateUsed;
    if (n > kStateSlots) n = kStateSlots;
    for (LONG i = 0; i < n; ++i)
        if (strcmp(g_state[i].key, k) == 0) { CopyTrunc(g_state[i].val, kValLen, v); return; }
    LONG idx = InterlockedIncrement(&g_stateUsed) - 1;
    if (idx >= kStateSlots) return;
    CopyTrunc(g_state[idx].val, kValLen, v);
    CopyTrunc(g_state[idx].key, kKeyLen, k);
}

void SetStateF(const char* key, const char* fmt, ...) {
    char b[kValLen * 4];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    SetState(key, b);
}

void NoteLog(const char* module, const char* line) {
    LONG i = (InterlockedIncrement(&g_logHead) - 1) % kLogLines;
    if (i < 0) i += kLogLines;
    LogLine& l = g_logRing[i];
    CopyTrunc(l.mod, sizeof l.mod, module);
    scrub::Mine(line, l.text, kLogLen);  // before the cut: "...\\run\\media\\" at its end says no more whose name follows
    for (char* p = l.text; *p; ++p) if (*p == '\n' || *p == '\r') *p = ' ';
    for (size_t n = strlen(l.text); n && l.text[n - 1] == ' '; --n) l.text[n - 1] = 0;
}

void Start(const StartInfo& info) {
    g_log = info.log;
    g_core = info.core;
    g_startTick = GetTickCount();
    if (info.dir) wcsncpy_s(g_dir, info.dir, _TRUNCATE);
    g_base = info.base;
    g_known = info.knownBuild;
    crashblame::Prepare();  // paths + ntdll lookups now, not on the crash path (#94704)
    int on = info.iniPath ? (int)GetPrivateProfileIntW(L"Debug", L"CrashReport", 1, info.iniPath) : 1;
    int test = info.iniPath ? (int)GetPrivateProfileIntW(L"Debug", L"CrashTest", 0, info.iniPath) : 0;
    if (!test && info.iniPath && GetPrivateProfileIntW(L"Debug", L"ForceCrashTest", 0, info.iniPath) != 0) test = 1;  // #64881 alias
    roster::Seed();  // before the uploader: its records name our mods too, also with CrashReport = 0
    {  // automatic crash upload (#64881): pending records from an earlier crash are sent even when CrashReport = 0
        crashupload::StartInfo cu;
        cu.log = info.log;
        cu.iniPath = info.iniPath;
        cu.dir = info.dir;
        cu.base = info.base;
        cu.knownBuild = info.knownBuild;
        cu.modVersion = info.modVersion ? info.modVersion : "";
        cu.testMode = test;
        crashupload::Start(cu);
    }
    int delay = info.iniPath ? (int)GetPrivateProfileIntW(L"Debug", L"CrashTestDelaySec", 30, info.iniPath) : 30;
    g_dump = info.iniPath && GetPrivateProfileIntW(L"Debug", L"CrashDump", 0, info.iniPath) != 0;
    if (info.iniPath) {
        wchar_t wu[300] = {};
        GetPrivateProfileStringW(L"Report", L"Url", L"", wu, 300, info.iniPath);
        if (wu[0]) WideCharToMultiByte(CP_UTF8, 0, wu, -1, g_url, sizeof(g_url), nullptr, nullptr);
    }
    if (!on) {
        if (g_log) g_log("CRASHREPORT: off ([Debug] CrashReport = 0)");
        return;
    }
    RegisterModHistory();
    devremoved::Start(info.iniPath, false);  // [Debug] Dred (default 1 page fault, 2 + breadcrumbs); before the game's device exists
    if (HANDLE h = CreateThread(nullptr, 128 * 1024, ExeShaThread, nullptr, 0, nullptr)) CloseHandle(h);
    if (info.iniPath) wcsncpy_s(g_iniPath, info.iniPath, _TRUNCATE);
    g_evGo = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_evDone = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    loadfaults::g_event = CreateEventW(nullptr, FALSE, TRUE, nullptr);  // set: a fault may be kept already
    if (!g_evGo || !g_evDone) return;
    if (HANDLE h = CreateThread(nullptr, 256 * 1024, Writer, nullptr, 0, &g_writerTid)) CloseHandle(h);
    if (HANDLE h = loadfaults::g_event ? CreateThread(nullptr, 64 * 1024, LoadFaultThread, nullptr, 0, nullptr) : nullptr) CloseHandle(h);
    if (HANDLE h = CreateThread(nullptr, 64 * 1024, PopupWatcher, nullptr, 0, nullptr)) CloseHandle(h);
    if (HANDLE h = CreateThread(nullptr, 256 * 1024, SpecsThread, nullptr, 0, nullptr)) CloseHandle(h);
    if (HANDLE h = CreateThread(nullptr, 64 * 1024, ReportCtxThread, nullptr, 0, nullptr)) CloseHandle(h);
    ArmFilter();
    g_imgEnd = g_base ? ImageEnd(g_base) : 0;
    if (g_imgEnd) AddVectoredExceptionHandler(0, GameAvVeh);  // last in the chain: guards that fix an AV and continue run first
    signal(SIGABRT, OnSignalAbort);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);  // our handler reports; no CRT message box in front of it
    std::set_terminate(OnTerminate);
    _set_invalid_parameter_handler(OnInvalidParam);
    _set_purecall_handler(OnPurecall);
    SetState("crashreport", "armed");
    if (g_log) g_log("CRASHREPORT: armed (dir %ls, dump %d, test %d, DRED %d %s)", g_dir, g_dump ? 1 : 0, test, devremoved::Mode(),
                     devremoved::ModeName(devremoved::Mode()));
    if (test > 0 && test <= 6) {
        if (delay < 0) delay = 0;
        if (HANDLE h = CreateThread(nullptr, 0, TestThread, new TestArgs{test, delay}, 0, nullptr)) CloseHandle(h);
        if (g_log) g_log("CRASHREPORT: CrashTest=%d scheduled in %d s", test, delay);
    }
}

void SetHeartbeatText(size_t (*fn)(char* out, size_t cap, bool previous)) { g_hbText = fn; }

}  // namespace crashreport

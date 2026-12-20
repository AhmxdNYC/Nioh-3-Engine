// crashreport.cpp - see crashreport.h.
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "advapi32.lib")
#include "crashreport.h"
#include "crashupload.h"
#include "crashblame.h"
#include "crashcapture.h"
#include "crashredact.h"
#include "../Nioh3EngineFix/src/mod_roster.h"
#include "build_name_calc.h"  // GH #293: the build the exe base line names
#include "supported_calc.h"  // report #300: "supported:" follows the pattern checks, not the build table
#include "roster_dirs.h"  // GH #293: layout-2 module folders for the sha list / settings sections
#include "devremoved.h"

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
#include "../Nioh3EngineFix/src/shellopen.h"
#include "../shared/pattern_skip.h"  // report #300: the skipped-line counts behind "supported:"

namespace crashreport {
namespace {

constexpr int kStateSlots = 32, kKeyLen = 24, kValLen = 96, kLogLines = 48, kLogLen = 200;

struct StateSlot { char key[kKeyLen]; char val[kValLen]; };
StateSlot g_state[kStateSlots];
volatile LONG g_stateUsed = 0;
char g_logRing[kLogLines][kLogLen];
volatile LONG g_logHead = 0;

void (*g_log)(const char*, ...) = nullptr;
HMODULE g_self = nullptr;
uintptr_t g_base = 0;
bool g_known = false, g_dump = false;
wchar_t g_dir[MAX_PATH * 2];
char g_shaText[1536];      // "Nioh3X.asi sha256 ... size ..." lines, computed once at Start
DWORD g_startTick = 0;
char g_fatalTitle[160];
char g_url[300] = "https://nioh3-mod-feedback.vercel.app";  // [Report] Url (placeholder: the feedback site)
bool g_urlOpen = false;
char g_lastSnapshot[MAX_PATH * 2];
// #171640: newest crash report that holds an exception record + stack. The popup watcher reports the same crash ~1 s later
// with no exception pointers; it used to reuse the same <date>-<time> file name (CREATE_ALWAYS) and so erased the stack of
// the C++ throw behind the "Fatal error" box (MPCS title crash on PC2, 12-03). Now every report gets its own file, the
// popup report names the earlier one, and -latest keeps the one with the stack.
wchar_t g_excReport[MAX_PATH * 2];
DWORD g_excTick = 0;

// hand-off to the helper thread (own stack): filled by the faulting thread, consumed by Writer()
HANDLE g_evGo = nullptr, g_evDone = nullptr;
struct Req {
    char reason[160];
    EXCEPTION_POINTERS ep;      // pointers only valid while the faulting thread waits
    bool hasEp = false;
    bool snapshot = false;      // menu Report row: files are Nioh3EngineFix-report-*, title says so
    DWORD tid = 0;
    EXCEPTION_RECORD erCopy;
    CONTEXT ctxCopy;
} g_req;
volatile LONG g_inReport = 0;
volatile LONG g_written = 0;
LPTOP_LEVEL_EXCEPTION_FILTER g_prevFilter = nullptr;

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
        static unsigned char buf[1 << 16];
        DWORD n = 0;
        while (ReadFile(f, buf, sizeof(buf), &n, nullptr) && n) { BCryptHashData(h, buf, n, 0); total += n; }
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
    if (reason == 1 && d->FullDllName && d->FullDllName->Buffer && d->BaseDllName && d->BaseDllName->Buffer)  // GH #293
        roster_dirs::Note(d->FullDllName->Buffer, d->FullDllName->Length / sizeof(wchar_t), d->BaseDllName->Buffer,
                          d->BaseDllName->Length / sizeof(wchar_t));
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
    // Never unregistered: safe only because EngineFix is never FreeLibrary'd (the callback must live as long as the process).
    // History starts here (Start): unloads before Start are not recorded; earlier loads still show in "loaded modules".
    if (reg && reg(0, OnModEvent, nullptr, &cookie) >= 0 && g_log) g_log("CRASHREPORT: module load/unload history armed");
}

// Nioh3.exe size + sha256, hashed once on a low-priority thread (not at Start: the file is ~100 MB)
char g_exeText[512];
volatile LONG g_exeDone = 0;
DWORD WINAPI ExeShaThread(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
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

void ComputeShas() {  // Start-time and the menu Report snapshot, never from the crash path
    g_shaText[0] = 0;
    size_t used = 0;
    roster_dirs::Seed();
    for (int i = 0; i < mod_roster::kIniN; ++i) {
        const mod_roster::Mod& m = *mod_roster::ByIniOrder(i);
        // GH #293: layout 2 hashes the loaded Mods\<Name>\<base>.dll (the root .asi only in layout 1)
        const wchar_t* mf = roster_dirs::ModFile(m);
        const std::wstring p = mf ? std::wstring(mf) : std::wstring(g_dir) + m.asi;
        const wchar_t* nm = p.c_str();
        for (const wchar_t* q = nm; *q; ++q) if (*q == L'\\' || *q == L'/') nm = q + 1;
        unsigned long long sz = 0;
        std::string sha = Sha256File(p.c_str(), &sz);
        if (sha.empty()) continue;
        int n = snprintf(g_shaText + used, sizeof(g_shaText) - used, "  %ls  sha256 %s  (%llu bytes)\n", nm, sha.c_str(), sz);
        if (n > 0) used += (size_t)n;
        if (used + 200 >= sizeof(g_shaText)) break;
    }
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
};

const char* ExcName(DWORD c) { return crashcap::ExcName(c, crashcap::NameStyle::Report); }

// ---- report extras (Linux test #ab2e42d4): system specs, mod / Training / Boss Rematch settings, summoned bosses -------------
// Specs port the Boss Rematch specs.txt (pc/report-specs 96611268): no user/computer name, paths, serials or network ids.
wchar_t g_iniPath[MAX_PATH * 2];
size_t (*g_perfText)(char*, size_t, bool) = nullptr;  // #97638 perfsnap::Text
size_t (*g_hbText)(char*, size_t, bool) = nullptr;    // #192866 heartbeat::Text
size_t (*g_loadText)(char*, size_t, bool) = nullptr;  // assetlog::LoadTimesText
size_t (*g_assetText)(char*, size_t, bool) = nullptr; // assetlog::AssetText
char g_installText[160] = "";  // GH #298 SetInstallText
crashredact::Table g_redact;       // Report profile: USERNAME / COMPUTERNAME / USERPROFILE -> <redacted> in copied settings
char g_specs[4096];
volatile LONG g_specsReady = 0;

std::string Utf8(const wchar_t* w) {
    char b[1024];
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, b, sizeof(b), nullptr, nullptr);
    return n > 0 ? std::string(b) : std::string();
}
// Specs parts (rewrite split of Specs, cx-pc #161012): each appends its lines to o in the original order.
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

// 0 = Training not loaded, 1 = no FightLog export (skip the section), 2 = written, -1 = the read faulted.
// SEH stays in this function: plain C only, same rule as TrainingState.
int ReadFightLog(char* buf, int cap) {
    if (!buf || cap <= 0) return 0;
    buf[0] = 0;
    HMODULE trm = mod_roster::Handle(mod_roster::Training());
    if (!trm) return 0;
    auto flog = (int (*)(char*, int))GetProcAddress(trm, "Nioh3Training_FightLog");
    if (!flog) return 1;
    __try {
        flog(buf, cap);
        return 2;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        buf[0] = 0;
        return -1;
    }
}

// TrainingState parts: each module's exports read under its own SEH guard (add = TrainingState's appender;
// plain C types only here too)
template <class Add>
void TsTraining(HMODULE tr, Add& add) {
    auto ver = (int (*)())GetProcAddress(tr, "Nioh3Training_Version");
    auto mode = (int (*)())GetProcAddress(tr, "Nioh3Training_SessionMode");
    auto act = (int (*)())GetProcAddress(tr, "Nioh3Training_SessionActive");
    auto cnt = (int (*)())GetProcAddress(tr, "Nioh3Training_SlotCount");
    auto chr = (uint32_t (*)(int))GetProcAddress(tr, "Nioh3Training_SlotChr");
    auto name = (int (*)(uint32_t, char*, int))GetProcAddress(tr, "Nioh3Training_BossName");
    auto vit = (int (*)(int, uint64_t*, uint64_t*, float*, float*, int*))GetProcAddress(tr, "Nioh3Training_BossVitalsGet");
    __try {
        const int m = mode ? mode() : -1, a = act ? act() : -1;
        add("  Training version %d, session %s, active bits %d (1 session, 2 summoned boss alive)\r\n", ver ? ver() : -1,
            m == 1 ? "Boss Match" : m == 2 ? "Practice" : m == 0 ? "none" : "?", a);
        const int n = cnt ? cnt() : 0;
        int alive = 0;
        for (int s = 0; s < n && s < 8; ++s) {
            const uint32_t c = chr ? chr(s) : 0;
            if (!c) continue;
            ++alive;
            char nm[96] = "?";
            if (name) name(c, nm, (int)sizeof(nm));
            uint64_t hc = 0, hm = 0;
            float kc = 0, km = 0;
            int cfg[4] = {0, 0, 100, 100};
            const int live = vit ? vit(s, &hc, &hm, &kc, &km, cfg) : -2;
            add("  summoned boss %c: %s (chr 0x%08X) HP %llu/%llu Ki %.0f/%.0f live %d, infHP %d infKi %d HP%% %d Ki%% %d\r\n", 'A' + s, nm, c,
                (unsigned long long)hc, (unsigned long long)hm, kc, km, live, cfg[0], cfg[1], cfg[2], cfg[3]);
        }
        if (!alive) add("  summoned bosses: none (%d slots)\r\n", n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        add("  (Training state read faulted)\r\n");
    }
}
template <class Add>
void TsRematch(HMODULE br, Add& add) {
    auto ver = (const char* (*)())GetProcAddress(br, "Nioh3BossRematch_Version");
    auto inm = (int (*)())GetProcAddress(br, "Nioh3BossRematch_InMatch");
    __try {
        const char* v = ver ? ver() : nullptr;
        add("  Boss Rematch version %s, in match %d\r\n", v ? v : "?", inm ? inm() : -1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        add("  (Boss Rematch state read faulted)\r\n");
    }
}

// Training / Boss Rematch state through their exports. SEH-guarded: plain C types only in this function.
void TrainingState(char* out, size_t cap) {
    out[0] = 0;
    size_t used = 0;
    auto add = [&](const char* fmt, auto... args) {
        if (used + 1 >= cap) return;
        int n = snprintf(out + used, cap - used, fmt, args...);
        if (n > 0) used += (size_t)n < cap - used ? (size_t)n : cap - used - 1;
    };
    HMODULE tr = mod_roster::Handle(mod_roster::Training());
    HMODULE br = mod_roster::Handle(mod_roster::BossRematch());
    if (!tr) add("  Nioh3Training: not loaded\r\n");
    if (tr) {
        TsTraining(tr, add);
    }
    if (!br) add("  Nioh3BossRematch.asi: not loaded\r\n");
    if (br) {
        TsRematch(br, add);
    }
}

// Settings file without comments / blank lines; user / computer names and the profile path are redacted.
std::string SettingsText(const wchar_t* path) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return "  (missing)\r\n";
    std::string raw(512 * 1024, 0);
    DWORD n = 0;
    ReadFile(f, raw.data(), (DWORD)raw.size(), &n, nullptr);
    CloseHandle(f);
    raw.resize(n);
    if (raw.size() >= 2 && (unsigned char)raw[0] == 0xFF && (unsigned char)raw[1] == 0xFE) {  // UTF-16 ini
        std::wstring w((const wchar_t*)(raw.data() + 2), (raw.size() - 2) / 2);
        int m = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        std::string u((size_t)m, 0);
        WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), u.data(), m, nullptr, nullptr);
        raw = u;
    }
    std::string out;
    size_t pos = 0, lines = 0;
    while (pos < raw.size()) {
        size_t e = raw.find('\n', pos);
        if (e == std::string::npos) e = raw.size();
        std::string l = raw.substr(pos, e - pos);
        pos = e + 1;
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ' || l.back() == '\t')) l.pop_back();
        size_t a = l.find_first_not_of(" \t\xEF\xBB\xBF");
        if (a == std::string::npos || l[a] == ';' || l[a] == '#') continue;
        crashredact::ApplyReport(g_redact, l);
        out += "  " + l.substr(a) + "\r\n";
        if (++lines >= 4000) { out += "  (truncated)\r\n"; break; }
    }
    return out.empty() ? "  (empty)\r\n" : out;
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

void WriteReport(const char* reason, const EXCEPTION_RECORD* er, const CONTEXT* ctx, DWORD faultTid, bool snapshot) {
    const wchar_t* kind = snapshot ? L"report" : L"crash";
    if (snapshot) ComputeShas();  // GH #293: the Mods\<Name> modules load after Start; a crash keeps the Start-time list
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t path[MAX_PATH * 2], latest[MAX_PATH * 2];
    swprintf(path, MAX_PATH * 2, L"%sNioh3EngineFix-%s-%04u%02u%02u-%02u%02u%02u.txt", g_dir, kind, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    swprintf(latest, MAX_PATH * 2, L"%sNioh3EngineFix-%s-latest.txt", g_dir, kind);
    Out o;
    o.f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    for (int k = 2; o.f == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_EXISTS && k <= 999; ++k) {  // #171640: never overwrite
        swprintf(path, MAX_PATH * 2, L"%sNioh3EngineFix-%s-%04u%02u%02u-%02u%02u%02u-%d.txt", g_dir, kind, st.wYear, st.wMonth, st.wDay,
                 st.wHour, st.wMinute, st.wSecond, k);
        o.f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    }
    if (o.f == INVALID_HANDLE_VALUE) return;
    // A report without exception pointers (popup watcher) soon after one with them is the same crash seen again.
    const bool laterSight = !snapshot && !er && g_excReport[0] && GetTickCount() - g_excTick < 60000;

    o.P(snapshot ? "Nioh 3 mod state snapshot (menu Report)\r\n======================================\r\n" : "Nioh 3 mod crash report\r\n=======================\r\n");
    o.P("time:      %04u-%02u-%02u %02u:%02u:%02u (local)\r\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    o.P("reason:    %s\r\n", reason);
    if (laterSight) {
        const wchar_t* nm = wcsrchr(g_excReport, L'\\');
        o.P("see also:  %ls (written %lu ms earlier: the exception, registers and stack of this crash)\r\n", nm ? nm + 1 : g_excReport,
            (unsigned long)(GetTickCount() - g_excTick));
    }
    o.P("uptime:    %lu s since mod start\r\n", (unsigned long)((GetTickCount() - g_startTick) / 1000));
    o.P("process:   pid %lu, crashing thread %lu\r\n", GetCurrentProcessId(), faultTid);
    {  // GH #293: name the detected build (the old "known build (v2.02)" label read as an old game on every supported exe)
        char bn[64];
        const IMAGE_NT_HEADERS* nh = nullptr;
        if (g_base && ((const IMAGE_DOS_HEADER*)g_base)->e_magic == IMAGE_DOS_SIGNATURE)
            nh = (const IMAGE_NT_HEADERS*)(g_base + ((const IMAGE_DOS_HEADER*)g_base)->e_lfanew);
        build_name::Format(nh != nullptr, nh ? nh->FileHeader.TimeDateStamp : 0, nh ? nh->OptionalHeader.SizeOfImage : 0, bn, sizeof bn);
        // report #300: g_known only says the exe is the patch table's exact build; every feature finds its code by pattern on any
        // build, so "supported" follows the pattern checks (pattern_skip.h counts; plain reads, also on the crash path)
        const volatile int* pc = g_pskip.count;
        const volatile int* pd = g_pskip.dropped;
        char sup[96];
        supported::Format(nh != nullptr, g_known, pc[PSKIP_NAMED] + (pd[PSKIP_NAMED] ? 1 : 0), pc[PSKIP_ADDR] + (pd[PSKIP_ADDR] ? 1 : 0), sup,
                          sizeof sup);
        o.P("exe base:  0x%llx, game build %s, supported: %s\r\n", (unsigned long long)g_base, bn, sup);
    }
    if (g_installText[0]) o.P("install:   %s\r\n", g_installText);  // GH #298
    o.P("\r\n-- mod build --\r\n%s", g_shaText[0] ? g_shaText : "  (no sha available)\r\n");
    {
        // #96825: why the GPU was removed (the game's own 0xE0000001 box only repeats 0x887A0005); #192866 DRED page fault /
        // breadcrumb detail can pass 1 KB, so it is written with W (P truncates at 1 KB)
        static char dr[2048];
        devremoved::Describe(dr, sizeof dr);
        o.P("\r\n-- gpu device --\r\n  ");
        o.W(dr, strlen(dr));
    }
    if (g_perfText) {  // #97638: fps / 1 % low / CPU-GPU bound / hardware / settings; a crash reads cached data only
        static char perf[32768];  // #98471: up to 64 freeze lines (~330 chars each) in a player report
        perf[0] = 0;
        const size_t n = g_perfText(perf, sizeof perf, !snapshot);
        o.P("\r\n-- performance (last ~10 s) --\r\n");
        if (n) o.W(perf, n);
        else o.P("  (no data)\r\n");
    }
    if (g_loadText) {  // per-load times + slowest assets (assetlog.cpp; static data, bounded lock tries on a crash)
        static char lt[8192];
        const size_t n = g_loadText(lt, sizeof lt, !snapshot);
        o.P("\r\n-- loading times --\r\n");
        if (n) o.W(lt, n);
        else o.P("  (no data)\r\n");
    }
    if (g_assetText) {  // asset failures / slow / modded loads, last 200 events (assetlog.cpp)
        static char at[24 * 1024];
        const size_t n = g_assetText(at, sizeof at, !snapshot);
        o.P("\r\n-- asset loading --\r\n");
        if (n) o.W(at, n);
        else o.P("  (no data)\r\n");
    }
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
        char fights[8192];
        const int fr = ReadFightLog(fights, (int)sizeof fights);
        if (fr == 2 || fr == -1) {  // missing export (fr == 1) or no Training: skip the section
            o.P("\r\n-- Fights (last 20 this session; local clock time) --\r\n");
            if (fr < 0) o.P("  (fight list read faulted)\r\n");
            else if (fights[0]) o.W(fights, strlen(fights));
            else o.P("  (no fights this session)\r\n");
        }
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
        if (CxxExceptionText(er, cx, sizeof cx)) o.P("%s", cx);
    }
    if (ctx) {
        o.P("\r\n-- registers --\r\n");
        o.P("RIP %016llx RSP %016llx RBP %016llx EFLAGS %08lx\r\n", ctx->Rip, ctx->Rsp, ctx->Rbp, ctx->EFlags);
        o.P("RAX %016llx RBX %016llx RCX %016llx RDX %016llx\r\n", ctx->Rax, ctx->Rbx, ctx->Rcx, ctx->Rdx);
        o.P("RSI %016llx RDI %016llx R8  %016llx R9  %016llx\r\n", ctx->Rsi, ctx->Rdi, ctx->R8, ctx->R9);
        o.P("R10 %016llx R11 %016llx R12 %016llx R13 %016llx\r\n", ctx->R10, ctx->R11, ctx->R12, ctx->R13);
        o.P("R14 %016llx R15 %016llx\r\n", ctx->R14, ctx->R15);

        o.P("\r\n-- stack (module+offset; unwound with RtlVirtualUnwind) --\r\n");
        crashcap::WalkStack(*ctx, 40, crashcap::Guard::Guarded, [&](int i, DWORD64 rip) {
            char nm[64];
            uintptr_t off = 0;
            ModuleOf((void*)rip, &off, nm, sizeof(nm));
            o.P("#%02d 0x%016llx %s+0x%llx\r\n", i, rip, nm, (unsigned long long)off);
        });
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
        if (g_state[i].key[0]) o.P("  %-24s %s\r\n", g_state[i].key, g_state[i].val);
    if (!used) o.P("  (none published)\r\n");

    o.P("\r\n-- last log lines (oldest first) --\r\n");
    LONG head = g_logHead;
    for (int i = 0; i < kLogLines; ++i) {
        const char* l = g_logRing[(head + i) % kLogLines];
        if (l[0]) o.P("  %s\r\n", l);
    }

    {
        for (int i = 0; i < mod_roster::kIniN; ++i) {  // EngineFix reads the ini it was started with
            const mod_roster::Mod& m = *mod_roster::ByIniOrder(i);
            wchar_t rp[MAX_PATH * 2];  // GH #293: layout 2 keeps it beside Mods\<Name>\<base>.dll, not in EngineFix's folder
            const std::wstring file = &m == &mod_roster::EngineFix() && g_iniPath[0] ? std::wstring(g_iniPath)
                                      : roster_dirs::FilePath(m, m.ini, g_dir, rp, MAX_PATH * 2) ? std::wstring(rp)
                                                                                                : std::wstring(g_dir) + m.ini;
            o.P("\r\n-- %s, comments removed --\r\n", m.settingsTitle);
            const std::string t = SettingsText(file.c_str());
            o.W(t.data(), t.size());
        }
    }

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
        o.P("  0x%016llx %8lx  %ls\r\n", (unsigned long long)(uintptr_t)mi.lpBaseOfDll, mi.SizeOfImage, w);
    });
    // human #94391/#94396: name what crashed. Written LAST (#94704): if the crash holds a lock this needs, every section above
    // is already on disk. Analyze itself is heap-free.
    if (er || ctx) {
        static char blame[16384];
        o.P("\r\n-- who crashed (best guess) --\r\n");
        crashblame::Analyze(er, ctx, blame, sizeof blame, nullptr, 0);
        o.W(blame, strlen(blame));
    }
    o.P("\r\n(end of report)\r\n");
    FlushFileBuffers(o.f);
    CloseHandle(o.f);
    if (!laterSight) CopyFileW(path, latest, FALSE);  // -latest keeps the report with the stack
    if (!snapshot && er) {
        wcsncpy_s(g_excReport, path, _TRUNCATE);
        g_excTick = GetTickCount();
    }

    if (g_dump && er && ctx) {  // opt-in minidump of the crashed state
        wchar_t dmp[MAX_PATH * 2];  // same name as its report (incl. the -N suffix), so two crashes in one second keep both dumps
        wcsncpy_s(dmp, path, _TRUNCATE);
        if (wchar_t* ext = wcsrchr(dmp, L'.')) wcscpy_s(ext, MAX_PATH * 2 - (ext - dmp), L".dmp");
        if (HMODULE dh = LoadLibraryW(L"dbghelp.dll")) {
            using MDW = BOOL(WINAPI*)(HANDLE, DWORD, HANDLE, int, void*, void*, void*);
            if (MDW fn = (MDW)GetProcAddress(dh, "MiniDumpWriteDump")) {
                HANDLE df = CreateFileW(dmp, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (df != INVALID_HANDLE_VALUE) {
                    struct { DWORD ThreadId; EXCEPTION_POINTERS* ExceptionPointers; BOOL ClientPointers; } mei = {faultTid, &g_req.ep, FALSE};
                    fn(GetCurrentProcess(), GetCurrentProcessId(), df, 0x00000001 /*MiniDumpWithDataSegs*/ | 0x00000004 /*WithHandleData*/ | 0x00001000 /*WithThreadInfo*/, &mei, nullptr, nullptr);
                    CloseHandle(df);
                }
            }
        }
    }
    if (snapshot) { snprintf(g_lastSnapshot, sizeof(g_lastSnapshot), "%ls", path); }
    if (g_log) g_log("CRASHREPORT: wrote %ls (%s)", path, reason);
}

DWORD WINAPI Writer(LPVOID) {  // fresh stack: survives a stack overflow in the faulting thread
    for (;;) {
        if (WaitForSingleObject(g_evGo, INFINITE) != WAIT_OBJECT_0) return 0;
        WriteReport(g_req.reason, g_req.hasEp ? &g_req.erCopy : nullptr, g_req.hasEp ? &g_req.ctxCopy : nullptr, g_req.tid, g_req.snapshot);
        if (!g_req.snapshot) {  // automatic crash upload (crashupload.cpp, #64881): JSON record to pending\, then one short send
            const char* ring[kLogLines];
            const LONG head = g_logHead;
            for (int i = 0; i < kLogLines; ++i) ring[i] = g_logRing[(head + i) % kLogLines];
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
            if (!uer && strncmp(g_req.reason, "error popup shown", 17) == 0 && !crashupload::ExceptionRecordedRecently() &&
                PopupUsesGameAv(GetTickCount(), g_gav.tick, g_gavSeq)) {
                s_up = g_gav;
                uer = &s_up.er;
                uctx = &s_up.ctx;
                snprintf(ureason, sizeof ureason, "%.*s (AV the game caught %lu ms before)", (int)(sizeof ureason - 48), g_req.reason,
                         (unsigned long)(GetTickCount() - s_up.tick));
            }
            crashupload::OnCrash(ureason, uer, uctx, ring, kLogLines, 4000);
        }
        InterlockedExchange(&g_written, 1);
        SetEvent(g_evDone);
    }
}

// Hands one report to the helper thread and waits for it (max waitMs). Re-entrancy / second faults: only the first reports.
void Submit(const char* reason, EXCEPTION_POINTERS* ep, DWORD waitMs, bool snapshot = false) {
    if (!g_evGo || InterlockedCompareExchange(&g_inReport, 1, 0) != 0) return;
    CopyTrunc(g_req.reason, sizeof(g_req.reason), reason);
    g_req.snapshot = snapshot;
    g_req.tid = GetCurrentThreadId();
    g_req.hasEp = ep && ep->ExceptionRecord && ep->ContextRecord;
    if (g_req.hasEp) {
        g_req.ep = *ep;
        g_req.erCopy = *ep->ExceptionRecord;
        g_req.ctxCopy = *ep->ContextRecord;
        g_req.ep.ExceptionRecord = &g_req.erCopy;
        g_req.ep.ContextRecord = &g_req.ctxCopy;
    }
    SetEvent(g_evGo);
    WaitForSingleObject(g_evDone, waitMs);
    InterlockedExchange(&g_inReport, 0);
}

LONG WINAPI Filter(EXCEPTION_POINTERS* ep) {
    char why[160];
    DWORD c = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0;
    snprintf(why, sizeof(why), "unhandled exception 0x%08lX %s", c, ExcName(c));
    Submit(why, ep, 8000);
    if (g_prevFilter) return g_prevFilter(ep);
    return EXCEPTION_CONTINUE_SEARCH;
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
    return true;
}

namespace {

struct PopupScan { char line[400]; };
BOOL CALLBACK EnumWnd(HWND w, LPARAM lp) {
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(w)) return TRUE;
    PopupScan* ps = (PopupScan*)lp;
    return PopupLine(w, ps->line, sizeof ps->line) ? FALSE : TRUE;  // skip non-message-box dialogs, keep looking
}

DWORD WINAPI PopupWatcher(LPVOID) {
    char seen[400] = {};
    for (;;) {
        Sleep(1000);
        PopupScan ps = {};
        EnumWindows(EnumWnd, (LPARAM)&ps);
        const char* cur = ps.line;
        if (!cur[0] || strcmp(cur, seen) == 0) continue;
        strcpy_s(seen, cur);
        char why[480];
        snprintf(why, sizeof(why), "error popup shown: %s", cur);
        for (char* p = why; *p; ++p) if ((unsigned char)*p < 32) *p = ' ';  // control chars only; UTF-8 bytes stay (#214)
        CopyTrunc(g_fatalTitle, sizeof(g_fatalTitle), cur);
        SetState("last_popup", g_fatalTitle);
        Submit(why, nullptr, 8000);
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

bool Snapshot(char* pathOut, unsigned cap) {
    if (pathOut && cap) pathOut[0] = 0;
    if (!g_evGo) return false;
    g_lastSnapshot[0] = 0;
    InterlockedExchange(&g_written, 0);
    Submit("manual snapshot (menu Report row)", nullptr, 10000, true);
    if (!g_lastSnapshot[0]) return false;
    if (pathOut && cap) snprintf(pathOut, cap, "%s", g_lastSnapshot);
    return true;
}
const char* ReportUrl() { return g_url; }
bool ReportOpenWanted() { return g_urlOpen; }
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
void OpenReportFolder(const char* path) {
    wchar_t target[MAX_PATH * 2]{};
    // Snapshot stores the wide path through narrow %ls, which is the ANSI code page, not UTF-8.
    if (path && path[0]) MultiByteToWideChar(CP_ACP, 0, path, -1, target, MAX_PATH * 2);
    if (!target[0] && g_dir[0]) wcsncpy_s(target, g_dir, _TRUNCATE);
    if (!target[0]) return;
    const DWORD attr = GetFileAttributesW(target);
    const bool folder = attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
    shellopen::Open(target, !folder);  // clean environment, see shellopen.h
}

void SetState(const char* key, const char* value) {
    if (!key) return;
    char k[kKeyLen];
    CopyTrunc(k, sizeof(k), key);
    LONG n = g_stateUsed;
    if (n > kStateSlots) n = kStateSlots;
    for (LONG i = 0; i < n; ++i)
        if (strcmp(g_state[i].key, k) == 0) { CopyTrunc(g_state[i].val, kValLen, value ? value : ""); return; }
    LONG idx = InterlockedIncrement(&g_stateUsed) - 1;
    if (idx >= kStateSlots) return;
    CopyTrunc(g_state[idx].val, kValLen, value ? value : "");
    CopyTrunc(g_state[idx].key, kKeyLen, k);
}

void SetStateF(const char* key, const char* fmt, ...) {
    char b[kValLen];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    SetState(key, b);
}

void NoteLog(const char* line) {
    LONG i = (InterlockedIncrement(&g_logHead) - 1) % kLogLines;
    if (i < 0) i += kLogLines;
    CopyTrunc(g_logRing[i], kLogLen, line);
    for (size_t n = strlen(g_logRing[i]); n && g_logRing[i][n - 1] == ' '; --n) g_logRing[i][n - 1] = 0;
}

void Start(const StartInfo& info) {
    g_log = info.log;
    g_self = (HMODULE)info.selfModule;
    g_base = info.base;
    g_known = info.knownBuild;
    crashblame::Prepare();  // paths + ntdll lookups now, not on the crash path (#94704)
    int on = info.iniPath ? (int)GetPrivateProfileIntW(L"Debug", L"CrashReport", 1, info.iniPath) : 1;
    int test = info.iniPath ? (int)GetPrivateProfileIntW(L"Debug", L"CrashTest", 0, info.iniPath) : 0;
    if (!test && info.iniPath && GetPrivateProfileIntW(L"Debug", L"ForceCrashTest", 0, info.iniPath) != 0) test = 1;  // #64881 alias
    {  // automatic crash upload (#64881): pending records from an earlier crash are sent even when CrashReport = 0
        crashupload::StartInfo cu;
        cu.log = info.log;
        cu.iniPath = info.iniPath;
        cu.selfModule = info.selfModule;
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
        g_urlOpen = GetPrivateProfileIntW(L"Report", L"Open", 0, info.iniPath) != 0;
    }
    if (!on) {
        if (g_log) g_log("CRASHREPORT: off ([Debug] CrashReport = 0)");
        return;
    }
    DWORD n = GetModuleFileNameW(g_self, g_dir, (DWORD)(sizeof(g_dir) / sizeof(g_dir[0])));
    while (n && g_dir[n - 1] != L'\\' && g_dir[n - 1] != L'/') --n;
    g_dir[n] = 0;
    g_startTick = GetTickCount();
    ComputeShas();
    RegisterModHistory();
    devremoved::Start(info.iniPath, false);  // [Debug] Dred (default 1 page fault, 2 + breadcrumbs); before the game's device exists
    if (HANDLE h = CreateThread(nullptr, 128 * 1024, ExeShaThread, nullptr, 0, nullptr)) CloseHandle(h);
    if (info.iniPath) wcsncpy_s(g_iniPath, info.iniPath, _TRUNCATE);
    crashredact::FillReport(g_redact);
    g_evGo = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_evDone = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!g_evGo || !g_evDone) return;
    if (HANDLE h = CreateThread(nullptr, 256 * 1024, Writer, nullptr, 0, nullptr)) CloseHandle(h);
    if (HANDLE h = CreateThread(nullptr, 64 * 1024, PopupWatcher, nullptr, 0, nullptr)) CloseHandle(h);
    if (HANDLE h = CreateThread(nullptr, 256 * 1024, SpecsThread, nullptr, 0, nullptr)) CloseHandle(h);
    g_prevFilter = SetUnhandledExceptionFilter(Filter);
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

void SetPerfText(size_t (*fn)(char* out, size_t cap, bool crashPath)) { g_perfText = fn; }
void SetInstallText(const char* text) {
    if (!text) text = "";
    strncpy_s(g_installText, text, _TRUNCATE);
}

void SetLoadingText(size_t (*loads)(char*, size_t, bool), size_t (*assets)(char*, size_t, bool)) {
    g_loadText = loads;
    g_assetText = assets;
}
void SetHeartbeatText(size_t (*fn)(char* out, size_t cap, bool previous)) { g_hbText = fn; }

}  // namespace crashreport

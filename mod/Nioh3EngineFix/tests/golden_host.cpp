// golden_host.cpp - runs the BUILT Nioh3EngineFix.asi's real install worker against a mapped game image and records what it
// does (tests/golden_ef.py builds and drives it; not a game test, never touches the game).
//
// No seam in the mod: the .asi's import table is redirected in the loader's post-map notification, before its DllMain runs.
//  - GetModuleHandle(NULL) is the mapped image (a decrypted dump at 0x140000000, or a tiny synthetic old build); its name is Nioh3.exe
//  - the code sections read CC until the worker's 3rd Sleep, like the DRM stub, so the decrypt wait and the boot patches run
//  - only the thread DllMain starts (the worker) is real; every later CreateThread is recorded and not started
//  - VirtualProtect arms a range; a changed armed range is one W record, in order with the log lines (the recording writer). A
//    full image compare at the end lists every other changed byte (LATE)
//  - the machine is fixed: CPU layout, GPU class, OS, clock, Core.dll (a stand-in); no network, no registry
//    writes, no files outside the run folder
// Output (tab separated): LOG text | W rva len hex view | THREAD | CALL name args | INI op section key a b | STATE name value |
// CAVE n size hash | LATE rva len hex view | PROT rva | CFG field value | END code
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#include <d3d12.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/start_abi.h"
#include "../../shared/ef_ctx_keys.h"
#include "../../shared/abi/present_abi.h"

namespace {
// ---- options
std::wstring g_asi, g_dump, g_symdir, g_dir, g_vars;
bool g_wine = false, g_synthetic = false, g_configOnly = false, g_core = true;
int g_uma = 0, g_cores = 8, g_threads = 16;
uint32_t g_stamp = 0;

// ---- output
FILE* g_out = nullptr;
void Out(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_out, fmt, ap);
    va_end(ap);
    fputc('\n', g_out);
}
[[noreturn]] void Die(int code, const char* why) {
    if (g_out) { Out("END\t%d\t%s", code, why); fflush(g_out); }
    fprintf(stderr, "golden_host: %s\n", why);
    TerminateProcess(GetCurrentProcess(), (UINT)code);
    for (;;) {}
}
std::string Utf8(const wchar_t* w) {
    if (!w) return "(null)";
    char b[2048];
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, b, sizeof b, nullptr, nullptr);
    return n > 0 ? std::string(b) : std::string("?");
}
std::string Clean(std::string s) {
    for (char& c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return s;
}

// ---- the image
uint8_t* const kBase = reinterpret_cast<uint8_t*>(0x140000000ull);
size_t g_size = 0;
std::vector<uint8_t> g_shadow;                      // what the image held at the last look
struct Hidden { uint8_t* p; std::vector<uint8_t> code; DWORD prot; };
std::vector<Hidden> g_hidden;                       // code sections, "encrypted" until the worker's 3rd Sleep
std::map<uint32_t, DWORD> g_prot0;                  // page rva -> protection after mapping
bool InImage(uint64_t a) { return a >= (uint64_t)kBase && a < (uint64_t)kBase + g_size; }

void Unhide() {
    for (Hidden& h : g_hidden) {
        DWORD o;
        VirtualProtect(h.p, h.code.size(), PAGE_READWRITE, &o);
        memcpy(h.p, h.code.data(), h.code.size());
        VirtualProtect(h.p, h.code.size(), h.prot, &o);
        memcpy(g_shadow.data() + (h.p - kBase), h.code.data(), h.code.size());
    }
    g_hidden.clear();
}

void MapImage() {
    if (g_synthetic) {  // headers + one empty code section, stamped older than 3.00.01: every install step says no, every key is read
        g_size = 0x10000;
        if (VirtualAlloc(kBase, g_size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) != kBase) Die(77, "image address taken");
        auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(kBase);
        dos->e_magic = IMAGE_DOS_SIGNATURE;
        dos->e_lfanew = 0x80;
        auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(kBase + 0x80);
        nt->Signature = IMAGE_NT_SIGNATURE;
        nt->FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
        nt->FileHeader.NumberOfSections = 1;
        nt->FileHeader.TimeDateStamp = 0x60000000;
        nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
        nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
        nt->OptionalHeader.ImageBase = (uint64_t)kBase;
        nt->OptionalHeader.SizeOfImage = (DWORD)g_size;
        nt->OptionalHeader.NumberOfRvaAndSizes = 16;
        auto s = IMAGE_FIRST_SECTION(nt);
        memcpy(s->Name, ".text", 5);
        s->VirtualAddress = 0x1000;
        s->Misc.VirtualSize = 0x4000;
        s->Characteristics = IMAGE_SCN_CNT_CODE | IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ;
        memset(kBase + 0x1000, 0xCC, 0x4000);
    } else {
        HANDLE f = CreateFileW(g_dump.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        LARGE_INTEGER n{};
        if (f == INVALID_HANDLE_VALUE || !GetFileSizeEx(f, &n)) Die(4, "cannot open the dump");
        g_size = (size_t)n.QuadPart;
        if (VirtualAlloc(kBase, g_size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) != kBase) Die(77, "image address taken");
        for (size_t o = 0; o < g_size;) {
            DWORD got = 0;
            if (!ReadFile(f, kBase + o, (DWORD)std::min<size_t>(g_size - o, 1u << 26), &got, nullptr) || !got) Die(4, "short dump read");
            o += got;
        }
        CloseHandle(f);
    }
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(kBase + reinterpret_cast<IMAGE_DOS_HEADER*>(kBase)->e_lfanew);
    if (nt->OptionalHeader.SizeOfImage != g_size) Die(4, "dump size is not SizeOfImage (raw offset must equal RVA)");
    if (g_stamp) nt->FileHeader.TimeDateStamp = g_stamp;
    if (!g_synthetic && nt->OptionalHeader.ImageBase != (uint64_t)kBase) {  // the dump holds the addresses of the process it came from
        const uint64_t delta = (uint64_t)kBase - nt->OptionalHeader.ImageBase;
        const auto& rd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
        for (uint32_t o = 0; o < rd.Size;) {
            auto b = reinterpret_cast<const IMAGE_BASE_RELOCATION*>(kBase + rd.VirtualAddress + o);
            if (b->SizeOfBlock < sizeof *b) break;
            auto e = reinterpret_cast<const WORD*>(b + 1);
            for (uint32_t i = 0; i < (b->SizeOfBlock - sizeof *b) / 2; ++i)
                if (e[i] >> 12 == IMAGE_REL_BASED_DIR64) {
                    auto q = reinterpret_cast<uint64_t*>(kBase + b->VirtualAddress + (e[i] & 0xFFF));
                    if (*q - nt->OptionalHeader.ImageBase < g_size) *q += delta;  // a slot the game changed since is left alone
                }
            o += b->SizeOfBlock;
        }
        nt->OptionalHeader.ImageBase = (uint64_t)kBase;
    }
    // the import slots as the loader fills them: the dump holds another process' addresses
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (dir.VirtualAddress)
        for (auto d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(kBase + dir.VirtualAddress); d->Name; ++d) {
            HMODULE m = LoadLibraryExA(reinterpret_cast<char*>(kBase + d->Name), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            auto ilt = reinterpret_cast<IMAGE_THUNK_DATA64*>(kBase + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
            auto iat = reinterpret_cast<IMAGE_THUNK_DATA64*>(kBase + d->FirstThunk);
            for (; ilt->u1.AddressOfData; ++ilt, ++iat) {
                const char* name = IMAGE_SNAP_BY_ORDINAL64(ilt->u1.Ordinal)
                                       ? reinterpret_cast<const char*>(IMAGE_ORDINAL64(ilt->u1.Ordinal))
                                       : reinterpret_cast<const char*>(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(kBase + (uint32_t)ilt->u1.AddressOfData)->Name);
                FARPROC p = m ? GetProcAddress(m, name) : nullptr;
                iat->u1.Function = p ? (ULONGLONG)p : 0x7FF000000000ull;  // a DLL this PC lacks: non-null, never called
            }
        }
    g_shadow.assign(kBase, kBase + g_size);
    auto s = IMAGE_FIRST_SECTION(nt);
    DWORD o;
    VirtualProtect(kBase, 0x1000, PAGE_READONLY, &o);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) {
        const DWORD c = s->Characteristics;
        const DWORD p = c & IMAGE_SCN_MEM_EXECUTE ? (c & IMAGE_SCN_MEM_WRITE ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ)
                                                  : (c & IMAGE_SCN_MEM_WRITE ? PAGE_READWRITE : PAGE_READONLY);
        uint8_t* a = kBase + s->VirtualAddress;
        const size_t n = std::min<size_t>(s->Misc.VirtualSize, g_size - s->VirtualAddress);
        if ((c & IMAGE_SCN_MEM_EXECUTE) && !g_synthetic) {
            g_hidden.push_back({a, std::vector<uint8_t>(a, a + n), p});
            memset(a, 0xCC, n);
            memset(g_shadow.data() + s->VirtualAddress, 0xCC, n);
        }
        if (n) VirtualProtect(a, n, p, &o);
    }
    for (size_t r = 0; r < g_size;) {
        MEMORY_BASIC_INFORMATION mb{};
        VirtualQuery(kBase + r, &mb, sizeof mb);
        const size_t end = std::min(g_size, r + mb.RegionSize);
        for (; r < end; r += 0x1000) g_prot0[(uint32_t)r] = mb.Protect;
    }
}

// ---- the recording writer
struct Rec { int kind; std::string text; uint32_t rva; std::vector<uint8_t> bytes; };  // kind 0 text, 1 W, 2 LATE
std::vector<Rec> g_rec;
struct Armed { uint32_t rva; uint32_t len; };
std::vector<Armed> g_armed;
struct Near { uint8_t* p; size_t n; };
std::vector<Near> g_near;                            // allocations the mod made within rel32 reach of the image, in order

void Text(std::string s) { g_rec.push_back({0, std::move(s), 0, {}}); }
void Textf(const char* fmt, ...) {
    char b[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    Text(b);
}
void EmitChange(int kind, uint32_t rva, uint32_t len) {
    g_rec.push_back({kind, "", rva, std::vector<uint8_t>(kBase + rva, kBase + rva + len)});
    memcpy(g_shadow.data() + rva, kBase + rva, len);
}
void Ranges(int kind, uint32_t rva, uint32_t len) {  // changed runs, a gap under 16 equal bytes joins them
    const uint8_t* a = kBase + rva;
    const uint8_t* b = g_shadow.data() + rva;
    for (uint32_t i = 0; i < len;) {
        if (a[i] == b[i]) { ++i; continue; }
        uint32_t last = i;
        for (uint32_t j = i + 1; j < len && j - last < 16; ++j) if (a[j] != b[j]) last = j;
        EmitChange(kind, rva + i, last - i + 1);
        i = last + 1;
    }
}
void Poll() {
    for (size_t i = 0; i < g_armed.size(); ++i) {
        const Armed r = g_armed[i];
        if (memcmp(kBase + r.rva, g_shadow.data() + r.rva, r.len) == 0) continue;
        if (r.len <= 64) EmitChange(1, r.rva, r.len);
        else Ranges(1, r.rva, r.len);
    }
}
void Arm(const void* p, size_t n) {
    if (!InImage((uint64_t)p) || !n) return;
    const uint32_t rva = (uint32_t)((const uint8_t*)p - kBase);
    const uint32_t len = (uint32_t)std::min(n, g_size - rva);
    for (const Armed& a : g_armed) if (a.rva == rva && a.len == len) return;
    g_armed.push_back({rva, len});
}

// ---- symbols of the .asi (its PDB's public names; they survive moving code between files)
HMODULE g_mod = nullptr;
size_t g_modSize = 0;
std::map<uint64_t, std::string> g_sym;               // address -> name (the smallest one when the linker folded several)
BOOL CALLBACK OnSym(PSYMBOL_INFO si, ULONG, PVOID) {
    std::string n(si->Name, si->NameLen);
    if (!n.empty() && n[0] == '?') {
        char u[1024];
        if (UnDecorateSymbolName(n.c_str(), u, sizeof u, UNDNAME_NAME_ONLY)) n = std::string("cpp:") + u;
        const size_t c = n.rfind("::");
        if (c != std::string::npos) n = "cpp:" + n.substr(c + 2);
    }
    auto it = g_sym.find(si->Address);
    if (it == g_sym.end() || n < it->second) g_sym[si->Address] = n;
    return TRUE;
}
void LoadSymbols() {
    SymSetOptions(SYMOPT_FAIL_CRITICAL_ERRORS | SYMOPT_EXACT_SYMBOLS);
    if (!SymInitializeW(GetCurrentProcess(), g_symdir.c_str(), FALSE)) Die(5, "SymInitialize failed");
    if (!SymLoadModuleExW(GetCurrentProcess(), nullptr, g_asi.c_str(), nullptr, (DWORD64)g_mod, (DWORD)g_modSize, nullptr, 0) ||
        !SymEnumSymbols(GetCurrentProcess(), (DWORD64)g_mod, "*", &OnSym, nullptr) || g_sym.size() < 100)
        Die(5, "no symbols: the .pdb beside the build does not belong to this .asi - rebuild the module");
}

std::string ExportName(HMODULE m, uint64_t v) {
    auto b = reinterpret_cast<const uint8_t*>(m);
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(b + reinterpret_cast<const IMAGE_DOS_HEADER*>(b)->e_lfanew);
    const auto& d = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!d.VirtualAddress) return "";
    auto e = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(b + d.VirtualAddress);
    auto names = reinterpret_cast<const DWORD*>(b + e->AddressOfNames);
    auto ord = reinterpret_cast<const WORD*>(b + e->AddressOfNameOrdinals);
    auto fn = reinterpret_cast<const DWORD*>(b + e->AddressOfFunctions);
    for (DWORD i = 0; i < e->NumberOfNames; ++i)
        if ((uint64_t)(b + fn[ord[i]]) == v) return reinterpret_cast<const char*>(b + names[i]);
    return "";
}
int NearIndex(uint64_t v) {
    for (size_t i = 0; i < g_near.size(); ++i)
        if (v >= (uint64_t)g_near[i].p && v < (uint64_t)g_near[i].p + g_near[i].n) return (int)i;
    return -1;
}
std::string Describe(uint64_t v);
// a cave slot: `jmp [rip+0]` + address = a trampoline -> the cave's own name
std::string DescribeNear(uint64_t v) {
    const int i = NearIndex(v);
    static const uint8_t kJmp[6] = {0xFF, 0x25, 0, 0, 0, 0};
    const uint8_t* p = (const uint8_t*)v;
    if (v + 14 <= (uint64_t)g_near[i].p + g_near[i].n && !memcmp(p, kJmp, 6)) {
        uint64_t t;
        memcpy(&t, p + 6, 8);
        if (t >= (uint64_t)g_mod && t < (uint64_t)g_mod + g_modSize) return Describe(t);
    }
    char b[48];
    snprintf(b, sizeof b, "near%d+%llX", i, (unsigned long long)(v - (uint64_t)g_near[i].p));
    return b;
}
// "" = a plain number
std::string Describe(uint64_t v) {
    char b[64];
    if (v < 0x10000) return "";
    if (InImage(v)) { snprintf(b, sizeof b, "img+%llX", (unsigned long long)(v - (uint64_t)kBase)); return b; }
    if (NearIndex(v) >= 0) return DescribeNear(v);
    if (v >= (uint64_t)g_mod && v < (uint64_t)g_mod + g_modSize) {
        auto it = g_sym.find(v);
        return it != g_sym.end() ? it->second : std::string("asi:unnamed");
    }
    if (v >> 47) return "";
    MEMORY_BASIC_INFORMATION mb{};
    if (v < 0x100000000ull || !VirtualQuery((void*)v, &mb, sizeof mb) || mb.State != MEM_COMMIT) return "";
    HMODULE m = nullptr;
    if (mb.Type == MEM_IMAGE && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)v, &m)) {
        const std::string e = ExportName(m, v);
        return e.empty() ? std::string("host") : "fn:" + e;
    }
    return "ptr";
}
// bytes with every reference into the mod's memory replaced by {name}. "ptr" (some committed memory) does not count: 8 bytes of code
// can read as a heap address, and whether the heap is there changes with every process. A stored heap pointer changes every hash.
std::string View(const uint8_t* b, size_t n, uint64_t at, bool rel) {
    std::string s;
    char t[8];
    for (size_t i = 0; i < n;) {
        if (i + 8 <= n) {
            uint64_t v;
            memcpy(&v, b + i, 8);
            const std::string d = Describe(v);
            if (!d.empty() && d != "ptr" && d.compare(0, 4, "img+") != 0) { s += "{" + d + "} "; i += 8; continue; }
        }
        if (rel && i + 4 <= n) {
            int32_t r;
            memcpy(&r, b + i, 4);
            const uint64_t v = at + i + 4 + (int64_t)r;
            if (NearIndex(v) >= 0) { s += "{" + DescribeNear(v) + "} "; i += 4; continue; }
        }
        snprintf(t, sizeof t, "%02X ", b[i]);
        s += t;
        ++i;
    }
    if (!s.empty()) s.pop_back();
    return s;
}
uint32_t Fnv(const std::string& s) {
    uint32_t h = 0x811C9DC5u;
    for (unsigned char c : s) h = (h ^ c) * 0x01000193u;
    return h;
}
// 16-digit addresses in a log line -> names
std::string LogView(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size();) {
        size_t j = i;
        while (j < s.size() && isxdigit((unsigned char)s[j])) ++j;
        if (j - i == 16) {
            const uint64_t v = strtoull(s.substr(i, 16).c_str(), nullptr, 16);
            const std::string d = Describe(v);
            o += "<" + (v == 0 ? std::string("null") : d.empty() ? std::string("value") : d) + ">";
            i = j;
        } else if (j > i) { o.append(s, i, j - i); i = j; }
        else o += s[i++];
    }
    return o;
}

// ---- the fixed machine
HANDLE g_worker = nullptr;
DWORD g_workerTid = 0;
int g_threadsSeen = 0, g_sleeps = 0;
ULONGLONG g_clock = 1000000;
HANDLE g_logFile = nullptr;
bool OnWorker() { return GetCurrentThreadId() == g_workerTid; }

HMODULE const kCore = reinterpret_cast<HMODULE>(0x7FF100000001ull), kD3d12 = reinterpret_cast<HMODULE>(0x7FF100000005ull),
              kVulkan = reinterpret_cast<HMODULE>(0x7FF100000009ull);

// Core v4 stand-in
volatile long g_flag = 1;
std::map<std::string, int64_t> g_ctx;
void CLog(const char* tag, int, const char* fmt, ...) {
    char b[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    Textf("CALL\tcore.log\t%s %s", tag ? tag : "", Clean(b).c_str());
}
int CIni(const wchar_t* p, const char* s, const char* k, int d) { return (int)GetPrivateProfileIntA(s, k, d, Utf8(p).c_str()); }
uintptr_t CBase() { return (uintptr_t)kBase; }
size_t CSize() { return g_size; }
uintptr_t CScan(const char*) { return 0; }
int CReg(uintptr_t, int, void*, const char* o) { Textf("CALL\tcore.hook_register\t%s", o ? o : ""); return 1; }
int CCbs(uintptr_t, void**, int) { return 0; }
void* CModule(const wchar_t*) { return nullptr; }
volatile long* CFlag(const char*) { return &g_flag; }
void CChanged() {}
uint32_t CGen() { return 1; }
int CPub(const char* n, uint32_t v, const void*, uint32_t, const char* o) { Textf("CALL\tcore.svc_publish\t%s v%u %s", n, v, o ? o : ""); return 1; }
void CSet(const char* k, int64_t v);
int32_t CStage(const char*, int32_t v) { CSet(N3CTX_START_STAGE, v); return 1; }
int32_t CWorkerCap(const char*, int32_t v) { CSet(N3CTX_START_WORKER_CAP, v); return 1; }
int32_t CLoaderCap(const char*, int32_t v) { CSet(N3CTX_START_LOADER_CAP, v); return 1; }
const N3StartApi kStart = {N3_SVC_HDR(N3StartApi, N3_START_VERSION), CStage, CWorkerCap, CLoaderCap};
const void* CGet(const char* n, uint32_t, uint32_t*) { return strcmp(n, N3_START_SVC) ? nullptr : (const void*)&kStart; }
int CAcq(const char* n, const char* u) { Textf("CALL\tcore.svc_acquire\t%s %s", n, u ? u : ""); return 1; }
int CRel(const char*, const char*) { return 0; }
int CRefs(const char*) { return 0; }
int CWatch(const char* n, void (*)(void*, int), void*, const char*) { Textf("CALL\tcore.svc_watch\t%s", n); return 1; }
int CClaim(uintptr_t a, uint32_t n, const char* o) { Textf("CALL\tcore.hook_claim\t%s +%X %u", o ? o : "", InImage(a) ? (unsigned)(a - (uintptr_t)kBase) : 0u, n); return 1; }
const char* COwner(uintptr_t) { return nullptr; }
int CTickAdd(int o, void (*)(void*), void*, volatile long*, const char* w) { Textf("CALL\tcore.tick_add\t%s order %d", w ? w : "", o); return 1; }
void CTickRem(int) {}
int CTickState() { return 0; }
void CSet(const char* k, int64_t v) { g_ctx[k] = v; Textf("CALL\tcore.ctx_set\t%s = %lld", k, (long long)v); }
int64_t CCtx(const char* k, int64_t d) { auto i = g_ctx.find(k); return i == g_ctx.end() ? d : i->second; }
const Nioh3CoreApi* CoreApi(uint32_t want) {
    static Nioh3CoreApi a{};
    if (want < 4) return nullptr;
    a.version = 4; a.size = sizeof a; a.log = CLog; a.ini_int = CIni; a.game_base = CBase; a.game_size = CSize; a.sig_scan = CScan;
    a.hook_register = CReg; a.hook_callbacks = CCbs; a.module = CModule; a.mod_flag = CFlag; a.mods_changed = CChanged;
    a.generation = CGen; a.svc_publish = CPub; a.svc_get = CGet; a.svc_acquire = CAcq; a.svc_release = CRel; a.svc_refs = CRefs;
    a.svc_watch = CWatch; a.hook_claim = CClaim; a.hook_owner = COwner; a.tick_add = CTickAdd; a.tick_remove = CTickRem;
    a.tick_state = CTickState; a.ctx_set = CSet; a.ctx_get = CCtx;
    return &a;
}

// D3D12 stand-in: only the "integrated or discrete" question
struct FakeDevice {
    void** vt;
};
HRESULT STDMETHODCALLTYPE FdQi(void*, REFIID, void** o) { if (o) *o = nullptr; return E_NOINTERFACE; }
ULONG STDMETHODCALLTYPE FdRef(void*) { return 1; }
HRESULT STDMETHODCALLTYPE FdNo(void*) { return E_NOTIMPL; }
HRESULT STDMETHODCALLTYPE FdCheck(void*, D3D12_FEATURE f, void* d, UINT n) {
    if (f != D3D12_FEATURE_ARCHITECTURE || n < sizeof(D3D12_FEATURE_DATA_ARCHITECTURE)) return E_INVALIDARG;
    static_cast<D3D12_FEATURE_DATA_ARCHITECTURE*>(d)->UMA = g_uma == 1 && !g_wine;  // vkd3d-proton: "no" on a handheld too
    return S_OK;
}
LUID* STDMETHODCALLTYPE FdLuid(void*, LUID* l) { *l = LUID{0x77, 0}; return l; }
HRESULT WINAPI FakeCreateDevice(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void** out) {
    static void* vt[64];
    for (void*& v : vt) v = (void*)&FdNo;
    vt[0] = (void*)&FdQi; vt[1] = vt[2] = (void*)&FdRef;
    vt[13] = (void*)&FdCheck;  // ID3D12Device::CheckFeatureSupport
    vt[43] = (void*)&FdLuid;   // ID3D12Device::GetAdapterLuid
    static FakeDevice d{vt};
    *out = &d;
    return S_OK;
}
const char* WineVersion() { return "10.0"; }
// Vulkan stand-in under --wine: one GPU, of the type --uma says
int32_t VkCreate(const void*, const void*, void** o) { *o = reinterpret_cast<void*>(1); return 0; }
void VkDestroy(void*, const void*) {}
int32_t VkList(void*, uint32_t* n, void** o) { *n = 1; o[0] = reinterpret_cast<void*>(2); return 0; }
void VkProps(void*, uint8_t* p) { *reinterpret_cast<int32_t*>(p + 32) = g_uma == 1 ? 1 : 2; }  // VkPhysicalDeviceProperties2 .properties.deviceType
FARPROC VkGet(void*, const char* n) {
    if (!strcmp(n, "vkCreateInstance")) return (FARPROC)&VkCreate;
    if (!strcmp(n, "vkDestroyInstance")) return (FARPROC)&VkDestroy;
    if (!strcmp(n, "vkEnumeratePhysicalDevices")) return (FARPROC)&VkList;
    return !strcmp(n, "vkGetPhysicalDeviceProperties2") ? (FARPROC)&VkProps : nullptr;
}

// ---- import hooks
std::wstring Lower(const wchar_t* p) { std::wstring s(p ? p : L""); for (wchar_t& c : s) c = (wchar_t)towlower(c); return s; }
std::wstring Wide(const char* p) { std::wstring s; for (; p && *p; ++p) s += (wchar_t)(unsigned char)*p; return s; }
FARPROC HookOf(const char* name);

HMODULE FindModule(const std::wstring& path, bool load) {
    std::wstring n = Lower(path.c_str());
    const size_t sep = n.find_last_of(L"\\/");
    if (sep != std::wstring::npos) n = n.substr(sep + 1);
    if (n == L"core.dll") return g_core ? kCore : nullptr;
    if (n == L"d3d12.dll") return load && g_uma >= 0 ? kD3d12 : nullptr;
    if (n == L"winevulkan.dll") return load && g_wine ? kVulkan : nullptr;
    if (n.find(L'.') == std::wstring::npos) n += L".dll";
    static const wchar_t* const kReal[] = {L"kernel32.dll", L"kernelbase.dll", L"ntdll.dll", L"user32.dll", L"advapi32.dll", L"bcrypt.dll",
                                           L"api-ms-win-core-synch-l1-2-0.dll"};
    for (const wchar_t* r : kReal) if (n == r) return load ? LoadLibraryW(r) : GetModuleHandleW(r);
    return nullptr;  // every other module: not in this process, whatever the PC has
}
HMODULE WINAPI hGetModuleHandleW(LPCWSTR n) { return n ? FindModule(n, false) : (HMODULE)kBase; }
HMODULE WINAPI hGetModuleHandleA(LPCSTR n) { return n ? FindModule(Wide(n), false) : (HMODULE)kBase; }
HMODULE WINAPI hLoadLibraryW(LPCWSTR n) { return FindModule(n, true); }
HMODULE WINAPI hLoadLibraryA(LPCSTR n) { return FindModule(Wide(n), true); }
HMODULE WINAPI hLoadLibraryExW(LPCWSTR n, HANDLE, DWORD) { return FindModule(n, true); }
HMODULE WINAPI hLoadLibraryExA(LPCSTR n, HANDLE, DWORD) { return FindModule(Wide(n), true); }
BOOL WINAPI hFreeLibrary(HMODULE) { return TRUE; }
BOOL WINAPI hGetModuleHandleExW(DWORD fl, LPCWSTR n, HMODULE* o) {
    if (fl & GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS) {
        if (InImage((uint64_t)n)) { *o = (HMODULE)kBase; return TRUE; }
        return GetModuleHandleExW(fl, n, o);
    }
    *o = n ? FindModule(n, false) : (HMODULE)kBase;
    return *o != nullptr;
}
DWORD WINAPI hGetModuleFileNameW(HMODULE m, LPWSTR b, DWORD n) {
    if (m && m != (HMODULE)kBase) return GetModuleFileNameW(m, b, n);
    const std::wstring p = g_dir + L"\\game\\Nioh3.exe";
    if (p.size() + 1 > n) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return n; }
    wcscpy_s(b, n, p.c_str());
    return (DWORD)p.size();
}
DWORD WINAPI hGetModuleFileNameA(HMODULE m, LPSTR b, DWORD n) {
    wchar_t w[1024];
    if (!hGetModuleFileNameW(m, w, 1024)) return 0;
    const std::string s = Utf8(w);
    if (s.size() + 1 > n) return 0;
    strcpy_s(b, n, s.c_str());
    return (DWORD)s.size();
}
FARPROC WINAPI hGetProcAddress(HMODULE m, LPCSTR n) {
    if (!m || (uint64_t)n < 0x10000) return (uint64_t)n < 0x10000 && m && m != kCore && m != kD3d12 && m != kVulkan ? GetProcAddress(m, n) : nullptr;
    if (m == kCore) return !strcmp(n, "Nioh3Core_GetApi") ? (FARPROC)&CoreApi : nullptr;
    if (m == kD3d12) return !strcmp(n, "D3D12CreateDevice") ? (FARPROC)&FakeCreateDevice : nullptr;
    if (m == kVulkan) return !strcmp(n, "vkGetInstanceProcAddr") ? (FARPROC)&VkGet : nullptr;
    if (m == (HMODULE)kBase) return nullptr;
    if (!strcmp(n, "wine_get_version")) return g_wine ? (FARPROC)&WineVersion : nullptr;
    FARPROC p = GetProcAddress(m, n);
    // a function the mod hands to a cave keeps its real address (it is only stored); one that reaches the PC is the hook
    static const char* const kStore[] = {"Sleep", "WaitForSingleObject", "SetEvent", "CloseHandle", "SwitchToThread", "WaitOnAddress", "WakeByAddressAll"};
    for (const char* k : kStore) if (!strcmp(k, n)) return p;
    FARPROC h = p ? HookOf(n) : nullptr;
    return h ? h : p;
}
HANDLE WINAPI hCreateThread(LPSECURITY_ATTRIBUTES sa, SIZE_T st, LPTHREAD_START_ROUTINE fn, LPVOID arg, DWORD fl, LPDWORD tid) {
    Poll();
    if (g_threadsSeen++ == 0 && !g_configOnly) {
        DWORD t = 0;
        HANDLE h = CreateThread(sa, st, fn, arg, CREATE_SUSPENDED, &t);
        if (!h) Die(6, "cannot start the worker");
        g_workerTid = t;
        if (tid) *tid = t;
        HANDLE dup = nullptr;
        DuplicateHandle(GetCurrentProcess(), h, GetCurrentProcess(), &dup, 0, FALSE, DUPLICATE_SAME_ACCESS);
        g_worker = dup;
        (void)fl;
        return h;  // resumed by main() once the load is over
    }
    Text("THREAD");
    if (tid) *tid = 4;
    return CreateEventW(nullptr, TRUE, TRUE, nullptr);  // "already ended"
}
void WINAPI hSleep(DWORD ms) {
    g_clock += ms;
    if (OnWorker() && !g_hidden.empty()) {
        if (++g_sleeps == 3) { Unhide(); Text("PHASE\tcode readable"); }
        else Text("PHASE\twait round");
        return;
    }
    if (ms <= 20) Sleep(ms);  // the TSC calibrations need the real time
}
DWORD WINAPI hSleepEx(DWORD ms, BOOL) { hSleep(ms); return 0; }
DWORD WINAPI hGetTickCount() { return (DWORD)g_clock; }
ULONGLONG WINAPI hGetTickCount64() { return g_clock; }
// Windows copies every thread on the PC into a snapshot (60 ms each, one per install group). The mod only looks at its own process'
// threads, so the list holds just those: same decision, and nothing depends on what else runs on the PC.
std::vector<DWORD> g_tids;
size_t g_tidAt = 0;
const HANDLE kThreadList = (HANDLE)0x7EADull;
HANDLE WINAPI hCreateToolhelp32Snapshot(DWORD flags, DWORD pid) {
    if (flags != TH32CS_SNAPTHREAD) return CreateToolhelp32Snapshot(flags, pid);
    using Next = LONG(NTAPI*)(HANDLE, HANDLE, ACCESS_MASK, ULONG, ULONG, PHANDLE);
    static const auto next = reinterpret_cast<Next>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtGetNextThread"));
    g_tids.clear();
    g_tidAt = 0;
    for (HANDLE h = nullptr, n = nullptr; next && next(GetCurrentProcess(), h, THREAD_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, 0, 0, &n) == 0; h = n) {
        if (h) CloseHandle(h);
        if (WaitForSingleObject(n, 0) == WAIT_TIMEOUT) g_tids.push_back(GetThreadId(n));
    }
    return g_tids.empty() ? CreateToolhelp32Snapshot(flags, pid) : kThreadList;
}
BOOL WINAPI hThread32Next(HANDLE s, LPTHREADENTRY32 e) {
    if (s != kThreadList) return Thread32Next(s, e);
    if (g_tidAt >= g_tids.size()) { SetLastError(ERROR_NO_MORE_FILES); return FALSE; }
    e->th32ThreadID = g_tids[g_tidAt++];
    e->th32OwnerProcessID = GetCurrentProcessId();
    e->tpBasePri = 8;
    return TRUE;
}
BOOL WINAPI hThread32First(HANDLE s, LPTHREADENTRY32 e) {
    if (s != kThreadList) return Thread32First(s, e);
    g_tidAt = 0;
    return hThread32Next(s, e);
}
BOOL WINAPI hCloseHandle(HANDLE h) { return h == kThreadList ? TRUE : CloseHandle(h); }
BOOL WINAPI hVirtualProtect(LPVOID p, SIZE_T n, DWORD prot, PDWORD o) {
    Poll();
    const BOOL ok = VirtualProtect(p, n, prot, o);
    if (ok && (prot & (PAGE_EXECUTE_READWRITE | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY))) Arm(p, n);
    return ok;
}
BOOL WINAPI hWriteProcessMemory(HANDLE h, LPVOID p, LPCVOID s, SIZE_T n, SIZE_T* w) {
    Poll();
    Arm(p, n);
    const BOOL ok = WriteProcessMemory(h, p, s, n, w);
    Poll();
    return ok;
}
LPVOID WINAPI hVirtualAlloc(LPVOID p, SIZE_T n, DWORD t, DWORD prot) {
    LPVOID r = VirtualAlloc(p, n, t, prot);
    const int64_t d = (int64_t)((uint64_t)r - (uint64_t)kBase);
    if (r && p && NearIndex((uint64_t)r) < 0 && d > -0x7FFF0000ll && d < 0x7FFF0000ll) g_near.push_back({(uint8_t*)r, n});
    return r;
}
// files: only the run folder
bool InDir(const wchar_t* p) {
    wchar_t f[2048];
    if (!p || !GetFullPathNameW(p, 2048, f, nullptr)) return false;
    const std::wstring a = Lower(f), b = Lower(g_dir.c_str());
    return a.compare(0, b.size(), b) == 0 && (a.size() == b.size() || a[b.size()] == L'\\');
}
bool Refuse(const wchar_t* p, const char* what, bool write) {
    if (InDir(p)) return false;
    if (write) Textf("CALL\tREFUSED\t%s", what);  // never expected: a write outside the run folder
    SetLastError(write ? ERROR_ACCESS_DENIED : ERROR_PATH_NOT_FOUND);
    return true;
}
HANDLE WINAPI hCreateFileW(LPCWSTR p, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD d, DWORD f, HANDLE t) {
    if (Refuse(p, "CreateFile", (a & (GENERIC_WRITE | FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE)) != 0 || d != OPEN_EXISTING)) return INVALID_HANDLE_VALUE;
    HANDLE h = CreateFileW(p, a, s, sa, d, f, t);
    const std::wstring n = Lower(p);
    if (h != INVALID_HANDLE_VALUE && (a & GENERIC_WRITE) && n.size() > 4 && n.compare(n.size() - 4, 4, L".log") == 0 && !g_logFile) g_logFile = h;
    return h;
}
HANDLE WINAPI hCreateFileA(LPCSTR p, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD d, DWORD f, HANDLE t) { return hCreateFileW(Wide(p).c_str(), a, s, sa, d, f, t); }
BOOL WINAPI hWriteFile(HANDLE h, LPCVOID b, DWORD n, LPDWORD w, LPOVERLAPPED o) {
    if (h == g_logFile) {
        Poll();
        std::string s((const char*)b, n);
        while (!s.empty()) {
            const size_t e = s.find('\n');
            std::string l = s.substr(0, e);
            if (!l.empty() && l[0] == '[') l = l.substr(std::min(l.size(), l.find(']') + 2));  // the time
            if (!l.empty()) Text("LOG\t" + Clean(l));
            s = e == std::string::npos ? "" : s.substr(e + 1);
        }
    }
    return WriteFile(h, b, n, w, o);
}
BOOL WINAPI hDeleteFileW(LPCWSTR p) { return Refuse(p, "DeleteFile", true) ? FALSE : DeleteFileW(p); }
BOOL WINAPI hMoveFileExW(LPCWSTR a, LPCWSTR b, DWORD f) { return Refuse(a, "MoveFile", true) || Refuse(b ? b : a, "MoveFile", true) ? FALSE : MoveFileExW(a, b, f); }
BOOL WINAPI hMoveFileW(LPCWSTR a, LPCWSTR b) { return hMoveFileExW(a, b, MOVEFILE_COPY_ALLOWED); }
BOOL WINAPI hCopyFileW(LPCWSTR a, LPCWSTR b, BOOL f) { return Refuse(b, "CopyFile", true) || Refuse(a, "CopyFile", false) ? FALSE : CopyFileW(a, b, f); }
BOOL WINAPI hReplaceFileW(LPCWSTR a, LPCWSTR b, LPCWSTR c, DWORD f, LPVOID x, LPVOID y) { return Refuse(a, "ReplaceFile", true) || Refuse(b, "ReplaceFile", true) ? FALSE : ReplaceFileW(a, b, c, f, x, y); }
BOOL WINAPI hCreateDirectoryW(LPCWSTR p, LPSECURITY_ATTRIBUTES s) { return Refuse(p, "CreateDirectory", true) ? FALSE : CreateDirectoryW(p, s); }
BOOL WINAPI hRemoveDirectoryW(LPCWSTR p) { return Refuse(p, "RemoveDirectory", true) ? FALSE : RemoveDirectoryW(p); }
BOOL WINAPI hSetFileAttributesW(LPCWSTR p, DWORD a) { return Refuse(p, "SetFileAttributes", true) ? FALSE : SetFileAttributesW(p, a); }
DWORD WINAPI hGetFileAttributesW(LPCWSTR p) { return Refuse(p, "", false) ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(p); }
DWORD WINAPI hGetFileAttributesA(LPCSTR p) { return hGetFileAttributesW(Wide(p).c_str()); }
BOOL WINAPI hGetFileAttributesExW(LPCWSTR p, GET_FILEEX_INFO_LEVELS l, LPVOID o) { return Refuse(p, "", false) ? FALSE : GetFileAttributesExW(p, l, o); }
HANDLE WINAPI hFindFirstFileW(LPCWSTR p, LPWIN32_FIND_DATAW d) { return Refuse(p, "", false) ? INVALID_HANDLE_VALUE : FindFirstFileW(p, d); }
HANDLE WINAPI hFindFirstFileExW(LPCWSTR p, FINDEX_INFO_LEVELS l, LPVOID d, FINDEX_SEARCH_OPS o, LPVOID f, DWORD x) { return Refuse(p, "", false) ? INVALID_HANDLE_VALUE : FindFirstFileExW(p, l, d, o, f, x); }
// ini: every read's answer, every write
const char* IniName(LPCWSTR f, std::string& s) {
    s = Utf8(f);
    const size_t p = s.find_last_of("\\/");
    if (p != std::string::npos) s = s.substr(p + 1);
    return s.c_str();
}
UINT WINAPI hGetPrivateProfileIntW(LPCWSTR s, LPCWSTR k, INT d, LPCWSTR f) {
    const UINT v = Refuse(f, "", false) ? (UINT)d : GetPrivateProfileIntW(s, k, d, f);
    std::string n;
    Textf("INI\tread\t%s\t%ls\t%ls\t%d", IniName(f, n), s, k, (int)v);
    return v;
}
UINT WINAPI hGetPrivateProfileIntA(LPCSTR s, LPCSTR k, INT d, LPCSTR f) { return hGetPrivateProfileIntW(Wide(s).c_str(), Wide(k).c_str(), d, Wide(f).c_str()); }
DWORD WINAPI hGetPrivateProfileStringW(LPCWSTR s, LPCWSTR k, LPCWSTR d, LPWSTR o, DWORD n, LPCWSTR f) {
    if (Refuse(f, "", false)) { wcsncpy_s(o, n, d ? d : L"", _TRUNCATE); return (DWORD)wcslen(o); }
    const DWORD r = GetPrivateProfileStringW(s, k, d, o, n, f);
    std::string nm;
    if (s && k) Textf("INI\tread\t%s\t%ls\t%ls\t\"%s\"", IniName(f, nm), s, k, Clean(Utf8(o)).c_str());
    return r;
}
DWORD WINAPI hGetPrivateProfileStringA(LPCSTR s, LPCSTR k, LPCSTR d, LPSTR o, DWORD n, LPCSTR f) {
    if (Refuse(Wide(f).c_str(), "", false)) { strncpy_s(o, n, d ? d : "", _TRUNCATE); return (DWORD)strlen(o); }
    const DWORD r = GetPrivateProfileStringA(s, k, d, o, n, f);
    std::string nm;
    if (s && k) Textf("INI\tread\t%s\t%s\t%s\t\"%s\"", IniName(Wide(f).c_str(), nm), s, k, Clean(o).c_str());
    return r;
}
BOOL WINAPI hWritePrivateProfileStringW(LPCWSTR s, LPCWSTR k, LPCWSTR v, LPCWSTR f) {
    if (Refuse(f, "WritePrivateProfileString", true)) return FALSE;
    std::string n;
    if (s) Textf("INI\twrite\t%s\t%ls\t%ls\t%s", IniName(f, n), s, k ? k : L"(section)", v ? Clean(Utf8(v)).c_str() : "(delete)");
    return WritePrivateProfileStringW(s, k, v, f);
}
BOOL WINAPI hWritePrivateProfileStringA(LPCSTR s, LPCSTR k, LPCSTR v, LPCSTR f) {
    return hWritePrivateProfileStringW(s ? Wide(s).c_str() : nullptr, k ? Wide(k).c_str() : nullptr, v ? Wide(v).c_str() : nullptr, Wide(f).c_str());
}
// CPUs
DWORD_PTR Mask() { return g_threads >= 64 ? ~(DWORD_PTR)0 : ((DWORD_PTR)1 << g_threads) - 1; }
BOOL WINAPI hGetProcessAffinityMask(HANDLE, PDWORD_PTR p, PDWORD_PTR s) { *p = *s = Mask(); return TRUE; }
DWORD WINAPI hGetActiveProcessorCount(WORD) { return (DWORD)g_threads; }
WORD WINAPI hGetActiveProcessorGroupCount() { return 1; }
BOOL WINAPI hGetLogicalProcessorInformationEx(LOGICAL_PROCESSOR_RELATIONSHIP r, PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX b, PDWORD n) {
    if (r != RelationProcessorCore) { *n = 0; SetLastError(ERROR_NOT_SUPPORTED); return FALSE; }
    constexpr DWORD kOne = 48;
    const DWORD need = kOne * (DWORD)g_cores;
    if (!b || *n < need) { *n = need; SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE; }
    *n = need;
    memset(b, 0, need);
    const int per = std::max(1, g_threads / g_cores);
    for (int i = 0; i < g_cores; ++i) {
        auto e = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>((uint8_t*)b + kOne * i);
        e->Relationship = RelationProcessorCore;
        e->Size = kOne;
        e->Processor.Flags = per > 1 ? LTP_PC_SMT : 0;
        e->Processor.GroupCount = 1;
        e->Processor.GroupMask[0].Mask = (((KAFFINITY)1 << per) - 1) << (per * i);
    }
    return TRUE;
}
BOOL WINAPI hGetLogicalProcessorInformation(PSYSTEM_LOGICAL_PROCESSOR_INFORMATION, PDWORD n) { *n = 0; SetLastError(ERROR_NOT_SUPPORTED); return FALSE; }
void WINAPI hGetSystemInfo(LPSYSTEM_INFO s) { GetSystemInfo(s); s->dwNumberOfProcessors = (DWORD)g_threads; s->dwActiveProcessorMask = Mask(); s->wProcessorLevel = 0; s->wProcessorRevision = 0; }
BOOL WINAPI hIsProcessorFeaturePresent(DWORD) { return TRUE; }
BOOL WINAPI hGlobalMemoryStatusEx(LPMEMORYSTATUSEX m) {
    m->dwMemoryLoad = 50;
    m->ullTotalPhys = m->ullTotalPageFile = 32ull << 30;
    m->ullAvailPhys = m->ullAvailPageFile = 16ull << 30;
    m->ullTotalVirtual = m->ullAvailVirtual = 1ull << 47;
    m->ullAvailExtendedVirtual = 0;
    return TRUE;
}
// nothing leaves the process
PVOID WINAPI hAddVectoredExceptionHandler(ULONG, PVECTORED_EXCEPTION_HANDLER) { Text("CALL\tAddVectoredExceptionHandler"); return (PVOID)1; }
LPTOP_LEVEL_EXCEPTION_FILTER WINAPI hSetUnhandledExceptionFilter(LPTOP_LEVEL_EXCEPTION_FILTER) { Text("CALL\tSetUnhandledExceptionFilter"); return nullptr; }
BOOL WINAPI hCreateProcessW(LPCWSTR, LPWSTR, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD, LPVOID, LPCWSTR, LPSTARTUPINFOW, LPPROCESS_INFORMATION) { Text("CALL\tREFUSED\tCreateProcess"); SetLastError(ERROR_ACCESS_DENIED); return FALSE; }
HINSTANCE WINAPI hShellExecuteW(HWND, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, INT) { Text("CALL\tREFUSED\tShellExecute"); return (HINSTANCE)5; }
LONG WINAPI hRegOpenKeyExW(HKEY, LPCWSTR, DWORD, REGSAM, PHKEY) { return ERROR_FILE_NOT_FOUND; }
LONG WINAPI hRegOpenKeyExA(HKEY, LPCSTR, DWORD, REGSAM, PHKEY) { return ERROR_FILE_NOT_FOUND; }
LONG WINAPI hRegGetValueW(HKEY, LPCWSTR, LPCWSTR, DWORD, LPDWORD, PVOID, LPDWORD) { return ERROR_FILE_NOT_FOUND; }
LONG WINAPI hRegCreateKeyExW(HKEY, LPCWSTR, DWORD, LPWSTR, DWORD, REGSAM, const LPSECURITY_ATTRIBUTES, PHKEY, LPDWORD) { Text("CALL\tREFUSED\tRegCreateKey"); return ERROR_ACCESS_DENIED; }
LONG WINAPI hRegSetValueExW(HKEY, LPCWSTR, DWORD, DWORD, const BYTE*, DWORD) { Text("CALL\tREFUSED\tRegSetValue"); return ERROR_ACCESS_DENIED; }
void* WINAPI hWinHttpOpen(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD) { Text("CALL\tREFUSED\tWinHttpOpen"); SetLastError(ERROR_ACCESS_DENIED); return nullptr; }

struct Hook { const char* name; void* fn; };
const Hook kHooks[] = {
#define H(n) {#n, (void*)&h##n}
    H(GetModuleHandleW), H(GetModuleHandleA), H(LoadLibraryW), H(LoadLibraryA), H(LoadLibraryExW), H(LoadLibraryExA), H(FreeLibrary),
    H(GetModuleHandleExW), H(GetModuleFileNameW), H(GetModuleFileNameA), H(GetProcAddress), H(CreateThread), H(Sleep), H(SleepEx),
    H(GetTickCount), H(GetTickCount64), H(VirtualProtect), H(CreateToolhelp32Snapshot), H(Thread32First), H(Thread32Next), H(CloseHandle), H(WriteProcessMemory), H(VirtualAlloc), H(CreateFileW), H(CreateFileA), H(WriteFile),
    H(DeleteFileW), H(MoveFileExW), H(MoveFileW), H(CopyFileW), H(ReplaceFileW), H(CreateDirectoryW), H(RemoveDirectoryW),
    H(SetFileAttributesW), H(GetFileAttributesW), H(GetFileAttributesA), H(GetFileAttributesExW), H(FindFirstFileW), H(FindFirstFileExW),
    H(GetPrivateProfileIntW), H(GetPrivateProfileIntA), H(GetPrivateProfileStringW), H(GetPrivateProfileStringA),
    H(WritePrivateProfileStringW), H(WritePrivateProfileStringA), H(GetProcessAffinityMask), H(GetActiveProcessorCount),
    H(GetActiveProcessorGroupCount), H(GetLogicalProcessorInformationEx), H(GetLogicalProcessorInformation), H(GetSystemInfo),
    H(IsProcessorFeaturePresent), H(GlobalMemoryStatusEx), H(AddVectoredExceptionHandler), H(SetUnhandledExceptionFilter),
    H(CreateProcessW), H(ShellExecuteW), H(RegOpenKeyExW), H(RegOpenKeyExA), H(RegGetValueW), H(RegCreateKeyExW), H(RegSetValueExW), H(WinHttpOpen),
#undef H
};
FARPROC HookOf(const char* name) {
    for (const Hook& h : kHooks) if (!strcmp(h.name, name)) return (FARPROC)h.fn;
    return nullptr;
}

// ---- redirect the .asi's imports before its DllMain
struct NotifyData { ULONG flags; const void* fullName; const void* baseName; PVOID base; ULONG size; };
std::wstring g_asiName;
bool g_hooked = false;
struct UStr { USHORT len, cap; PWSTR b; };
VOID CALLBACK OnDll(ULONG reason, const NotifyData* d, PVOID) {
    if (reason != 1 || g_hooked) return;
    auto n = static_cast<const UStr*>(d->baseName);
    if (Lower(std::wstring(n->b, n->len / 2).c_str()) != Lower(g_asiName.c_str())) return;
    g_mod = (HMODULE)d->base;
    g_modSize = d->size;
    uint8_t* b = (uint8_t*)d->base;
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(b + reinterpret_cast<IMAGE_DOS_HEADER*>(b)->e_lfanew);
    for (auto i = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(b + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress); i->Name; ++i) {
        auto ilt = reinterpret_cast<IMAGE_THUNK_DATA64*>(b + i->OriginalFirstThunk);
        auto iat = reinterpret_cast<void**>(b + i->FirstThunk);
        for (; ilt->u1.AddressOfData; ++ilt, ++iat) {
            if (IMAGE_SNAP_BY_ORDINAL64(ilt->u1.Ordinal)) continue;
            FARPROC h = HookOf(reinterpret_cast<const char*>(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(b + (uint32_t)ilt->u1.AddressOfData)->Name));
            if (!h) continue;
            DWORD o;
            VirtualProtect(iat, 8, PAGE_READWRITE, &o);
            *iat = (void*)h;
            VirtualProtect(iat, 8, o, &o);
        }
    }
    g_hooked = true;
}

LONG WINAPI OnCrash(EXCEPTION_POINTERS* e) {
    const uint64_t ip = (uint64_t)e->ExceptionRecord->ExceptionAddress;
    char b[256];
    snprintf(b, sizeof b, "crash %08lX at %s+%llX, thread is %s", e->ExceptionRecord->ExceptionCode,
             ip >= (uint64_t)g_mod && ip < (uint64_t)g_mod + g_modSize ? "asi" : InImage(ip) ? "image" : "other",
             (unsigned long long)(ip - (InImage(ip) ? (uint64_t)kBase : (uint64_t)g_mod)), OnWorker() ? "the worker" : "not the worker");
    for (const Rec& r : g_rec) if (r.kind == 0) Out("%s", r.text.c_str());
    Die(3, b);
}

// ---- results
// "name size" lines (golden_ef.py reads them from the symbol tables of the .obj files the link names) -> the value now
void DumpState() {
    FILE* f = nullptr;
    if (_wfopen_s(&f, g_vars.c_str(), L"r") || !f) Die(4, "no variable list");
    std::map<std::string, uint64_t> at;
    for (const auto& e : g_sym) at[e.second] = e.first;
    char name[256];
    unsigned size = 0;
    while (fscanf_s(f, "%255s %u", name, (unsigned)sizeof name, &size) == 2) {
        auto it = at.find(name);
        if (it == at.end()) continue;
        std::vector<std::string> v;
        size_t keep = 0;
        const uint64_t n = std::min(size, 1u << 16);
        for (uint64_t o = 0; o < n; o += 8) {
            uint64_t q = 0;
            memcpy(&q, (void*)(it->second + o), (size_t)std::min<uint64_t>(8, n - o));
            const std::string d = Describe(q);
            char b[32];
            snprintf(b, sizeof b, "%llX", (unsigned long long)q);
            v.push_back(d.empty() ? b : d);
            if (q) keep = v.size();
        }
        std::string t;
        for (size_t k = 0; k < keep;) {
            size_t r = k;
            while (r < keep && v[r] == v[k]) ++r;
            t += (k ? " " : "") + v[k] + (r - k > 1 ? "*" + std::to_string(r - k) : "");
            k = r;
        }
        if (keep) Out("STATE\t%s\t%s", name, t.c_str());
    }
    fclose(f);
}
// the fields of one class, base classes included
void DumpFields(const uint8_t* c, ULONG cls) {
    HANDLE p = GetCurrentProcess();
    DWORD n = 0;
    if (!SymGetTypeInfo(p, (DWORD64)g_mod, cls, TI_GET_CHILDRENCOUNT, &n) || !n) return;
    std::vector<char> cb(sizeof(TI_FINDCHILDREN_PARAMS) + n * sizeof(ULONG));
    auto fc = reinterpret_cast<TI_FINDCHILDREN_PARAMS*>(cb.data());
    fc->Count = n;
    SymGetTypeInfo(p, (DWORD64)g_mod, cls, TI_FINDCHILDREN, fc);
    for (DWORD i = 0; i < n; ++i) {
        const ULONG id = fc->ChildId[i];
        DWORD off = 0, type = 0, tag = 0;
        ULONG64 len = 0;
        WCHAR* name = nullptr;
        if (!SymGetTypeInfo(p, (DWORD64)g_mod, id, TI_GET_SYMTAG, &tag) || (tag != 7 /*SymTagData*/ && tag != 18 /*SymTagBaseClass*/)) continue;
        if (!SymGetTypeInfo(p, (DWORD64)g_mod, id, TI_GET_OFFSET, &off)) continue;
        SymGetTypeInfo(p, (DWORD64)g_mod, id, TI_GET_TYPEID, &type);
        if (tag == 18) { DumpFields(c + off, type); continue; }
        SymGetTypeInfo(p, (DWORD64)g_mod, type, TI_GET_LENGTH, &len);
        SymGetTypeInfo(p, (DWORD64)g_mod, id, TI_GET_SYMNAME, &name);
        std::string v;
        if (len == 1) v = c[off] ? "1" : "0";
        else if (len == 128) v = "\"" + std::string((const char*)c + off) + "\"";
        else for (ULONG64 k = 0; k + 4 <= len; k += 4) v += (k ? " " : "") + std::to_string(*reinterpret_cast<const int*>(c + off + k));
        Out("CFG\t%ls\t%s", name ? name : L"?", v.c_str());
        LocalFree(name);
    }
}
void DumpConfig() {  // the resolved settings, field by field, from the type information of the test build
    auto get = reinterpret_cast<const uint8_t* (*)()>(GetProcAddress(g_mod, "EfGoldenConfig"));
    if (!get) Die(7, "EfGoldenConfig is not exported");
    const uint8_t* c = get();
    alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256] = {};
    auto si = reinterpret_cast<PSYMBOL_INFO>(buf);
    si->SizeOfStruct = sizeof(SYMBOL_INFO);
    si->MaxNameLen = 255;
    HANDLE p = GetCurrentProcess();
    if (!SymFromName(p, "g_efGoldenConfig", si)) Die(7, "no type information for the config");
    DumpFields(c, si->TypeIndex);
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
    std::wstring out;
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        auto next = [&]() { return i + 1 < argc ? std::wstring(argv[++i]) : std::wstring(); };
        if (a == L"--asi") g_asi = next();
        else if (a == L"--dump") g_dump = next();
        else if (a == L"--out") out = next();
        else if (a == L"--symdir") g_symdir = next();
        else if (a == L"--dir") g_dir = next();
        else if (a == L"--vars") g_vars = next();
        else if (a == L"--stamp") g_stamp = wcstoul(next().c_str(), nullptr, 16);
        else if (a == L"--uma") g_uma = _wtoi(next().c_str());
        else if (a == L"--cores") g_cores = _wtoi(next().c_str());
        else if (a == L"--threads") g_threads = _wtoi(next().c_str());
        else if (a == L"--wine") g_wine = true;
        else if (a == L"--config") g_configOnly = true;
        else if (a == L"--alone") g_core = false;
        else { fprintf(stderr, "golden_host: unknown option %ls\n", a.c_str()); return 2; }
    }
    g_synthetic = g_dump.empty();
    if (_wfopen_s(&g_out, out.c_str(), L"wb") || !g_out) return 2;
    g_ctx[N3CTX_PRESENT_PACED] = 1;
    // the Menu tool starts before Engine Fix and publishes its [General] ControllerFeatures (tools/menu/menu_main.cpp)
    const std::wstring menuIni = g_dir + L"\\game\\Mods\\Tools\\Menu\\Nioh3Menu.ini";
    if (GetFileAttributesW(menuIni.c_str()) != INVALID_FILE_ATTRIBUTES)
        g_ctx[N3CTX_EF_CTLFEAT] = GetPrivateProfileIntW(L"General", L"ControllerFeatures", 1, menuIni.c_str()) != 0;
    MapImage();
    g_asiName = g_asi.substr(g_asi.find_last_of(L'\\') + 1);
    using Reg = LONG(NTAPI*)(ULONG, void (CALLBACK*)(ULONG, const NotifyData*, PVOID), PVOID, PVOID*);
    auto reg = reinterpret_cast<Reg>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "LdrRegisterDllNotification"));
    PVOID cookie = nullptr;
    if (!reg || reg(0, &OnDll, nullptr, &cookie) != 0) Die(6, "no DLL load notification");
    SetUnhandledExceptionFilter(&OnCrash);
    if (!LoadLibraryW(g_asi.c_str())) Die(6, "the .asi does not load");
    if (!g_hooked) Die(6, "the .asi's imports were not redirected");
    LoadSymbols();
    if (g_configOnly) {
        DumpConfig();
        for (const Rec& r : g_rec) if (r.kind == 0 && !r.text.compare(0, 9, "INI\twrite")) Out("%s", r.text.c_str());
    } else {
        if (!g_worker) Die(6, "DllMain started no worker");
        ResumeThread(g_worker);
        if (WaitForSingleObject(g_worker, 300000) != WAIT_OBJECT_0) {
            SuspendThread(g_worker);
            for (const Rec& r : g_rec) if (r.kind == 0) Out("%s", r.text.c_str());
            Die(8, "the install worker did not finish in 300 s");
        }
        Poll();
        for (size_t o = 0; o < g_size; o += 0x1000)
            if (memcmp(kBase + o, g_shadow.data() + o, 0x1000) != 0) Ranges(2, (uint32_t)o, 0x1000);
        for (const Rec& r : g_rec) {
            if (r.kind == 0) { Out("%s", !r.text.compare(0, 4, "LOG\t") ? LogView(r.text).c_str() : r.text.c_str()); continue; }
            std::string hex;
            char t[4];
            for (uint8_t b : r.bytes) { snprintf(t, sizeof t, "%02X", b); hex += t; }
            Out("%s\t%X\t%zu\t%s\t%s", r.kind == 1 ? "W" : "LATE", r.rva, r.bytes.size(), hex.c_str(),
                View(r.bytes.data(), r.bytes.size(), (uint64_t)kBase + r.rva, true).c_str());
        }
        const uint64_t heap = (uint64_t)&g_rec[0];  // the hashes below must not depend on where this process has its heap
        if (View((const uint8_t*)&heap, 8, 0, false).find('{') != std::string::npos) Die(9, "View() takes a heap address for a reference");
        for (size_t i = 0; i < g_near.size(); ++i) {
            const std::string v = View(g_near[i].p, g_near[i].n, (uint64_t)g_near[i].p, false);
            Out("CAVE\t%zu\t%zX\t%08X", i, g_near[i].n, Fnv(v));
        }
        for (size_t r = 0; r < g_size;) {
            MEMORY_BASIC_INFORMATION mb{};
            VirtualQuery(kBase + r, &mb, sizeof mb);
            const size_t end = std::min(g_size, r + mb.RegionSize);
            for (; r < end; r += 0x1000) if (g_prot0[(uint32_t)r] != mb.Protect) Out("PROT\t%zX\t%lX->%lX", r, g_prot0[(uint32_t)r], mb.Protect);
        }
        DumpState();
    }
    Out("END\t0\tok");
    fflush(g_out);
    TerminateProcess(GetCurrentProcess(), 0);  // no DLL detach: nothing is saved or sent on the way out
    return 0;
}

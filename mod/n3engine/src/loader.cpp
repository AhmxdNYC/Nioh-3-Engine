// Nioh3Engine.asi (rewrite step 1, #162900): the only .asi. Loads Common/Core.dll, then each enabled module
// with LoadLibraryExW(full path, LOAD_WITH_ALTERED_SEARCH_PATH). A missing module = one log line; the others still load.
// Loads from a worker thread, not DllMain (loader lock; Proton DllMain crash noted in CamKi main.cpp).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <malloc.h>
#include <stdio.h>
#include <string>
#include <algorithm>
#include <stdint.h>
#include "core_api.h"
#include "liveflag_calc.h"
#include "switches.h"
#include "startwatch.h"
#include "loadfault_calc.h"
#include "overlay.h"
#include "startgate.h"
#include "tellbroken_calc.h"
#include "../../common/engine_paths.h"
#include "../../shared/single_instance_calc.h"
#include "../../shared/n3modlist.h"
#include "../../shared/n3manifest.h"
#include "../../shared/n3requires.h"
#include "../../shared/n3combo_calc.h"
#include "retired.h"
#include "../../shared/abi/combos_abi.h"
#include "../../shared/loader_ctx.h"
#include "../../shared/abi/modules_abi.h"
#include "../../shared/abi/reports_abi.h"
#include "../../shared/our_modules_gen.h"

static wchar_t g_root_raw[MAX_PATH];  // populated in DllMain without heap allocation under loader lock
static std::wstring g_root;  // the folder of this .asi (the game folder): dinput8.dll, scripts\, plugins\, other mods' .asi, the archive folder
static std::wstring g_eng, g_mods;  // our own files: engine root and Mods folder (engine_paths_calc.h; classic: g_root and g_root + Mods\)

// Report #303: one Nioh3Engine.asi per process (single_instance_calc.h). Filled in DllMain (kernel32 only, no heap).
static wchar_t g_self_path[MAX_PATH];
static wchar_t g_exe_path[MAX_PATH];
static n3single::Table* g_single = nullptr;  // the shared page; stays mapped for the life of the process
static bool g_self_in_root = false;
static int g_single_slot = -1;

// Folder and file names as UTF-8, both ways: a mod's folder may have any name.
static std::string narrow(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
static std::wstring widen(const std::string& s) {
    for (const UINT cp : {(UINT)CP_UTF8, (UINT)CP_ACP}) {  // a manifest saved in the PC's own code page is not valid UTF-8
        const DWORD f = cp == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0;
        const int n = MultiByteToWideChar(cp, f, s.c_str(), (int)s.size(), nullptr, 0);
        if (n <= 0) continue;
        std::wstring w((size_t)n, L'\0');
        MultiByteToWideChar(cp, f, s.c_str(), (int)s.size(), &w[0], n);
        return w;
    }
    return L"";
}
// One line into <engine root>\Nioh3Engine.log (the file Core writes) without Core: an inert copy never loads it.
static void append_engine_log(const char* level, const char* msg) {
    wchar_t lp[MAX_PATH];
    if (!N3P_EngineExeW(lp, MAX_PATH)) return;
    wchar_t* const nm = wcsrchr(lp, L'\\') + 1;
    if (nm - lp + 16 >= MAX_PATH) return;
    wcscpy_s(nm, MAX_PATH - (nm - lp), L"Nioh3Engine.log");
    SYSTEMTIME t;
    GetLocalTime(&t);
    char line[1400];
    const int n = _snprintf_s(line, sizeof line, _TRUNCATE, "%02d:%02d:%02d.%03d [%s] Loader: %s\n", t.wHour, t.wMinute, t.wSecond,
                              t.wMilliseconds, level, msg);
    const DWORD len = n > 0 ? (DWORD)n : (DWORD)strlen(line);
    OutputDebugStringA(line);
    for (int i = 0; i < 25; ++i) {  // a reader or Core holding the file: retry briefly (Core opens it share-all, as here)
        HANDLE f = CreateFileW(lp, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD w = 0;
            WriteFile(f, line, len, &w, nullptr);
            CloseHandle(f);
            return;
        }
        Sleep(2);
    }
}
static void utf8(const wchar_t* w, char* out, int n) {
    if (!w || !WideCharToMultiByte(CP_UTF8, 0, w, -1, out, n, nullptr, nullptr)) out[0] = 0;
}
// DllMain (loader lock held: every copy's DllMain runs one after another, so registration never interleaves). true = this copy
// runs the loader; false = inert duplicate (it has written its one log line). Any failure to judge = run, as before the guard.
static bool single_instance_claim() {
    const DWORD n = GetModuleFileNameW(nullptr, g_exe_path, MAX_PATH);
    if (!n || n >= MAX_PATH) { g_exe_path[0] = 0; return true; }
    g_self_in_root = n3single::InGameRoot(g_self_path, g_exe_path);
    wchar_t name[64];
    n3single::TableName(GetCurrentProcessId(), name, 64);
    HANDLE m = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, (DWORD)sizeof(n3single::Table), name);
    if (!m) return true;
    auto* t = (n3single::Table*)MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(n3single::Table));
    if (!t) { CloseHandle(m); return true; }
    g_single = t;  // handle + view stay open: the page lives as long as any copy is mapped (all of them, until exit)
    wchar_t rootCopy[MAX_PATH];
    const size_t d = n3single::DirLen(g_exe_path);
    bool rootOnDisk = false;
    if (d && d + 16 < MAX_PATH) {
        wmemcpy(rootCopy, g_exe_path, d);
        wcscpy_s(rootCopy + d, MAX_PATH - d, L"Nioh3Engine.asi");
        const DWORD a = GetFileAttributesW(rootCopy);
        rootOnDisk = a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
    } else {
        rootCopy[0] = 0;
    }
    const n3single::Reg r = n3single::Register(
        *t, g_self_path, g_self_in_root, rootOnDisk, [](volatile long* p) { return InterlockedIncrement(p); },
        [](volatile long* p, long v, long c) { return InterlockedCompareExchange(p, v, c); });
    g_single_slot = r.slot;
    if (r.active) return true;
    static char self8[MAX_PATH * 3], owner8[MAX_PATH * 3], root8[MAX_PATH * 3], line[1200];
    utf8(g_self_path, self8, sizeof self8);
    utf8(r.owner >= 0 ? t->path[r.owner] : nullptr, owner8, sizeof owner8);
    utf8(rootOnDisk ? rootCopy : nullptr, root8, sizeof root8);
    n3single::InertLine(line, sizeof line, self8, owner8, root8);
    append_engine_log("WRN", line);
    return false;
}
static bool same_path(const std::wstring& a, const std::wstring& b) { return a.size() == b.size() && _wcsicmp(a.c_str(), b.c_str()) == 0; }
// Report #303, end of the load: name the inert copies registered so far, then (game-folder copy only) move every duplicate
// found in update\ / scripts\ / plugins\ (plus registered ones elsewhere below the game folder) to Nioh3-old-asi-backup\<time>\,
// like the v2.0.4 stale-.asi move-aside. Renaming a loaded image is allowed; it stays inert in memory until the game exits.
static void retire_duplicate_loaders(const Nioh3CoreApi* api) {
    if (!g_exe_path[0]) return;
    std::vector<std::wstring> inert, cand;
    if (g_single) {
        const long cnt = g_single->count < n3single::kMaxCopies ? g_single->count : n3single::kMaxCopies;
        for (long i = 0; i < cnt; ++i) {
            if ((int)i == g_single_slot || !g_single->path[i][0]) continue;
            std::wstring p(g_single->path[i], wcsnlen(g_single->path[i], n3single::kPathLen));
            inert.push_back(p);
            cand.push_back(p);
        }
        if (g_single->count > n3single::kMaxCopies)
            api->log("Loader", N3_LOG_WARN, "single instance: %ld copies of Nioh3Engine.asi registered, only %d listed", g_single->count, n3single::kMaxCopies);
    }
    const std::wstring game(g_exe_path, n3single::DirLen(g_exe_path));
    for (int i = 0; i < n3single::kDupDirs; ++i) {
        const std::wstring p = game + n3single::DupDir(i) + L"Nioh3Engine.asi";
        const DWORD a = GetFileAttributesW(p.c_str());
        if (a == INVALID_FILE_ATTRIBUTES || (a & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) continue;
        bool dup = false;
        for (auto& c : cand) dup = dup || same_path(c, p);
        if (!dup) cand.push_back(p);
    }
    if (cand.empty()) return;
    std::wstring list;
    for (auto& p : inert) list += (list.empty() ? L"" : L", ") + p;
    if (!inert.empty())
        api->log("Loader", N3_LOG_WARN, "single instance: %zu inert duplicate cop%s of Nioh3Engine.asi in this process (loaded nothing): %s",
                 inert.size(), inert.size() == 1 ? "y" : "ies", narrow(list).c_str());
    if (!g_self_in_root) {
        for (auto& p : cand)
            api->log("Loader", N3_LOG_WARN, "duplicate %s left in place: the active copy (%s) is not the game-folder one; keep one Nioh3Engine.asi next to Nioh3.exe",
                     narrow(p).c_str(), narrow(g_self_path).c_str());
        return;
    }
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t stamp[32];
    swprintf_s(stamp, L"%04u%02u%02u-%02u%02u%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    const std::wstring top = g_eng + L"Nioh3-old-asi-backup\\", bak = top + stamp + L"\\";
    for (auto& p : cand) {
        if (!n3single::MoveAside(p.c_str(), g_self_path, g_exe_path, true)) continue;
        const DWORD a = GetFileAttributesW(p.c_str());
        if (a == INVALID_FILE_ATTRIBUTES || (a & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) continue;
        const std::wstring rel = n3single::RelUnder(p.c_str(), g_exe_path);
        CreateDirectoryW(top.c_str(), nullptr);
        CreateDirectoryW(bak.c_str(), nullptr);
        for (size_t k = rel.find(L'\\'); k != std::wstring::npos; k = rel.find(L'\\', k + 1))
            CreateDirectoryW((bak + rel.substr(0, k)).c_str(), nullptr);
        bool loaded = false;
        for (auto& q : inert) loaded = loaded || same_path(q, p);
        const bool moved = MoveFileExW(p.c_str(), (bak + rel).c_str(), MOVEFILE_WRITE_THROUGH) != 0;
        const DWORD error = GetLastError();
        if (moved)
            api->log("Loader", N3_LOG_WARN, "duplicate %s moved to Nioh3-old-asi-backup\\%s\\%s (%s); the next launch has one copy",
                     narrow(rel).c_str(), narrow(stamp).c_str(), narrow(rel).c_str(), loaded ? "it was loaded inert this launch" : "not loaded yet");
        else
            api->log("Loader", N3_LOG_ERROR, "duplicate %s could not be moved (error %lu); delete it and keep only the game-folder Nioh3Engine.asi",
                     narrow(rel).c_str(), error);
    }
}


// TASK #197309: Mods/<Folder>/manifest.ini files. Read errors and bad manifests are logged and skipped, never fatal.
static bool read_small(const std::wstring& path, std::string& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    char buf[n3m::kMaxText + 1];
    DWORD got = 0;
    const BOOL ok = ReadFile(f, buf, sizeof buf, &got, nullptr);
    CloseHandle(f);
    if (!ok) return false;
    out.assign(buf, got);
    return true;
}
constexpr size_t kMaxFound = 1000;  // manifests of one folder, or plugins
// "Mods\X\X.dll" / "Performance\X\X.dll" -> its full path in this install
static std::wstring ours(const std::wstring& rel) {
    wchar_t p[1024];
    return N3P_Target(g_root.c_str(), g_eng.c_str(), g_mods.c_str(), rel.c_str(), p, 1024) ? std::wstring(p) : g_eng + rel;
}
// The modules read their own folder with the ANSI API. When the ANSI code page cannot hold it, load through the short (8.3) folder name.
static std::wstring ansi_safe(const std::wstring& path) {
    BOOL lossy = FALSE;
    const size_t k = path.find_last_of(L'\\');
    if (GetACP() == CP_UTF8 || k == std::wstring::npos) return path;
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, path.c_str(), -1, nullptr, 0, nullptr, &lossy);
    wchar_t s[MAX_PATH];
    if (!lossy) return path;
    const DWORD n = GetShortPathNameW(path.substr(0, k + 1).c_str(), s, MAX_PATH);
    return n && n < MAX_PATH ? std::wstring(s) + path.substr(k + 1) : path;
}
// sub = L"Mods\\", L"Performance\\" (mods) or L"Mods\\Tools\\" (hidden tools, tools/README-tools.md)
static Nioh3Core_NoteArea_t g_note_area;  // null: an older Common\\Core.dll
static std::vector<n3m::Found> scan_manifests(const Nioh3CoreApi* api, const wchar_t* sub) {
    std::vector<n3m::Found> found;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((ours(sub) + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return found;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        const std::wstring dir = fd.cFileName, path = ours(sub) + dir + L"\\manifest.ini";
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        std::string text, err;
        n3m::Found f;
        f.folder = narrow(dir);
        f.base = narrow(sub);
        if (!read_small(path, text)) { api->log("Loader", N3_LOG_WARN, "manifest %s%s\\manifest.ini unreadable, skipped", f.base.c_str(), f.folder.c_str()); continue; }
        if (!n3m::Parse(text, f.m, err)) { api->log("Loader", N3_LOG_WARN, "manifest %s%s\\manifest.ini skipped: %s", f.base.c_str(), f.folder.c_str(), err.c_str()); continue; }
        for (const auto& ig : f.m.ignored)  // a key from a newer release, or a slip: skipped, the mod still loads
            api->log("Loader", N3_LOG_INFO, "manifest %s%s\\manifest.ini: %s (ignored)", f.base.c_str(), f.folder.c_str(), ig.c_str());
        f.m.folder = f.folder;
        if (g_note_area && !f.m.reportArea.empty()) {
            g_note_area(f.m.name.c_str(), f.m.reportArea.c_str());
            g_note_area(f.m.dll.substr(0, f.m.dll.size() - 4).c_str(), f.m.reportArea.c_str());
        }
        if (found.size() >= kMaxFound) { api->log("Loader", N3_LOG_WARN, "%s has more than %zu mods: %s and the ones after it are left out", f.base.c_str(), kMaxFound, f.folder.c_str()); break; }
        found.push_back(f);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}

static const Nioh3CoreApi* g_api;
// ---- Core's "modules" table (shared/abi/modules_abi.h): one row per module, before any of our own code loads ----
static Nioh3Core_ModuleAdd_t g_row_add;      // null with an older Core: no table, everything else works
static Nioh3Core_ModuleState_t g_row_state;
static void row_state(int row, int state, DWORD code = 0, HMODULE image = nullptr) {
    if (g_row_state && row >= 0) g_row_state(row, state, code, image);
}
static std::string u8(const std::wstring& w) {
    char b[2048];
    utf8(w.c_str(), b, sizeof b);
    return b;
}
// CompanyName and file version from the file's version resource; both stay "" when it has none
static void version_strings(const std::wstring& path, std::string& company, std::string& version) {
    DWORD dummy = 0;
    const DWORD size = GetFileVersionInfoSizeW(path.c_str(), &dummy);
    if (!size) return;
    std::vector<uint8_t> buf(size);
    if (!GetFileVersionInfoW(path.c_str(), 0, size, buf.data())) return;
    VS_FIXEDFILEINFO* fi = nullptr;
    UINT n = 0;
    if (VerQueryValueW(buf.data(), L"\\", (void**)&fi, &n) && fi && n >= sizeof *fi && (fi->dwFileVersionMS || fi->dwFileVersionLS))
        version = std::to_string(HIWORD(fi->dwFileVersionMS)) + "." + std::to_string(LOWORD(fi->dwFileVersionMS)) + "." +
                  std::to_string(HIWORD(fi->dwFileVersionLS)) + "." + std::to_string(LOWORD(fi->dwFileVersionLS));
    const WORD* tr = nullptr;
    wchar_t key[64] = L"\\StringFileInfo\\040904b0\\CompanyName";
    if (VerQueryValueW(buf.data(), L"\\VarFileInfo\\Translation", (void**)&tr, &n) && tr && n >= 4)
        swprintf_s(key, L"\\StringFileInfo\\%04x%04x\\CompanyName", tr[0], tr[1]);
    const wchar_t* v = nullptr;
    if (VerQueryValueW(buf.data(), key, (void**)&v, &n) && v) company = u8(v);
}
// Ours = a DLL name we ship, and the file does not say it is somebody else's. A manifest cannot claim it.
static bool ours_by_file(const std::wstring& file, const std::string& company) {
    const std::wstring stem = file.substr(0, file.find_last_of(L'.'));
    bool named = false;
    for (const wchar_t* n : our_modules::kDlls) named = named || !_wcsicmp(stem.c_str(), n);
    return named && (company.empty() || company == our_modules::kCompany);
}
// shown = "Mods\X\X.dll", path = the same file in full. The state is WAITING, or MISSING without a file.
static int row_add(int kind, const std::string& name, const std::wstring& shown, const std::wstring& path, const n3m::Manifest* mf, uint32_t flags = 0) {
    if (!g_row_add) return -1;
    WIN32_FILE_ATTRIBUTE_DATA d = {};
    const bool there = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d) != 0;
    const size_t cut = path.find_last_of(L'\\') + 1;
    const std::wstring folder = path.substr(0, cut), dll = path.substr(cut), stem = dll.substr(0, dll.find_last_of(L'.'));
    std::string company, version;
    if (there) version_strings(path, company, version);
    if (mf && !mf->version.empty()) version = mf->version;
    if (ours_by_file(dll, company)) flags |= N3MOD_F_OURS;
    if (mf) flags |= N3MOD_F_MANIFEST | (mf->reportIni ? N3MOD_F_REPORT_INI : 0);
    // without a manifest our modules keep the usual names beside the DLL (Core writes the loader's log); of a stranger nothing is known
    std::wstring ini, log, report;
    if (mf) {
        if (mf->iniNamed) ini = (mf->iniRoot ? g_eng : folder) + widen(mf->ini);
        if (!mf->log.empty()) log = (mf->logRoot ? g_eng : folder) + widen(mf->log);
        if (!mf->reportFile.empty()) report = g_eng + widen(mf->reportFile);
    } else if (kind == N3MOD_KIND_CORE) {
        ini = g_eng + L"Nioh3Engine.ini";
        log = g_eng + L"Nioh3Engine.log";
    } else if (flags & N3MOD_F_OURS) {
        ini = folder + stem + L".ini";
        log = folder + stem + L".log";
    }
    const std::string shown8 = u8(shown);
    N3ModuleInfo r = {};
    r.size = sizeof r;
    r.kind = kind;
    r.flags = flags;
    r.state = there ? N3MOD_WAITING : N3MOD_MISSING;
    r.name = name.c_str();
    r.version = version.c_str();
    r.folder = folder.c_str();
    r.dll = dll.c_str();
    r.ini = ini.c_str();
    r.log = log.c_str();
    r.report_file = report.c_str();
    r.log_lines = mf ? (uint32_t)mf->reportLogLines : 0;
    r.file = shown8.c_str();
    r.file_size = there ? ((uint64_t)d.nFileSizeHigh << 32) | d.nFileSizeLow : 0;
    r.file_time = there ? ((uint64_t)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime : 0;
    const int at = g_row_add(&r);
    static bool full;
    if (at < 0 && !full) { full = true; g_api->log("Loader", N3_LOG_WARN, "more modules than Core's list holds: %s and the ones after it are missing in reports and in the menu's list", name.c_str()); }
    return at;
}

// TASK #197602: drop-in mods written for kassent's NIOH3-Plugin-Loader (MIT, a dinput8.dll proxy) ship as
// plugins\*.dll exporting nioh3_plugin_initialize(param). That loader is also named dinput8.dll, so it cannot sit
// next to the ASI loader that loads us (one of the two gets overwritten). We host its API v1 instead: same folder,
// same struct, same call point (after the game creates its "Nioh3_Mutex"), same rule (false = unload). If the real
// plugin loader is in the process anyway (ours renamed to winmm/version), we load no plugins so none load twice.
struct Nioh3PluginInitializeParam {
    uint32_t loader_api_version;
    uint16_t game_version_major, game_version_minor, game_version_patch, game_version_build;
    const char* game_version_string;
    const char* game_root_dir;
    const char* plugins_dir;
};
typedef bool (*nioh3_plugin_initialize_fn)(const Nioh3PluginInitializeParam*);
static const uint32_t kPluginApiVersion = 1;

// SEH-guarded PE data-section scan (plain C types only, C2712): avoids 0xC0000005 on malformed/discarded/unmapped pages.
static bool image_has(HMODULE m, const char* needle) {
    if (!m || !needle || !needle[0]) return false;
    __try {
        auto* b = (const unsigned char*)m;
        auto* dos = (const IMAGE_DOS_HEADER*)b;
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew >= 0x100000) return false;
        auto* nt = (const IMAGE_NT_HEADERS*)(b + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
        const size_t n = strlen(needle), size = nt->OptionalHeader.SizeOfImage;
        if (size < sizeof(IMAGE_DOS_HEADER) || n == 0 || n > size) return false;
        auto* sec = IMAGE_FIRST_SECTION(nt);
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
            if (sec->Characteristics & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_DISCARDABLE)) continue;
            if (!(sec->Characteristics & IMAGE_SCN_MEM_READ)) continue;
            const size_t lo = sec->VirtualAddress;
            if (lo >= size) continue;
            size_t len = sec->Misc.VirtualSize;
            if (len > size - lo) len = size - lo;
            if (len < n) continue;
            for (size_t j = lo; j + n <= lo + len; ++j)
                if (b[j] == (unsigned char)needle[0] && memcmp(b + j, needle, n) == 0) return true;
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// kassent's loader resolves nioh3_plugin_initialize by name, so its image carries that string; the ASI loader does not.
// It may run as a proxy (dinput8.dll ...) or, after Mod Forge put the ASI loader back at dinput8.dll, as a renamed .asi
// (dinput8Proxy.asi, loaded by the ASI loader from the root, scripts\ or update\). Either way it loads plugins\*.dll
// itself, so we must not: a second nioh3_plugin_initialize call double-installs every plugin hook.
static wchar_t g_foreign_host[MAX_PATH];
static const wchar_t* foreign_plugin_host() {
    static const wchar_t* proxies[] = {L"dinput8.dll", L"winmm.dll", L"version.dll", L"dxgi.dll", L"d3d12.dll"};
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCWSTR)&foreign_plugin_host, &self);
    HMODULE mods[1024];
    DWORD need = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need)) return nullptr;
    const DWORD count = (need / sizeof(HMODULE)) < 1024 ? need / sizeof(HMODULE) : 1024;
    for (DWORD i = 0; i < count; ++i) {
        HMODULE m = mods[i];
        if (!m || m == self || m == GetModuleHandleW(nullptr)) continue;
        wchar_t p[MAX_PATH];
        DWORD len = GetModuleFileNameW(m, p, MAX_PATH);
        if (!len || len >= MAX_PATH || _wcsnicmp(p, g_root.c_str(), g_root.size()) != 0) continue;  // system copy
        const wchar_t* rel = p + g_root.size();
        const wchar_t* base = wcsrchr(p, L'\\');
        base = base ? base + 1 : p;
        // report #303: a duplicate Nioh3Engine.asi (inert, or an old copy without the guard) carries the same string; not a host
        if (_wcsicmp(base, L"Nioh3Engine.asi") == 0) continue;
        bool ours = false;
        for (long k = 0; g_single && k < g_single->count && k < n3single::kMaxCopies && !ours; ++k)
            ours = _wcsicmp(p, g_single->path[k]) == 0;
        if (ours) continue;
        bool cand = len > 4 && _wcsicmp(p + len - 4, L".asi") == 0
            && (base == rel || _wcsnicmp(rel, L"scripts\\", 8) == 0 || _wcsnicmp(rel, L"update\\", 7) == 0);
        if (!cand && base == rel)
            for (auto* n : proxies) if (_wcsicmp(base, n) == 0) cand = true;
        if (!cand || !image_has(m, "nioh3_plugin_initialize")) continue;
        wcsncpy_s(g_foreign_host, base, _TRUNCATE);
        return g_foreign_host;
    }
    return nullptr;
}
static void exe_version(uint16_t v[4]) {
    v[0] = v[1] = v[2] = v[3] = 0;
    wchar_t exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    DWORD dummy = 0, size = GetFileVersionInfoSizeW(exe, &dummy);
    if (!size) return;
    std::vector<unsigned char> buf(size);
    VS_FIXEDFILEINFO* fi = nullptr;
    UINT fl = 0;
    if (!GetFileVersionInfoW(exe, 0, size, buf.data()) || !VerQueryValueW(buf.data(), L"\\", (void**)&fi, &fl) || !fi)
        return;
    v[0] = HIWORD(fi->dwFileVersionMS); v[1] = LOWORD(fi->dwFileVersionMS);
    v[2] = HIWORD(fi->dwFileVersionLS); v[3] = LOWORD(fi->dwFileVersionLS);
}
// ---- a module that faults while it loads: the game goes on without it, and the Reports tool is told (loadfault_calc.h). Without
// Reports it is the log line and the row in Core's table, as for every other failure. The loader thread only.
static loadfault::Watch g_watch;
static EXCEPTION_RECORD g_fault_rec;  // the newest first-chance fault of a DllMain; its stack is gone when the load has failed
static CONTEXT g_fault_ctx;
static void tell_reports(int phase, const char* module, DWORD code, const EXCEPTION_RECORD* rec, const CONTEXT* ctx) {
    const N3ReportsApi* const r = (const N3ReportsApi*)N3SvcGet(g_api, N3_REPORTS_SVC, 1);
    if (!r || !r->load_fault) return;
    N3ReportFault f = {};
    f.size = sizeof f;
    f.phase = phase;
    f.module = module;
    f.code = code;
    f.record = rec;
    f.context = ctx;
    __try {
        r->load_fault(&f);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}
static LONG CALLBACK dllmain_first_chance(EXCEPTION_POINTERS* ep) {
    if (g_watch.FirstChance(GetCurrentThreadId(), ep->ExceptionRecord->ExceptionCode, (uintptr_t)ep->ExceptionRecord->ExceptionAddress)) {
        g_fault_rec = *ep->ExceptionRecord;
        g_fault_rec.ExceptionRecord = nullptr;
        g_fault_ctx = *ep->ContextRecord;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
// The filter of the __try around an Init. Its stack is still there, so Reports can walk it now; after a stack overflow there is no
// room for that, and init_overflow() tells it once the stack is unwound.
static LONG init_filter(EXCEPTION_POINTERS* ep, const char* module, DWORD* out_exc) {
    const DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (out_exc) *out_exc = code;
    const loadfault::Verdict v = g_watch.Fault(code, (uintptr_t)ep->ExceptionRecord->ExceptionAddress);
    if (v.report && code != loadfault::kStackOverflow) tell_reports(N3RP_PHASE_INIT, module, code, ep->ExceptionRecord, ep->ContextRecord);
    return EXCEPTION_EXECUTE_HANDLER;
}
static void init_overflow(const char* module, DWORD code) {
    if (code != loadfault::kStackOverflow) return;
    _resetstkoflw();  // the next overflow of this thread is an exception again, not the end of the process
    tell_reports(N3RP_PHASE_INIT, module, code, nullptr, nullptr);
}
// SEH guards in their own frames (no C++ objects here, C2712).
// call_plugin: 1 = true, 0 = false, -1 = faulted (out_exc receives exception code).
static int call_plugin(nioh3_plugin_initialize_fn fn, const Nioh3PluginInitializeParam* p, const char* module, DWORD* out_exc) {
    DWORD exc = 0;
    g_watch.Begin(loadfault::Phase::Init, GetCurrentThreadId());
    __try {
        const int r = fn(p) ? 1 : 0;
        g_watch.End(true);
        return r;
    } __except (init_filter(GetExceptionInformation(), module, &exc)) {
        init_overflow(module, exc);
        if (out_exc) *out_exc = exc;
        return -1;
    }
}
// safe_load_lib: loads a module or plugin. A fault in its DllMain is Windows' own to catch (LoadLibrary then just fails), so out_exc
// comes from the first-chance handler; the __except is for a structured exception that escapes LoadLibrary itself.
static HMODULE load_lib_seh(const wchar_t* path, DWORD* err, DWORD* exc) {
    __try {
        HMODULE h = LoadLibraryExW(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!h) *err = GetLastError();
        return h;
    } __except (*exc = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
static HMODULE safe_load_lib(const wchar_t* path, const char* module, DWORD* out_err, DWORD* out_exc) {
    DWORD err = 0, exc = 0;
    g_watch.Begin(loadfault::Phase::DllMain, GetCurrentThreadId());
    void* const veh = AddVectoredExceptionHandler(1, dllmain_first_chance);
    startwatch::Begin(module, "loading its DLL");
    HMODULE h = load_lib_seh(path, &err, &exc);
    startwatch::End();
    if (veh) RemoveVectoredExceptionHandler(veh);
    const loadfault::Verdict v = g_watch.End(h != nullptr);
    if (!h && !exc) exc = v.what.code;
    if (v.report) tell_reports(N3RP_PHASE_DLLMAIN, module, v.what.code, &g_fault_rec, &g_fault_ctx);
    if (out_err) *out_err = err;
    if (out_exc) *out_exc = h ? 0 : exc;
    return h;
}
// Does the DLL export fn? Asked without running any of its code (no DllMain, no imports), then unmapped again.
static bool exports_fn(const wchar_t* path, const char* fn) {
    HMODULE h = LoadLibraryExW(path, nullptr, DONT_RESOLVE_DLL_REFERENCES);
    const bool yes = h && GetProcAddress(h, fn);
    if (h) FreeLibrary(h);
    return yes;
}
// call_mod_init: 1 = returned cleanly (out_rc set), 0 = faulted (out_exc set).
static int call_mod_init_seh(Nioh3Mod_Init_t fn, const Nioh3CoreApi* api, const char* module, int* out_rc, DWORD* out_exc) {
    if (out_rc) *out_rc = 0;
    DWORD exc = 0;
    if (out_exc) *out_exc = 0;
    g_watch.Begin(loadfault::Phase::Init, GetCurrentThreadId());
    __try {
        int r = fn(api);
        g_watch.End(true);
        if (out_rc) *out_rc = r;
        return 1;
    } __except (init_filter(GetExceptionInformation(), module, &exc)) {
        init_overflow(module, exc);
        if (out_exc) *out_exc = exc;
        return 0;
    }
}
// The same, watched; Core takes back what a module published before it faulted (null with an older Core: it stays, as before).
static Nioh3Core_DropModule_t g_drop;
static int call_mod_init(Nioh3Mod_Init_t fn, const Nioh3CoreApi* api, const char* module, HMODULE image, int* out_rc, DWORD* out_exc) {
    startwatch::Begin(module, "Nioh3Mod_Init");
    const int ok = call_mod_init_seh(fn, api, module, out_rc, out_exc);
    startwatch::End();
    if (!ok && g_drop) g_drop(module, image);
    return ok;
}
// Fallback log when Common\Core.dll cannot be loaded or fails the ABI check (never fail silently).
static void log_early_failure(const char* msg, DWORD code) {
    char buf[256];
    _snprintf_s(buf, sizeof buf, _TRUNCATE, "Nioh3Engine Loader ERROR: %s (code %lu / 0x%08lX)\n", msg, code, code);
    OutputDebugStringA(buf);
    if (!g_root.empty()) {
        std::wstring lp = g_eng + L"Nioh3Engine.log";
        FILE* f = nullptr;
        if (_wfopen_s(&f, lp.c_str(), L"a") == 0 && f) {
            fputs(buf, f);
            fclose(f);
        }
    }
}
// Game paths for plugins in the ANSI code page, as kassent's loader passes them (narrow() would turn non-ASCII to '?').
static std::string acp(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
// Call one plugin's init and unload it on a clean false. A fault leaves it loaded: it may already have live hooks.
// Strings stay alive for the whole process (plugins may keep the pointers).
// 1 = it runs, 0 = it said no and is unloaded, -1 = it crashed
static int plugin_init(HMODULE h, const std::wstring& dir, const Nioh3CoreApi* api, const char* who, int row) {
    auto fn = (nioh3_plugin_initialize_fn)GetProcAddress(h, "nioh3_plugin_initialize");
    if (!fn) return 0;
    static uint16_t v[4];
    static std::string vs, root;
    static std::vector<std::string*> dirs;
    if (vs.empty()) {
        exe_version(v);
        vs = std::to_string(v[0]) + "." + std::to_string(v[1]) + "." + std::to_string(v[2]) + "." + std::to_string(v[3]);
        root = g_root.empty() ? std::string() : acp(g_root.substr(0, g_root.size() - 1));
    }
    std::string* d = new std::string(acp(dir));
    dirs.push_back(d);
    Nioh3PluginInitializeParam p{};
    p.loader_api_version = kPluginApiVersion;
    p.game_version_major = v[0]; p.game_version_minor = v[1]; p.game_version_patch = v[2]; p.game_version_build = v[3];
    p.game_version_string = vs.c_str();
    p.game_root_dir = root.c_str();
    p.plugins_dir = d->c_str();
    DWORD exc = 0;
    row_state(row, N3MOD_LOADING, 0, h);
    startwatch::Begin(who, "nioh3_plugin_initialize");
    const int r = call_plugin(fn, &p, who, &exc);
    startwatch::End();
    if (r == -1) {
        api->log("Loader", N3_LOG_ERROR, "%s: nioh3_plugin_initialize faulted, left loaded (0x%08lX, game %s)", who, exc, vs.c_str());
    } else {
        api->log("Loader", r == 1 ? N3_LOG_INFO : N3_LOG_WARN, "%s: nioh3_plugin_initialize %s (game %s)", who,
                 r == 1 ? "true" : "false, unloaded", vs.c_str());
    }
    if (r == 0) FreeLibrary(h);
    row_state(row, r == 1 ? N3MOD_LOADED : r == 0 ? N3MOD_FAILED : N3MOD_FAULTED, exc, r == 0 ? nullptr : h);
    return r;
}
// Wait (up to 3 min) for the game's own single-instance mutex, the point kassent's loader calls plugins at.
// 5 ms poll (down from 50 ms) shrinks the post-mutex concurrency window before game threads enter hot init (#197852).
// Note (review #197685): synchronous main-thread CreateMutexA hook remains the architectural follow-up if needed.
static bool wait_game_mutex() {
    wchar_t t[16];
    const bool test = GetEnvironmentVariableW(L"NIOH3_TEST_MUTEX_LIMIT_MS", t, 16) && _wtoi(t) > 0;  // tests only: do not wait the 3 min
    const ULONGLONG limit = test ? (ULONGLONG)_wtoi(t) : 180000, t0 = GetTickCount64();  // by the clock: Sleep(5) can take 15 ms
    do {
        HANDLE m = OpenMutexA(SYNCHRONIZE, FALSE, "Nioh3_Mutex");
        if (m) { CloseHandle(m); return true; }
        Sleep(5);
    } while (GetTickCount64() - t0 < limit);
    return false;
}
struct Wrapped { HMODULE h; std::wstring dir; std::string name; int row; };
static std::vector<Wrapped> g_wrapped;  // manifest mods whose dll is a NIOH3-Plugin-Loader plugin (load_all thread only)
// done(mod, why) after each: why = nullptr when it runs, else what the mods that need it are told.
template <class Done>
static void init_wrapped(const Nioh3CoreApi* api, Done&& done) {
    if (g_wrapped.empty()) return;
    const bool started = wait_game_mutex();
    if (!started) api->log("Loader", N3_LOG_WARN, "plugins: game mutex not seen in 3 min, %zu wrapped plugin(s) not started", g_wrapped.size());
    for (auto& w : g_wrapped) {
        const int r = started ? plugin_init(w.h, w.dir, api, w.name.c_str(), w.row) : 0;
        if (r == 1) api->log("Loader", N3_LOG_INFO, "%s loaded from manifest + plugin init", w.name.c_str());
        done(w, r == 1 ? nullptr : r < 0 ? "crashed while it started" : started ? "refused to start" : "was not started");
    }
}
// For the mods that start before the plugins: they hold their later patches back until this is 1 (shared/plugins_wait.h)
static void plugins_through(const Nioh3CoreApi* api, bool through) {
    if (NIOH3_CORE_HAS_V4(api) && api->ctx_set) api->ctx_set(N3CTX_LOADER_PLUGINS, through ? 1 : 0);
}
struct PluginItem { std::wstring name; int row; };
// The plugins of plugins\ that are switched on, each with its row in Core's table; empty = nothing for load_plugins to do.
static std::vector<PluginItem> plan_plugins(const Nioh3CoreApi* api, const std::wstring& ini) {
    const std::wstring dir = g_root + L"plugins";
    std::vector<std::wstring> files;
    std::vector<PluginItem> on;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((dir + L"\\*.dll").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return on;
    do {
        const size_t n = wcslen(fd.cFileName);
        // FindFirstFile "*.dll" also matches 8.3 aliases of longer names (x.dll.shrine-off); keep real .dll names only
        if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        if (n < 5 || _wcsicmp(fd.cFileName + n - 4, L".dll") != 0) continue;
        if (files.size() >= kMaxFound) { api->log("Loader", N3_LOG_WARN, "plugins\\ has more than %zu plugins: %s and the ones after it are left out", kMaxFound, narrow(fd.cFileName).c_str()); break; }
        files.push_back(fd.cFileName);
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    if (files.empty()) return on;
    std::sort(files.begin(), files.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
    if (const wchar_t* host = foreign_plugin_host()) {
        api->log("Loader", N3_LOG_INFO, "plugins: %s is NIOH3-Plugin-Loader; it loads the %zu plugin(s), not us", narrow(host).c_str(), files.size());
        return on;
    }
    bool readable = false;
    const Switches sw = ReadSwitchesAtStart(ini, L"Plugins", &readable);
    for (auto& name : files) {
        const std::wstring stem = name.substr(0, name.size() - 4);
        const int row = row_add(N3MOD_KIND_PLUGIN, u8(stem), L"plugins\\" + name, dir + L"\\" + name, nullptr);
        if (LiveFlagNext(1, sw.Find(stem.c_str()))) {
            on.push_back({name, row});
            continue;
        }
        row_state(row, N3MOD_OFF);
        api->log("Loader", N3_LOG_INFO, "%s off ([Plugins] %s=0)", narrow(L"plugins\\" + name).c_str(), narrow(stem).c_str());
    }
    return on;
}
// TASK #197728 (human #197725: both must run): plugins init BEFORE our modules, so their start-up checks of game code
// (AOB / vtable anchors) see the stock bytes; our hooks then chain onto theirs (shared/hookchain.h HcForeignJump, BossRematch
// HasSkillSlot). They still get the moment kassent's loader gives them (the game's mutex); only then do ours start.
// The exception is what the game waits for (BeforeGame=1, load_all "early"): the mutex comes from the game's main, which is held
// until those are ready, so they and the tools they use are loaded before this. What they
// patch later, they hold back until this is through (N3CTX_LOADER_PLUGINS).
// Only plugins that are on make ours wait (all off or none = no wait, the old start-up exactly).
static void load_plugins(const Nioh3CoreApi* api, const std::vector<PluginItem>& files, bool early) {
    if (files.empty()) return;
    const std::wstring dir = g_root + L"plugins";
    auto none = [&] { for (auto& f : files) row_state(f.row, N3MOD_SKIPPED); };
    const DWORD t0 = GetTickCount();
    if (!wait_game_mutex()) { none(); api->log("Loader", N3_LOG_WARN, "plugins: game mutex not seen in 3 min, %zu plugin(s) not loaded", files.size()); return; }
    // an .asi the ASI loader maps after ours (alphabetical) is only visible now: check again before loading anything
    if (const wchar_t* host = foreign_plugin_host()) {
        none();
        api->log("Loader", N3_LOG_INFO, "plugins: %s is NIOH3-Plugin-Loader; it loads the %zu plugin(s), not us", narrow(host).c_str(), files.size());
        return;
    }
    api->log("Loader", N3_LOG_INFO, "plugins: %zu found, init before our %smodules (waited %lu ms for the game mutex)", files.size(), early ? "other " : "", GetTickCount() - t0);
    int ok = 0;
    for (auto& f : files) {
        const std::wstring& name = f.name;
        const int row = f.row;
        const std::string who = narrow(L"plugins\\" + name);
        DWORD err = 0, exc = 0;
        row_state(row, N3MOD_LOADING);
        HMODULE h = safe_load_lib((dir + L"\\" + name).c_str(), who.c_str(), &err, &exc);
        if (!h) {
            row_state(row, exc ? N3MOD_FAULTED : N3MOD_FAILED, exc ? exc : err);
            if (exc) api->log("Loader", N3_LOG_ERROR, "%s load faulted (0x%08lX)", who.c_str(), exc);
            else api->log("Loader", N3_LOG_ERROR, "%s load failed, error %lu", who.c_str(), err);
            continue;
        }
        if (!GetProcAddress(h, "nioh3_plugin_initialize")) {
            // kassent's loader keeps a dll without the export (it may self-start in DllMain); do the same
            api->log("Loader", N3_LOG_INFO, "%s loaded (no nioh3_plugin_initialize export)", who.c_str());
            row_state(row, N3MOD_LOADED, 0, h);
            ++ok;
            continue;
        }
        if (plugin_init(h, dir, api, who.c_str(), row) == 1) ++ok;
    }
    api->log("Loader", N3_LOG_INFO, "plugins: %d of %zu loaded", ok, files.size());
}

// v2.0.4 (report #274): the ASI loader also loads *.asi from update\ (which overrides the root), scripts\ and plugins\.
// A layout-1 copy of one of our modules left there keeps the old version running and makes us skip that module, and
// no installer of that era cleans those folders. Move each one into Nioh3-old-asi-backup\<time>\ (renaming a loaded
// image is allowed) so the next launch is clean with nothing for the player to do. The module stays skipped for this
// launch: the old copy may already be loaded (or be loading), and two copies would install every hook twice.
static std::vector<std::wstring> retire_subdir_legacy(const Nioh3CoreApi* api) {
    std::vector<std::wstring> stale;
    static const wchar_t* const kSubs[] = {L"update\\", L"scripts\\", L"plugins\\"};
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t stamp[32];
    swprintf_s(stamp, L"%04u%02u%02u-%02u%02u%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    const std::wstring top = g_eng + L"Nioh3-old-asi-backup\\", bak = top + stamp + L"\\";
    auto mtime = [](const std::wstring& p, ULONGLONG* t) {
        WIN32_FILE_ATTRIBUTE_DATA d;
        if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) return false;
        *t = ((ULONGLONG)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
        return true;
    };
    // Report #326: file times are not proof of age (an updater or unzip writes its own times), so a v1.9 .asi copied in after the
    // v2 module looked "newer" and kept the old Training / Style meter running. The PE build stamp is: MSVC writes the link time
    // (EngineFix, BossRematch, CamKi). zig writes a hash instead (Training), so a stamp counts only inside a plausible build-time
    // range. One old .asi proven older than its module marks the whole leftover layout-1 set as old: they were installed together.
    auto pestamp = [](const std::wstring& p, DWORD* s) {
        HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE) return false;
        IMAGE_DOS_HEADER d{};
        IMAGE_NT_HEADERS64 n{};
        DWORD r = 0;
        bool ok = ReadFile(f, &d, sizeof d, &r, nullptr) && r == sizeof d && d.e_magic == IMAGE_DOS_SIGNATURE && d.e_lfanew > 0 &&
                  SetFilePointer(f, d.e_lfanew, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER &&
                  ReadFile(f, &n, sizeof n, &r, nullptr) && r == sizeof n && n.Signature == IMAGE_NT_SIGNATURE;
        CloseHandle(f);
        if (ok) *s = n.FileHeader.TimeDateStamp;
        return ok;
    };
    FILETIME ftNow;
    GetSystemTimeAsFileTime(&ftNow);
    const ULONGLONG unixNow = ((((ULONGLONG)ftNow.dwHighDateTime << 32) | ftNow.dwLowDateTime) - 116444736000000000ull) / 10000000ull;
    const DWORD nowStamp = (DWORD)(unixNow + 2 * 86400);
    auto plausible = [&](DWORD s) { return s >= 0x67000000u && s <= nowStamp; };  // 2024-10 .. now (+2 days of clock skew)
    // -1 = the root .asi is provably older than its module, +1 = provably newer, 0 = not provable from the stamps
    auto stampOrder = [&](const ModSpec& m, const std::wstring& old) {
        DWORD sm = 0, sa = 0;  // no old root copy (the normal case): nothing is opened
        if (GetFileAttributesW((g_root + old).c_str()) == INVALID_FILE_ATTRIBUTES) return 0;
        if (!pestamp(g_root + old, &sa) || !pestamp(ours(m.rel), &sm) || !plausible(sm) || !plausible(sa)) return 0;
        return sa < sm ? -1 : sa > sm ? 1 : 0;
    };
    bool setOld = false;
    for (auto& m : kMods) setOld = setOld || stampOrder(m, legacy_asi_name(m.rel)) < 0;
    // the mods we ship, then the ones that are part of another mod now (retired.h): an old copy of those is stale wherever it is
    std::vector<std::pair<const ModSpec*, std::wstring>> olds;
    for (auto& m : kMods) olds.push_back({&m, legacy_asi_name(m.rel)});
    for (auto& r : n3retired::kList) olds.push_back({nullptr, std::wstring(r.dll) + L".asi"});
    for (auto& [spec, old] : olds) {
        // Root copy too, but only when the module dll is newer: an old Mod Forge unpacks the layout-2 zip
        // without removing the root .asi, which then keeps the old version running. A root .asi written after the
        // module (an old schema-1 updater) is kept and wins as before (#163962) unless its build stamp shows it is older.
        const wchar_t* subs[] = {L"", kSubs[0], kSubs[1], kSubs[2]};
        ULONGLONG tm = 0, ta = 0;
        const int so = spec ? stampOrder(*spec, old) : -1;
        const bool rootOlder = so < 0 || (so == 0 && setOld) || (so == 0 && spec && mtime(ours(spec->rel), &tm) && mtime(g_root + old, &ta) && tm > ta);
        for (const wchar_t* sub : subs) {
            if (!*sub && !rootOlder) continue;
            const std::wstring src = g_root + sub + old;
            const DWORD a = GetFileAttributesW(src.c_str());
            if (a == INVALID_FILE_ATTRIBUTES || (a & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) continue;
            if (std::find(stale.begin(), stale.end(), old) == stale.end()) stale.push_back(old);
            const std::wstring dir = bak + sub;
            CreateDirectoryW(top.c_str(), nullptr);
            CreateDirectoryW(bak.c_str(), nullptr);
            CreateDirectoryW(dir.c_str(), nullptr);
            const wchar_t* where = *sub ? sub : L"the game folder";
            const bool moved = MoveFileExW(src.c_str(), (dir + old).c_str(), MOVEFILE_WRITE_THROUGH) != 0;
            const DWORD error = GetLastError();
            if (moved)
                api->log("Loader", N3_LOG_WARN, "old %s in %s moved to Nioh3-old-asi-backup\\%s\\%s (it kept the old version running); "
                         "the next launch uses the new module", narrow(old).c_str(), narrow(where).c_str(), narrow(stamp).c_str(), narrow(sub).c_str());
            else
                api->log("Loader", N3_LOG_ERROR, "old %s in %s could not be moved (error %lu); delete it", narrow(old).c_str(), narrow(where).c_str(), error);
        }
    }
    return stale;
}

static std::wstring ini_of(const n3m::Found& f) { return f.m.iniRoot ? g_eng + widen(f.m.ini) : ours(widen(f.base + f.folder + "\\" + f.m.ini)); }
// Mods that are part of another one now (retired.h): never loaded from their old folder, their switches go into the new mod's once.
static void fold_retired(const Nioh3CoreApi* api, const std::wstring& ini, std::vector<n3m::Found>& found) {
    std::wstring combos;
    for (size_t i = 0; i < found.size();) {
        if (const n3retired::Mod* const m = n3retired::Find(found[i].m)) {
            api->log("Loader", N3_LOG_INFO, "%s is part of %s now: %s%s is not loaded (it can be deleted)", narrow(m->shown).c_str(), narrow(m->now).c_str(), found[i].base.c_str(), found[i].folder.c_str());
            found.erase(found.begin() + (ptrdiff_t)i);
            continue;
        }
        if (n3m::Lower(found[i].m.name) == "modcombos") combos = ini_of(found[i]);
        ++i;
    }
    using n3retired::There;
    for (const auto& m : n3retired::kList) {
        if (m.settings == n3retired::Settings::none) continue;
        bool on = false;
        const std::wstring dir = ours(std::wstring(L"Mods\\") + m.was), own = dir + L"\\" + m.dll;
        const bool left = (m.fresh ? There(own + L".ini") || There(own + L".dll") : There(dir)) || There(g_eng + m.dll + L".ini") || There(g_root + m.dll + L".ini");
        if (n3retired::Fold(m, ini, left, found, combos, ini_of, &on))
            api->log("Loader", N3_LOG_INFO, "%s is part of %s now, its switch went in there%s", narrow(m.shown).c_str(), narrow(m.now).c_str(), on ? ": switched on, because it was on" : "");
    }
    for (const auto& m : n3retired::kList) {  // after every switch: one of several that was off turns its part off
        if (m.settings != n3retired::Settings::carry) continue;
        for (const auto& f : found) {
            if (n3m::Lower(f.m.name) != n3retired::Low(m.now)) continue;
            const std::wstring own = ours(widen(f.base + f.folder + "\\")), old = ours(std::wstring(L"Mods\\") + m.was);
            const n3retired::Carried r = n3retired::Carry(m, ini, ini_of(f), own, {own, old + L"\\", g_eng, g_root});
            const std::string shown = narrow(m.shown), now = narrow(m.now);
            if (r.failed) api->log("Loader", N3_LOG_WARN, "%s: its settings could not be taken over into %s, again at the next start", shown.c_str(), now.c_str());
            else if (!r.from.empty()) api->log("Loader", N3_LOG_INFO, "%s: %d settings went into %s, from %s", shown.c_str(), r.keys, now.c_str(), narrow(r.from).c_str());
            if (r.kept) api->log("Loader", N3_LOG_INFO, "%s: its old settings file is kept in \"Old settings\" of %s", shown.c_str(), now.c_str());
            if (r.off) api->log("Loader", N3_LOG_INFO, "%s: it was off, so its part of %s is off", shown.c_str(), now.c_str());
            RemoveDirectoryW(old.c_str());  // only when it is empty
            break;
        }
    }
}

// File overlays of mods with Overlay=1 (overlay.h). InitializeASI is called by the ASI loader on the game's main thread, outside
// the loader lock and before the game's main; what it found goes to the log from load_all, once Core has it open.
static n3ovl::Report g_ovl;
static HANDLE g_ovl_done;                // set when g_ovl may be read
static volatile LONG g_ovl_called = 0;
static void overlay_run() {
    try { n3ovl::Run(g_root_raw, g_ovl); }
    catch (...) { g_ovl.add(N3_LOG_ERROR, "overlays: out of memory or an unexpected error"); }
}
static void overlay_guarded() {
    __try { overlay_run(); }
    __except (EXCEPTION_EXECUTE_HANDLER) { append_engine_log("ERR", "overlays faulted; the game uses its own files where none is active"); }
}
// The game's main waits here until the modules with BeforeGame=1 are ready (startgate.h). The line goes out at once: Core is there by then.
static void gate_run() {
    try {
        int level = N3_LOG_INFO;
        const std::string line = startgate::Hold(g_root_raw, level);
        const Nioh3CoreApi* api;
        { startgate::Lock l; api = startgate::g_s.api; }
        if (line.empty()) return;
        if (api) api->log("Loader", level, "%s", line.c_str());
        else append_engine_log(level == N3_LOG_WARN ? "WRN" : "INF", line.c_str());
    } catch (...) { append_engine_log("ERR", "start: out of memory or an unexpected error, the game did not wait for the mods"); }
}
static void gate_guarded() {
    __try { gate_run(); }
    __except (EXCEPTION_EXECUTE_HANDLER) { append_engine_log("ERR", "start: the wait for the mods faulted, the game goes on"); }
}
extern "C" __declspec(dllexport) void InitializeASI() {
    if (!g_root_raw[0] || InterlockedExchange(&g_ovl_called, 1)) return;  // an inert duplicate, or called twice
    overlay_guarded();
    if (g_ovl_done) SetEvent(g_ovl_done);
    gate_guarded();
}
static void overlay_log(const Nioh3CoreApi* api) {
    if (g_ovl_done) WaitForSingleObject(g_ovl_done, 2000);  // the ASI loader calls it right after loading us
    if (InterlockedCompareExchange(&g_ovl_called, 0, 0)) {
        if (g_ovl_done && WaitForSingleObject(g_ovl_done, 30000) == WAIT_OBJECT_0)
            for (const auto& l : g_ovl.lines) api->log("Loader", l.first, "%s", l.second.c_str());
        return;
    }
    static N3P_Roots r;
    if (N3P_Resolve(g_root_raw, &r))
        for (const auto& m : n3ovl::Mods(r))
            if (m.list) {
                api->log("Loader", N3_LOG_WARN, "overlay of %s off: the ASI loader in use did not call InitializeASI; the game uses its own files", m.mod.c_str());
                n3ovl::WriteStatus(m.dir, "off\t*\tloader\tthe ASI loader in use did not call InitializeASI\n");
            }
}

// v4 tools (tools/README-tools.md): Mods\Tools\<Folder>\manifest.ini with Tool=1. Loaded first and always (no [Mods] key, no Mods
// page row), Init gets the v4 table, never unloaded. A tool idles until a mod acquires it. Needs a v4 Core (tools only talk to it).
// plan_tools: every manifest in Mods\Tools with its row in Core's table; load_tools runs the ones it kept.
// The names of all Tool=1 manifests (loaded or not) go to the mod list: a Mods\<same name> folder left by an older layout (2.0.28:
// Mods\TokoyamiWatch became Mods\Tools\TokoyamiWatch) is then skipped, so the same DLL never runs twice.
struct ToolItem { std::string name; std::wstring rel, path; int row; bool first; n3m::Manifest m; bool done = false; };
// A broken tool with Tell= in its manifest: one message box per start, whatever the number of tools.
static std::wstring g_tell;
static void tell_later(const Nioh3CoreApi* api, const n3m::Manifest& m, const std::wstring& file, tellbroken::Why why) {
    if (m.tell.empty() || why == tellbroken::kFine || !g_tell.empty()) return;
    const std::wstring ini = m.iniRoot ? g_eng + widen(m.ini) : ours(L"Mods\\Tools\\" + widen(m.folder) + L"\\" + widen(m.ini));
    if (!tellbroken::Wanted(m, [&](const std::string& s, const std::string& k) { return GetPrivateProfileIntW(widen(s).c_str(), widen(k).c_str(), 1, ini.c_str()); })) {
        api->log("Loader", N3_LOG_INFO, "tool %s cannot run; no message to the player, who has switched it off", m.name.c_str());
        return;
    }
    api->log("Loader", N3_LOG_WARN, "tool %s cannot run: the player is told in a message box", m.name.c_str());
    g_tell = tellbroken::Text(widen(m.tell), file, why);
}
static DWORD WINAPI tell_box(LPVOID) {
    const HMODULE u = LoadLibraryW(L"user32.dll");
    const auto box = u ? (decltype(&MessageBoxW))GetProcAddress(u, "MessageBoxW") : nullptr;
    if (box) box(nullptr, g_tell.c_str(), n3box::kTitle, MB_OK | MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND);
    return 0;
}
static void tell_now() {
    if (g_tell.empty()) return;
    if (HANDLE h = CreateThread(nullptr, 0, tell_box, nullptr, 0, nullptr)) CloseHandle(h);  // its own thread: the game goes on
}
static std::vector<ToolItem> plan_tools(const Nioh3CoreApi* api) {
    const auto found = scan_manifests(api, L"Mods\\Tools\\");
    std::vector<ToolItem> names;
    if (found.empty()) return names;
    if (!NIOH3_CORE_HAS_V4(api)) {
        api->log("Loader", N3_LOG_WARN, "%u tools in Mods\\Tools skipped: Common\\Core.dll is older than v4", (unsigned)found.size());
        for (auto& f : found) if (f.m.tool) tell_later(api, f.m, L"Common\\Core.dll", tellbroken::kOldCore);
        return names;
    }
    for (auto& f : found) {
        const n3m::Manifest& mf = f.m;
        const std::wstring rel = L"Mods\\Tools\\" + widen(mf.folder) + L"\\" + widen(mf.dll), path = ours(rel);
        const int row = row_add(N3MOD_KIND_TOOL, mf.name, rel, path, &mf);
        auto skipped = [&] { if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) row_state(row, N3MOD_SKIPPED); };
        if (!mf.tool) { skipped(); api->log("Loader", N3_LOG_WARN, "Mods\\Tools\\%s skipped: its manifest has no Tool=1", mf.folder.c_str()); continue; }
        bool dup = false;
        for (auto& n : names) dup = dup || n3m::Lower(n.name) == n3m::Lower(mf.name);
        if (dup) { skipped(); api->log("Loader", N3_LOG_WARN, "tool %s in Mods\\Tools\\%s skipped: another folder already has that name", mf.name.c_str(), mf.folder.c_str()); continue; }
        names.push_back({mf.name, rel, path, row, mf.loadFirst, mf});
    }
    return names;
}
static bool wants_tool(const std::vector<std::string>& names, const std::string& tool) {
    for (const auto& n : names) if (n3m::Lower(n) == n3m::Lower(tool)) return true;
    return false;
}
// Adds the tools that the named ones use themselves, until nothing new comes
static void add_used_tools(const std::vector<ToolItem>& tools, std::vector<std::string>& names) {
    for (size_t before = 0; before != names.size();) {
        before = names.size();
        for (const ToolItem& t : tools)
            if (wants_tool(names, t.name))
                for (const auto& u : t.m.uses) if (!wants_tool(names, u)) names.push_back(u);
    }
}
// Loads the tools `pick` wants that did not have their turn yet, in their usual order
template <class Pick>
static void load_tools(const Nioh3CoreApi* api, std::vector<ToolItem>& tools, Pick&& pick) {
    for (ToolItem& mf : tools) {
        if (mf.done || !pick(mf)) continue;
        mf.done = true;
        startgate::Turn turn(mf.name);
        const std::wstring &rel = mf.rel, &path = mf.path;
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) { api->log("Loader", N3_LOG_WARN, "tool %s missing (%s), skipped", mf.name.c_str(), narrow(rel).c_str()); tell_later(api, mf.m, rel, tellbroken::kNotLoaded); continue; }
        row_state(mf.row, N3MOD_LOADING);
        DWORD err = 0, exc = 0;
        HMODULE h = safe_load_lib(ansi_safe(path).c_str(), mf.name.c_str(), &err, &exc);
        row_state(mf.row, h ? N3MOD_LOADING : exc ? N3MOD_FAULTED : N3MOD_FAILED, exc ? exc : err, h);
        if (!h) {
            if (exc) api->log("Loader", N3_LOG_ERROR, "tool %s load faulted (0x%08lX)", mf.name.c_str(), exc);
            else api->log("Loader", N3_LOG_ERROR, "tool %s load failed, error %lu", mf.name.c_str(), err);
            tell_later(api, mf.m, rel, tellbroken::kNotLoaded);
            continue;
        }
        auto init = (Nioh3Mod_Init_t)GetProcAddress(h, "Nioh3Mod_Init");
        if (!init) { row_state(mf.row, N3MOD_LOADED, 0, h); api->log("Loader", N3_LOG_WARN, "tool %s loaded but has no Nioh3Mod_Init", mf.name.c_str()); tell_later(api, mf.m, rel, tellbroken::kNotStarted); continue; }
        int r = 0;
        DWORD iexc = 0;
        const bool ok = call_mod_init(init, api, mf.name.c_str(), h, &r, &iexc) != 0;
        row_state(mf.row, ok ? N3MOD_LOADED : N3MOD_FAULTED, iexc, h);
        if (ok) turn.Ran(r);
        if (ok) api->log("Loader", N3_LOG_INFO, "tool %s loaded + init (%d)", mf.name.c_str(), r);
        else api->log("Loader", N3_LOG_ERROR, "tool %s Nioh3Mod_Init faulted (0x%08lX), left loaded", mf.name.c_str(), iexc);
        tell_later(api, mf.m, rel, tellbroken::AfterInit(ok, r));
    }
}

static DWORD WINAPI load_all(LPVOID) {
    if (!g_root_raw[0]) return 1;
    g_root.assign(g_root_raw);
    static N3P_Roots roots;
    if (!N3P_Resolve(g_root_raw, &roots)) return 1;
    g_eng = roots.engine;
    g_mods = roots.mods;
    std::wstring core = g_eng + L"Common\\Core.dll";
    DWORD core_err = 0, core_exc = 0;
    HMODULE hc = safe_load_lib(core.c_str(), "Core", &core_err, &core_exc);
    if (!hc) {
        log_early_failure(core_exc ? "Common\\Core.dll load faulted" : "Common\\Core.dll load failed", core_exc ? core_exc : core_err);
        return 1;
    }
    auto get = (Nioh3Core_GetApi_t)GetProcAddress(hc, "Nioh3Core_GetApi");
    // v3 Core first, else a v2 Core (mixed install: newer loader, older Common\Core.dll): modules then get the v2 table and
    // nothing loads dormant (no live flags).
    // v4 Core (tools) first, then v3, then v2.
    const Nioh3CoreApi* api = get ? get(NIOH3_CORE_API_VERSION) : nullptr;
    if (!api && get) api = get(NIOH3_CORE_API_V3);
    if (!api && get) api = get(NIOH3_CORE_API_V2);
    const uint32_t apiv = api ? LoaderCoreVersion(api->version, api->size, (uint32_t)NIOH3_CORE_API_V2_SIZE, (uint32_t)NIOH3_CORE_API_V3_SIZE) : 0;
    if (!api || !apiv || !api->log) {
        log_early_failure("Common\\Core.dll ABI mismatch or missing Nioh3Core_GetApi", api ? api->version : 0);
        return 2;
    }
    g_api = api;
    startgate::Core(api);
    g_row_add = (Nioh3Core_ModuleAdd_t)GetProcAddress(hc, "Nioh3Core_ModuleAdd");
    g_row_state = (Nioh3Core_ModuleState_t)GetProcAddress(hc, "Nioh3Core_ModuleState");
    row_state(row_add(N3MOD_KIND_CORE, "Core", L"Common\\Core.dll", core, nullptr), N3MOD_LOADED, 0, hc);
    g_note_area = (Nioh3Core_NoteArea_t)GetProcAddress(hc, "Nioh3Core_NoteArea");
    std::wstring ini = g_eng + L"Nioh3Engine.ini";
    api->log("Loader", N3_LOG_INFO, "Nioh3Engine loader, Core API v%u", api->version);
    api->log("Loader", N3_LOG_INFO, "layout: %s, engine folder %s, Mods folder %s", roots.tidy ? "tidy" : "classic", narrow(g_eng).c_str(), narrow(g_mods).c_str());
    if (g_single)
        api->log("Loader", N3_LOG_INFO, "single instance: active copy %s (pid %lu)%s", narrow(g_self_path).c_str(), GetCurrentProcessId(),
                 g_self_in_root ? "" : ", not the game-folder copy");
    else
        api->log("Loader", N3_LOG_WARN, "single instance: guard unavailable (no shared page); copy %s runs unchecked", narrow(g_self_path).c_str());
    g_drop = (Nioh3Core_DropModule_t)GetProcAddress(hc, "Nioh3Core_DropModule");
    startwatch::Start(api);
    // Reports before any code that can crash, ours or a plugin's (load_plugins can also wait minutes for the game's mutex)
    std::vector<ToolItem> tools = plan_tools(api);
    load_tools(api, tools, [](const ToolItem& t) { return t.first; });
    const std::vector<PluginItem> plugins = plan_plugins(api, ini);
    plugins_through(api, plugins.empty());
    const std::vector<std::wstring> stale = retire_subdir_legacy(api);
    // v3 live on/off: Core's flag per [Mods] name; the loader hands Core every module it loads (Core calls Nioh3Mod_SetEnabled on a flip)
    const bool live = apiv >= 3 && NIOH3_CORE_HAS_V3(api) && api->mod_flag;
    const auto note = live ? (Nioh3Core_NoteSwitch_t)GetProcAddress(hc, "Nioh3Core_NoteSwitch") : nullptr;  // null: an older Core
    bool readable = false;
    Switches sw = ReadSwitchesAtStart(ini, L"Mods", &readable);
    if (!readable) api->log("Loader", N3_LOG_WARN, "Nioh3Engine.ini could not be read for 2 s (another program holds it): the mods start as if it had no switches");
    auto regmod = live ? (Nioh3Core_RegisterModule_t)GetProcAddress(hc, "Nioh3Core_RegisterModule") : nullptr;
    int loaded = 0, total = 0, withManifest = 0;
    // report #304: what loaded, and why the others did not, for the Requires= check after the list
    std::vector<std::string> loadedNames;
    std::vector<std::pair<std::string, std::string>> notLoaded;
    auto skip = [&](const std::string& n, const std::string& why) { notLoaded.push_back({n, why}); };
    // One list: every Mods\\<Folder> and Performance\\<Folder> with a manifest.ini, by its Order= (n3manifest.h LoadOrder). A new mod
    // needs its folder and manifest, nothing here. n3modlist.h (generated) is for a mod of ours whose manifest or folder is missing.
    std::vector<n3m::Found> found = scan_manifests(api, L"Performance\\");
    for (auto& f : scan_manifests(api, L"Mods\\")) found.push_back(f);
    fold_retired(api, ini, found);
    if (readable) sw = ReadSwitches(ini, L"Mods");
    std::vector<n3m::Known> known;
    for (auto& m : kMods) {
        const std::string rel = narrow(m.rel);
        known.push_back({narrow(m.name), rel.substr(0, rel.find_last_of('\\') + 1), GetFileAttributesW(ours(m.rel).c_str()) != INVALID_FILE_ATTRIBUTES});
    }
    const std::vector<n3m::LoadItem> order = n3m::LoadOrder(found, known);
    // Core's table is complete before the first tool without LoadFirst=1 loads: tools, plugins, then mods in load order; an old root
    // .asi gets a row of its own
    std::vector<int> rows;
    for (const auto& it : order) {
        const n3m::Found* const f = it.found >= 0 ? &found[(size_t)it.found] : nullptr;
        const std::wstring rel = f ? widen(f->base + f->folder + "\\" + f->m.dll) : std::wstring(kMods[it.known].rel);
        const int kind = n3m::Lower(narrow(rel)).rfind("performance\\", 0) == 0 ? N3MOD_KIND_PERFORMANCE : N3MOD_KIND_MOD;
        rows.push_back(row_add(kind, it.name, rel, ours(rel), f ? &f->m : nullptr));
        const std::wstring old = legacy_asi_name(rel.c_str());
        if (it.duplicate || GetFileAttributesW((g_root + old).c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        const int o = row_add(kind, it.name, old, g_root + old, nullptr, N3MOD_F_OLD_COPY);
        row_state(o, N3MOD_WAITING, 0, GetModuleHandleW(old.c_str()));
    }
    // Core's list of mod combos, complete before the first mod loads (n3combo_calc.h). null: an older Core, then every combo is just on
    if (const auto add = (Nioh3Core_ComboAdd_t)GetProcAddress(hc, "Nioh3Core_ComboAdd")) {
        const auto addSetting = (Nioh3Core_ComboSettingAdd_t)GetProcAddress(hc, "Nioh3Core_ComboSettingAdd");
        for (const auto& p : n3combo::Pairs(found)) {
            if (!add(p.mod.c_str(), p.partner.c_str(), p.modShown.c_str(), p.partnerShown.c_str(), p.text.c_str()) || !addSetting) continue;
            for (const auto& s : n3combo::Settings(found, p)) {
                const n3m::Found& f = found[(size_t)s.at];
                const std::wstring where = ini_of(f);
                std::string items;
                for (const auto& i : s.row.items) items += (items.empty() ? "" : ",") + i;
                N3ComboSetting c = {};
                c.size = sizeof c;
                c.kind = s.isSwitch ? N3COMBO_SET_SWITCH : s.row.type == n3m::kSlider ? N3COMBO_SET_SLIDER : N3COMBO_SET_LIST;
                c.def = s.row.def; c.lo = s.row.lo; c.hi = s.row.hi; c.step = s.row.step;
                c.mod = p.mod.c_str(); c.partner = p.partner.c_str();
                c.label = s.row.label.c_str(); c.help = s.row.help.c_str();
                c.section = s.row.section.c_str(); c.key = s.row.key.c_str();
                c.items = items.c_str(); c.ini = where.c_str();
                addSetting(&c);
            }
        }
    }
    auto load_mod = [&](size_t at) {
        const n3m::LoadItem& it = order[at];
        const int row = rows[at];
        const n3m::Found* const mf = it.found >= 0 ? &found[(size_t)it.found] : nullptr;
        const char* const mn = it.name.c_str();
        startgate::Turn turn(it.name);
        const std::wstring name = widen(it.name);
        const std::wstring rel = mf ? widen(mf->base + mf->folder + "\\" + mf->m.dll) : std::wstring(kMods[it.known].rel);
        const std::wstring dir = rel.substr(0, rel.find_last_of(L'\\'));  // "Mods\X"
        bool isTool = false;
        for (auto& tn : tools) isTool = isTool || n3m::Lower(tn.name) == n3m::Lower(it.name);
        if ((isTool || it.duplicate) && GetFileAttributesW(ours(rel).c_str()) != INVALID_FILE_ATTRIBUTES) row_state(row, N3MOD_SKIPPED);
        if (isTool) { api->log("Loader", N3_LOG_WARN, "manifest %s in %s skipped: %s is a tool now (Mods\\Tools); delete the old folder", mn, narrow(dir).c_str(), mn); return; }
        if (it.duplicate) { api->log("Loader", N3_LOG_WARN, "manifest %s in %s skipped: another folder already has that name", mn, narrow(dir).c_str()); return; }
        ++total;
        const Switches newer = ReadSwitches(ini, L"Mods");  // the player may have flipped a switch while the mods before it started
        sw.Merge(newer);
        readable = readable || !newer.empty();
        const wchar_t* const val = sw.Find(name.c_str());
        const bool defaultOn = !mf || mf->m.defaultOn, en = ModOnFromIni(val, defaultOn);
        // everything that reads the switch (the Core flag, the Mods page, Mod Forge) takes a missing key as on, so write it down
        // (not over an ini nobody could read: the player's own value may be in it)
        if (!(val && *val) && !defaultOn && readable && !WritePrivateProfileStringW(L"Mods", name.c_str(), L"0", ini.c_str()))
            api->log("Loader", N3_LOG_WARN, "%s is off by default, but [Mods] %s=0 could not be written (error %lu)", mn, mn, GetLastError());
        if (note) note(mn, en);
        int kind = LoaderLoadKind(en, mf && mf->m.liveToggle, mf && mf->m.loadWhenOff, live && regmod);
        // Only a Nioh3Mod_Init can be told that the mod is off. Without one (a wrapped plugin) the DLL would simply start.
        const std::wstring path = ours(rel);
        if (kind > 1 && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES && !exports_fn(path.c_str(), "Nioh3Mod_Init")) kind = 0;
        if (!kind || kind == 3) api->log("Loader", N3_LOG_INFO, "%s off ([Mods] %s=0)", mn, mn);
        if (!kind) {
            if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) row_state(row, N3MOD_OFF);
            skip(it.name, "is off ([Mods] " + it.name + "=0)");
            return;
        }
        skip(it.name, "did not load");  // removed again once it loads
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
            api->log("Loader", N3_LOG_WARN, "%s missing (%s), skipped", mn, narrow(rel).c_str());
            notLoaded.back().second = "is not installed";
            return;
        }
        const std::wstring old = legacy_asi_name(rel.c_str());
        if (GetModuleHandleW(old.c_str()) || GetFileAttributesW((g_root + old).c_str()) != INVALID_FILE_ATTRIBUTES) {
            // #163962: a leftover layout-1 root .asi is (or will be) loaded by the ASI loader; loading the module too
            // would install every hook twice. Delete the old .asi (installer/updater do it) to use the module.
            row_state(row, N3MOD_SKIPPED);
            api->log("Loader", N3_LOG_WARN, "%s skipped: old %s in the game folder; delete it", mn, narrow(old).c_str());
            notLoaded.back().second = "was skipped (old " + narrow(old) + " in the game folder)";
            return;
        }
        if (std::find(stale.begin(), stale.end(), old) != stale.end()) {
            row_state(row, N3MOD_SKIPPED);
            api->log("Loader", N3_LOG_WARN, "%s skipped this launch: its old %s was just moved out (the next launch loads the module)", mn, narrow(old).c_str());
            return;
        }
        DWORD err = 0, exc = 0;
        row_state(row, N3MOD_LOADING);
        HMODULE h = safe_load_lib(ansi_safe(path).c_str(), mn, &err, &exc);
        row_state(row, h ? N3MOD_LOADING : exc ? N3MOD_FAULTED : N3MOD_FAILED, exc ? exc : err, h);
        if (!h) {
            if (exc) api->log("Loader", N3_LOG_ERROR, "%s load faulted (0x%08lX)", mn, exc);
            else api->log("Loader", N3_LOG_ERROR, "%s load failed, error %lu", mn, err);
            return;
        }
        if (kind != 1 && !note) api->mod_flag(mn);  // off: it reads its Core flag (0) and stays idle
        bool ran = true;
        auto init = (Nioh3Mod_Init_t)GetProcAddress(h, "Nioh3Mod_Init");
        if (!init && GetProcAddress(h, "nioh3_plugin_initialize")) {
            // TASK #197602: a NIOH3-Plugin-Loader plugin wrapped in a manifest (for its menu tab); its folder is its plugins_dir
            // started with the plugins\ batch after the game mutex, so it never holds up the mods after it
            g_wrapped.push_back({h, ours(dir), it.name, row});
            if (regmod) regmod(name.c_str(), h);
            notLoaded.back().second = "was not started";
            return;  // it counts once it runs
        } else if (init) {
            int r = 0;
            DWORD iexc = 0;
            ran = call_mod_init(init, api, mn, h, &r, &iexc) != 0;
            row_state(row, ran ? N3MOD_LOADED : N3MOD_FAULTED, iexc, h);
            if (ran && kind == 1) turn.Ran(r);  // 2, 3: it is off, so nobody waits for it
            if (!ran) api->log("Loader", N3_LOG_ERROR, "%s Nioh3Mod_Init faulted (0x%08lX), left loaded", mn, iexc);
            else if (kind == 2) api->log("Loader", N3_LOG_INFO, "%s loaded dormant ([Mods] %s=0, live toggle) + init (%d)", mn, mn, r);
            else if (kind == 3) api->log("Loader", N3_LOG_INFO, "%s: its Init ran (%d) only to put back what it changed (LoadWhenOff=1)", mn, r);
            else api->log("Loader", N3_LOG_INFO, "%s loaded + init (%d)", mn, r);
        } else {
            row_state(row, N3MOD_LOADED, 0, h);
            api->log("Loader", N3_LOG_INFO, "%s loaded (0)", mn);
        }
        if (!ran) { notLoaded.back().second = "crashed while it started"; return; }
        if (regmod) regmod(name.c_str(), h);  // v3: Core calls its Nioh3Mod_SetEnabled on a live [Mods] flip, now that its Init is done
        notLoaded.pop_back();
        if (kind == 3) { skip(it.name, "is off ([Mods] " + it.name + "=0)"); return; }  // to the count and the others it is off
        ++loaded;
        if (mf) ++withManifest;
        loadedNames.push_back(it.name);
    };
    const auto isEarly = [&](const n3m::LoadItem& it, bool andOn) {  // BeforeGame=1
        const n3m::Manifest* const m = it.found >= 0 ? &found[(size_t)it.found].m : nullptr;
        return m && m->beforeGame && (!andOn || ModOnFromIni(sw.Find(widen(it.name).c_str()), m->defaultOn));
    };
    std::string first;  // the module that a test delay goes before: the first early one, or the first mod
    for (const ToolItem& t : tools) if (first.empty() && !t.done && t.m.beforeGame) first = t.name;
    for (const auto& it : order) if (first.empty() && isEarly(it, true)) first = it.name;
    if (first.empty() && !order.empty()) first = order[0].name;
    startgate::DelayBefore(api, first);
    // Plugins that are on wait for the game's mutex, which the game's main makes, and that is held until every module with BeforeGame=1 is
    // ready (startgate.h). So those and the tools they use go first, then the plugins (TASK #197728, see load_plugins), then all the others.
    const auto all = [](const ToolItem&) { return true; };
    std::vector<char> early(order.size(), 0);
    if (!plugins.empty()) {
        std::vector<std::string> names;  // of tools
        for (const ToolItem& t : tools) if (t.m.beforeGame) names.push_back(t.name);
        for (size_t at = 0; at < order.size(); ++at) {
            early[at] = isEarly(order[at], false);
            if (!isEarly(order[at], true)) continue;
            const auto& uses = found[(size_t)order[at].found].m.uses;
            names.insert(names.end(), uses.begin(), uses.end());
        }
        add_used_tools(tools, names);
        load_tools(api, tools, [&](const ToolItem& t) { return wants_tool(names, t.name); });
        for (size_t at = 0; at < order.size(); ++at) if (early[at]) load_mod(at);
        startgate::NoMore();
        load_plugins(api, plugins, std::count(early.begin(), early.end(), 1) != 0 || !names.empty());
        plugins_through(api, true);
    }
    load_tools(api, tools, all);  // v4: hidden tools first, so their services exist before any mod's Init
    for (size_t at = 0; at < order.size(); ++at) if (!early[at]) load_mod(at);
    startgate::NoMore();
    tell_now();  // only now: the game does not wait for our mods any more, and the plugins had their turn. A box must never keep either of them
    // every mod is loaded; before the wrapped plugins, which can wait minutes for the game's mutex
    if (NIOH3_CORE_HAS_V4(api) && api->ctx_set) api->ctx_set(N3CTX_LOADER_DONE, 1);
    // manifest-wrapped plugins start last (the plugins\ ones started before our modules but the early ones, #197728)
    init_wrapped(api, [&](const Wrapped& w, const char* why) {
        for (size_t k = notLoaded.size(); k-- > 0;) {
            if (notLoaded[k].first != w.name) continue;
            if (why) notLoaded[k].second = why;
            else notLoaded.erase(notLoaded.begin() + (ptrdiff_t)k);
        }
        if (why) return;
        ++loaded;
        ++withManifest;
        loadedNames.push_back(w.name);
    });
    // report #304: a mod that loads without a mod it Requires= (manifest.ini, or n3requires.h for built-ins without one) does
    // nothing (e.g. the meters are driven by Training). Say so once per pair; Mod Forge's Last launch shows these lines.
    for (const auto& u : n3req::Unmet(n3req::Table(found), loadedNames)) {
        std::string why = "is not installed";
        for (const auto& nl2 : notLoaded) if (n3req::Same(nl2.first, u.second)) why = nl2.second;
        api->log("Loader", N3_LOG_WARN, "%s needs %s, which %s: %s does nothing this launch. Turn on %s in Mod Forge and restart",
                 u.first.c_str(), u.second.c_str(), why.c_str(), u.first.c_str(), u.second.c_str());
    }
    // mod combos (n3combo_calc.h): one INFO line per combo whose two mods both loaded, so a report shows which bonuses were live
    const auto* const combos = (const N3CombosApi*)N3SvcGet(api, N3_COMBOS_SVC, 1);
    for (const auto& c : n3combo::Table(found)) {
        if (!n3req::Has(loadedNames, c.mod) || !n3req::Has(loadedNames, c.partner)) continue;
        const volatile long* const on = combos ? combos->flag(c.mod.c_str(), c.partner.c_str()) : nullptr;
        api->log("Loader", N3_LOG_INFO, "combo: %s + %s: %s%s", c.mod.c_str(), c.partner.c_str(), c.text.c_str(), on && !*on ? " (switched off)" : "");
    }
    overlay_log(api);
    if (!InterlockedCompareExchange(&g_ovl_called, 0, 0))
        api->log("Loader", N3_LOG_INFO, "start: the ASI loader in use did not call InitializeASI, so the game did not wait for our mods");
    retire_duplicate_loaders(api);  // report #303 (the ASI loader has mapped every copy by now)
    startwatch::Stop();
    api->log("Loader", N3_LOG_INFO, "done: %d of %d modules loaded (%d from manifests)", loaded, total, withManifest);
    return 0;
}

static DWORD WINAPI load_thread(LPVOID x) {
    const DWORD rc = load_all(x);
    startgate::NoMore();  // no Core, or nothing to load: nobody waits for what cannot come
    if (g_api) plugins_through(g_api, true);
    return rc;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        DWORD n = GetModuleFileNameW(h, g_root_raw, MAX_PATH);
        if (!n || n >= MAX_PATH) { g_root_raw[0] = 0; return TRUE; }
        wcscpy_s(g_self_path, g_root_raw);
        // report #303: a second copy (scripts\, plugins\, update\ ...) stays fully inert: no body-mask check, no thread, no Core
        if (!single_instance_claim()) { g_root_raw[0] = 0; return TRUE; }
        wchar_t* slash = wcsrchr(g_root_raw, L'\\');
        if (!slash) { g_root_raw[0] = 0; return TRUE; }
        slash[1] = 0;
        g_ovl_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        HANDLE t = CreateThread(nullptr, 0, load_thread, nullptr, 0, nullptr);
        if (t) CloseHandle(t);
        else startgate::NoMore();
    }
    return TRUE;
}

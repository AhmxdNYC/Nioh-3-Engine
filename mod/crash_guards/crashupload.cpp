// crashupload.cpp - see crashupload.h.
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "version.lib")
#include "crashupload.h"
#include "crashreport.h"  // ReportCtxVersion: the module list versions from report ctx keys (2.0.28 layers audit)
#include "crashblame.h"
#include "crashcapture.h"
#include "crashredact.h"
#include "../Nioh3EngineFix/src/mod_roster.h"
#include "side_logs_scan.h"  // 2.0.28: side mods' own logs (paths found off the crash path)
#include "logtag_strip.h"  // 2.0.28: tag prefix off before the 120-char site cap
#include "roster_dirs.h"  // GH #293: layout-2 module folders (filled by crashreport's module-load callback)
#include "../input/inputlog.h"

#include <windows.h>
#include <psapi.h>
#include <bcrypt.h>
#include <winhttp.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace crashupload {
namespace {

constexpr size_t kCap = 64 * 1024;       // record cap (server cap is the same)
constexpr int kOtherLogLines = 40;      // per other mod log
constexpr int kMaxPending = 20;         // oldest dropped beyond this (S56)
// Retry policy (S52-S54: real server / offline requirements). 401/403/408/429 stay pending (SendFile).
constexpr int kSendPerRound = 10;          // records sent per round; the round stops at the first one not taken
constexpr DWORD kRoundTimeoutMs = 10000;   // per-record HTTP timeout in the sender rounds
constexpr int kFastRounds = 10;            // rounds retried after kFastRetryMs, then every kSlowRetryMs
constexpr DWORD kFastRetryMs = 60000, kSlowRetryMs = 300000;

void (*g_log)(const char*, ...) = nullptr;
wchar_t g_dir[MAX_PATH * 2];            // folder of the .asi, trailing backslash
wchar_t g_rootDir[MAX_PATH * 2];        // <dir>Nioh3CrashReports\ (trailing backslash)
wchar_t g_pendDir[MAX_PATH * 2];        // <root>pending\ (trailing backslash)
wchar_t g_url[512] = L"https://nioh3-mod-feedback.vercel.app/api/crash";
char g_bypass[128];
char g_id[33];
char g_ver[48];
bool g_upload = true, g_known = false;
volatile LONG g_share = 0;         // [Report] ShareData: the player's opt-in (menu 'Share data'); 0 = nothing recorded for upload, nothing sent
wchar_t g_ini[MAX_PATH * 2];       // EngineFix ini (ShareData / InstallId writes)
bool Uploading() { return g_upload && g_share; }
int g_test = 0;
uintptr_t g_base = 0;
DWORD g_startTick = 0;
volatile LONG g_started = 0, g_sending = 0;
DWORD g_lastExcTick = 0;  // tick of the last record that had an exception (0 = none)

// redaction table, Upload profile (UTF-8, longest first); filled at Start
crashredact::Table g_red;

// facts gathered once at Start on the info thread (JSON fragments, already scrubbed)
char g_gameJson[768];
char g_modsJson[4096];
char g_loadersJson[512];
char g_osJson[320];
volatile LONG g_infoReady = 0;

void Logf(const char* fmt, ...) {
    if (!g_log) return;
    char b[700];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    g_log("%s", b);
}

char Lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c; }
bool StartsI(const char* s, const char* p) {
    for (; *p; ++s, ++p) if (!*s || Lower(*s) != Lower(*p)) return false;
    return true;
}
bool IsDigit(char c) { return c >= '0' && c <= '9'; }

// ---- scrubber -------------------------------------------------------------------------------------------------------------
// in -> out (cap incl. NUL). Replaces the redaction table entries (case-insensitive), user-folder paths and Steam ids.
void Scrub(const char* in, char* out, size_t cap) {
    size_t o = 0;
    auto put = [&](const char* s) { while (*s && o + 1 < cap) out[o++] = *s++; };
    const char* p = in ? in : "";
    while (*p && o + 1 < cap) {
        bool hit = false;
        for (int i = 0; i < g_red.n && !hit; ++i)
            if (g_red.e[i].len >= 3 && StartsI(p, g_red.e[i].from)) { put(g_red.e[i].to); p += g_red.e[i].len; hit = true; }
        if (hit) continue;
        // ...\Users\<name>  /Users/<name>  \home\<name>  /home/<name>  (drive letter before it dropped too)
        const char* tok = nullptr;
        if (StartsI(p, "\\users\\") || StartsI(p, "/users/")) tok = p + 7;
        else if (StartsI(p, "\\home\\") || StartsI(p, "/home/")) tok = p + 6;
        if (tok) {
            if (o >= 2 && out[o - 1] == ':' && ((out[o - 2] | 0x20) >= 'a' && (out[o - 2] | 0x20) <= 'z')) o -= 2;
            put("<user>");
            p = tok;
            while (*p && *p != '\\' && *p != '/' && *p != '"' && *p != '\'' && *p != '\r' && *p != '\n') ++p;
            continue;
        }
        // 17-digit Steam id (7656119...), not part of a longer digit run
        if (*p == '7' && (p == in || !IsDigit(p[-1])) && StartsI(p, "7656119")) {
            int n = 0;
            while (IsDigit(p[n])) ++n;
            if (n == 17) { put("<steamid>"); p += 17; continue; }
        }
        out[o++] = *p++;
    }
    out[o] = 0;
}

// ---- tiny JSON writer over a fixed buffer (no heap: usable from a crash) ---------------------------------------------------
struct J {
    char* b;
    size_t n, cap;
    bool over = false;
    void sep(bool& any) { if (any) raw(","); any = true; }  // "," before every list item but the first
    void raw(const char* s) {
        size_t l = strlen(s);
        if (n + l + 1 > cap) { over = true; return; }
        memcpy(b + n, s, l);
        n += l;
        b[n] = 0;
    }
    void f(const char* fmt, ...) {
        char t[512];
        va_list ap;
        va_start(ap, fmt);
        int k = vsnprintf(t, sizeof t, fmt, ap);
        va_end(ap);
        if (k > 0) raw(t);
    }
    // scrub, then escape; invalid UTF-8 bytes become '?'
    void str(const char* s, size_t maxLen = 400) {
        static char sc[2048];
        Scrub(s, sc, maxLen + 1 < sizeof sc ? maxLen + 1 : sizeof sc);
        raw("\"");
        const unsigned char* q = (const unsigned char*)sc;
        while (*q && !over) {
            unsigned char c = *q;
            char e[8];
            if (c == '"' || c == '\\') { e[0] = '\\'; e[1] = (char)c; e[2] = 0; raw(e); ++q; continue; }
            if (c < 0x20) { snprintf(e, sizeof e, "\\u%04x", c); raw(e); ++q; continue; }
            if (c < 0x80) { e[0] = (char)c; e[1] = 0; raw(e); ++q; continue; }
            int len = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
            bool ok = len > 0;
            for (int i = 1; ok && i < len; ++i) ok = (q[i] & 0xC0) == 0x80;
            if (!ok) { raw("?"); ++q; continue; }
            memcpy(e, q, (size_t)len);
            e[len] = 0;
            raw(e);
            q += len;
        }
        raw("\"");
    }
};

// ---- small helpers --------------------------------------------------------------------------------------------------------
void ToUtf8(const wchar_t* w, char* out, int cap) {
    out[0] = 0;
    if (w && WideCharToMultiByte(CP_UTF8, 0, w, -1, out, cap, nullptr, nullptr) <= 0) out[0] = 0;
}

const char* BaseName(const char* p) {
    const char* b = p;
    for (; *p; ++p) if (*p == '\\' || *p == '/') b = p + 1;
    return b;
}

void ModuleOf(const void* addr, char* name, size_t cap, uintptr_t* off) {
    HMODULE m = nullptr;
    if (addr && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)addr, &m) && m) {
        wchar_t w[MAX_PATH];
        DWORD k = GetModuleFileNameW(m, w, MAX_PATH);
        w[k < MAX_PATH ? k : MAX_PATH - 1] = 0;
        char u[MAX_PATH * 3];
        ToUtf8(w, u, sizeof u);
        snprintf(name, cap, "%s", BaseName(u));
        *off = (uintptr_t)addr - (uintptr_t)m;
        return;
    }
    snprintf(name, cap, "?");
    *off = (uintptr_t)addr;
}

const char* ExcName(DWORD c) { return crashcap::ExcName(c, crashcap::NameStyle::Upload); }

bool Sha256Prefix(const wchar_t* path, char* hex9, unsigned long long* size) {
    hex9[0] = 0;
    *size = 0;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    bool ok = false;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 && BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) >= 0) {
        static unsigned char buf[1 << 16];
        DWORD n = 0;
        while (ReadFile(f, buf, sizeof buf, &n, nullptr) && n) { BCryptHashData(h, buf, n, 0); *size += n; }
        unsigned char d[32];
        if (BCryptFinishHash(h, d, 32, 0) >= 0) {
            snprintf(hex9, 9, "%02x%02x%02x%02x", d[0], d[1], d[2], d[3]);
            ok = true;
        }
    }
    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    CloseHandle(f);
    return ok;
}

// ---- facts gathered at Start ----------------------------------------------------------------------------------------------
void BuildOs() {
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    using WineVer = const char*(__cdecl*)();
    using WineHost = void(__cdecl*)(const char**, const char**);
    WineVer wv = nt ? (WineVer)GetProcAddress(nt, "wine_get_version") : nullptr;
    WineHost wh = nt ? (WineHost)GetProcAddress(nt, "wine_get_host_version") : nullptr;
    using RtlGV = LONG(WINAPI*)(OSVERSIONINFOW*);
    RtlGV rgv = nt ? (RtlGV)GetProcAddress(nt, "RtlGetVersion") : nullptr;
    OSVERSIONINFOW vi{};
    vi.dwOSVersionInfoSize = sizeof vi;
    if (rgv) rgv(&vi);
    char t[256];
    if (wv) {
        const char* sys = nullptr;
        const char* rel = nullptr;
        if (wh) wh(&sys, &rel);
        snprintf(t, sizeof t, "Wine %s on %s %s (reports Windows %lu.%lu.%lu)", wv() ? wv() : "?", sys ? sys : "?", rel ? rel : "?",
                 vi.dwMajorVersion, vi.dwMinorVersion, vi.dwBuildNumber);
    } else {
        snprintf(t, sizeof t, "Windows %lu.%lu.%lu", vi.dwMajorVersion, vi.dwMinorVersion, vi.dwBuildNumber);
    }
    J j{g_osJson, 0, sizeof g_osJson};
    j.str(t, 240);
}

void BuildGame() {
    wchar_t exe[MAX_PATH * 2] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH * 2);
    char u[MAX_PATH * 3];
    ToUtf8(exe, u, sizeof u);
    DWORD stamp = 0, img = 0;
    if (g_base) {
        auto* dos = (IMAGE_DOS_HEADER*)g_base;
        if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
            auto* nth = (IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
            if (nth->Signature == IMAGE_NT_SIGNATURE) { stamp = nth->FileHeader.TimeDateStamp; img = nth->OptionalHeader.SizeOfImage; }
        }
    }
    unsigned long long fsize = 0;
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (GetFileAttributesExW(exe, GetFileExInfoStandard, &fa)) fsize = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    char fver[64] = "";
    DWORD dummy = 0, vsz = GetFileVersionInfoSizeW(exe, &dummy);
    static unsigned char vbuf[16384];
    if (vsz && vsz <= sizeof vbuf && GetFileVersionInfoW(exe, 0, vsz, vbuf)) {
        VS_FIXEDFILEINFO* ffi = nullptr;
        UINT l = 0;
        if (VerQueryValueW(vbuf, L"\\", (void**)&ffi, &l) && ffi)
            snprintf(fver, sizeof fver, "%u.%u.%u.%u", HIWORD(ffi->dwFileVersionMS), LOWORD(ffi->dwFileVersionMS), HIWORD(ffi->dwFileVersionLS), LOWORD(ffi->dwFileVersionLS));
    }
    J j{g_gameJson, 0, sizeof g_gameJson};
    j.raw("{\"exe\":");
    j.str(BaseName(u), 80);
    j.f(",\"stamp\":\"0x%08lX\",\"image_size\":%lu,\"file_size\":%llu,\"known\":%s,\"version\":", stamp, img, fsize, g_known ? "true" : "false");
    j.str(fver, 60);
    j.raw("}");
}

// BuildMods parts (cx-pc #162029): bodies moved verbatim.
void BmPutMod(J& j, const WIN32_FIND_DATAW& fd, int& count, const wchar_t* dir = nullptr) {
    wchar_t full[MAX_PATH * 2];
    swprintf(full, MAX_PATH * 2, L"%s%s", dir ? dir : g_dir, fd.cFileName);
    char sha[9];
    unsigned long long size = 0;
    Sha256Prefix(full, sha, &size);
    char nm[MAX_PATH * 3];
    ToUtf8(fd.cFileName, nm, sizeof nm);
    char ver[64] = "";
    HMODULE m = GetModuleHandleW(fd.cFileName);
    const mod_roster::Mod* r = mod_roster::ByAsi(fd.cFileName);
    const mod_roster::VerExport vk = r ? r->ver : mod_roster::VerExport::None;
    if (vk == mod_roster::VerExport::Self) snprintf(ver, sizeof ver, "%s", g_ver);
    else if (m && (vk == mod_roster::VerExport::CtxInt || vk == mod_roster::VerExport::CtxDotted))  // 2.0.28: ctx key, no export
        crashreport::ReportCtxVersion(r->verKey, vk == mod_roster::VerExport::CtxDotted, ver, sizeof ver);
    j.raw(count ? ",{\"name\":" : "{\"name\":");
    j.str(nm, 80);
    j.f(",\"size\":%llu,\"sha\":\"%s\",\"loaded\":%s,\"ver\":", size, sha, m ? "true" : "false");
    j.str(ver, 40);
    j.raw("}");
    ++count;
}
void BmModsJson() {
    J j{g_modsJson, 0, sizeof g_modsJson};
    j.raw("[");
    wchar_t pat[MAX_PATH * 2];
    swprintf(pat, MAX_PATH * 2, L"%s*.asi", g_dir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    int count = 0;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (count >= 24) break;
            BmPutMod(j, fd, count);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    // Layout 2: Mods\<Name>\Nioh3*.dll (TASK #197278). Only roster names count.
    swprintf(pat, MAX_PATH * 2, L"%sMods\\*", g_dir);
    HANDLE hd = FindFirstFileW(pat, &fd);
    if (hd != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
            wchar_t sub[MAX_PATH * 2], dpat[MAX_PATH * 2];
            swprintf(sub, MAX_PATH * 2, L"%sMods\\%s\\", g_dir, fd.cFileName);
            swprintf(dpat, MAX_PATH * 2, L"%s*.dll", sub);
            WIN32_FIND_DATAW fm;
            HANDLE hm = FindFirstFileW(dpat, &fm);
            if (hm == INVALID_HANDLE_VALUE) continue;
            do {
                if (fm.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                if (count >= 24) break;
                if (mod_roster::ByAsi(fm.cFileName)) BmPutMod(j, fm, count, sub);
            } while (FindNextFileW(hm, &fm));
            FindClose(hm);
        } while (count < 24 && FindNextFileW(hd, &fd));
        FindClose(hd);
    }
    j.raw("]");
    if (j.over) snprintf(g_modsJson, sizeof g_modsJson, "[]");
}
void BmLoadersJson() {
    J l{g_loadersJson, 0, sizeof g_loadersJson};
    l.raw("[");
    static const wchar_t* kProxies[] = {L"dinput8.dll", L"winmm.dll", L"version.dll", L"dsound.dll", L"d3d12.dll", L"dxgi.dll",
                                        L"winhttp.dll", L"xinput1_3.dll", L"nvngx.dll", L"OptiScaler.dll"};
    int lc = 0;
    for (const wchar_t* p : kProxies) {
        wchar_t full[MAX_PATH * 2];
        swprintf(full, MAX_PATH * 2, L"%s%s", g_dir, p);
        if (GetFileAttributesW(full) == INVALID_FILE_ATTRIBUTES) continue;
        char nm[64];
        ToUtf8(p, nm, sizeof nm);
        l.raw(lc++ ? "," : "");
        l.str(nm, 40);
    }
    l.raw("]");
}

void BuildMods() {
    BmModsJson();
    BmLoadersJson();
}

// ---- install id -----------------------------------------------------------------------------------------------------------
// Crash-time snapshot catches late-loaded DLL mods. Never serialize directory paths.
char g_modulesJson[8192];
bool g_modulesTruncated = false, g_modulesAvailable = false;
bool IncludeModule(const wchar_t* path) {
    wchar_t lower[1024];
    if (wcslen(path) >= _countof(lower)) return false;
    wcscpy_s(lower, path);
    for (wchar_t* p = lower; *p; ++p) {
        if (*p == L'/') *p = L'\\';
        if (*p >= L'A' && *p <= L'Z') *p += L'a' - L'A';
    }
    const wchar_t* name = wcsrchr(lower, L'\\');
    name = name ? name + 1 : lower;
    return !wcsstr(lower, L"\\system32\\") && !wcsstr(lower, L"\\winsxs\\") &&
           wcscmp(name, L"gameoverlayrenderer64.dll") && wcscmp(name, L"gameoverlayrenderer.dll");
}
void BuildModules() {
    J j{g_modulesJson, 0, sizeof g_modulesJson};
    j.raw("[");
    unsigned count = 0;
    DWORD needed = 0;
    g_modulesTruncated = false;
    g_modulesAvailable = crashcap::ForEachModule([&](HMODULE m) {
        wchar_t path[1024];
        DWORD n = GetModuleFileNameW(m, path, _countof(path));
        if (!n || n >= _countof(path)) { g_modulesTruncated = true; return; }
        if (!IncludeModule(path)) return;
        char utf8[3072], entry[768];
        ToUtf8(path, utf8, sizeof utf8);
        MODULEINFO mi{};
        if (!K32GetModuleInformation(GetCurrentProcess(), m, &mi, sizeof mi)) {
            g_modulesTruncated = true;
            return;
        }
        J e{entry, 0, sizeof entry};
        e.raw("{\"name\":");
        e.str(BaseName(utf8), 96);
        e.f(",\"image_size\":%lu}", mi.SizeOfImage);
        // Reserve comma, closing bracket and NUL before appending a whole entry.
        if (count >= 64 || e.over || j.n + e.n + 3 > j.cap) { g_modulesTruncated = true; return; }
        if (count++) j.raw(",");
        j.raw(entry);
    }, &needed);
    if (g_modulesAvailable && needed > crashcap::kMaxModules * sizeof(HMODULE)) g_modulesTruncated = true;  // more than 512
    j.raw("]");
}

bool IsHex32(const char* s) {
    int n = 0;
    for (; s[n]; ++n) if (!((s[n] >= '0' && s[n] <= '9') || (s[n] >= 'a' && s[n] <= 'f'))) return false;
    return n == 32;
}
void LoadInstallId(const wchar_t* ini) {
    wchar_t w[80] = {};
    if (ini) GetPrivateProfileStringW(L"Report", L"InstallId", L"", w, 80, ini);
    char a[80];
    ToUtf8(w, a, sizeof a);
    for (char* p = a; *p; ++p) *p = Lower(*p);
    if (IsHex32(a)) { memcpy(g_id, a, 33); return; }
    unsigned char r[16] = {};
    if (BCryptGenRandom(nullptr, r, 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) {
        LARGE_INTEGER q;
        QueryPerformanceCounter(&q);
        for (int i = 0; i < 16; ++i) r[i] = (unsigned char)((q.QuadPart >> (i % 8 * 8)) ^ (GetTickCount() >> (i % 4)) ^ (i * 37));
    }
    for (int i = 0; i < 16; ++i) snprintf(g_id + i * 2, 3, "%02x", r[i]);
    if (ini) {
        wchar_t wid[40];
        MultiByteToWideChar(CP_UTF8, 0, g_id, -1, wid, 40);
        WritePrivateProfileStringW(L"Report", L"InstallId", wid, ini);
    }
}

// ---- reading log tails (crash path: fixed buffers) -------------------------------------------------------------------------
// Fills lines[] (each NUL-terminated, max 200 chars) with the last maxLines lines of dir+name. Returns the count.
// GH #293: a roster mod's log (row given) is read where that mod keeps it (layout 2: beside Mods\<Name>\<base>.dll).
template<size_t Width>
int TailLines(const wchar_t* name, char (*lines)[Width], int maxLines, const mod_roster::Mod* row = nullptr) {
    wchar_t p[MAX_PATH * 2];
    if (name[0] && name[1] == L':') swprintf(p, MAX_PATH * 2, L"%s", name);  // 2.0.28: a full path (side mod log)
    else if (!row || !roster_dirs::FilePath(*row, name, g_dir, p, MAX_PATH * 2)) swprintf(p, MAX_PATH * 2, L"%s%s", g_dir, name);
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return 0;
    static char buf[65536 + 1];
    LARGE_INTEGER sz{};
    GetFileSizeEx(f, &sz);
    LARGE_INTEGER pos;
    pos.QuadPart = sz.QuadPart > 65536 ? sz.QuadPart - 65536 : 0;
    SetFilePointerEx(f, pos, nullptr, FILE_BEGIN);
    DWORD got = 0;
    ReadFile(f, buf, 65536, &got, nullptr);
    CloseHandle(f);
    buf[got] = 0;
    // walk backwards collecting lines
    int count = 0;
    long end = (long)got;
    static int starts[512], lens[512];
    while (end > 0 && count < maxLines && count < 512) {
        long e = end;
        while (e > 0 && (buf[e - 1] == '\n' || buf[e - 1] == '\r')) --e;
        long s = e;
        while (s > 0 && buf[s - 1] != '\n') --s;
        if (s == 0 && pos.QuadPart > 0) break;  // first (partial) line of the window
        if (e > s) { starts[count] = s; lens[count] = (int)(e - s); ++count; }
        end = s;
    }
    for (int i = 0; i < count; ++i) {  // oldest first
        int k = count - 1 - i;
        int l = lens[k] < (int)Width - 1 ? lens[k] : (int)Width - 1;
        memcpy(lines[i], buf + starts[k], (size_t)l);
        lines[i][l] = 0;
    }
    return count;
}

// A jsonl event line is embedded as an object only if it is structurally sane (balanced, strings closed, plain text).
bool SaneJsonObject(const char* s) {
    size_t n = strlen(s);
    if (n < 2 || s[0] != '{' || s[n - 1] != '}') return false;
    int depth = 0;
    bool inStr = false;
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20 || c >= 0x80) return false;
        if (inStr) {
            if (c == '\\') { if (++i >= n) return false; continue; }
            if (c == '"') inStr = false;
            continue;
        }
        if (c == '"') inStr = true;
        else if (c == '{' || c == '[') ++depth;
        else if (c == '}' || c == ']') { if (--depth < 0) return false; }
    }
    return depth == 0 && !inStr;
}


// Crash-only diagnostics: fixed storage, no STL/heap and no locks/profile API.
// Read the on-disk INIs once per crash; only allowlisted numeric fields escape.
char g_settings[16384];
// #97638 performance snapshot ("perf"): perfsnap::Json on the crash path, scrubbed; empty = key left out
PerfJsonFn g_perfFn = nullptr;
char g_perf[8192];
char g_perfRaw[8192];
void CapturePerf() {
    g_perf[0] = 0;
    if (!g_perfFn) return;
    __try {
        const size_t pn = g_perfFn(g_perfRaw, sizeof g_perfRaw, true);
        if (pn < 2 || pn + 1 >= sizeof g_perfRaw || g_perfRaw[0] != '{' || g_perfRaw[pn - 1] != '}') return;  // cut: leave it out
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    Scrub(g_perfRaw, g_perf, sizeof g_perf);
    const size_t n = strlen(g_perf);
    if (n < 2 || g_perf[n - 1] != '}') g_perf[0] = 0;  // the scrub cut it
}
char g_training[20][2048];
int g_trainingN = 0;
bool ReadWord(uintptr_t addr, unsigned long long* out) {
    __try { *out = *(const unsigned long long*)addr; return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void ContextJson(J& j, const CONTEXT* c) {
    j.raw(",\"registers\":");
    if (!c) { j.raw("null,\"stack_top\":[]"); return; }
    j.raw("{");
#define REG(name) j.f("\"" #name "\":\"0x%016llx\",", c->name)
    REG(Rip); REG(Rsp); REG(Rbp); REG(Rax); REG(Rbx); REG(Rcx); REG(Rdx);
    REG(Rsi); REG(Rdi); REG(R8); REG(R9); REG(R10); REG(R11); REG(R12); REG(R13); REG(R14);
#undef REG
    j.f("\"R15\":\"0x%016llx\",\"EFlags\":\"0x%08lx\"}", c->R15, c->EFlags);
    j.raw(",\"stack_top\":[");
    for (unsigned i = 0; i < 16; ++i) {
        if (i) j.raw(",");
        unsigned long long word = 0;
        if (c->Rsp && c->Rsp <= UINTPTR_MAX - i * 8 && ReadWord((uintptr_t)c->Rsp + i * 8, &word)) j.f("\"0x%016llx\"", word);
        else j.raw("null");
    }
    j.raw("]");
}
bool Numeric(const char* s) {
    if (!*s) return true; // explicit empty move-block list
    for (; *s; ++s) if (!strchr("0123456789abcdefABCDEFxX,+-. \t", *s)) return false;
    return true;
}
bool SettingAllowed(const mod_roster::Mod& mod, const char* sec, const char* key) {
    if (&mod == &mod_roster::BossRematch()) return !_stricmp(sec, "Spirit") && !_stricmp(key, "SoulCoreForms");
    if (!_stricmp(sec, "Summon")) {
        static const char* keys[] = {"KiBreakLog", "KiBreakNoFinisher", "KiBreakActFix", "KiBreakActFixMode", "KiBreakActBadIds", "KiBreakActGoodId", "MoveBlock", "MoveBlockFallback", "PlayerNoDeath", "SessionNoDeath", "PlayerCantDie"};
        for (auto k : keys) if (!_stricmp(key, k)) return true;
    }
    if (!_stricmp(sec, "Training")) {
        static const char* keys[] = {"RepeatGapMs", "BossAggro", "AggroFace", "AggroRangeCm", "AggroWalkTimeoutMs"};
        for (auto k : keys) if (!_stricmp(key, k)) return true;
    }
    if (StartsI(sec, "Moves.") && sec[6] && strspn(sec + 6, "0123456789") == strlen(sec + 6))
        return !_stricmp(key, "RepeatGapMs") || (StartsI(key, "0x") && key[2] && strspn(key + 2, "0123456789abcdefABCDEF") == strlen(key + 2));
    return false;
}
char* Trim(char* s) {
    while (*s == ' ' || *s == '\t' || *s == '\r') ++s;
    size_t n = strlen(s);
    while (n && (s[n-1] == ' ' || s[n-1] == '\t' || s[n-1] == '\r')) s[--n] = 0;
    return s;
}
// CaptureSettings part (cx-pc #162029): one ini's numeric allowed keys, body moved verbatim.
void CsParse(J& j, const mod_roster::Mod& m, char* buf, DWORD got, int& count, bool& truncated) {
    char sec[48] = {};
    char* line = buf;
    if (got >= 3 && !memcmp(line, "\xef\xbb\xbf", 3)) line += 3;
    while (*line) {
        char* end = strchr(line, '\n'); if (end) *end = 0;
        // Do not parse an incomplete final line of a capped file.
        if (!end && got == 65536) break;
        char* text = Trim(line);
        if (*text == '[') {
            char* close = strchr(text, ']'); sec[0] = 0;
            if (close && close - text < (int)sizeof sec) { *close = 0; strcpy_s(sec, text + 1); }
        } else if (*text && *text != ';' && *text != '#') {
            char* eq = strchr(text, '=');
            if (eq) {
                *eq = 0; char* key = Trim(text); char* val = Trim(eq + 1);
                if (char* comment = strchr(val, ';')) *comment = 0;
                val = Trim(val);
                if (strlen(key) < 48 && SettingAllowed(m, sec, key) && Numeric(val)) {
                    if (count >= 64 || strlen(val) > 512 || j.n + 700 >= j.cap) truncated = true;
                    else {
                        if (count++) j.raw(",");
                        j.raw("{\"mod\":"); j.str(m.key);
                        j.raw(",\"section\":"); j.str(sec); j.raw(",\"key\":"); j.str(key);
                        j.raw(",\"value\":"); j.str(val, 512); j.raw("}");
                    }
                }
            }
        }
        if (!end) break; line = end + 1;
    }
}
void CaptureSettings() {
    J j{g_settings, 0, sizeof g_settings};
    j.raw("{\"source\":\"ini_at_crash_not_live_state\",\"values\":[");
    int count = 0; bool truncated = false;
    static char buf[65537];
    for (int i = 1; i < mod_roster::kIniN; ++i) {  // the other mods' inis (EngineFix's own is in g_settings' perf/state)
        const mod_roster::Mod& m = *mod_roster::ByIniOrder(i);
        wchar_t path[MAX_PATH * 2];  // GH #293: where that mod keeps its ini (layout 2: its own folder)
        if (!roster_dirs::FilePath(m, m.ini, g_dir, path, MAX_PATH * 2)) swprintf(path, MAX_PATH * 2, L"%s%s", g_dir, m.ini);
        HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE) continue;
        DWORD got = 0; ReadFile(f, buf, 65536, &got, nullptr); CloseHandle(f); buf[got] = 0;
        if (got == 65536) truncated = true;
        if (got >= 2 && (unsigned char)buf[0] == 0xff && (unsigned char)buf[1] == 0xfe) {
            DWORD out = 0;
            for (DWORD in = 2; in + 1 < got; in += 2) buf[out++] = buf[in + 1] || (unsigned char)buf[in] >= 128 ? '?' : buf[in];
            buf[out] = 0;
        }
        CsParse(j, m, buf, got, count, truncated);
    }
    j.f("],\"truncated\":%s}", truncated ? "true" : "false");
}

// ---- record ---------------------------------------------------------------------------------------------------------------
char g_rec[kCap + 1];
char g_ef[48][208];
char g_other[mod_roster::kTailN][kOtherLogLines][208];  // by mod_roster tailSlot
int g_otherN[3];
char g_events[32][208];
int g_eventsN = 0;
// 2.0.28: side mods (Jumpscare, StyleMeter, ...) log to their own Nioh3<Mod>.log now. SideRefresh (own thread, every 2 min)
// keeps the newest 4 paths here; the crash path only reads them (CreateFile + ReadFile, like the other tails) and puts
// the newest kSideLines of each into "last" (mod = the side mod's name; the site's "log" groups stay as they are).
constexpr int kSideLogs = 4, kSideLines = 3;
wchar_t g_sidePath[kSideLogs][MAX_PATH * 2];
char g_sideMod[kSideLogs][32];
volatile LONG g_sideN = 0;
char g_side[kSideLogs][kSideLines][208];
int g_sideLN[kSideLogs];
SRWLOCK g_sideLock = SRWLOCK_INIT;
char g_blame[4][120];  // crashblame "WHO:" lines, first in "last" (human #94391/#94396)
int g_blameN = 0;

// GitHub #72 (#98557): a game-side access violation needs the memory around it to tell "freed" from "decommitted" from "re-pointed".
// "MEM" lines (in "last", after WHO; the site caps a line at 120): the fault address's region state, then 12 qwords (two lines of 6,
// +00 and +30) at up to 4 pointer-like registers that point at committed readable memory. Generic (no game addresses), crash path
// only: VirtualQuery + SEH-guarded reads, static data.
constexpr int kMemLines = 9, kMemLen = 119;
char g_mem[kMemLines][120];
int g_memN = 0;
bool Readable(DWORD prot) {
    if (prot & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    return (prot & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                    PAGE_EXECUTE_WRITECOPY)) != 0;
}
int ReadQwords(uintptr_t p, unsigned long long* out, int n) {
    __try {
        for (int i = 0; i < n; ++i) out[i] = ((const volatile unsigned long long*)p)[i];
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
// #98728: MEM qwords go to a public crash API; a qword whose non-zero bytes are all printable ASCII (3+ of them) is text, ASCII or
// UTF-16 (a name or a path piece), not a pointer or number, so it prints as "txt". User-space pointers keep a 0x00-0x7f top byte
// pair with non-printable bytes (0x7ff6.., 0x0000021a..), so they still print.
static bool LooksLikeText(unsigned long long q) {
    int printable = 0;
    for (int b = 0; b < 8; ++b) {
        const unsigned c = (unsigned)(q >> (b * 8)) & 0xff;
        if (!c) continue;
        if (c < 0x20 || c > 0x7e) return false;
        ++printable;
    }
    return printable >= 3;
}

const char* StateText(const MEMORY_BASIC_INFORMATION& m) {
    if (m.State == MEM_FREE) return "free";
    if (m.State == MEM_RESERVE) return "reserved";
    return "committed";
}
int CaptureMem(const EXCEPTION_RECORD* er, const CONTEXT* ctx) {
    int n = 0;
    if (er && er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2) {
        const uintptr_t a = (uintptr_t)er->ExceptionInformation[1];
        MEMORY_BASIC_INFORMATION m{};
        if (VirtualQuery((const void*)a, &m, sizeof m))
            snprintf(g_mem[n++], kMemLen, "MEM fault 0x%llx: %s prot %lx type %lx alloc %llx region %llx+%llx",
                     (unsigned long long)a, StateText(m), m.Protect, m.Type, (unsigned long long)(uintptr_t)m.AllocationBase,
                     (unsigned long long)(uintptr_t)m.BaseAddress, (unsigned long long)m.RegionSize);
        else
            snprintf(g_mem[n++], kMemLen, "MEM fault 0x%llx: not queryable", (unsigned long long)a);
    }
    if (!ctx) return n;
    const struct { const char* name; DWORD64 v; } regs[] = {{"rbx", ctx->Rbx}, {"rsi", ctx->Rsi}, {"rdi", ctx->Rdi}, {"r12", ctx->R12},
        {"r13", ctx->R13}, {"r14", ctx->R14}, {"r15", ctx->R15}, {"rbp", ctx->Rbp}, {"rcx", ctx->Rcx}, {"rdx", ctx->Rdx}, {"rax", ctx->Rax},
        {"r8", ctx->R8}, {"r9", ctx->R9}};
    for (const auto& r : regs) {
        if (n + 2 > kMemLines) break;
        const uintptr_t v = (uintptr_t)r.v;
        if (v < 0x10000 || v >= 0x800000000000ull || (v & 7)) continue;
        MEMORY_BASIC_INFORMATION m{};
        if (!VirtualQuery((const void*)v, &m, sizeof m) || m.State != MEM_COMMIT || !Readable(m.Protect)) continue;
        const uintptr_t end = (uintptr_t)m.BaseAddress + m.RegionSize;
        int want = (int)((end - v) / 8);
        if (want > 12) want = 12;
        unsigned long long q[12];
        const int got = ReadQwords(v, q, want);
        if (!got) continue;
        for (int half = 0; half * 6 < got; ++half) {
            int k = snprintf(g_mem[n], kMemLen, "MEM %s+%02x:", r.name, half * 0x30);
            for (int i = half * 6; i < got && i < half * 6 + 6 && k > 0 && k < kMemLen; ++i)
                k += LooksLikeText(q[i]) ? snprintf(g_mem[n] + k, kMemLen - k, " txt")  // #98728: no player text (names, paths)
                                         : snprintf(g_mem[n] + k, kMemLen - k, " %llx", q[i]);
            ++n;
        }
    }
    return n;
}

// GitHub #23: "last" read only Nioh3ModEvents.jsonl, a shared event log that no mod writes (1.8.5), so every crash record had
// "last": [] even when the mod logs were full. Fallback when the jsonl gives nothing: the newest timestamped lines of the logs this
// record already collected (EngineFix ring, BossRematch and Training tails), merged by their [HH:MM:SS.mmm] stamp, oldest first, in
// the player report's event shape {"mod","event":"log","fields":{"line"}}. Static data only (crash path).
static bool Stamped(const char* s) { return s[0] == '[' && s[3] == ':' && s[6] == ':' && s[9] == '.' && s[13] == ']'; }
static int LastFromLogs(J& j, int efN, int maxN, bool any) {  // any: items already in the list (comma before ours)
    static constexpr const char* kSrc[3] = {mod_roster::EngineFix().key, mod_roster::ByTailSlot(0)->key, mod_roster::ByTailSlot(1)->key};
    const char* line[64];
    int src[64], n = 0, idx[3] = {efN, g_otherN[0], g_otherN[1]};
    auto at = [](int s, int i) -> const char* { return s == 0 ? g_ef[i] : g_other[s - 1][i]; };
    if (maxN > 64) maxN = 64;
    while (n < maxN) {
        int best = -1;
        for (int s = 0; s < 3; ++s) {
            while (idx[s] > 0 && !Stamped(at(s, idx[s] - 1))) --idx[s];
            if (idx[s] > 0 && (best < 0 || memcmp(at(s, idx[s] - 1) + 1, at(best, idx[best] - 1) + 1, 12) > 0)) best = s;
        }
        if (best < 0) break;
        line[n] = at(best, --idx[best]);
        src[n++] = best;
    }
    for (int k = n - 1; k >= 0; --k) {
        j.sep(any);
        j.raw("{\"mod\":\"");
        j.raw(kSrc[src[k]]);
        j.raw("\",\"event\":\"log\",\"fields\":{\"line\":");
        char bare[256];
        j.str(StripLogTags(line[k], bare, sizeof bare), 120);  // server rejects last[].fields.line > 120 chars (HTTP 400, Ally #67268)
        j.raw("}}");
    }
    return n;
}

size_t BuildRecord(const char* reason, const EXCEPTION_RECORD* er, const CONTEXT* ctx, int efN, int otherLines, int trainingLines) {
    J j{g_rec, 0, sizeof g_rec};
    SYSTEMTIME st;
    GetLocalTime(&st);
    char code[16] = "0x00000000", mod[96] = "", off[24] = "0x0";
    uintptr_t o = 0;
    if (er) {
        snprintf(code, sizeof code, "0x%08lX", er->ExceptionCode);
        ModuleOf(er->ExceptionAddress, mod, sizeof mod, &o);
        snprintf(off, sizeof off, "0x%llx", (unsigned long long)o);
    }
    DWORD stamp = 0, img = 0;
    if (g_base) {
        auto* dos = (IMAGE_DOS_HEADER*)g_base;
        auto* nth = (IMAGE_NT_HEADERS64*)(g_base + dos->e_lfanew);
        if (dos->e_magic == IMAGE_DOS_SIGNATURE && nth->Signature == IMAGE_NT_SIGNATURE) { stamp = nth->FileHeader.TimeDateStamp; img = nth->OptionalHeader.SizeOfImage; }
    }
    j.f("{\"schema\":1,\"t\":\"%04u-%02u-%02uT%02u:%02u:%02u\",\"mod\":\"EngineFix\",\"ver\":", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    j.str(g_ver, 40);
    j.f(",\"event\":\"crash\",\"id\":\"%s\",\"fields\":{\"code\":\"%s\",\"module\":", g_id, code);
    j.str(mod, 80);
    j.f(",\"offset\":\"%s\",\"game_stamp\":\"0x%08lX\",\"game_size\":%lu,\"reason\":", off, stamp, img);
    j.str(reason ? reason : "", 120);
    j.raw("}");
    j.raw(",\"exc_name\":");
    j.str(er ? ExcName(er->ExceptionCode) : "", 40);
    if (crashcap::IsAccessFault(er)) j.f(",\"access\":\"%s 0x%llx\"", crashcap::AccessKind(er), (unsigned long long)er->ExceptionInformation[1]);
    ContextJson(j, ctx);
    j.raw(",\"settings\":"); j.raw(g_settings);
    if (g_perf[0]) { j.raw(",\"perf\":"); j.raw(g_perf); }  // #97638: last ~10 s fps / 1 % low / bound / hardware
    j.f(",\"training_tail\":{\"captured\":%d,\"included\":%d,\"line_cap\":2047}", g_trainingN, g_trainingN < trainingLines ? g_trainingN : trainingLines);
    j.raw(",\"stack\":[");
    if (ctx)
        crashcap::WalkStack(*ctx, 24, crashcap::Guard::CheckPtr, [&](int i, DWORD64 rip) {
            char nm[96];
            uintptr_t fo = 0;
            ModuleOf((void*)rip, nm, sizeof nm, &fo);
            char fr[160];
            snprintf(fr, sizeof fr, "%s+0x%llx", nm, (unsigned long long)fo);
            if (i) j.raw(",");
            j.str(fr, 150);
        });
    j.raw("]");
    const bool info = g_infoReady != 0;
    j.raw(",\"game\":");
    j.raw(info && g_gameJson[0] ? g_gameJson : "{}");
    j.raw(",\"mods\":");
    j.raw(info && g_modsJson[0] ? g_modsJson : "[]");
    j.raw(",\"loaders\":");
    j.raw(info && g_loadersJson[0] ? g_loadersJson : "[]");
    j.raw(",\"modules\":");
    j.raw(g_modulesJson[0] ? g_modulesJson : "[]");
    j.f(",\"modules_truncated\":%s,\"modules_available\":%s", g_modulesTruncated ? "true" : "false", g_modulesAvailable ? "true" : "false");
    j.raw(",\"os\":");
    j.raw(info && g_osJson[0] ? g_osJson : "\"\"");
    j.f(",\"uptime_s\":%lu,\"test\":%d", (unsigned long)((GetTickCount() - g_startTick) / 1000), g_test);
    j.raw(",\"last\":[");
    int lastW = 0;
    for (int i = 0; i < g_blameN; ++i) {
        if (lastW++) j.raw(",");
        j.raw("{\"mod\":\"EngineFix\",\"event\":\"log\",\"fields\":{\"line\":");
        j.str(g_blame[i], 118);
        j.raw("}}");
    }
    for (int i = 0; i < g_memN && lastW < 32; ++i) {
        if (lastW++) j.raw(",");
        j.raw("{\"mod\":\"EngineFix\",\"event\":\"log\",\"fields\":{\"line\":");
        j.str(g_mem[i], 118);
        j.raw("}}");
    }
    for (int i = 0; i < g_eventsN && lastW < 32; ++i) {
        static char sc[260];
        Scrub(g_events[i], sc, sizeof sc);
        if (!SaneJsonObject(sc)) continue;
        if (lastW++) j.raw(",");
        j.raw(sc);
    }
    int sideRoom = 0;  // 2.0.28: keep room for the side mods' newest lines
    for (int k = 0; k < g_sideN && k < kSideLogs; ++k) sideRoom += g_sideLN[k];
    if (sideRoom > 32 - lastW) sideRoom = 32 - lastW > 0 ? 32 - lastW : 0;
    if (lastW == g_blameN + g_memN) {  // #23: no jsonl events -> newest mod log lines
        const int room = 32 - lastW - sideRoom;
        if (room > 0) lastW += LastFromLogs(j, efN, otherLines < room ? otherLines : room, lastW > 0);
    }
    for (int k = 0; k < g_sideN && k < kSideLogs; ++k) {
        for (int i = 0; i < g_sideLN[k] && lastW < 32; ++i) {
            char bare[256];
            if (lastW++) j.raw(",");
            j.raw("{\"mod\":");
            j.str(g_sideMod[k], 31);
            j.raw(",\"event\":\"log\",\"fields\":{\"line\":");
            j.str(StripLogTags(g_side[k][i], bare, sizeof bare), 120);
            j.raw("}}");
        }
    }
    j.raw("],\"input\":[");
    {
        static char tail[20 * 1024];
        inputlog::WriteTail(tail, (int)sizeof tail, inputlog::kCrashTail);
        if (tail[0]) j.raw(tail);
    }
    j.raw("]");
    j.raw(",\"log\":{\"EngineFix\":[");
    for (int i = 0; i < efN; ++i) { if (i) j.raw(","); j.str(g_ef[i], 200); }
    j.raw("]");
    // Other mods' tails. Training uses its own 2047-wide tail (g_training; g_other[1] only feeds "last") and is always listed.
    struct Tail { const char* name; int n; const char* (*line)(int); int keep; size_t width; bool always; };
    const Tail tails[3] = {
        {mod_roster::ByTailSlot(0)->key, g_otherN[0], [](int i) -> const char* { return g_other[0][i]; }, otherLines, 200, false},
        {mod_roster::Training().key, g_trainingN, [](int i) -> const char* { return g_training[i]; }, trainingLines, 2047, true},
        {mod_roster::ByTailSlot(2)->key, g_otherN[2], [](int i) -> const char* { return g_other[2][i]; }, otherLines, 200, false},
    };
    for (const Tail& t : tails) {
        if (!t.n && !t.always) continue;
        j.f(",\"%s\":[", t.name);
        bool any = false;
        for (int i = t.n > t.keep ? t.n - t.keep : 0; i < t.n; ++i) { j.sep(any); j.str(t.line(i), t.width); }
        j.raw("]");
    }
    j.raw("}}");
    return j.over ? 0 : j.n;
}

bool WriteAll(const wchar_t* path, const char* data, size_t n) {
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    BOOL ok = WriteFile(f, data, (DWORD)n, &w, nullptr) && w == n;
    FlushFileBuffers(f);
    CloseHandle(f);
    return ok != FALSE;
}

void EnsureDirs() {
    CreateDirectoryW(g_rootDir, nullptr);
    CreateDirectoryW(g_pendDir, nullptr);
}

// ---- sending --------------------------------------------------------------------------------------------------------------
// POST body to g_url. Returns the HTTP status (0 = network failure).
int Post(const char* body, size_t n, DWORD timeoutMs) {
    URL_COMPONENTS u{};
    u.dwStructSize = sizeof u;
    wchar_t host[256] = {}, path[1024] = {};
    u.lpszHostName = host;
    u.dwHostNameLength = 256;
    u.lpszUrlPath = path;
    u.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(g_url, 0, 0, &u)) return 0;
    int status = 0;
    HINTERNET s = WinHttpOpen(L"Nioh3EngineFix-crash/1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET c = nullptr, r = nullptr;
    if (s) {
        WinHttpSetTimeouts(s, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs);
        c = WinHttpConnect(s, host, u.nPort, 0);
    }
    if (c) r = WinHttpOpenRequest(c, L"POST", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                  u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (r) {
        wchar_t hdr[400];
        if (g_bypass[0]) swprintf(hdr, 400, L"Content-Type: application/json\r\nx-vercel-protection-bypass: %hs\r\n", g_bypass);
        else swprintf(hdr, 400, L"Content-Type: application/json\r\n");
        if (WinHttpSendRequest(r, hdr, (DWORD)-1L, (void*)body, (DWORD)n, (DWORD)n, 0) && WinHttpReceiveResponse(r, nullptr)) {
            DWORD code = 0, sz = sizeof code;
            if (WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX))
                status = (int)code;
            char sink[512];
            DWORD got = 0;
            while (WinHttpReadData(r, sink, sizeof sink, &got) && got) {}
        }
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return status;
}

// Sends one pending file. true = finished with it (sent or rejected), false = keep for a retry.
bool SendFile(const wchar_t* full, const wchar_t* name, DWORD timeoutMs, bool* accepted) {
    *accepted = false;
    HANDLE f = CreateFileW(full, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    static char body[kCap + 1];
    DWORD got = 0;
    ReadFile(f, body, kCap, &got, nullptr);
    CloseHandle(f);
    if (!got) { DeleteFileW(full); return true; }
    const int st = Post(body, got, timeoutMs);
    if (st >= 200 && st < 300) {
        DeleteFileW(full);
        *accepted = true;
        Logf("CRASHUPLOAD: sent %ls (HTTP %d)", name, st);
        return true;
    }
    if (st >= 400 && st < 500 && st != 401 && st != 403 && st != 408 && st != 429) {  // the server will never take it
        wchar_t rej[MAX_PATH * 2], dst[MAX_PATH * 2];
        swprintf(rej, MAX_PATH * 2, L"%srejected", g_rootDir);
        CreateDirectoryW(rej, nullptr);
        swprintf(dst, MAX_PATH * 2, L"%s\\%s", rej, name);
        MoveFileExW(full, dst, MOVEFILE_REPLACE_EXISTING);
        Logf("CRASHUPLOAD: %ls rejected (HTTP %d), moved to rejected\\", name, st);
        return true;
    }
    Logf("CRASHUPLOAD: %ls not sent (HTTP %d), kept for retry", name, st);
    return false;
}

// The pending queue: fn(fd, full path) for each pending crash-*.json file (directories skipped) until fn returns false.
template <class F> void ForEachPending(F&& fn) {
    wchar_t pat[MAX_PATH * 2];
    swprintf(pat, MAX_PATH * 2, L"%scrash-*.json", g_pendDir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        wchar_t full[MAX_PATH * 2];
        swprintf(full, MAX_PATH * 2, L"%s%s", g_pendDir, fd.cFileName);
        if (!fn(fd, full)) break;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

int SendAll(DWORD timeoutMs) {
    if (!Uploading() || InterlockedCompareExchange(&g_sending, 1, 0) != 0) return 0;
    int ok = 0, tries = 0;
    ForEachPending([&](const WIN32_FIND_DATAW& fd, const wchar_t* full) {
        bool acc = false;
        const bool done = SendFile(full, fd.cFileName, timeoutMs, &acc);
        if (acc) ++ok;
        if (!done) return false;  // offline or server down: stop this round, retry later
        return ++tries < kSendPerRound;  // a few per round
    });
    InterlockedExchange(&g_sending, 0);
    return ok;
}

int CountPending(bool prune) {
    int n = 0;
    wchar_t oldest[MAX_PATH] = {};
    FILETIME ot{0xFFFFFFFF, 0xFFFFFFFF};
    ForEachPending([&](const WIN32_FIND_DATAW& fd, const wchar_t*) {
        ++n;
        if (CompareFileTime(&fd.ftLastWriteTime, &ot) < 0) { ot = fd.ftLastWriteTime; wcsncpy_s(oldest, fd.cFileName, _TRUNCATE); }
        return true;
    });
    if (prune && n > kMaxPending && oldest[0]) {
        wchar_t full[MAX_PATH * 2];
        swprintf(full, MAX_PATH * 2, L"%s%s", g_pendDir, oldest);
        DeleteFileW(full);
        return CountPending(true);
    }
    return n;
}

constexpr int kStartDelayMs = 20000;  // first pending scan after Start (ini [Report] CrashSendDelayMs overrides)
int g_delayMs = kStartDelayMs;

DWORD WINAPI InfoThread(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    Sleep(3000);  // let the other mods finish loading so their version exports answer
    BuildOs();
    BuildGame();
    BuildMods();
    InterlockedExchange(&g_infoReady, 1);
    return 0;
}

DWORD WINAPI SenderThread(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    Sleep((DWORD)g_delayMs);
    const int start = CountPending(true);
    if (!start) { Logf("CRASHUPLOAD: nothing pending"); return 0; }
    Logf("CRASHUPLOAD: %d crash record(s) pending, sending", start);
    for (int round = 0;; ++round) {
        SendAll(kRoundTimeoutMs);
        if (!CountPending(false)) { Logf("CRASHUPLOAD: pending queue empty"); return 0; }
        Sleep(round < kFastRounds ? kFastRetryMs : kSlowRetryMs);
    }
}

// OnCrashImpl parts (cx-pc #162029): bodies moved verbatim.
void OcCopyRing(const char* const* ring, int ringN, int& efN) {
    for (int i = 0; ring && i < ringN && efN < 48; ++i) {
        if (!ring[i] || !ring[i][0]) continue;
        snprintf(g_ef[efN], sizeof g_ef[efN], "%s", ring[i]);
        size_t l = strlen(g_ef[efN]);
        while (l && (g_ef[efN][l - 1] == '\n' || g_ef[efN][l - 1] == '\r' || g_ef[efN][l - 1] == ' ')) g_ef[efN][--l] = 0;
        ++efN;
    }
}
void OcCapture(const EXCEPTION_RECORD* er, const CONTEXT* ctx) {
    for (int m = 0; m < mod_roster::kTailN; ++m) g_otherN[m] = TailLines(mod_roster::ByTailSlot(m)->log, g_other[m], kOtherLogLines, mod_roster::ByTailSlot(m));
    g_eventsN = TailLines(L"Nioh3ModEvents.jsonl", g_events, 32);
    if (TryAcquireSRWLockShared(&g_sideLock)) {  // never wait on the crash path
        for (int k = 0; k < g_sideN && k < kSideLogs; ++k) g_sideLN[k] = TailLines(g_sidePath[k], g_side[k], kSideLines);
        ReleaseSRWLockShared(&g_sideLock);
    }
    g_blameN = crashblame::Analyze(er, ctx, nullptr, 0, g_blame, 4);
    g_memN = CaptureMem(er, ctx);
    for (int i = 0; i < g_memN; ++i) Logf("CRASHUPLOAD: %s", g_mem[i]);
    BuildModules();
    g_trainingN = TailLines(mod_roster::Training().log, g_training, 20, &mod_roster::Training());
    CaptureSettings();
    CapturePerf();
}
size_t OcBuild(const char* reason, const EXCEPTION_RECORD* er, const CONTEXT* ctx, int efN) {
    // One ordered shrink list, first fit wins: other-mod tails 40 -> 15 -> 0 lines with the EngineFix ring, then without the
    // ring as many complete newest Training lines as the wire budget permits (20 -> 0). Same attempts, same order as before.
    struct Try { bool ring; int other, training; };
    Try tries[3 + 21];
    int nt = 0;
    static const int kOtherTry[3] = {kOtherLogLines, 15, 0};
    for (int lines : kOtherTry) tries[nt++] = {true, lines, 20};
    for (int keep = 20; keep >= 0; --keep) tries[nt++] = {false, 0, keep};
    size_t n = 0;
    for (int t = 0; !n && t < nt; ++t) n = BuildRecord(reason, er, ctx, tries[t].ring ? efN : 0, tries[t].other, tries[t].training);
    return n;
}
void OcWrite(size_t n, unsigned budget) {
    EnsureDirs();
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t name[96], full[MAX_PATH * 2], tmp[MAX_PATH * 2];
    swprintf(name, 96, L"crash-%04u%02u%02u-%02u%02u%02u-%04lx.json", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
             (unsigned long)(GetTickCount() & 0xFFFF));
    swprintf(full, MAX_PATH * 2, L"%s%s", g_pendDir, name);
    swprintf(tmp, MAX_PATH * 2, L"%s%s.tmp", g_rootDir, name);
    if (!WriteAll(tmp, g_rec, n) || !MoveFileExW(tmp, full, MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp);
        Logf("CRASHUPLOAD: could not write the crash record");
        return;
    }
    Logf("CRASHUPLOAD: crash record %ls (%u bytes)", name, (unsigned)n);
    if (budget && Uploading()) {
        bool acc = false;
        SendFile(full, name, budget, &acc);
    }
}

void OnCrashImpl(const char* reason, const EXCEPTION_RECORD* er, const CONTEXT* ctx, const char* const* ring, int ringN, unsigned budget) {
    if (!g_share) { Logf("CRASHUPLOAD: data sharing is off: no crash record kept for upload"); return; }
    // The engine's own "Fatal error" popup (or abort) right after an exception we already recorded is the same crash: one record.
    if (!er && ExceptionRecordedRecently()) {
        Logf("CRASHUPLOAD: follow-up (%.60s) of the recorded crash, no second record", reason ? reason : "");
        return;
    }
    if (er) g_lastExcTick = GetTickCount() | 1;
    int efN = 0;
    OcCopyRing(ring, ringN, efN);
    OcCapture(er, ctx);
    size_t n = OcBuild(reason, er, ctx, efN);
    if (!n) return;
    OcWrite(n, budget);
}

volatile LONG g_senderOn = 0, g_infoOn = 0;
DWORD WINAPI SideRefresh(LPVOID) {
    for (;;) {
        Sleep(g_sideN ? 120000 : 45000);
        const std::vector<side_logs::Found> f = side_logs::Scan(kSideLogs);
        AcquireSRWLockExclusive(&g_sideLock);
        int n = 0;
        for (const side_logs::Found& x : f) {
            if (n >= kSideLogs || x.path.size() >= MAX_PATH * 2) continue;
            wcsncpy_s(g_sidePath[n], x.path.c_str(), _TRUNCATE);
            snprintf(g_sideMod[n], sizeof g_sideMod[n], "%s", side_logs::SideLogMod(x.name.c_str()).c_str());
            ++n;
        }
        g_sideN = n;
        ReleaseSRWLockExclusive(&g_sideLock);
    }
}

void StartSender() {
    if (!InterlockedExchange(&g_infoOn, 1)) {  // OS / game / mod list: gathered only once the player shares data
        if (HANDLE h = CreateThread(nullptr, 128 * 1024, InfoThread, nullptr, 0, nullptr)) CloseHandle(h);
        else InterlockedExchange(&g_infoOn, 0);
    }
    if (InterlockedExchange(&g_senderOn, 1)) return;
    if (HANDLE h = CreateThread(nullptr, 128 * 1024, SenderThread, nullptr, 0, nullptr)) CloseHandle(h);
    else InterlockedExchange(&g_senderOn, 0);
}

void DropPending() {
    int n = 0;
    ForEachPending([&](const WIN32_FIND_DATAW&, const wchar_t* full) {
        if (DeleteFileW(full)) ++n;
        return true;
    });
    if (n) Logf("CRASHUPLOAD: data sharing is off: deleted %d unsent crash record(s)", n);
}

}  // namespace

void Start(const StartInfo& info) {
    if (InterlockedExchange(&g_started, 1)) return;
    g_log = info.log;
    g_base = info.base;
    g_known = info.knownBuild;
    g_test = info.testMode;
    g_startTick = GetTickCount();
    snprintf(g_ver, sizeof g_ver, "%s", info.modVersion ? info.modVersion : "");
    DWORD n = GetModuleFileNameW((HMODULE)info.selfModule, g_dir, MAX_PATH * 2);
    while (n && g_dir[n - 1] != L'\\' && g_dir[n - 1] != L'/') --n;
    g_dir[n] = 0;
    swprintf(g_rootDir, MAX_PATH * 2, L"%sNioh3CrashReports\\", g_dir);
    swprintf(g_pendDir, MAX_PATH * 2, L"%spending\\", g_rootDir);
    g_delayMs = kStartDelayMs;
    if (info.iniPath) {
        wcsncpy_s(g_ini, info.iniPath, _TRUNCATE);
        g_upload = GetPrivateProfileIntW(L"Report", L"CrashUpload", 1, info.iniPath) != 0;
        g_share = GetPrivateProfileIntW(L"Report", L"ShareData", 0, info.iniPath) != 0;  // opt-in only: missing / 0 = off
        wchar_t w[512] = {};
        GetPrivateProfileStringW(L"Report", L"CrashUrl", L"", w, 512, info.iniPath);
        if (w[0]) wcsncpy_s(g_url, w, _TRUNCATE);
        wchar_t b[128] = {};
        GetPrivateProfileStringW(L"Report", L"CrashBypass", L"", b, 128, info.iniPath);
        ToUtf8(b, g_bypass, sizeof g_bypass);
        g_delayMs = (int)GetPrivateProfileIntW(L"Report", L"CrashSendDelayMs", (UINT)kStartDelayMs, info.iniPath);
        if (g_delayMs < 0) g_delayMs = 0;
    }
    if (g_share) EnsureInstallId(info.iniPath);
    else DropPending();  // records queued before the opt-in existed are never sent
    crashredact::FillUpload(g_red, g_dir, [](const wchar_t* w, char* o, size_t cap) { ToUtf8(w, o, (int)cap); });
    if (HANDLE h = CreateThread(nullptr, 64 * 1024, SideRefresh, nullptr, 0, nullptr)) CloseHandle(h);  // 2.0.28 side logs
    if (g_share) StartSender();
    char u[600];
    ToUtf8(g_url, u, sizeof u);
    Logf("CRASHUPLOAD: armed (share data %d, upload %d, url %s, bypass %s, id %.8s..., send scan in %d ms)", g_share ? 1 : 0, g_upload ? 1 : 0, u, g_bypass[0] ? "set" : "none", g_id, g_delayMs);
}

void OnCrash(const char* reason, const _EXCEPTION_RECORD* er, const _CONTEXT* ctx, const char* const* logRing, int ringLines, unsigned sendBudgetMs) {
    if (!g_started) return;
    __try {
        OnCrashImpl(reason, (const EXCEPTION_RECORD*)er, (const CONTEXT*)ctx, logRing, ringLines, sendBudgetMs);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void SetPerfJson(PerfJsonFn fn) { g_perfFn = fn; }
size_t PerfJson(char* out, size_t cap, bool crashPath) {
    if (!out || !cap) return 0;
    out[0] = 0;
    return g_perfFn ? g_perfFn(out, cap, crashPath) : 0;
}

bool ShareData() { return g_share != 0; }
bool ExceptionRecordedRecently() {
    const DWORD t = g_lastExcTick;
    return t && GetTickCount() - t < kFollowUpMs;
}
void SetShareData(bool on) {
    InterlockedExchange(&g_share, on ? 1 : 0);
    if (g_ini[0]) WritePrivateProfileStringW(L"Report", L"ShareData", on ? L"1" : L"0", g_ini);
    Logf("CRASHUPLOAD: data sharing %s by the player", on ? "ON" : "OFF");
    if (on) { EnsureInstallId(nullptr); if (g_started) StartSender(); }
    else if (g_started) DropPending();
}

int SendPendingNow() { return SendAll(10000); }
int PendingCount() { return CountPending(false); }
const wchar_t* PendingDir() { return g_pendDir; }
const char* InstallId() { return g_id; }
bool InfoReady() { return g_infoReady != 0; }
const char* EnsureInstallId(const wchar_t* iniPath) {
    static SRWLOCK lock = SRWLOCK_INIT;
    AcquireSRWLockExclusive(&lock);
    if (!g_id[0]) LoadInstallId(iniPath ? iniPath : g_ini[0] ? g_ini : nullptr);
    ReleaseSRWLockExclusive(&lock);
    return g_id;
}

}  // namespace crashupload

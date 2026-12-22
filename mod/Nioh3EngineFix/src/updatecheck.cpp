#include "updatecheck.h"
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#include <atomic>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>
#include "../../common/engine_paths.h"  // our own files: engine root / Mods folder in either layout
#include "../../common/shellopen.h"
#include "../../shared/send_gate.h"
namespace updatecheck {
namespace {
SRWLOCK g_lock = SRWLOCK_INIT;
char g_notice[128]{};
char g_gameNotice[160]{};
char g_folderNotice[2048]{};
ULONGLONG g_folderUntil=0;
std::atomic<bool> g_busy{false};
std::atomic<bool> g_forgeLaunched{false};
std::atomic<ULONGLONG> g_next{0};
bool g_enabled=true;
bool g_launchModForge=true;
wchar_t g_url[1024]{};
void Publish(std::string_view body,const char* installed) {
    Version remote{},local{};
    if(!ParseManifest(body,remote)||!ParseVersion(installed,local,true)) return;
    char notice[128]{};
    if(Newer(remote,local)) std::snprintf(notice,sizeof(notice),"Update %u.%u.%u available: Mod Menu > Report > Update + Page",
        remote.part[0],remote.part[1],remote.part[2]);
    AcquireSRWLockExclusive(&g_lock);
    std::memcpy(g_notice,notice,sizeof(g_notice));
    ReleaseSRWLockExclusive(&g_lock);
}
struct Context { HMODULE module{}; Transport get{}; wchar_t url[1024]{}; char installed[64]{}; };
DWORD WINAPI Worker(LPVOID p) {
    auto* ctx=static_cast<Context*>(p);
    char body[kMaxBody+1]{};size_t length=0;
    if(ctx->get(ctx->url,body,sizeof(body),&length)) Publish(std::string_view(body,length),ctx->installed);
    const HMODULE module=ctx->module;
    delete ctx;
    g_next.store(GetTickCount64()+kPollMs);
    g_busy.store(false);
    FreeLibraryAndExitThread(module,0);
}
}
void Configure(const wchar_t* iniPath) {
    wchar_t url[1024]{};
    g_enabled=GetPrivateProfileIntW(L"Update",L"Check",1,iniPath)!=0;
    g_launchModForge=GetPrivateProfileIntW(L"Update",L"LaunchModForge",1,iniPath)!=0;
    const DWORD n=GetPrivateProfileStringW(L"Update",L"Url",kDefaultUrl,url,1024,iniPath);
    if(n>=1023) g_enabled=false;
    wcscpy_s(g_url,url);
}
void Tick(const char* installedVersion, Transport get) {
    if(!g_enabled || !get) return;
    const ULONGLONG now=GetTickCount64();
    if(now<g_next.load()) return;
    bool expected=false;
    if(!g_busy.compare_exchange_strong(expected,true)) return;
    auto* ctx=new(std::nothrow) Context;
    if(ctx) {
        ctx->get=get;
        wcscpy_s(ctx->url,g_url);
        std::snprintf(ctx->installed,sizeof(ctx->installed),"%s",installedVersion);
        // Keep our code mapped only while the request thread runs, including during shutdown/unload.
        if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(&Tick),&ctx->module)) {
            if(HANDLE thread=CreateThread(nullptr,0,Worker,ctx,0,nullptr)) { CloseHandle(thread);return; }
            FreeLibrary(ctx->module);
        }
        delete ctx;
    }
    g_next.store(now+30ull*60*1000); // allocation/thread failure: quiet backoff
    g_busy.store(false);
}
namespace {
std::atomic<ULONGLONG> g_openAfter{0};
// Wine's Explorer can stay open indefinitely without reaching a Linux file manager.
// Launch the native desktop opener in a separate process, never wait on desktop UI.
bool IsWine() {
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    return ntdll && GetProcAddress(ntdll, "wine_get_version");
}
void ShowFolderNotice(const std::wstring& folder) {
    char path[1900]{};
    if (!WideCharToMultiByte(CP_UTF8, 0, folder.c_str(), -1, path, sizeof(path), nullptr, nullptr))
        std::snprintf(path, sizeof(path), "Path too long; use Steam > Manage > Browse local files");
    AcquireSRWLockExclusive(&g_lock);
    std::snprintf(g_folderNotice, sizeof(g_folderNotice), "Update website: https://nioh3-mod-feedback.vercel.app | Game folder: %s", path);
    g_folderUntil = 0; // starts only when the foreground game can draw it
    ReleaseSRWLockExclusive(&g_lock);
}
void OpenWineFolder(const std::wstring& folder) {
    using UnixName = char* (__cdecl*)(LPCWSTR);
    const HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
    const auto convert = kernel ? reinterpret_cast<UnixName>(GetProcAddress(kernel, "wine_get_unix_file_name")) : nullptr;
    if (!convert) { ShowFolderNotice(folder); return; }
    char* path = convert(folder.c_str());
    if (!path) { ShowFolderNotice(folder); return; }
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, nullptr, 0);
    std::wstring target(count > 0 ? count : 0, L'\0');
    if (count > 0) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, target.data(), count);
    HeapFree(GetProcessHeap(), 0, path);
    if (count <= 1) { ShowFolderNotice(folder); return; }
    target.resize(count - 1);
    ShowFolderNotice(target);
}
std::wstring EngineDirNoSlash() {  // where Nioh3Updater.exe, Nioh3ModForge.exe and Forge's files are (common/engine_paths.h)
    wchar_t p[MAX_PATH * 2];
    if (!N3P_EngineExeW(p, MAX_PATH * 2)) return {};
    const std::wstring s = p;
    return s.substr(0, s.find_last_of(L'\\'));
}
void LaunchFixedPage(HMODULE module) {
    // Never use manifest or INI values as browser targets.
    const bool wine = IsWine();
    if (!wine) shellopen::Open(L"https://nioh3-mod-feedback.vercel.app");  // clean environment, see shellopen.h
    // Resolve only this ASI's directory; no configuration, manifest or working-directory input.
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length >= path.size()) { if(wine) ShowFolderNotice(L"Use Steam > Manage > Browse local files"); return; }
    path.resize(length);
    const auto slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) { if(wine) ShowFolderNotice(L"Use Steam > Manage > Browse local files"); return; }
    const std::wstring folder = path.substr(0, slash + 1);
    if (wine) { OpenWineFolder(folder); return; }
    const std::wstring updater = EngineDirNoSlash() + L"\\Nioh3Updater.exe";
    const DWORD attributes = GetFileAttributesW(updater.c_str());
    const bool exists = attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
    // Avoid a trailing backslash before the closing quote for the folder fallback.
    const std::wstring target = exists ? updater : folder + L".";
    // Fully qualified Explorer with the Steam game variables removed (shellopen.h).
    shellopen::Open(target, exists);
}
DWORD WINAPI OpenPageWorker(LPVOID module) {
    try { LaunchFixedPage(static_cast<HMODULE>(module)); } catch (...) { /* Shell UI is best-effort; never unwind into the game. */ }
    FreeLibraryAndExitThread(static_cast<HMODULE>(module), 0);
}
bool IsRegularFile(const std::wstring& path) {
    if (path.empty()) return false;
    const DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
}
bool IsTrustedForgeExePath(const std::wstring& path) {
    if (path.size() < 20 || path.size() > 1024) return false;
    const wchar_t drive = path[0];
    if (!((drive >= L'A' && drive <= L'Z') || (drive >= L'a' && drive <= L'z'))) return false;
    if (path[1] != L':' || (path[2] != L'\\' && path[2] != L'/')) return false;
    if (path.find(L"..") != std::wstring::npos) return false;
    static const wchar_t kSuffix[] = L"\\Nioh3ModForge.exe";
    constexpr size_t kSuffixLen = (sizeof(kSuffix) / sizeof(wchar_t)) - 1;
    if (path.size() < kSuffixLen) return false;
    return _wcsnicmp(path.c_str() + path.size() - kSuffixLen, kSuffix, kSuffixLen) == 0;
}
std::wstring ReadPointerForgePath(const std::wstring& pointerFile) {
    if (!IsRegularFile(pointerFile)) return {};
    FILE* f = nullptr;
    if (_wfopen_s(&f, pointerFile.c_str(), L"rb") != 0 || !f) return {};
    char buf[1025]{};
    const size_t n = std::fread(buf, 1, 1024, f);
    std::fclose(f);
    if (!n) return {};
    size_t start = 0;
    if (n >= 3 && (unsigned char)buf[0] == 0xEF && (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF) start = 3;
    size_t end = n;
    while (start < end && (buf[start] == ' ' || buf[start] == '\t' || buf[start] == '\r' || buf[start] == '\n')) ++start;
    while (end > start && (buf[end - 1] == ' ' || buf[end - 1] == '\t' || buf[end - 1] == '\r' || buf[end - 1] == '\n')) --end;
    if (start >= end) return {};
    const int need = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, buf + start, static_cast<int>(end - start), nullptr, 0);
    if (need <= 0 || need > 1024) return {};
    std::wstring out(static_cast<size_t>(need), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, buf + start, static_cast<int>(end - start), out.data(), need);
    for (wchar_t& c : out) if (c == L'/') c = L'\\';
    return out;
}
std::wstring ModuleDirNoSlash(HMODULE module) {
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length >= path.size()) return {};
    path.resize(length);
    const auto slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return {};
    return path.substr(0, slash);
}
bool LaunchModForgeSync(HMODULE module) {
    if (!g_launchModForge || IsWine()) return false;
    wchar_t checked[16]{};
    if (GetEnvironmentVariableW(L"NIOH3_FORGE_CHECKED", checked, 16) > 0 && checked[0] != L'0') return false;
    const std::wstring gameDir = ModuleDirNoSlash(nullptr);
    const std::wstring asiDir = ModuleDirNoSlash(module);
    const std::wstring engineDir = EngineDirNoSlash();
    const std::wstring rootDir = !engineDir.empty() ? engineDir : !gameDir.empty() ? gameDir : asiDir;
    if (rootDir.empty()) return false;

    std::wstring forgeExe;
    const std::wstring inRoot = rootDir + L"\\Nioh3ModForge.exe";
    if (IsRegularFile(inRoot)) {
        forgeExe = inRoot;
    } else if (!asiDir.empty() && _wcsicmp(asiDir.c_str(), rootDir.c_str()) != 0 && IsRegularFile(asiDir + L"\\Nioh3ModForge.exe")) {
        forgeExe = asiDir + L"\\Nioh3ModForge.exe";
    } else {
        const std::wstring pointed = ReadPointerForgePath(rootDir + L"\\shrine-forge-path.txt");
        if (IsTrustedForgeExePath(pointed) && IsRegularFile(pointed)) forgeExe = pointed;
    }
    if (forgeExe.empty()) return false;
    const std::wstring args = L"--check-update-prompt --root \"" + (gameDir.empty() ? rootDir : gameDir) + L"\"";
    return shellopen::LaunchExe(forgeExe, args, rootDir);
}
DWORD WINAPI LaunchModForgeWorker(LPVOID module) {
    try { LaunchModForgeSync(static_cast<HMODULE>(module)); } catch (...) { /* Best-effort; never unwind into the game. */ }
    FreeLibraryAndExitThread(static_cast<HMODULE>(module), 0);
}
}
void LaunchModForgeOnce() {
    if (!g_launchModForge) return;
    bool expected = false;
    if (!g_forgeLaunched.compare_exchange_strong(expected, true)) return;
    HMODULE module{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
        reinterpret_cast<LPCWSTR>(&LaunchModForgeOnce), &module)) return;
    HANDLE thread = CreateThread(nullptr, 0, LaunchModForgeWorker, module, 0, nullptr);
    if (thread) CloseHandle(thread); else FreeLibrary(module);
}
void OpenPage() {
    const auto now = GetTickCount64();
    auto after = g_openAfter.load();
    if (now < after || !g_openAfter.compare_exchange_strong(after, now + 2000)) return;
    HMODULE module{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
        reinterpret_cast<LPCWSTR>(&OpenPage), &module)) return;
    HANDLE thread = CreateThread(nullptr, 0, OpenPageWorker, module, 0, nullptr);
    if (thread) CloseHandle(thread); else FreeLibrary(module);
}
bool RunningUnderWine() { return IsWine(); }
bool CopyFolderNotice(char* dst, size_t capacity, bool focused) {
    if (!dst || !capacity) return false;
    dst[0]=0;
    if (!TryAcquireSRWLockExclusive(&g_lock)) return false;
    if (g_folderNotice[0]) {
        if (!focused) g_folderUntil=0;
        else {
            const auto now=GetTickCount64();
            if (!g_folderUntil) g_folderUntil=now+20000;
            if (now < g_folderUntil) std::snprintf(dst,capacity,"%s",g_folderNotice);
            else g_folderNotice[0]=0;
        }
    }
    ReleaseSRWLockExclusive(&g_lock);
    return dst[0]!=0;
}
bool CopyNotice(char* dst,size_t capacity) {
    if(!dst||!capacity) return false;
    dst[0]='\0';
    if(!TryAcquireSRWLockShared(&g_lock)) return false;
    std::snprintf(dst,capacity,"%s",g_notice[0]?g_notice:g_gameNotice);  // a pending mod update wins; else the game-version note
    ReleaseSRWLockShared(&g_lock);
    return dst[0]!=0;
}
void SetGameNote(const char* text) {
    AcquireSRWLockExclusive(&g_lock);
    std::snprintf(g_gameNotice,sizeof(g_gameNotice),"%s",text?text:"");
    ReleaseSRWLockExclusive(&g_lock);
}
}

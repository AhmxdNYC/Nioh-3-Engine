#include "updatecheck.h"
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#include <atomic>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>
#include "shellopen.h"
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
std::wstring g_host=L"nioh3-mod-feedback.vercel.app",g_path=L"/version.json";
INTERNET_PORT g_port=INTERNET_DEFAULT_HTTPS_PORT;
bool SetEndpoint(const wchar_t* url) {
    URL_COMPONENTS u{};u.dwStructSize=sizeof(u);
    u.dwHostNameLength=u.dwUrlPathLength=u.dwExtraInfoLength=u.dwUserNameLength=u.dwPasswordLength=(DWORD)-1;
    if(!url || wcslen(url)>1023 || !WinHttpCrackUrl(url,0,0,&u) ||
       u.nScheme!=INTERNET_SCHEME_HTTPS || !u.dwHostNameLength ||
       u.dwUserNameLength || u.dwPasswordLength || wcschr(url,L'#')) return false;
    g_host.assign(u.lpszHostName,u.dwHostNameLength);
    g_path=u.dwUrlPathLength?std::wstring(u.lpszUrlPath,u.dwUrlPathLength):L"/";
    if(u.dwExtraInfoLength) g_path.append(u.lpszExtraInfo,u.dwExtraInfoLength);
    g_port=u.nPort;return true;
}
struct HttpHandle {
    HINTERNET value;
    explicit HttpHandle(HINTERNET h) : value(h) {}
    ~HttpHandle() { if(value) WinHttpCloseHandle(value); }
    HttpHandle(const HttpHandle&)=delete;
    HttpHandle& operator=(const HttpHandle&)=delete;
};
// Configured HTTPS endpoint; no identifiers, cookies, automatic credentials or redirects.
bool Fetch(char (&body)[kMaxBody+1], size_t& length) {
    length=0;
    const ULONGLONG start=GetTickCount64();
    HttpHandle session(WinHttpOpen(L"Nioh3EngineFix/update-check",WINHTTP_ACCESS_TYPE_NO_PROXY,
        WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    if(!session.value || !WinHttpSetTimeouts(session.value,1000,2000,2000,2000)) return false;
    DWORD retries=0;
    if(!WinHttpSetOption(session.value,WINHTTP_OPTION_CONNECT_RETRIES,&retries,sizeof(retries))) return false;
    HttpHandle connection(WinHttpConnect(session.value,g_host.c_str(),g_port,0));
    if(!connection.value) return false;
    const wchar_t* accept[]={L"application/json",nullptr};
    HttpHandle request(WinHttpOpenRequest(connection.value,L"GET",g_path.c_str(),nullptr,
        WINHTTP_NO_REFERER,accept,WINHTTP_FLAG_SECURE));
    if(!request.value) return false;
    DWORD redirect=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    DWORD disabled=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
    if(!WinHttpSetOption(request.value,WINHTTP_OPTION_REDIRECT_POLICY,&redirect,sizeof(redirect)) ||
       !WinHttpSetOption(request.value,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled))) return false;
    if(!WinHttpSendRequest(request.value,L"Cache-Control: no-cache\r\n",(DWORD)-1L,
           WINHTTP_NO_REQUEST_DATA,0,0,0) ||
       !WinHttpReceiveResponse(request.value,nullptr)) return false;
    DWORD status=0,bytes=sizeof(status);
    if(!WinHttpQueryHeaders(request.value,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,&status,&bytes,WINHTTP_NO_HEADER_INDEX) || status!=200) return false;
    // One extra byte detects oversized bodies, including responses without Content-Length.
    while(length<sizeof(body)) {
        if(GetTickCount64()-start>=8000) return false;
        DWORD got=0;
        if(!WinHttpReadData(request.value,body+length,(DWORD)(sizeof(body)-length),&got)) return false;
        if(!got) { body[length]='\0'; return true; }
        length+=got;
        if(length>kMaxBody) return false;
    }
    return false;
}
void Publish(std::string_view body,const char* installed) {
    Version remote{},local{};
    if(!ParseManifest(body,remote)||!ParseVersion(installed,local,true)) return;
    char notice[128]{};
    if(Newer(remote,local)) std::snprintf(notice,sizeof(notice),"Update %u.%u.%u available: Mod Menu > Update + Page",
        remote.part[0],remote.part[1],remote.part[2]);
    AcquireSRWLockExclusive(&g_lock);
    std::memcpy(g_notice,notice,sizeof(g_notice));
    ReleaseSRWLockExclusive(&g_lock);
}
struct Context { HMODULE module{}; char installed[64]{}; };
DWORD WINAPI Worker(LPVOID p) {
    auto* ctx=static_cast<Context*>(p);
    char body[kMaxBody+1]{};size_t length=0;
    if(Fetch(body,length)) Publish(std::string_view(body,length),ctx->installed);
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
    const DWORD n=GetPrivateProfileStringW(L"Update",L"Url",
        L"https://nioh3-mod-feedback.vercel.app/version.json",url,1024,iniPath);
    if(n>=1023 || !SetEndpoint(url)) g_enabled=false;
}
void Tick(const char* installedVersion) {
    if(!g_enabled) return;
    const ULONGLONG now=GetTickCount64();
    if(now<g_next.load()) return;
    bool expected=false;
    if(!g_busy.compare_exchange_strong(expected,true)) return;
    auto* ctx=new(std::nothrow) Context;
    if(ctx) {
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
std::atomic<ULONGLONG> g_openV3After{0};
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
    const std::wstring updater = folder + L"Nioh3Updater.exe";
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
void ShowV3Notice(const std::wstring& folder) {
    char path[1500]{};
    if (!WideCharToMultiByte(CP_UTF8, 0, folder.c_str(), -1, path, sizeof(path), nullptr, nullptr))
        std::snprintf(path, sizeof(path), "Use Steam > Manage > Browse local files");
    AcquireSRWLockExclusive(&g_lock);
    std::snprintf(g_folderNotice, sizeof(g_folderNotice),
        "v3.0.0 Major Update (Reinstall Required): https://github.com/AhmxdNYC/Nioh-3-Engine/releases/latest | Website: https://nioh3-mod-feedback.vercel.app | Game folder: %s",
        path);
    g_folderUntil = 0; // starts only when the foreground game can draw it
    ReleaseSRWLockExclusive(&g_lock);
}
void OpenWineV3Notice(const std::wstring& folder) {
    using UnixName = char* (__cdecl*)(LPCWSTR);
    const HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
    const auto convert = kernel ? reinterpret_cast<UnixName>(GetProcAddress(kernel, "wine_get_unix_file_name")) : nullptr;
    if (!convert) { ShowV3Notice(folder); return; }
    char* path = convert(folder.c_str());
    if (!path) { ShowV3Notice(folder); return; }
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, nullptr, 0);
    std::wstring target(count > 0 ? count : 0, L'\0');
    if (count > 0) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, target.data(), count);
    HeapFree(GetProcessHeap(), 0, path);
    if (count <= 1) { ShowV3Notice(folder); return; }
    target.resize(count - 1);
    ShowV3Notice(target);
}
void LaunchV3ReleasePage(HMODULE module) {
    // Fixed GitHub releases/latest URL; never use manifest or INI values.
    const bool wine = IsWine();
    if (!wine) {
        shellopen::Open(L"https://github.com/AhmxdNYC/Nioh-3-Engine/releases/latest");  // clean environment, see shellopen.h
        return;
    }
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length >= path.size()) { ShowV3Notice(L"Use Steam > Manage > Browse local files"); return; }
    path.resize(length);
    const auto slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) { ShowV3Notice(L"Use Steam > Manage > Browse local files"); return; }
    OpenWineV3Notice(path.substr(0, slash + 1));
}
DWORD WINAPI OpenV3ReleasePageWorker(LPVOID module) {
    try { LaunchV3ReleasePage(static_cast<HMODULE>(module)); } catch (...) { /* Shell UI is best-effort; never unwind into the game. */ }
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
    const std::wstring rootDir = !gameDir.empty() ? gameDir : asiDir;
    if (rootDir.empty()) return false;
    const std::wstring rootIni = rootDir + L"\\Nioh3EngineFix.ini";
    if (GetPrivateProfileIntW(L"Update", L"LaunchModForge", 1, rootIni.c_str()) == 0) return false;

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
    const std::wstring args = L"--check-update-prompt --root \"" + rootDir + L"\"";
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
void OpenV3ReleasePage() {
    const auto now = GetTickCount64();
    auto after = g_openV3After.load();
    if (now < after || !g_openV3After.compare_exchange_strong(after, now + 2000)) return;
    HMODULE module{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
        reinterpret_cast<LPCWSTR>(&OpenV3ReleasePage), &module)) return;
    HANDLE thread = CreateThread(nullptr, 0, OpenV3ReleasePageWorker, module, 0, nullptr);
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
const char* GameBuildNotice(unsigned long stamp,unsigned long known,bool isKnownBuild) {
    if(isKnownBuild||!stamp||!known||stamp==known) return "";
    // #anybuild: on a DLC2-layout exe (3.00.01 and later) every fix whose code is found by pattern runs; the note then names
    // only what still can't (GameBuildNoticeMissing). Older exes: most fixes stay off.
    if(stamp<known) return stamp==0x6B1FC343ul
        ? "Nioh 3 is out of date (3.00.01): fixes run where this version supports them"
        : stamp>0x6B1FC343ul ? "Nioh 3 is out of date: fixes run where this version supports them"
        : "Nioh 3 is out of date: update it in Steam to turn on all fixes";
    return "Nioh 3 is newer than this mod: fixes run where this version supports them";
}
// #330: once the features started on an other build, only what still can't run is named ("" = all of them run)
std::string GameBuildNoticeMissing(unsigned long stamp,unsigned long known,bool isKnownBuild,const char* missing) {
    const std::string base=GameBuildNotice(stamp,known,isKnownBuild);
    if(base.empty()||!missing) return base;
    const bool older=stamp<known;
    const char* ver=stamp==0x6B1FC343ul?" (3.00.01)":"";
    char out[160];
    if(!*missing) {
        if(older) std::snprintf(out,sizeof out,"Nioh 3 is out of date%s: all fixes run, but update it in Steam when you can",ver);
        else return "";
        return out;
    }
    std::string list(missing);
    if(list.size()>70) { const size_t cut=list.rfind(',',67); list=list.substr(0,cut==std::string::npos?67:cut)+", ..."; }
    if(older) std::snprintf(out,sizeof out,"Nioh 3 is out of date%s: update it in Steam to turn on %s",ver,list.c_str());
    else std::snprintf(out,sizeof out,"Nioh 3 is newer than this mod: %s wait for a mod update",list.c_str());
    return out;
}
void SetGameBuildMissing(unsigned long stamp,unsigned long known,bool isKnownBuild,const char* missing) {
    const std::string t=GameBuildNoticeMissing(stamp,known,isKnownBuild,missing);
    AcquireSRWLockExclusive(&g_lock);
    std::snprintf(g_gameNotice,sizeof(g_gameNotice),"%s",t.c_str());
    ReleaseSRWLockExclusive(&g_lock);
}
void SetGameBuild(unsigned long stamp,unsigned long known,bool isKnownBuild) {
    const char* t=GameBuildNotice(stamp,known,isKnownBuild);
    AcquireSRWLockExclusive(&g_lock);
    std::snprintf(g_gameNotice,sizeof(g_gameNotice),"%s",t);
    ReleaseSRWLockExclusive(&g_lock);
}
}

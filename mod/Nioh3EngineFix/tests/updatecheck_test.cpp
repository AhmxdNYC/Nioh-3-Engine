// No network or game access: every WinHTTP call of the real transport is a fake here except WinHttpCrackUrl, which only reads a
// string. run_updatecheck.py checks that in the .exe's import table. The check with a handed-in transport: updatecheck_transport_test.cpp.
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <cstdlib>
#include <vector>
static std::string response;
static size_t cursor=0,chunk=11;
static DWORD statusCode=200;
static int calls=0,failAt=0,opened=0,closed=0,readFail=0;
static ULONGLONG clockMs=100;
static bool deadline=false;
static bool ok(){return ++calls!=failAt;}
static HINTERNET openFake(){if(!ok())return nullptr;++opened;return reinterpret_cast<HINTERNET>((uintptr_t)opened);}
static HINTERNET Open(...){return openFake();}
static HINTERNET Connect(...){return openFake();}
static HINTERNET Request(...){return openFake();}
static BOOL Timeouts(HINTERNET,int resolve,int connect,int send,int receive){if(resolve!=1000||connect!=2000||send!=2000||receive!=2000)std::abort();return ok();}
static BOOL Option(HINTERNET,DWORD option,LPVOID value,DWORD size){
 if(size!=sizeof(DWORD))std::abort();
 DWORD v=*static_cast<DWORD*>(value);
 if(option==WINHTTP_OPTION_REDIRECT_POLICY && v!=WINHTTP_OPTION_REDIRECT_POLICY_NEVER)std::abort();
 if(option==WINHTTP_OPTION_DISABLE_FEATURE && v!=(WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION))std::abort();
 if(option==WINHTTP_OPTION_CONNECT_RETRIES && v!=0)std::abort();
 return ok();
}
static BOOL Send(...){return ok();}
static BOOL Receive(...){return ok();}
static BOOL Headers(HINTERNET,DWORD,LPCWSTR,LPVOID out,LPDWORD,LPDWORD){*static_cast<DWORD*>(out)=statusCode;return ok();}
static BOOL Read(HINTERNET,LPVOID dst,DWORD count,LPDWORD got){
 if(readFail || !ok())return FALSE;
 size_t n=std::min((size_t)count,std::min(chunk,response.size()-cursor));
 std::memcpy(dst,response.data()+cursor,n);cursor+=n;*got=(DWORD)n;
 if(deadline)clockMs+=8000;
 return TRUE;
}
static BOOL Close(HINTERNET){++closed;return TRUE;}
static ULONGLONG Clock(){return clockMs;}
static int threadAttempts=0;
static HANDLE NoThread(...){++threadAttempts;return nullptr;}
struct ShellCall { std::wstring target, args; };
static std::wstring modulePath = L"C:\\Steam Games\\Nioh3\\Nioh3EngineFix.asi", checkedPath;
static DWORD updaterAttributes = FILE_ATTRIBUTE_NORMAL;
static bool pathTruncated=false, pathFailure=false;
static HMODULE seenModule{};
static DWORD FakeModulePath(HMODULE module, LPWSTR out, DWORD capacity) {
 if(module)seenModule=module;  // null = the game exe (common/engine_paths.h asks for that one)
 if(pathFailure)return 0;
 if(pathTruncated)return capacity;
 wcscpy_s(out,capacity,modulePath.c_str());return static_cast<DWORD>(modulePath.size());
}
static DWORD FakeAttributes(LPCWSTR path){checkedPath=path;return updaterAttributes;}
static UINT FakeWindows(LPWSTR out,UINT capacity){wcscpy_s(out,capacity,L"C:\\Windows");return 10;}
static int popupCount=0;
[[maybe_unused]] static int FakeMessage(HWND,LPCWSTR,LPCWSTR,UINT){++popupCount;return IDOK;}
#define MessageBoxW FakeMessage
#define GetModuleFileNameW FakeModulePath
static bool wineMode=false, conversionFails=false, processFails=false, missingUnixExport=false;
static std::string unixFolder="/home/player/Steam Games/Nioh3/";
static std::vector<ShellCall> processCalls;
static int processCloses=0, steamEnvLeaks=0, cleanEnvLaunches=0;
// shellopen::Open (links/folders from the game) must start Explorer with Steam's game id removed from the environment.
static bool IsSteamVarEntry(const wchar_t* e){
 for(const wchar_t* n:{L"SteamAppId=",L"SteamGameId=",L"SteamOverlayGameId="})if(_wcsnicmp(e,n,wcslen(n))==0)return true;
 return false;
}
static std::wstring Ex(const wchar_t* args){return std::wstring(L"\"C:\\Windows\\explorer.exe\" ")+args;}
static char* __cdecl FakeUnixName(LPCWSTR) {
 if(conversionFails)return nullptr;
 char* p=static_cast<char*>(HeapAlloc(GetProcessHeap(),0,unixFolder.size()+1));
 std::memcpy(p,unixFolder.c_str(),unixFolder.size()+1);return p;
}
static FARPROC FakeProc(HMODULE module,LPCSTR name) {
 if(std::strcmp(name,"wine_get_version")==0)return wineMode?reinterpret_cast<FARPROC>(&FakeUnixName):nullptr;
 if(std::strcmp(name,"wine_get_unix_file_name")==0)return missingUnixExport?nullptr:reinterpret_cast<FARPROC>(&FakeUnixName);
 return GetProcAddress(module,name);
}
[[maybe_unused]] static UINT FakeSystem(LPWSTR out,UINT capacity){wcscpy_s(out,capacity,L"C:\\Windows\\system32");return 19;}
[[maybe_unused]] static BOOL FakeProcess(LPCWSTR app,LPWSTR command,LPSECURITY_ATTRIBUTES,LPSECURITY_ATTRIBUTES,
 BOOL inherit,DWORD flags,LPVOID env,LPCWSTR,LPSTARTUPINFOW,LPPROCESS_INFORMATION pi) {
 // CREATE_NO_WINDOW = Wine folder helper; CREATE_UNICODE_ENVIRONMENT = shellopen::Open with a filtered block.
 if(inherit || (flags!=CREATE_NO_WINDOW && flags!=CREATE_UNICODE_ENVIRONMENT))std::abort();
 if(flags==CREATE_UNICODE_ENVIRONMENT){
  if(!env)std::abort();
  ++cleanEnvLaunches;
  for(const wchar_t* e=static_cast<const wchar_t*>(env);*e;e+=wcslen(e)+1)if(IsSteamVarEntry(e))++steamEnvLeaks;
 }
 processCalls.push_back({app,command});
 if(processFails)return FALSE;
 pi->hThread=reinterpret_cast<HANDLE>(234);pi->hProcess=reinterpret_cast<HANDLE>(235);return TRUE;
}
static BOOL FakeCloseProcess(HANDLE){++processCloses;return TRUE;}
#define GetProcAddress FakeProc
#define GetSystemDirectoryW FakeSystem
#define CreateProcessW FakeProcess
#define CloseHandle FakeCloseProcess
#define GetFileAttributesW FakeAttributes
#define GetWindowsDirectoryW FakeWindows
#define WinHttpOpen Open
#define WinHttpConnect Connect
#define WinHttpOpenRequest Request
#define WinHttpSetTimeouts Timeouts
#define WinHttpSetOption Option
#define WinHttpSendRequest Send
#define WinHttpReceiveResponse Receive
#define WinHttpQueryHeaders Headers
#define WinHttpReadData Read
#define WinHttpCloseHandle Close
#define GetTickCount64 Clock
#define CreateThread NoThread
#include "../../shared/send_gate.h"
static bool gateOpen=true;  // the whole WinHTTP is fake above, so this test may use other addresses
static bool FakeAllowed(const wchar_t*){return gateOpen;}
#define SendAllowed FakeAllowed
namespace send_gate { using ::FakeAllowed; }
#include "updatecheck.cpp"
#include "updatecheck_https.cpp"
#include "../src/game_build_note.h"
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static int checks=0;
static void reset(){response="{\"version\":\"1.8.0\"}";cursor=0;chunk=11;statusCode=200;calls=failAt=opened=closed=readFail=0;clockMs=100;deadline=false;}
static const wchar_t* kUrl=L"https://example.com/version.json";
static bool Fetch(char (&body)[updatecheck::kMaxBody+1],size_t& length){return updatecheck::HttpsGet(kUrl,body,sizeof(body),&length);}
static bool noGet(const wchar_t*,char*,size_t,size_t*){std::abort();}  // no thread runs in this test
int main(){
 using namespace updatecheck;
 using namespace gamebuild;
 static_assert(kPollMs == 3600000ull, "Release poll must be hourly"); // hourly release polling; allocation/thread backoff below remains 30 minutes
 Version v{};
 CHECK(ParseManifest(R"({"notes":"hello\nworld","url":"https://example.com","version":"1.8.0"})",v));
 CHECK(!ParseManifest(R"({"version":"1.8.0","notes":"x","notes":"y"})",v));
 CHECK(!ParseManifest(R"({"version":"1.8.0","notes":42})",v));
 CHECK(!ParseManifest(R"({"version":"1.8.0","extra":"x"})",v));
 // The in-game check reads version.json only. A stable.json file list is an unknown key, so it is ignored:
 // no notice, no download, and no installed file changes. Bodies over 512 bytes fail the same closed way.
 CHECK(!ParseManifest(R"({"version":"1.8.1","files":[{"name":"Nioh3BossRematch_bosses.tsv"}]})",v));
 CHECK(!Available(R"({"version":"1.8.1","files":[{"name":"Nioh3Training_arenas.tsv"}]})","1.8.1",v));
 {   // refused by the gate: no request is even opened
  reset();gateOpen=false;char body[kMaxBody+1]{};size_t n=9;
  CHECK(!HttpsGet(kDefaultUrl,body,sizeof(body),&n)&&n==0&&opened==0);gateOpen=true;
 }
 {
  Endpoint e{};
  CHECK(ParseUrl(L"https://example.com:8443/check/version.json?q=1",e));
  CHECK(!wcscmp(e.host,L"example.com") && e.port==8443 && !wcscmp(e.path,L"/check/version.json?q=1"));
  CHECK(ParseUrl(L"https://example.com",e) && e.port==443 && !wcscmp(e.path,L"/"));
  CHECK(ParseUrl(kDefaultUrl,e));
  CHECK(!wcscmp(e.host,L"nioh3-mod-feedback.vercel.app") && e.port==443 && !wcscmp(e.path,L"/version.json"));
  CHECK(ParseUrl((L"https://e.co/"+std::wstring(1010,L'p')).c_str(),e) && wcslen(e.path)==1011);  // 1023 characters, the longest
  // a refused address is refused before anything is opened
  for(const wchar_t* bad:{L"",L"http://example.com/version.json",L"https://user:password@example.com/version.json",
      L"https://example.com/version.json#fragment",L"not an address"}) {
   char b[kMaxBody+1]{};size_t n=1;reset();
   CHECK(!ParseUrl(bad,e));CHECK(!HttpsGet(bad,b,sizeof(b),&n));CHECK(n==0 && calls==0 && opened==0);
  }
  CHECK(!ParseUrl((L"https://e.co/"+std::wstring(1011,L'p')).c_str(),e));CHECK(!ParseUrl(nullptr,e));
 }
 wchar_t tempDir[MAX_PATH]{},tempIni[MAX_PATH]{};
 CHECK(GetTempPathW(MAX_PATH,tempDir)>0);
 CHECK(GetTempFileNameW(tempDir,L"n3u",0,tempIni)!=0);
 CHECK(WritePrivateProfileStringW(L"Update",L"Check",L"0",tempIni));
 Configure(tempIni);g_next.store(0);g_busy.store(false);Tick("1.7.80",noGet);CHECK(threadAttempts==0);
 CHECK(WritePrivateProfileStringW(L"Update",L"Check",L"1",tempIni));
 CHECK(WritePrivateProfileStringW(L"Update",L"Url",(L"https://example.com/"+std::wstring(1100,L'x')).c_str(),tempIni));
 Configure(tempIni);CHECK(!g_enabled);
 CHECK(WritePrivateProfileStringW(L"Update",L"Url",L"https://example.com/version.json",tempIni));
 Configure(tempIni);CHECK(g_enabled && !wcscmp(g_url,L"https://example.com/version.json"));
 CHECK(DeleteFileW(tempIni));

 CHECK(Available("{\"version\":\"1.8.0\"}","1.7.80-settings37433",v));
 CHECK(Available(" { \"version\" : \"1.7.81\" }\r\n","1.7.80",v));
 CHECK(Available("{\"version\":\"2.0.0\"}","1.999999.999999",v));
 CHECK(!Available("{\"version\":\"1.7.80\"}","1.7.80-settings37433",v));
 CHECK(!Available("{\"version\":\"1.7.9\"}","1.7.80",v));
 CHECK(!Available("{\"version\":\"1.8.0\"}","broken",v));
 for(const char* s:{"", "{}","[]","<html>offline</html>","{\"version\":3}","{\"version\":\"1.8\"}","{\"version\":\"1.8.0\",\"version\":\"9.0.0\"}","{\"version\":\"01.8.0\"}","{\"version\":\"1.8.-1\"}","{\"version\":\"1.8.1000000\"}","{\"version\":\"1.8.0<script>\"}","{\"version\":\"1.8.0-beta\"}","{\"version\":\"1.8.0\"}junk"}) CHECK(!ParseManifest(s,v));
 CHECK(!ParseManifest(std::string(513,' '),v));
 char body[kMaxBody+1]{};size_t length=0;
 reset();CHECK(Fetch(body,length));CHECK(std::string(body,length)==response);CHECK(opened==closed);
 for(int failure=1;failure<=10;++failure){reset();failAt=failure;CHECK(!Fetch(body,length));CHECK(opened==closed);}
 for(DWORD code:{301u,404u,500u}){reset();statusCode=code;CHECK(!Fetch(body,length));CHECK(opened==closed);}
 reset();readFail=1;CHECK(!Fetch(body,length));CHECK(opened==closed);
 reset();response=std::string(513,'x');CHECK(!Fetch(body,length));CHECK(opened==closed);
 reset();response=std::string(512,' ');CHECK(Fetch(body,length));CHECK(length==512);CHECK(opened==closed);
 reset();deadline=true;chunk=1;CHECK(!Fetch(body,length));CHECK(opened==closed);
 char notice[128]{};
 Publish("{\"version\":\"1.8.0\"}","1.7.80");CHECK(CopyNotice(notice,sizeof(notice)));CHECK(std::string(notice)=="Update 1.8.0 available: Mod Menu > Report > Update + Page");
 Publish("<html>error</html>","1.7.80");CHECK(CopyNotice(notice,sizeof(notice))); // silent failure retains last validated result
 Publish("{\"version\":\"1.7.80\"}","1.7.80");CHECK(!CopyNotice(notice,sizeof(notice)));
 CHECK(!CopyNotice(nullptr,0));
 Publish("{\"version\":\"999999.999999.999999\"}","1.7.83");
 CHECK(CopyNotice(notice,sizeof(notice)));
 CHECK(std::string(notice)=="Update 999999.999999.999999 available: Mod Menu > Report > Update + Page");
 // #330: the game-version note: shown only when no mod update is pending, never on the known build
 CHECK(std::string(GameBuildNotice(0x6B223E95ul,0x6B223E95ul,true))=="");
 CHECK(std::string(GameBuildNotice(0x6B1FC343ul,0x6B223E95ul,false))=="Nioh 3 is out of date (3.00.01): fixes run where this version supports them");
 CHECK(std::string(GameBuildNotice(0x6A000000ul,0x6B223E95ul,false))=="Nioh 3 is out of date: update it in Steam to turn on all fixes");
 CHECK(std::string(GameBuildNotice(0x6B200000ul,0x6B223E95ul,false))=="Nioh 3 is out of date: fixes run where this version supports them");  // #anybuild: a DLC2 build between 3.00.01 and 3.00.02
 CHECK(std::string(GameBuildNotice(0x6C000000ul,0x6B223E95ul,false))=="Nioh 3 is newer than this mod: fixes run where this version supports them");
 CHECK(std::string(GameBuildNotice(0x6B223E95ul,0x6B223E95ul,false))=="");  // same stamp, other size: a repack, no version claim
 CHECK(GameBuildNoticeMissing(0x6B1FC343ul,0x6B223E95ul,false,"")=="Nioh 3 is out of date (3.00.01): all fixes run, but update it in Steam when you can");
 CHECK(GameBuildNoticeMissing(0x6B1FC343ul,0x6B223E95ul,false,"frame rate")=="Nioh 3 is out of date (3.00.01): update it in Steam to turn on all frame rate fixes");
 CHECK(GameBuildNoticeMissing(0x6C000000ul,0x6B223E95ul,false,"loading and other")=="Nioh 3 is newer than this mod: some loading and other fixes wait for a mod update");
 CHECK(GameBuildNoticeMissing(0x6A000000ul,0x6B223E95ul,false,"all")=="Nioh 3 is out of date: update it in Steam to turn on all fixes");
 // the lines of a real 2.02 start: no patch code and no game address reaches the player
 const std::string pre=PSKIP_PREFIX "EngineFix ";
 CHECK(MissingKinds("pid=1\r\n")=="");
 CHECK(MissingKinds("pid=1\r\n"+pre+"game address +403D7 (rvas.json) (no ini key)\r\n" PSKIP_PREFIX "... more" PSKIP_ADDR_TAG "lines (see the mod log)\r\n")=="all");
 CHECK(MissingKinds("pid=1\r\n"+pre+"VRR (site P3c) ([Patches] VRR)\r\n")=="frame rate");
 CHECK(MissingKinds("pid=1\r\n"+pre+"RS (site RS1) (no ini key)\r\n"+pre+"VRR (site P9) ([Patches] VRR)\r\n")=="frame rate and crash");
 const std::string kinds=MissingKinds("pid=1\r\n"+pre+"PTS (unknown game build) ([Patches] PTS)\r\n"+pre+"game address +403D7 (rvas.json) (no ini key)\r\n"+pre+"game address +D8400 (rvas.json) (no ini key)\r\n"+
  pre+"VRR (site P3c) ([Patches] VRR)\r\n"+pre+"WK (site WK) ([Patches] WK)\r\n"+pre+"OPF (site OPF4b) (no ini key)\r\n"+pre+"IK (deps RVA 1A0B60) ([Patches] IK)\r\n"+pre+"RS (site RS1) (no ini key)\r\n"+PSKIP_PREFIX "... more (see the mod log)\r\n");
 CHECK(kinds=="frame rate, loading, streaming, crash, menu and other");
 CHECK(GameBuildNoticeMissing(0x6B1FC343ul,0x6B223E95ul,false,kinds.c_str()).size()<128);
 CHECK(GameBuildNoticeMissing(0x6C000000ul,0x6B223E95ul,false,"")=="");
 CHECK(GameBuildNoticeMissing(0x6B223E95ul,0x6B223E95ul,true,"X")=="");
 CHECK(GameBuildNoticeMissing(0x6B1FC343ul,0x6B223E95ul,false,nullptr)=="Nioh 3 is out of date (3.00.01): fixes run where this version supports them");
 SetGameNote(GameBuildNotice(0x6B1FC343ul,0x6B223E95ul,false));CHECK(CopyNotice(notice,sizeof(notice)));CHECK(std::string(notice).rfind("Update 999999",0)==0);
 Publish("{\"version\":\"1.7.83\"}","1.7.83");CHECK(CopyNotice(notice,sizeof(notice)));CHECK(std::string(notice).rfind("Nioh 3 is out of date (3.00.01)",0)==0);
 SetGameNote(GameBuildNotice(0x6B223E95ul,0x6B223E95ul,true));CHECK(!CopyNotice(notice,sizeof(notice)));
 Publish("{\"version\":\"999999.999999.999999\"}","1.7.83");
 reset();g_next.store(500);g_busy.store(false);Tick("1.7.80",noGet);CHECK(threadAttempts==0);
 g_next.store(0);g_busy.store(true);Tick("1.7.80",noGet);CHECK(threadAttempts==0);
 g_busy.store(false);Tick("1.7.80",noGet);CHECK(threadAttempts==1);CHECK(!g_busy.load());CHECK(g_next.load()==clockMs+30ull*60*1000);
 Tick("1.7.80",noGet);CHECK(threadAttempts==1);

 wcscpy_s(g_url,L"https://untrusted.example/manifest.json");  // never a browser target
 HMODULE testModule=reinterpret_cast<HMODULE>(123);
 // The game's environment carries Steam's game id; the page and the folder must open without it.
 CHECK(SetEnvironmentVariableW(L"SteamAppId",L"3681010"));CHECK(SetEnvironmentVariableW(L"SteamGameId",L"3681010"));
 CHECK(SetEnvironmentVariableW(L"SteamOverlayGameId",L"3681010"));
 processCalls.clear();LaunchFixedPage(testModule);
 CHECK(processCalls.size()==2);CHECK(seenModule==testModule);
 CHECK(processCalls[0].target==L"C:\\Windows\\explorer.exe");
 CHECK(processCalls[0].args==Ex(L"\"https://nioh3-mod-feedback.vercel.app\""));
 CHECK(processCalls[1].target==L"C:\\Windows\\explorer.exe");
 CHECK(processCalls[1].args==Ex(L"/select,\"C:\\Steam Games\\Nioh3\\Nioh3Updater.exe\""));
 CHECK(checkedPath==L"C:\\Steam Games\\Nioh3\\Nioh3Updater.exe");
 CHECK(cleanEnvLaunches==2);CHECK(steamEnvLeaks==0);CHECK(processCloses==4);
 processCalls.clear();updaterAttributes=INVALID_FILE_ATTRIBUTES;LaunchFixedPage(testModule);
 CHECK(processCalls.size()==2);CHECK(processCalls[1].args==Ex(L"\"C:\\Steam Games\\Nioh3\\.\""));
 processCalls.clear();updaterAttributes=FILE_ATTRIBUTE_DIRECTORY;LaunchFixedPage(testModule);
 CHECK(processCalls[1].args==Ex(L"\"C:\\Steam Games\\Nioh3\\.\""));
 processCalls.clear();pathTruncated=true;LaunchFixedPage(testModule);CHECK(processCalls.size()==1);
 pathTruncated=false;pathFailure=true;processCalls.clear();LaunchFixedPage(testModule);CHECK(processCalls.size()==1);
 pathFailure=false;modulePath=L"no-directory.asi";processCalls.clear();LaunchFixedPage(testModule);CHECK(processCalls.size()==1);
 CHECK(steamEnvLeaks==0);
 wineMode=true;modulePath=L"C:\\Steam Games\\Nioh3\\Nioh3EngineFix.asi";
 processCalls.clear();const int wineCloses=processCloses;LaunchFixedPage(testModule);
 CHECK(processCalls.empty());CHECK(processCloses==wineCloses);CHECK(popupCount==0);
 char folderNotice[2048]{}; CHECK(!CopyFolderNotice(folderNotice,sizeof(folderNotice),false));
 clockMs+=60000; CHECK(CopyFolderNotice(folderNotice,sizeof(folderNotice),true));
 CHECK(std::string(folderNotice)=="Update website: https://nioh3-mod-feedback.vercel.app | Game folder: /home/player/Steam Games/Nioh3/");
 clockMs+=20000; CHECK(!CopyFolderNotice(folderNotice,sizeof(folderNotice),true));
 CHECK(CopyNotice(folderNotice,sizeof(folderNotice)));
 CHECK(std::string(folderNotice).find("Update ")==0);
 conversionFails=true;processCalls.clear();LaunchFixedPage(testModule);CHECK(processCalls.empty());
 conversionFails=false;processFails=true;processCalls.clear();int closes=processCloses;
 LaunchFixedPage(testModule);CHECK(processCalls.empty());CHECK(processCloses==closes);
 processFails=false;unixFolder="relative/path";processCalls.clear();LaunchFixedPage(testModule);CHECK(processCalls.empty());
 missingUnixExport=true;processCalls.clear();LaunchFixedPage(testModule);CHECK(processCalls.empty());
 missingUnixExport=false;unixFolder="/bad/\xC3\x28";processCalls.clear();LaunchFixedPage(testModule);CHECK(processCalls.empty());
 CHECK(popupCount==0);
 wineMode=false;
 reset();g_openAfter.store(0);int before=threadAttempts;
 OpenPage();CHECK(threadAttempts==before+1);OpenPage();CHECK(threadAttempts==before+1);
 clockMs+=2000;OpenPage();CHECK(threadAttempts==before+2);

 // LaunchModForge default-ON + toggle-OFF + clean Steam env + path validation tests
 CHECK(IsTrustedForgeExePath(L"C:\\Games\\Nioh3\\Nioh3ModForge.exe"));
 CHECK(!IsTrustedForgeExePath(L"Nioh3ModForge.exe"));
 CHECK(!IsTrustedForgeExePath(L"C:\\Games\\..\\Nioh3ModForge.exe"));
 CHECK(!IsTrustedForgeExePath(L"C:\\Games\\cmd.exe"));
 wchar_t forgeIni[MAX_PATH]{};
 CHECK(GetTempFileNameW(tempDir,L"n3f",0,forgeIni)!=0);
 Configure(forgeIni);
 CHECK(g_launchModForge); // default ON when LaunchModForge key is absent
 CHECK(WritePrivateProfileStringW(L"Update",L"LaunchModForge",L"0",forgeIni));
 Configure(forgeIni);
 CHECK(!g_launchModForge);
 g_forgeLaunched.store(false);
 before=threadAttempts;
 LaunchModForgeOnce();
 CHECK(threadAttempts==before); // disabled -> never spawns thread
 CHECK(WritePrivateProfileStringW(L"Update",L"LaunchModForge",L"1",forgeIni));
 Configure(forgeIni);
 CHECK(g_launchModForge);
 g_forgeLaunched.store(false);
 LaunchModForgeOnce();
 CHECK(threadAttempts==before+1);
 LaunchModForgeOnce();
 CHECK(threadAttempts==before+1); // strictly once per game boot
 CHECK(DeleteFileW(forgeIni));

 // Direct LaunchModForgeSync test: verifies clean Steam env, arguments, and NIOH3_FORGE_CHECKED guard
 SetEnvironmentVariableW(L"NIOH3_FORGE_CHECKED",nullptr);
 SetEnvironmentVariableW(L"SteamAppId",L"3681010");
 SetEnvironmentVariableW(L"SteamGameId",L"3681010");
 SetEnvironmentVariableW(L"SteamOverlayGameId",L"3681010");
 modulePath=L"C:\\Steam Games\\Nioh3\\Nioh3EngineFix.asi";
 updaterAttributes=FILE_ATTRIBUTE_NORMAL;
 processCalls.clear();
 steamEnvLeaks=0;
 CHECK(LaunchModForgeSync(testModule));
 CHECK(processCalls.size()==1);
 CHECK(processCalls[0].target==L"C:\\Steam Games\\Nioh3\\Nioh3ModForge.exe");
 CHECK(processCalls[0].args==L"\"C:\\Steam Games\\Nioh3\\Nioh3ModForge.exe\" --check-update-prompt --root \"C:\\Steam Games\\Nioh3\"");
 CHECK(steamEnvLeaks==0);
 SetEnvironmentVariableW(L"NIOH3_FORGE_CHECKED",L"1");
 processCalls.clear();
 CHECK(!LaunchModForgeSync(testModule));
 CHECK(processCalls.empty());
 SetEnvironmentVariableW(L"NIOH3_FORGE_CHECKED",nullptr);
 wineMode=true;
 processCalls.clear();
 CHECK(!LaunchModForgeSync(testModule));
 CHECK(processCalls.empty());
 wineMode=false;

 std::printf("PASS %d update-check assertions; no network, game or installed files accessed\n",checks);
}


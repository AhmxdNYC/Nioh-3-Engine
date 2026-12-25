#include "../savefiles.cpp"
// The menu gate is what this harness checks. These stand-ins satisfy the link
// without running savelib's real save I/O. A refused start returns no thread.
namespace savelib {
const char* tLast = "";
bool tPlain = false, tLocked = false;
const char* LastResult() { return tLast; }
bool LastIsPlain() { return tPlain; }
bool StillLocked() { return tLocked; }
void* StartBootstrap(const std::wstring&, const std::wstring&) { return nullptr; }
void* StartLiveImport(const std::wstring&, const std::wstring&, const std::string&, const std::wstring&, bool, GateFn) { return nullptr; }
void* StartBackup(const std::wstring&, const std::wstring&, const std::string&, const std::wstring&, GateFn) { return nullptr; }
void RequestCancel() {}
void SetLog(LogFn) {}
}
#include <cstdlib>
#include <cstdarg>
#include <initializer_list>
int checks=0,logs=0;
char lastLog[2048]{};
std::string logAll;  // every line since the last clear (#anybuild gate checks)
uintptr_t* mutateState=nullptr;
void Capture(const char* fmt,...){++logs;va_list ap;va_start(ap,fmt);vsnprintf(lastLog,sizeof lastLog,fmt,ap);va_end(ap);logAll+=lastLog;logAll+='\n';
 if(mutateState&&strstr(lastLog,"action=switch-request")){*mutateState=10;mutateState=nullptr;}}
#define CHECK(x) do{++checks;if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(){
 using namespace savefiles;
 // Configure defaults are enabled; explicit user opt-out must still win.
 // Configure fills blank paths from LOCALAPPDATA: point it at a made-up temp folder first, so no real save path is ever built.
 {wchar_t t[MAX_PATH]{};CHECK(GetTempPathW(MAX_PATH,t));CHECK(SetEnvironmentVariableW(L"LOCALAPPDATA",(std::wstring(t)+L"n3saves-none").c_str()));}
 wchar_t configDir[MAX_PATH]{},configPath[MAX_PATH]{};
 CHECK(GetTempPathW(MAX_PATH,configDir));CHECK(GetTempFileNameW(configDir,L"n3d",0,configPath));
 Configure(nullptr,false,configPath,nullptr);CHECK(enabled);CHECK(liveEnabled);CHECK(realRoot);
 CHECK(saveRoot.find(L"n3saves-none\\")!=std::wstring::npos&&sandbox.find(L"n3saves-none\\")!=std::wstring::npos);CHECK(!saveRoot.empty());CHECK(!sandbox.empty());CHECK(!helper.empty());CHECK(!liveHelper.empty());
 CHECK(WritePrivateProfileStringW(L"SaveFiles",L"Enabled",L"0",configPath));
 CHECK(WritePrivateProfileStringW(L"SaveFiles",L"LiveTitle",L"0",configPath));
 Configure(nullptr,false,configPath,nullptr);CHECK(!enabled);CHECK(!liveEnabled);
 CHECK(DeleteFileW(configPath));
 base=(uint8_t*)VirtualAlloc(nullptr,0x4800000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);CHECK(base);
 uintptr_t manager[8]{},mode[12]{},stack[1]{},messages[25]{};unsigned char gm[0x600]{};
 *(uintptr_t*)(base+0x4709B50)=(uintptr_t)manager;
 *(uintptr_t*)(base+0x45BBF80)=(uintptr_t)messages;
 *(uintptr_t*)(base+0x4759910)=(uintptr_t)gm;
 manager[0]=(uintptr_t)stack;manager[1]=(uintptr_t)(stack+1);stack[0]=(uintptr_t)mode;
 mode[1]=(uintptr_t)base+0x44C91D0;mode[2]=3;mode[6]=100;mode[7]=200;mode[8]=300;mode[11]=1;
 known=true;enabled=true;logfn=&Capture;
 CHECK(ValidSlotName("Yoritomo Practice"));CHECK(ValidSlotName("New Game"));
 for(const char* name:{"../escape","A/B","CON","com1","bad "," bad","","A\"B"})CHECK(!ValidSlotName(name));
 auto arm=[&](){const auto now=GetTickCount64();gate={};gate.tracking=true;gate.since=now-1000;gate.last=now;gate.manager=(uintptr_t)manager;gate.top=(uintptr_t)mode;polled=now;allowed=true;};
 // Exercise real Win32 directory enumeration against disposable metadata only.
 wchar_t temp[MAX_PATH]{};CHECK(GetTempPathW(MAX_PATH,temp));
 sandbox=std::wstring(temp)+L"nioh3-slot-catalog-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
 CHECK(CreateDirectoryW(sandbox.c_str(),nullptr));CHECK(CreateDirectoryW((sandbox+L"\\slots").c_str(),nullptr));
 auto addSlot=[&](const wchar_t* name){
  const auto path=sandbox+L"\\slots\\"+name;if(!CreateDirectoryW(path.c_str(),nullptr))return false;
  HANDLE f=CreateFileW((path+L"\\manifest.json").c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(f==INVALID_HANDLE_VALUE)return false;CloseHandle(f);return true;
 };
 CHECK(addSlot(L"Yoritomo Practice"));CHECK(addSlot(L"New Game"));CHECK(addSlot(L"slot1"));
 CHECK(CreateDirectoryW((sandbox+L"\\slots\\Incomplete").c_str(),nullptr));
 arm();RefreshSlots();CHECK(SlotCount()==3);CHECK(!strcmp(SlotName(0),"New Game"));CHECK(!strcmp(SlotName(1),"Yoritomo Practice"));
 CHECK(!strcmp(SlotName(2),"slot1"));CHECK(!*SlotName(-1)&&!*SlotName(3));
 for(int i=3;i<=64;++i)CHECK(addSlot((L"extra"+std::to_wstring(i)).c_str()));
 arm();RefreshSlots();CHECK(SlotCount()==0);CHECK(strstr(Note(),"more than 64"));sandbox.clear();
 CHECK(Ready(Read()));arm();CHECK(Allowed());CHECK(ActionAllowed("test-main"));CHECK(strstr(lastLog,"allow=1"));
 CHECK(!Queue(0,false));CHECK(!Queue(9,false));CHECK(!Queue(1,false)); // no helper config
 native=false;  // the Python helper path ([SaveFiles] Native = 0)
 sandbox=L"D:\\fake-sandbox";helper=L"D:\\fake-helper.pyz";python=L"D:\\fake-python.exe";
 arm();mutateState=&mode[2];CHECK(!Queue(1,false));CHECK(strstr(lastLog,"switch-dispatch")&&strstr(lastLog,"allow=0"));
 CHECK(!child);mode[2]=3;sandbox.clear();helper.clear();python.clear();
 native=true;  // native: a switch is a live import; refused without SaveRoot/CopySandbox, nothing dispatched
 saveRoot.clear();arm();CHECK(!Queue(1,false));CHECK(!child);CHECK(strstr(Note(),"Unavailable"));
 arm();CHECK(!QueueNewBackup());CHECK(!child);
 enabled=false;arm();CHECK(!ActionAllowed("disabled"));enabled=true;
 auto deny=[&](){arm();return !ActionAllowed("deny")&&strstr(lastLog,"allow=0");};
 // Live-reset PRESS ANY BUTTON (self-pointer and all-zero phases) is an idle title for save actions...
 mode[6]=mode[7]=mode[8]=(uintptr_t)mode+0x30;mode[11]=0;arm();CHECK(ActionAllowed("press-any"));CHECK(strstr(lastLog,"allow=1"));
 mode[6]=mode[7]=mode[8]=0;arm();CHECK(ActionAllowed("press-any-zero"));
 // ...but loading, other states, queued modes and system messages there still deny.
 mode[6]=mode[7]=mode[8]=(uintptr_t)mode+0x30;
 gm[0x592]=1;CHECK(deny());gm[0x592]=0;  // DLC2 loading byte G+592h (titlegate_core.h)
 for(uint32_t state:{0u,2u,9u,10u}){mode[2]=state;CHECK(deny());}mode[2]=3;
 messages[24]=1;CHECK(deny());messages[24]=0;
 manager[3]=0x100;manager[4]=0x108;CHECK(deny());manager[3]=manager[4]=0;
 mode[1]=(uintptr_t)base+0x44C91E0;CHECK(deny());mode[1]=(uintptr_t)base+0x44C91D0;
 arm();gate.since=GetTickCount64();CHECK(!ActionAllowed("press-any-not-stable"));
 mode[6]=100;mode[7]=200;mode[8]=300;mode[11]=1;
 for(uint32_t state:{0u,1u,2u,6u,9u,10u,18u,99u}){mode[2]=state;CHECK(deny());}
 mode[2]=3;messages[24]=1;CHECK(deny());messages[24]=0;
 *(uintptr_t*)(base+0x45BBF80)=1;CHECK(deny());*(uintptr_t*)(base+0x45BBF80)=(uintptr_t)messages;
 manager[3]=0x100;manager[4]=0x108;CHECK(deny());manager[4]=0x100;arm();CHECK(Allowed());
 gm[0x592]=1;CHECK(deny());gm[0x592]=0;  // DLC2 loading byte G+592h (titlegate_core.h)
 known=false;CHECK(deny());known=true;
 mode[1]=(uintptr_t)base+0x44C91E0;CHECK(deny());mode[1]=(uintptr_t)base+0x44C91D0;
 arm();polled-=600;CHECK(!ActionAllowed("stale"));
 arm();gate.top++;CHECK(!ActionAllowed("new-object"));
 arm();gate.since=GetTickCount64();CHECK(!ActionAllowed("not-stable"));
 uintptr_t invalid=123;CHECK(!Rd((uintptr_t)1,invalid)&&invalid==0);
 void* unreadable=VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_NOACCESS);CHECK(unreadable);
 stack[0]=(uintptr_t)unreadable;CHECK(deny());stack[0]=(uintptr_t)mode;
 VirtualFree(unreadable,0,MEM_RELEASE);
 arm();CHECK(ActionAllowed("good-again"));CHECK(logs>=20);
 // What the page says when a backup has ended: a sentence of savelib is shown alone, and a lock that stayed is told.
 auto ended=[&](DWORD code,const char* last,bool plain,bool locked){
  savelib::tLast=last;savelib::tPlain=plain;savelib::tLocked=locked;
  child=CreateThread(nullptr,0,[](LPVOID c)->DWORD{return (DWORD)(uintptr_t)c;},(LPVOID)(uintptr_t)code,0,nullptr);
  WaitForSingleObject(child,INFINITE);liveChild=requestCancelled=false;polled=0;Poll();return std::string(Note());};
 CHECK(ended(1,"Not made. Your saves are unchanged.",true,false)=="Not made. Your saves are unchanged.");CHECK(!child);
 CHECK(ended(1,"Slot exists",false,false)=="Refused; nothing overwritten: Slot exists");
 {const std::string n=ended(0,"{}",false,true);CHECK(n.find("Backup saved.")==0&&n.find("restart the game to free it")!=std::string::npos&&n.size()<=110);}
 CHECK(ended(0,"{}",false,false).find("locked")==std::string::npos);
 // An action fault resets accumulated stability even if the next read recovers.
 stack[0]=1;CHECK(!ActionAllowed("fault"));stack[0]=(uintptr_t)mode;CHECK(!ActionAllowed("recovered-too-soon"));
 manager[1]=manager[0];CHECK(!Read().readable);manager[1]=manager[0]+5000;CHECK(!Read().readable);
 // #anybuild: Configure's title-gate address gate (gamerva::SitesOk) + the top-mode predicate byte check
 {static const unsigned char top[]={0x48,0x8b,0x15,0x11,0x22,0x33,0x44,0x33,0xc0,0x48,0x85,0xd2,0x74,0x1c,0x4c,0x8b,0x42,0x08,0x4c,0x39,0x02,0x74,0x13,0x49,0x8b,0x50,0xf8,0x48,0x85,0xd2,0x74,0x0a,0x48,0x8b,0x01,0x48,0x39,0x42,0x08,0x0f,0x94,0xc0,0xc3};
  wchar_t skipPath[MAX_PATH]{};CHECK(GetTempFileNameW(configDir,L"n3s",0,skipPath));PSkip_SetPathForTest(skipPath);
  wchar_t noIni[MAX_PATH]{};swprintf_s(noIni,L"%sn3-no-such-%lu.ini",configDir,GetCurrentProcessId());
  uint8_t* const b=base;memcpy(b+0x85960,top,sizeof top);
  auto saw=[&](const char* t){return logAll.find(t)!=std::string::npos;};
  logAll.clear();Configure(b,true,noIni,&Capture);CHECK(known);CHECK(!saw("not started"));             // known build: on
  logAll.clear();Configure(b,false,noIni,&Capture);CHECK(!known);CHECK(saw("title gate not started on this game build - game exe older than 3.00.01"));
  gamerva::g_isDlc2=true;  // another DLC2 build (3.00.01), every address found: on
  logAll.clear();Configure(b,false,noIni,&Capture);CHECK(known);CHECK(saw("other game build - title gate addresses found by pattern"));
  CHECK(saw("known top-mode bytes=1"));
  gamerva::g_sitesMissing=[](const char* f,uint32_t* first)->int{if(!strcmp(f,"titlegate_core.h")){*first=0x4709B50;return 1;}return 0;};
  logAll.clear();Configure(b,false,noIni,&Capture);CHECK(!known);CHECK(saw("1 game address(es) not found by byte pattern on this build (first: v2.02 RVA 4709B50)"));
  CHECK(saw("known top-mode bytes=0"));
  gamerva::g_sitesMissing=nullptr;
  b[0x85960+8]^=0xFF;logAll.clear();Configure(b,false,noIni,&Capture);CHECK(!known);CHECK(saw("known top-mode bytes=0"));b[0x85960+8]^=0xFF;  // bytes differ
  gamerva::g_isDlc2=false;DeleteFileW(skipPath);}
 VirtualFree(base,0,MEM_RELEASE);base=nullptr;
 printf("ALL PASSED: %d save-action checks, %d action recheck logs\n",checks,logs);return 0;
}

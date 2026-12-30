"""Run the actual last-hit tick, settings API and tuning menu with bounded fake collision memory."""
from pathlib import Path
import sys as _sys; _sys.path.insert(0, str(Path(__file__).resolve().parent)); from sc_src import forms_src
import subprocess
root=Path(__file__).resolve().parent.parent
src=forms_src('utf-8')
# Nothing about a core is learned: no old section is read, no per-core value is written, no smoke is kept for a later use.
for old in ('SealHitsA5','SealHits5','SealHitsFull','SealHelperLast5','SealHelperLastA5','SealHelperSpawns','CoreIniSet','CoreIniGet','L"SealDur"','L"SealLastHit"','L"SealLastHitA','g_coreTpl','g_slotTpl','SdhDurTable'):
    assert old not in src+(root/'seal_data_hits.h').read_text(encoding='utf-8'),old
assert not __import__('re').search(r'(?m)^\[Seal',(root/'Nioh3SoulCores.ini').read_text(encoding='utf-8-sig'))
motion=src[src.index('void SealIdleEndTick()'):src.index('// SealEndOnHit=1 (pc #57014')]
tick=src[src.index('bool SealTimingIdentityMatches('):src.index('struct SlSnap')]
tune=src[src.index('double SoulTune('):src.index('// human #61869: Player settings')]
load=src[src.index('    const int lastHitMs = IniInt'):src.index('    g_plFadeMs = IniInt')]
pre=r'''
#include <windows.h>
#include "common/engine_paths.h"
#include "shared/soul_core_api.h"  // TASK #136197
#include <atomic>
#include <algorithm>
#include <vector>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <string>
#include <map>
#include <set>
#include <cassert>
#include "soulcores/seal_data_hits.h"
#include "shared/hit_owner.h"  // TASK #142938
std::map<std::wstring,std::wstring> ini;
BOOL FakeWrite(const wchar_t*,const wchar_t* key,const wchar_t* value,const wchar_t*){ini[key]=value;return TRUE;}
#define WritePrivateProfileStringW FakeWrite
int IniInt(const wchar_t*,const wchar_t* key,int d){auto i=ini.find(key);return i==ini.end()?d:std::stoi(i->second);}
const wchar_t* IniPath(){return L"memory-only";}
#include <cstdarg>
bool logOn=false;std::vector<std::string> logLines;  // TASK #147060: the live-end open-object diagnostic is checked by its log line
void Log(const char* f,...){if(!logOn)return;char b[1200];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);logLines.push_back(b);}
int LogHas(const char* a,const char* b=nullptr){int k=0;for(const auto& l:logLines)if(strstr(l.c_str(),a)&&(!b||strstr(l.c_str(),b)))++k;return k;}
namespace bosslog {
int SealBodyOpacityMenu(int){return 80;}  // #177762 stub (release soul core page row)
struct {uint64_t owner=0,seal=0;double started=0;} g_fh4;
struct {double t=-100;} g_pressSnap;
std::atomic<uint32_t> g_pickCore{0};std::atomic<bool> g_equippedReady{false};  // GH #127: PressPrimarySeal reads it
// TASK #135148/#135613: seal data count stub (dataHits: >0 certain, 0 not certain, <0 unread) and the end-% rule; both off = the old rule
std::atomic<int> g_sealHitsData{0},g_sealEndFrame{1},g_exitAfterShotMs{-1},g_formSteerMove{5},g_formSteerSpeed{1300},g_fastSpeed{0},g_exitZero{1},g_fastPoseMs{200},g_formShrink{1},g_formHugePct{15},g_formShrinkPct{30},g_formScaleAtk{1},g_formAtkPct{60};std::atomic<float> g_formSizeTrigger{2.5f};int dataHits=-1;
std::atomic<float> g_fastStartMul{6.f},g_fastEndMul{6.f},g_fastPlayerMul{2.f};std::atomic<int> g_fastSpawnCm{0};std::atomic<int> g_fastSpawnSide{0};std::atomic<int> g_fastEarlyF{0};  // human #143831  // human #143782  // human #143572  // TASK #137323
SdhResult g_sdhLastRead;bool g_sdhLastReadOk=false;  // TASK #135803: settle off unless a case sets it
std::atomic<int> g_sealLiveEnd{0};SdhLiveTab g_sdhLive;SdhQueue fakeQ;extern std::map<uint64_t,SdhQueue> queues;void SealQueueRead(uint64_t a,SdhQueue& q){q=queues.count(a)?queues[a]:fakeQ;}bool g_sdhDumpAll=false;float SealHitFrame(uint64_t,float f){return f;}  // TASK #146322: these replays test the count rules (SealLiveEnd=0); seal_live_done_test covers the live rule
std::map<uint64_t,SdhLiveTab> tabs;std::map<uint64_t,SdhQueue> queues;int helperHits=0;  // per actor: its action table, its live state, a helper's own count
int SealDataHits(uint64_t a,uint32_t,char* d,size_t n){snprintf(d,n,"stub");if(tabs.count(a)){g_sdhLive=tabs[a];g_sdhLastReadOk=true;}return a==456?dataHits:helperHits;}

std::atomic<int> g_sehMode{0},g_ghostOn{1},g_coverOn{1},g_formSid{0},g_sieMode{2},g_exitAtLastHitMs{0},g_exitOnHelperMs{-1},g_lastHitGraceMs{50},g_exitLeadMs{600},g_sehAtk{1},g_sealEndMinMs{700},g_formMaxSec{20},g_exitSmokeAtMs{1450},g_sxfOn{0},g_ghostHideMs{0},g_revealMs{100},g_fhDelayMs{400};
std::atomic<int> g_frz[2];std::atomic<int> g_fxrRepeatMs{0};
std::atomic<bool> g_fhFaceReq{false},g_ftHooked{true};
std::atomic<uint64_t> g_tailSeal{0},g_ghostSeal{0},g_ghostFadeSeal{0},g_ghostReq{0};
std::atomic<double> g_tailT0{0},g_ghostT{0},g_ghostHideAt{0},g_ghostReqAt{0},g_fxrT0{0},g_afterHitFormT{-1},g_afterHitT0{0},g_afterHitSess{-1};std::atomic<float> g_afterHitMul{3.f};std::atomic<uint64_t> g_afterHitSeal{0};
std::atomic<double> g_formPressT{0};
std::atomic<float> g_tailMul{4},g_sealMul{1.4f},g_tailRampMs{100},g_fxrFwd{0},g_fxrSide{0};
float SealMulNow(){return g_sealMul.load();}
std::atomic<float> g_ftMul{0};std::atomic<int> g_rtMaxMs{1200};  // #129115: FastThrow / RunThrow rows (human #128855)
bool g_sieNativeEnd=true;
uint64_t g_sieFireSeal=0,g_sdHeld=0,g_base=0,g_sehKid[8]={};double g_sehKidT[8]={};
const char* g_sieWhy="idle",*g_fh4EndWhy="test-end";
int g_ghostFadeMs=0,g_sxfN=0,g_sxfOwner=0,g_sxfBone=0,g_sxfMs=0;
float g_ghostFade0=0;double clockNow=10;int smokes=0,despawns=0,hidden=0,releases=0;
bool g_nativeExitPending=false;
bool censusMode=false,censusBodies=false;std::map<uint64_t,uint64_t> census;
bool persistent=false,extraAttack=false;uint64_t extraOwner=456;
bool attack=false,poolReadable=true,bodyOnly=false,manualAction=false;
uint32_t action=0x4E57,coreId=0x5129B;
struct SieSample {uint32_t act=0xFFFFFFFF;uint16_t mot=0,fact=0;float f=0,e=0,rate=0;uint8_t loop=0;bool moOk=false;};
std::atomic<int> g_sieLog{0},g_sieMinMs{300},g_sieLoop{1},g_sieHold{1},g_sieHoldMs{100};
struct {uint64_t actorGlobal=1;} g_fhEnd;
float actionFrame=0;void SieRead(uint64_t,SieSample& s){s.act=action;s.f=actionFrame;}
double Now(){return clockNow;} uint64_t Grva(uint64_t r){return r;}uint64_t GameAt(uint64_t a){return a;}uint64_t FkPlayer(){return 123;}
void SmokeFreezeTick(){}void SealExitReplayTick(){}void FxMuteTick(){}
bool SealExitCore(uint32_t){return true;}int extraSmokes=0;int SealExitReplayQueue(uint64_t,uint64_t,bool append=false){if(append)++extraSmokes;else ++smokes;return 1;}
int tailPresent=1;uint64_t ActorTableGlobal(){return 1;}int FormHideSealPresent(uint64_t,uint64_t){return tailPresent;}int ObjRegPresent(uint64_t,uint64_t){return tailPresent;}
void SealExitReplayBegin(double){}void SealExitReplayBound(double){}void FormSmokeBind(uint32_t,double){}
void ScUseBind(uint32_t,int,bool,int){}void ScUseWant(int,bool){}void ScUseBurst(int,char,double){}void ScUseAfterHit(double){}void ScUseEnd(const char*,double){}  // TASK #146237 log-only hooks
int SealQueueDespawn(uint64_t){++despawns;return 1;}void SealDeferRelease(const char*){++releases;}
int SealExitFxSpawn(uint64_t){return 0;}void GhostHideSeal(uint64_t){++hidden;}
std::vector<uint64_t> ghostActors;
std::atomic<bool> g_ghostKeepSpeed{false};bool ghostKept=false;void PressGhostBegin(const std::vector<uint64_t>& a,bool){ghostActors=a;ghostKept=g_ghostKeepSpeed.load();}
bool rowMode=false;int rowPower=0,rowHits=0;  // TASK #147060: hit record 0x30000 -> row 0x31000 (power, cap 1), hits done at H+0xE4
template<class T>bool Rd(uint64_t a,T& v){
 if(rowMode){if(a==0x30000){v=(T)0x31000;return true;}if(a==0x300E4){v=(T)rowHits;return true;}
  if(a>=0x31000&&a<0x31100){v=(T)(a==0x31010?rowPower:a==0x31021?1:a==0x31008?20:a==0x3100A?40:0);return true;}}
 if(censusMode) for(const auto& c:census){
  if(a==c.first+8){v=(T)c.second;return true;}
  if(a==c.first+0xB0){v=(T)(censusBodies&&c.first<=0x21000?0:0x30000);return true;}
  if(a==c.first+0x1E8){v=(T)0xFFFFFFFF;return true;}
 }
 if(a==0x45C6F38){v=(T)0x10000;return poolReadable;}
 if(a==456){v=(T)(coreId<<4);return true;}
 if(a==0x21008){v=(T)extraOwner;return true;}
 if(a==0x50000||a==0x51000){v=(T)0x4;return true;}  // TASK #142938: type-4 projectile objects
 if(a==0x50260){v=(T)456;return true;} if(a==0x51260){v=(T)0x7770;return true;} if(a==0x7770){v=(T)0x10;return true;}
 if(a==0x210B0){v=(T)0x30000;return true;}
 if(a==0x211E8){v=(T)0xFFFFFFFF;return true;}
 if(a==0x20008){v=(T)456;return true;}
 if(a==0x200B0){v=(T)(bodyOnly?0:0x30000);return true;}
 if(a==0x201E8){v=(T)0xFFFFFFFF;return true;}
 return false;
}
bool Copy(void* dst,uint64_t a,size_t n){if(a!=0x10020||!poolReadable)return false;memset(dst,0,n);if(censusMode){int i=0;for(const auto& c:census)((uint64_t*)dst)[i++]=c.first;return true;}if(attack||persistent)((uint64_t*)dst)[0]=0x20000;if(extraAttack)((uint64_t*)dst)[1]=0x21000;return true;}
'''
pre += 'std::atomic<double> g_pickT{0};bool AliveAtPress(uint64_t){return false;}void PressGhostForget(uint64_t){}\n'
pre += src[src.index('struct PressHitSource'):src.index('// human #61056',src.index('struct PressHitSource'))]
ui=r'''
int FormCoreChrOf(const uint16_t*,int n,uint32_t* c){for(int i=0;i<n;++i)c[i]=0;return 0;}int FormCoreSeen(uint32_t*,int*,int){return 0;}bool FormCorePendingTransforms(int){return true;}
bool FormCorePendingSet(int,bool b){return b;}bool FormCoreTransforms(uint32_t){return true;}bool FormCoreToggle(uint32_t){return false;}
int g_stubCall=SC_CALL_TRANSFORM;bool g_stubMoved=false;
int FormCoreCallGet(uint32_t){return g_stubCall;}int FormCoreCallSet(uint32_t,int c){return c;}  // TASK #136197
bool FormCoreMoved(uint32_t){return g_stubMoved;}bool FormCoreEquippedIds(uint32_t o[2]){o[0]=o[1]=0;return false;}  // TASK #137000
bool SoulCoreFormsSet(int,bool*){return true;}bool SoulCoreForms(bool*){return true;}const char* SoulCoreFormsWhy(){return nullptr;}
void LoadExitSetting(){
'''+load+r'''}
}
char g_msg[512];int g_sel=0,g_confirm=0;constexpr uint32_t cWhite=1,cDim=2,cGray=3,cYellow=4;
struct {bool Enter(int,int){return true;}} g_uiPages;void EnterPage(int p){g_uiPages.Enter(p,g_sel);g_sel=0;g_msg[0]=0;g_confirm=-9;}  // M11 #159620: rematch.cpp helper
void* ScSwapFn(const char*){return nullptr;}  // human #129277 Equip core rows: no swap engine here
const char* DlcLockCoreItem(int){return nullptr;} namespace rcore{inline const char* DlcLockRowName(){return "BUY DLC";}}  // sc_dlc.cpp / sc_menu.cpp (no DLC lock offline)
constexpr uint32_t cGreen=5;ULONGLONG Ms(){return 0;}void ToastF(uint32_t,ULONGLONG,const char*,...){}void Command(const char*,char* r,size_t n){if(n)r[0]=0;}  // human #135018 pair keys
#include "soul_cores/soul_core_tuning_menu.h"
using namespace bosslog;
int checks=0;double base=0;
void checkAt(bool b,int line){++checks;if(!b){printf("FAIL %d line %d\n",checks,line);fflush(stdout);exit(1);}}
#define check(b) checkAt((b),__LINE__)
void start(int count=2,int offset=0,bool bound=true,bool atBind=false,uint32_t id=0x5129B){
 g_tailHitWatches.clear();tailPresent=1;g_sehMode=0;g_ghostOn=1;g_coverOn=1;g_fh4.owner=0;SealEndOnHitTick();
 g_pickCore=0;g_pressSnap.t=-100;g_hitSourceSnapshot=-100;g_pressHitSources.clear();clockNow+=20;base=clockNow;g_sehKid[0]=456;g_sehKidT[0]=base;g_fh4.owner=123;g_fh4.seal=bound?456:0;g_sealHitsData=1;dataHits=count>0?count:0;g_afterHitSess=-1;g_afterHitSeal=0;g_exitAtLastHitMs=offset;
 censusMode=false;censusBodies=false;census.clear();persistent=false;extraAttack=false;extraOwner=456;g_sehKid[1]=0;g_sehKidT[1]=0;g_sieMode=2;g_sieFireSeal=0;g_sieNativeEnd=true;g_sdHeld=0;attack=atBind;action=0x4E57;coreId=id;manualAction=false;poolReadable=true;bodyOnly=false;
 g_ghostReq=0;g_ghostSeal=0;g_sealEndMinMs=700;smokes=despawns=hidden=releases=0;SealEndOnHitTick();
}
void step(double dt,bool active){clockNow=base+dt;attack=active;if(!manualAction)action=0x4E59;SealEndOnHitTick();}
void first(){step(.8,true);step(1.0,false);}
int main(){
 g_pressSnap.t=1;clockNow=1.27;SealEndOnHitNoteSpawn(789);clockNow=1.38;SealEndOnHitNoteSpawn(456);
 check(g_pressHitSources.size()==2);SealEndOnHitNoteSpawn(789);check(g_pressHitSources.size()==2&&g_pressHitSources[0].at==1.27);
 for(int i=0;i<12;++i)SealEndOnHitNoteSpawn(1000+i);check(g_pressHitSources.size()==14);
 g_pressSnap.t=2;clockNow=2.1;SealEndOnHitNoteSpawn(789);check(g_pressHitSources.size()==1&&g_pressHitSources[0].at==2.1);
 for(int i=0;i<8;++i){g_sehKid[i]=0;g_sehKidT[i]=0;}
 ini.clear();LoadExitSetting();check(g_exitAtLastHitMs==0);
 ini[L"SealExitAtLastHitMs"]=L"-9999";LoadExitSetting();check(g_exitAtLastHitMs==-9999);
 ini[L"SealExitAtLastHitMs"]=L"-900";LoadExitSetting();check(g_exitAtLastHitMs==-500);
 ini[L"SealExitAtLastHitMs"]=L"9000";LoadExitSetting();check(g_exitAtLastHitMs==1000);
 check(g_exitAfterShotMs==0);g_exitAfterShotMs=-1;  // TASK #136113 / #141441: shipped 0 (was 700); the older cases keep the EndPct hold
 check(g_exitOnHelperMs==0);g_exitOnHelperMs=150; // #137035: shipped 0 (human settings); #108189: the rule stays ON at 150 ms for every case below; only for a yokai with no hit in its own data
 start();first();check(smokes==0&&g_ghostReq==0);step(1.5,true);
 check(smokes==1&&g_ghostReq==456&&hidden==1&&despawns==0&&releases==0);
 check(std::abs(g_ghostReqAt.load()-(base+1.6))<.00001);step(1.6,true);step(1.7,false);check(smokes==1);
 start(2,200);first();step(1.5,true);check(!smokes);step(1.6,false);g_sieFireSeal=456;step(1.69,false);check(!smokes);step(1.701,false);check(smokes==1&&!despawns);
 start(2,500);first();step(1.5,true);step(1.6,false);step(1.7,true);check(!smokes);step(2.001,true);check(smokes==1); // later burst never shifts scheduled exit
 start(2);first();g_sieFireSeal=456;step(1.2,false);check(smokes==1); // missing expected bursts retain idle safety
 start(2,-500);first();check(!smokes);step(1.5,true);check(smokes==1&&!despawns);
 start(2,-9999);first();step(1.5,true);check(!smokes);step(1.7,false);check(!g_ghostReq);step(1.74,false);check(!g_ghostReq);step(1.751,false);check(g_ghostReq==456);
 start(0);first();step(1.5,true);step(1.7,false);check(!smokes&&!g_ghostReq);g_sieFireSeal=456;step(2,false);check(smokes==1&&g_ghostReq==456);
 start(1);step(.401,true);check(!smokes);step(.71,true);check(smokes==1); // min guard still applies
 start(2,0,false);first();step(1.5,true);check(!smokes);g_fh4.seal=456;step(1.6,true);check(!smokes); // late bind cannot classify earlier bursts as attacks
 manualAction=true;action=0x4E5A;step(1.7,true);check(!smokes);step(1.8,false);step(2,true);step(2.1,false);step(2.3,true);check(smokes==1);
 start(1);bodyOnly=true;step(1,true);check(!smokes);bodyOnly=false;step(1.1,true);check(smokes==1);
 start();first();g_sdHeld=456;step(1.5,true);check(smokes==1&&!releases&&!despawns); // never release/de-spawn on OPEN
 start();g_sieMode=1;first();step(1.5,true);check(!smokes);g_sieFireSeal=456;step(1.6,true);check(smokes==1);
 start();g_ghostOn=0;first();step(1.5,true);check(!smokes&&!despawns); // natural ghost-off remains off
 start();poolReadable=false;step(1.5,true);check(!smokes);poolReadable=true;step(1.6,true);check(!smokes); // no invented final burst
 start(1);g_sehMode=1;step(1,true);check(smokes==1&&!despawns); // explicit mode uses ghost too
 // TASK #142938 (human #142934): a collider owned by the seal's projectile/effect object is the seal's hit (game chain 325F40);
 // one owned by another character's projectile is not.
 start();first();extraOwner=0x50000;extraAttack=true;step(1.5,false);check(smokes==1&&g_ghostReq==456);extraAttack=false;
 start();first();extraOwner=0x51000;extraAttack=true;step(1.5,false);check(!smokes);extraAttack=false;
 // #81988: 60B86 bind collider is appearance: it is no hit, however long it stays; the first real burst after it is.
 start(1,0,true,true,0x60B86);manualAction=true;step(.3,true);action=0x4E59;step(.53,true);step(.7,true);check(!smokes&&!g_ghostReq);
 step(.8,false);step(1.2,true);check(smokes==1&&g_ghostReq==456);
 start(2,0,true,true,0x60B86);manualAction=true;step(.2,false);action=0x4E59;step(.53,false);step(1.2,true);check(!smokes);
 step(1.5,false);step(2,true);check(smokes==1);
 // no certain count in the data: no hit ends the form, the yokai's own idle edge does. Every use the same.
 for(int use=0;use<3;++use){start(0);first();step(1.5,true);step(1.7,false);check(!smokes&&!g_ghostReq);g_sieFireSeal=456;step(3.33,false);check(smokes==1&&g_ghostReq==456);
  g_fh4EndWhy="seal-despawn";g_fh4.owner=0;SealEndOnHitTick();g_fh4EndWhy="test-end";}
 // Ibaraki's two ordinary attack bursts still exit at final OPEN 1.55, not CLOSE 1.67.
 start(2);manualAction=true;action=0xC53;first();step(1.55,true);check(smokes==1&&g_ghostReq==456);
 check(std::abs(g_ghostReqAt.load()-(base+1.65))<.00001);step(1.67,false);check(smokes==1);
 // #82033: inclusive 100-ms boundary, and no action gate even when action is unreadable.
 for(double dt : {0.0,0.05,0.1,0.2,0.274,0.4}) {
  start(1);manualAction=true;step(dt,true);step(.71,true);check(!smokes);
  step(.8,false);step(1.1,true);check(smokes==1);
 }
 start(1);manualAction=true;action=0xFFFFFFFF;step(.401,true);step(.71,true);check(smokes==1);
 // Live regression timings: both Ibaraki bursts in the unchanged bind action C53.
 start(2);manualAction=true;action=0xC53;step(1.351,true);step(1.45,false);check(!smokes);
 step(1.634,true);check(smokes==1&&g_ghostReq==456);
 // #82077: persistent appearance must not mask later hit windows. A helper's own count adds to the yokai's; a helper with none drops the count.
 for(int own : {1,0}) {
  start(1,0,true,true,0x60B86);helperHits=own;persistent=true;extraOwner=789;g_sehKid[1]=789;g_sehKidT[1]=base+.3;
  extraAttack=true;step(.6,false);extraAttack=false;step(.9,false);check(!smokes);
  extraAttack=true;step(1.3,false);check(smokes==own);extraAttack=false;helperHits=0;
 }
 // SealExitOnHelperMs: a yokai with no hit in its own data ends by its thrown helper's first burst; one with hits never does.
 for(int own : {0,1}) {
  g_sdhLastRead=SdhResult();g_sdhLastRead.chain=1;g_sdhLastRead.bursts=own;g_sdhLastReadOk=true;
  start(0,0,true,true,0x60B86);persistent=true;extraOwner=789;g_sehKid[1]=789;g_sehKidT[1]=base+.3;
  extraAttack=true;step(.6,false);check(!smokes);step(.76,false);check(smokes==(own?0:1));extraAttack=false;g_sdhLastReadOk=false;g_sdhLastRead=SdhResult();
 }
 // Once an excluded object disappears, its address can become a new attack window.
 start(1,0,true,true);step(.4,false);step(.8,true);check(smokes==1);
 // The invisible tail is only watched: bursts after the exit change nothing, unreadable pool / liveness never invent edges, 30 s cap.
 start(1);step(.8,true);check(smokes==1&&g_tailHitWatches.size()==1);g_fh4.owner=0;poolReadable=false;step(.9,false);poolReadable=true;
 step(1.3,true);tailPresent=-1;step(1.5,false);tailPresent=1;step(2,true);check(smokes==1);check(!ini.count(L"5129B"));step(31.0,false);check(g_tailHitWatches.empty());
 // #82179: NEW real-hit objects count while older ones stay open; the appearance ones (bind, .084 - .117 s) never do.
 for(double second : {.084,.100,.117}) {
  start(1,0,true,true,0x60B86);censusMode=true;census={{0x20000,456},{0x21000,456}};step(second,false);
  step(.533,false);step(.7,false);check(!smokes);census[0x22000]=456;step(1.276,false);
  check(smokes==1&&std::abs(g_ghostReqAt.load()-(base+1.376))<.00001);census[0x23000]=456;step(1.310,false);check(smokes==1);
 }
 // A new cluster can open while older hit objects persist. Appearance owner flips do not reclassify it.
 start(2,0,true,true);censusMode=true;census={{0x20000,456}};step(.2,false);
 census[0x20000]=457;step(.533,false);check(!smokes);
 census[0x22000]=456;step(1.0,false);census[0x23000]=456;step(1.066,false);check(!smokes);
 census[0x24000]=456;step(1.517,false);check(smokes==1&&std::abs(g_ghostReqAt.load()-(base+1.617))<.00001);
 // #82289: the actor that hits can come before the bound yokai; a stale one from before the press cannot supply a hit.
 start(1,0,false);helperHits=1;g_fh4.owner=0;SealEndOnHitTick();g_pressSnap.t=base;g_pickCore=0x16127;
 g_sehKid[0]=789;g_sehKidT[0]=base-.1;g_sehKid[1]=0;g_hitSourceSnapshot=base;g_pressHitSources={{1011,base+.1}};
 clockNow=base+.4;g_fh4.owner=123;g_fh4.seal=456;SealEndOnHitTick();
 censusMode=true;census={{0x22000,789}};step(1.0,false);check(!smokes);
 census[0x23000]=1011;step(1.3,false);check(!smokes);census[0x24000]=1011;step(1.6,false);check(smokes==1);helperHits=0;
 // TASK #141682: a window that re-opens inside the 150 ms merge is the next hit only while the data expects more.
 for(int dh : {2,3}){
  start(dh,0,true,false,0x16127);censusMode=true;
  census[0x90000]=456;step(.834,false);census.clear();step(.896,false);census[0x91000]=456;step(.944,false);
  census.clear();for(double t=.96;t<=1.4;t+=.016)step(t,false);
  check(dh==2?(g_ghostReq==456):(!g_ghostReq&&!smokes));census.clear();censusMode=false;
 }
 // The boundary is spawn-relative even when the spawn is delayed after the press.
 start(1,0,false,false,0xA2ACB);g_sehKidT[0]=base+1;g_fh4.seal=456;step(1,false);
 step(1.274,true);check(!smokes);step(1.574,false);step(2.665,true);check(smokes==1);
 // Fewer hits than the data says: the yokai's idle edge ends the form, never over an active hit or without a readable pool.
 for(int expected:{2,3}){
  start(expected);g_sieMode=0;step(.8,true);check(!smokes);g_sieFireSeal=456;
  step(1.1,true);check(!smokes);step(1.3,false);check(smokes==1&&g_ghostReq==456);
 }
 start(2);g_sieMode=0;g_sieFireSeal=456;step(1,false);check(!smokes); // no real hit
 start(2);g_sieMode=0;first();g_sieFireSeal=456;poolReadable=false;step(1.5,false);check(!smokes);
 poolReadable=true;step(1.6,false);check(smokes==1); // recover readable pool
 // Actual motion watcher, default mode/log both0: C53 -> idle drives the short-count exit.
 for(int expected:{2,3}){
  g_fh4.owner=0;SealIdleEndTick();start(expected);g_sieMode=0;manualAction=true;action=0xC53;
  SealIdleEndTick();step(.8,true);SealIdleEndTick();step(1,false);check(!smokes);
  clockNow=base+1.2;action=1;SealIdleEndTick();check(g_sieFireSeal==456);
  SealEndOnHitTick();check(smokes==1&&g_ghostReq==456);
 }
 // The yokai's own despawn: smoke and hide first, then the player (NativeSealExitReady).
 {start(0);first();step(1.5,true);step(1.7,false);clockNow=base+4;const int before=smokes;
  check(!NativeSealExitReady(456,base,123)&&smokes==before+1&&g_nativeExitPending);check(!NativeSealExitReady(456,base,123)&&smokes==before+1);
  step(4.05,false);check(smokes==before+1);clockNow=base+4.101;check(NativeSealExitReady(456,base,123)&&!g_nativeExitPending);
  g_fh4EndWhy="seal-despawn";g_fh4.owner=0;SealEndOnHitTick();g_fh4EndWhy="test-end";}
 // Reused address changes desc during a form: reject the foreign burst.
 start(1,0,true,false,0x5B402);coreId=0xA65A1;g_sieFireSeal=456;step(1.4,true);check(!smokes);
 // Blood Edge Demon has 10 bursts across C80/C81/C82.
 start(10,0,true,false,0x16127);g_sieMode=0;manualAction=true;action=0xC80;
 for(int i=0;i<10;++i){const double t=.9+i*.4;step(t,true);check(smokes==(i==9?1:0));if(i==3)action=0xC81;if(i==6)action=0xC82;step(t+.05,false);}
 // "Speed after last hit" with live end off: the data's count; a later burst undoes it, the object that stays out does not.
 g_exitOnHelperMs=-1;g_exitAtLastHitMs=1000;
 start(1,1000,true,false,0x80D63);step(1.337,true);check(g_afterHitSeal.load()!=456);step(1.4,false);check(g_afterHitSeal.load()==456&&g_afterHitSess.load()>0&&!g_ghostReq);
 step(1.45,true);check(g_afterHitSeal.load()==456);step(1.5,true);step(1.62,false);
 start(1,1000,true,false,0x80D64);step(1.337,true);step(1.45,true);check(g_afterHitSeal.load()!=456);
 step(1.5,true);check(g_afterHitSeal.load()==456&&!g_ghostReq);
 {const double t0=g_afterHitT0.load();step(1.6,true);step(1.9,true);check(g_afterHitSeal.load()==456&&g_afterHitT0.load()==t0&&!g_ghostReq);}
 // Live end on (shipped): the speed-up comes from what the yokai plays, the same on the first use and on every later one, whatever the
 // player's ini has from old versions. C53 has two hits (f20, f60), can go on to C54 (hit f30, open to the end of the move), C54 can pick C53.
 g_sealLiveEnd=1;g_exitAtLastHitMs=0;
 auto tab=[&](){SdhLiveTab t;t.n=3;t.id[0]=0xC53;t.hit[0]=1;t.srcFrom[0]=60;t.srcEnd[0]=t.rowEnd[0]=70;t.next[0]=0xC54;
  t.id[1]=0xC54;t.hit[1]=1;t.srcFrom[1]=30;t.srcEnd[1]=t.rowEnd[1]=65534;t.next[1]=1;t.id[2]=1;t.next[2]=1;return t;};
 SdhTrans again;again.tgt[0]=0xC53;again.start=0;again.end=SDH_TR_END_OF_MOVE;again.kind=1;again.enabled=true;
 auto say=[&](uint64_t a,uint32_t act,float f,uint16_t link){SdhQueue q;q.ok=true;q.act=act;q.frame=f;q.link=link;if(act==0xC54)q.t[q.nt++]=again;queues[a]=q;};
 double when[3]={};
 for(int use=0;use<3;++use){
  ini.clear();if(use==2){ini[L"5B402"]=L"1";ini[L"H:5B402"]=L"1";}
  g_sdhLastRead=SdhResult();g_sdhLastRead.chain=2;g_sdhLastRead.bursts=3;
  tabs.clear();queues.clear();tabs[456]=tab();say(456,0xC53,1,0xC54);start(3,0,true,false,0x5B402);step(.05,false);
  say(456,0xC53,25,0xC54);step(.8,true);step(.9,false);check(g_afterHitSeal.load()!=456);
  say(456,0xC53,61,0xC54);step(1.3,true);step(1.5,false);check(g_afterHitSeal.load()!=456);  // C54 still comes
  say(456,0xC54,10,1);step(1.8,false);check(g_afterHitSeal.load()!=456);
  for(double t=2;t<3&&!when[use];t+=.01){say(456,0xC54,(float)(30+(t-2)*96),1);step(t,t>=2.01);if(g_afterHitSeal.load()==456)when[use]=t;}
  check(when[use]>2.14&&when[use]<2.2&&!g_ghostReq);
  g_fh4EndWhy="seal-despawn";g_fh4.owner=0;SealEndOnHitTick();g_fh4EndWhy="test-end";
  check(use<2?ini.empty():ini.size()==2);  // nothing written
 }
 check(when[0]==when[1]&&when[1]==when[2]);
 // The attack is a helper's own (the yokai has no hit in its data): its table decides; waiting helper, no action file, helper gone.
 {double at[2]={};
  for(int use=0;use<2;++use){
   g_sdhLastRead=SdhResult();g_sdhLastRead.chain=1;tabs.clear();queues.clear();
   {SdhLiveTab t;t.n=2;t.id[0]=0xC53;t.next[0]=1;t.id[1]=1;t.next[1]=1;tabs[456]=t;}tabs[789]=tab();say(456,0xC53,1,1);say(789,1,0,1);start(0,0,true,false,0x3B1AB);
   g_sehKid[1]=789;g_sehKidT[1]=base;censusMode=true;census.clear();step(.5,false);
   census={{0x22000,789}};step(.8,false);step(1.0,false);step(1.2,false);check(g_afterHitSeal.load()!=456&&!g_ghostReq);  // idle, has not attacked
   say(789,0xC53,61,0xC54);step(1.25,false);check(g_afterHitSeal.load()!=456);say(789,0xC54,31,1);for(double t=1.3;t<2&&!at[use];t+=.01){census={{0x22000,789},{0x23000,789}};step(t,false);if(g_afterHitSeal.load()==456)at[use]=t;}
   check(at[use]>1.44&&at[use]<1.5);g_fh4.owner=0;SealEndOnHitTick();
  }
  check(at[0]==at[1]);
  tabs.clear();queues.clear();{SdhLiveTab t;t.n=1;t.id[0]=0xC53;t.next[0]=1;tabs[456]=t;}say(456,0xC53,1,1);start(0,0,true,false,0x3B1AB);censusMode=true;
  census={{0x22000,456}};step(.8,false);step(1.2,false);check(g_afterHitSeal.load()!=456);census.clear();censusMode=false;}  // no hit in any data: never guessed
 g_sealLiveEnd=0;g_sdhLastReadOk=false;g_sdhLastRead=SdhResult();g_sdhLive=SdhLiveTab{};tabs.clear();queues.clear();
 // TASK #140119: a data-mapped count (certain, chain C5A > 1, last window opens f110) ends on the seal's action frame, not the live count.
 {g_exitAfterShotMs=-1;g_sdhLastRead=SdhResult();g_sdhLastRead.bursts=2;g_sdhLastRead.chain=2;g_sdhLastRead.ids[0]=0xC5A;g_sdhLastRead.ids[1]=1;
  g_sdhLastRead.perAct[0]=2;g_sdhLastRead.lastIdx=0;g_sdhLastRead.lastStart=110;g_sdhLastReadOk=true;ini.clear();
  start(2,0,true,false,0x52B7A);manualAction=true;action=0xC5A;actionFrame=20;step(.8,true);step(.9,false);step(1.0,true);check(!g_ghostReq);  // live count 2/2 (inflated): no exit
  step(1.1,false);actionFrame=109;step(1.2,false);check(!g_ghostReq);actionFrame=110.5f;step(1.3,false);check(g_ghostReq==456);  // frame reached: exit
  start(2,0,true,false,0x72FA);manualAction=true;action=0xC5A;actionFrame=20;step(.8,true);step(.9,false);actionFrame=111;step(1.0,false);check(g_ghostReq==456);  // undercount 1/2: frame still exits
  start(2,0,true,false,0x72FA);manualAction=true;action=0xC5A;actionFrame=20;step(.8,true);step(.9,false);action=1;actionFrame=5;step(.95,false);check(!g_ghostReq);  // left the act early
  step(1.2,true);check(g_ghostReq==456);  // count fallback: burst 2/2 opens -> exit
  g_sealEndFrame=0;start(2,0,true,false,0x52B7A);manualAction=true;action=0xC5A;actionFrame=111;step(.8,true);check(!g_ghostReq);step(.9,false);step(1.0,true);check(g_ghostReq==456);g_sealEndFrame=1;  // off: count
  g_sdhLastReadOk=false;g_sdhLastRead=SdhResult();ini.clear();}
 // TASK #136113: AfterShot turns back this long after the last hit of the data's count closed. OFF (-1) leaves it to the other rules.
 start(1,1000,true,false,0x80D5F);g_exitAfterShotMs=300;step(1.337,true);step(1.4,false);step(1.69,false);check(!g_ghostReq);step(1.71,false);check(g_ghostReq==456);
 g_exitAfterShotMs=-1;start(1,1000,true,false,0x80D5F);step(1.337,true);step(1.4,false);step(1.71,false);check(!g_ghostReq);g_exitAtLastHitMs=0;
 {bool lv=false;g_exitAfterShotMs=-1;check(SoulTune(19,1,&lv)==0&&g_exitAfterShotMs==0&&ini[L"SealExitAfterShotMs"]==L"0");
  check(SoulTune(19,1,&lv)==50);check(SoulTune(19,-1,&lv)==0);check(SoulTune(19,-1,&lv)==-1);
  char tx[512];uint32_t co=0;g_exitAfterShotMs=700;SctRowText(kItSctBase+19,false,"",tx,sizeof tx,&co);check(strstr(tx,"Exit After Final Shot:")&&strstr(tx,"700 ms"));
  check(strstr(SctFooter(kItSctBase+19),"final hit")&&!strstr(SctFooter(kItSctBase+19),"[Spirit]"));g_exitAfterShotMs=-1;ini.clear();}
 // TASK #135613 exit rows: SealGhostExit / SealIdleMinMs / SealExitOnHelperMs are live atomics
 {bool lv=false;g_ghostOn=1;check(SoulTune(15,-1,&lv)==0&&lv&&g_ghostOn==0&&ini[L"SealGhostExit"]==L"0");check(SoulTune(15,1,&lv)==1&&g_ghostOn==1);
  g_sieMinMs=300;check(SoulTune(16,1,&lv)==350&&g_sieMinMs==350&&ini[L"SealIdleMinMs"]==L"350");g_sieMinMs=300;
  g_exitOnHelperMs=-1;check(SoulTune(17,1,&lv)==0&&g_exitOnHelperMs==0);check(SoulTune(17,-1,&lv)==-1&&g_exitOnHelperMs==-1);
  g_exitOnHelperMs=150;check(SoulTune(17,1,&lv)==200&&ini[L"SealExitOnHelperMs"]==L"200");g_exitOnHelperMs=-1;
  check(SoulTune(14,1,&lv)==0);  // the Start + end speed row has no own value
  char tx[512];uint32_t co=0;
  SctRowText(kItSctBase+17,false,"",tx,sizeof tx,&co);check(strstr(tx,"OFF"));ini.clear();}
 bool live=false;g_exitAtLastHitMs=0;g_ftHooked=false;check(SoulTune(9,0,&live)==0&&live);
 check(SoulTune(9,1,&live)==50&&ini[L"SealExitAtLastHitMs"]==L"50");
 check(SoulTune(9,-1,&live)==0);g_exitAtLastHitMs=-500;check(SoulTune(9,-1,&live)==-500);
 g_exitAtLastHitMs=1000;check(SoulTune(9,1,&live)==1000);g_exitAtLastHitMs=-9999;check(SoulTune(9,1,&live)==50);
 std::vector<int> rows,adv;SctAddPage(false,[&](int i){rows.push_back(i);});SctAddPage(true,[&](int i){adv.push_back(i);});check(rows.size()==13&&rows[0]==kItSctBase+21&&rows.back()==kItSctAdv);  /* fast summon first, Advanced last */ rows.pop_back();rows.insert(rows.end(),adv.begin(),adv.end());std::sort(rows.begin(),rows.end());check(rows.size()==34&&rows.back()==kItSctBody);for(int i=0;i<33;++i)check(rows[i]==kItSctBase+i+(i>=10)+(i>=17));  /* every value once */  /* human #143831 row 34 yokai earlier */ check(SoulTune(34,0,&live)==0);check(SoulTune(34,1,&live)==1&&g_fastEarlyF==1&&ini[L"FastSummonSpawnEarlyF"]==L"1");g_fastEarlyF=0;check(SoulTune(34,-1,&live)==0);  /* human #143826 row 33 spawn left/right */ check(SoulTune(33,0,&live)==0);check(SoulTune(33,-1,&live)==-25&&g_fastSpawnSide==-25&&ini[L"FastSummonSpawnSideCm"]==L"-25");g_fastSpawnSide=0;  /* human #143782 row 32 Fast summon spawn distance */ check(SoulTune(32,0,&live)==0);check(SoulTune(32,1,&live)==25&&g_fastSpawnCm==25&&ini[L"FastSummonSpawnCm"]==L"25");g_fastSpawnCm=0;  /* human #143572 row 31 Fast summon your speed */ check(SoulTune(31,0,&live)==2);check(SoulTune(31,1,&live)==2.5&&g_fastPlayerMul==2.5f&&ini[L"FastSummonPlayerSpeed"]==L"2.5");g_fastPlayerMul=1.f;check(SoulTune(31,-1,&live)==1);g_fastPlayerMul=8.f;check(SoulTune(31,1,&live)==8);check(SoulTune(31,2,&live)==2&&g_fastPlayerMul==2.f);  // TASK #143133: +4 form size rows 26-29  // TASK #142639: +1 Fast summon pose hold row 25  // TASK #141682: +1 Move speed row (3d55fd27, human #141255)  // TASK #137323: +2 Fast summon startup / end pose rows  // TASK #136502: +1 Fast summon speed row  // TASK #136113: +1 after-last-projectile row; #136492: +1 Move sensitivity row
 char text[512];uint32_t color=0;g_exitAtLastHitMs=0;SctRowText(kItSctBase+9,true,">",text,sizeof text,&color);
 check(strstr(text,"Exit Timing After Last Hit:")&&strstr(text,"0 ms"));printf("PREVIEW|%s\n",text);
 SctChange(kItSctBase+9,1);check(g_exitAtLastHitMs==50&&ini[L"SealExitAtLastHitMs"]==L"50");
 SctChange(kItSctBase+9,-1);check(g_exitAtLastHitMs==0);check(strstr(SctFooter(kItSctBase+9),"Unknown hit counts"));
 g_exitAtLastHitMs=-9999;SctRowText(kItSctBase+9,false,"",text,sizeof text,&color);check(strstr(text,"Legacy close"));
 g_frz[0]=1;SctRowText(kItSctBase+7,false,"",text,sizeof text,&color);check(strstr(text,"ON"));
 // rows 10 (once the crouch cancel window) and 18 (exit at a learned % of the attack) are free: on no page, no value, nothing written
 for(int w:{10,18}){check(!*kSctLabel[w]&&!SctGroupOf(false,kItSctBase+w)&&!SctGroupOf(true,kItSctBase+w));
 const auto was=ini;for(int d=-1;d<=2;++d)check(SoulTune(w,d,nullptr)==0);SctChange(kItSctBase+w,1);check(ini==was);}
 g_ftHooked=true;
 const double shipped[]={100,100,0,0,400,1.6,2,0,0,0,0};  // #137035 human settings
 for(int w=0;w<11;++w) for(int j=0;j<4;++j) SoulTune(w,1,nullptr);
 SoulTune(21,1,nullptr);const double fast=SoulTune(21,0,nullptr);check(SctDiffer(false)>0);SctReset(true);check(SoulTune(21,0,nullptr)==fast&&SctDiffer(true)==0);  // the other page's value stays
 SctReset(false);check(SoulTune(21,0,nullptr)==0);SoulTune(33,1,nullptr);SoulTune(34,1,nullptr);SctReset(false);check(SctDiffer(false)==0);check(g_fastSpawnSide==0&&g_fastEarlyF==0);  // also the last rows
 for(int w=0;w<11;++w) check(std::fabs(SoulTune(w,0,nullptr)-shipped[w])<.001);
 check(ini[L"SealExitRevealMs"]==L"100"&&ini[L"SealExitSmokeFwd"]==L"100"&&ini[L"FormHideDelayMs"]==L"400");
 check(g_ghostOn==1&&g_sieMinMs==0&&g_exitOnHelperMs==0&&g_exitAfterShotMs==0&&ini[L"SealExitAfterShotMs"]==L"0");  // TASK #135613 / #136113 rows reset to the shipped ini
 g_ftHooked=false;g_sealMul=0;g_tailMul=0;SctReset(true);
 check(g_sealMul==0&&g_tailMul==0&&ini[L"SealSpeed"]==L"1.6"&&ini[L"SealTailSpeed"]==L"2.0");
 {// TASK #137000: soul core overlay row (default OFF since public 1.8.47, user 2026-11-26; A flips, Left OFF, Right ON, saved) and the S / T / TM tag
  ini.clear();g_scOverlay=-1;check(!ScOverlayOn());char tx[512];uint32_t co=0;
  check(ScEqRowText(kItScOverlay,false,"",tx,sizeof tx,&co)&&strstr(tx,"Soul Core Overlay: OFF"));
  check(ScEqChange(kItScOverlay,0)&&ScOverlayOn()&&ini[L"SoulCoreOverlay"]==L"1");
  ScEqRowText(kItScOverlay,false,"",tx,sizeof tx,&co);check(strstr(tx,"ON")!=nullptr);
  ScEqChange(kItScOverlay,-1);check(!ScOverlayOn()&&ini[L"SoulCoreOverlay"]==L"0");
  ScEqChange(kItScOverlay,1);check(ScOverlayOn()&&ini[L"SoulCoreOverlay"]==L"1");ScEqChange(kItScOverlay,-1);check(!ScOverlayOn());
  g_scOverlay=-1;check(!ScOverlayOn());ini[L"SoulCoreOverlay"]=L"1";g_scOverlay=-1;check(ScOverlayOn());
  check(strstr(SctFooter(kItScOverlay),"Yang slot")!=nullptr&&!strstr(SctFooter(kItScOverlay),"[Menu]")&&IsScEqItem(kItScOverlay));
  g_stubCall=SC_CALL_TRANSFORM;g_stubMoved=false;check(!strcmp(ScOverlayTag(0x5129B,true),"T"));
  g_stubMoved=true;check(!strcmp(ScOverlayTag(0x5129B,true),"TM"));check(!strcmp(ScOverlayTag(0x5129B,false),"S"));
  g_stubCall=SC_CALL_GAME;check(!strcmp(ScOverlayTag(0x5129B,true),"S"));g_stubCall=SC_CALL_FAST_SUMMON;check(!strcmp(ScOverlayTag(0x5129B,true),"FS"));check(!strcmp(ScOverlayTag(0x5129B,false),"FS"));
  check(!strcmp(ScOverlayTag(0,true),"?"));g_stubCall=SC_CALL_TRANSFORM;g_stubMoved=false;ini.clear();}
 // TASK #147060: the live end blocked on an open seal hit object logs each blocking object (fields the game's contact handler tests),
 // once as 'new', then again as 'still' every 500 ms; closing it ends the form from the live state as before (diagnostic only, no rule change)
 {g_sealLiveEnd=1;g_sdhLastReadOk=true;g_sdhLive=SdhLiveTab{};g_sdhLive.n=2;g_sdhLive.id[0]=0x4E59;g_sdhLive.hit[0]=1;g_sdhLive.srcEnd[0]=10;g_sdhLive.next[0]=1;
  g_sdhLive.id[1]=1;g_sdhLive.next[1]=1;fakeQ=SdhQueue{};fakeQ.ok=true;fakeQ.act=0x4E59;fakeQ.frame=50;fakeQ.link=1;
  ini.clear();logLines.clear();logOn=true;start(1);censusMode=true;census.clear();rowMode=true;rowPower=0;rowHits=0;
  step(.75,false);check(LogHas("SealLiveEnd core 5129B: no hit yet this form"));check(!LogHas("SealLiveEnd open"));
  census[0x22000]=456;step(.8,false);check(LogHas("SealLiveEnd core 5129B: seal hit objects still open"));
  check(LogHas("SealLiveEnd open core 5129B dump 1 #0 new: obj 22000","H 30000")==1);
  check(LogHas("dump 1 #0 new","row 31000 f20..f40 len 0 power 0 elem 0 type 0 cap 1")&&LogHas("dump 1 #0 new","[row deals no damage]"));
  step(1.0,false);check(!LogHas("dump 2"));  // same object, under 500 ms: no new line
  rowPower=30;rowHits=1;step(1.31,false);check(LogHas("dump 2 #0 still: obj 22000","[hit cap reached]")&&LogHas("dump 2","age 0.510 s"));
  census[0x23000]=456;rowHits=0;step(1.4,false);check(LogHas("dump 3 #0 still: obj 22000","[can still hit]")&&LogHas("dump 3 #1 new: obj 23000"));
  check(!LogHas("attack over from live state"));
  census.clear();step(1.5,false);check(LogHas("SealLiveEnd core 5129B: attack over from live state"));
  check(!LogHas("fired projectile/effect objects stay open"));
  // TASK #147156 + #147337 (pc2 #147336): an open object the seal FIRED (obj+8 = its projectile/effect, chain 325F40) blocks the live end
  // while its row can still hit (493B: the fired objects make hits 3-9); once it has no hit left it outlives the form and does not block.
  logLines.clear();start(1);censusMode=true;rowPower=30;rowHits=0;step(.75,false);
  census[0x22000]=456;step(.8,false);check(LogHas("seal hit objects still open"));
  census.erase(0x22000);census[0x24000]=0x50000;step(1.0,false);
  check(!LogHas("attack over from live state"));
  check(LogHas("open core 5129B","obj 24000 slot")&&LogHas("(projectile/effect chain)","[can still hit]"));
  rowPower=30;rowHits=1;step(1.2,false);  // hit cap 1 reached: no hit left
  check(LogHas("SealLiveEnd core 5129B: attack over from live state","1 fired projectile/effect objects with no hit left stay open"));
  logLines.clear();start(1);censusMode=true;rowPower=30;rowHits=0;step(.75,false);census[0x24000]=0x50000;step(.8,false);
  check(LogHas("SealLiveEnd core 5129B: 1 fired projectile/effect objects of the seal can still hit"));check(!LogHas("attack over from live state"));
  rowPower=0;step(1.0,false);  // row deals no damage
  check(LogHas("SealLiveEnd core 5129B: attack over from live state","1 fired projectile/effect objects with no hit left stay open"));
  logOn=false;rowMode=false;g_sealLiveEnd=0;g_sdhLastReadOk=false;g_sdhLive=SdhLiveTab{};fakeQ=SdhQueue{};census.clear();censusMode=false;logLines.clear();}
 printf("last-hit tick, ghost safety, settings and menu: %d checks PASS (offline)\n",checks);
}
'''
out=root/'build/last-hit-test';out.mkdir(parents=True,exist_ok=True);unit=out/'last-hit.cpp';unit.write_text(pre+motion+tick+tune+ui,encoding='utf-8')
setup=Path('tools/msvc/setup_x64.bat');exe=out/'last-hit.exe'
cmd=f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 /W4 /I"{root.parent}" /Fo"{out / "last-hit.obj"}" /Fe"{exe}" "{unit}"'
r=subprocess.run('cmd /s /c "'+cmd+'"',capture_output=True,text=True);print(r.stdout,end='');print(r.stderr,end='');r.check_returncode()
subprocess.run([str(exe)],check=True,timeout=30)

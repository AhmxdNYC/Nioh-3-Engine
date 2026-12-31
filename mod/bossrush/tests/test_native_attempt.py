"""Compile production admission, cleanup, tracking and pump bodies with native fault stubs."""
from pathlib import Path
import subprocess
import tempfile
import os, sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from rematch_src import pick, with_readers  # noqa: E402
code=r"""
#include <Windows.h>
DWORD FakeTicks();
#define GetTickCount FakeTicks  // the save writers' clock is the fixture's
#include <atomic>
#include <cstring>
#include <cstdio>
#include "bossrush/one/rematch_core.h"
#include "bossrush/one/gate_start_calc.h"
static bool g_gateOn=false; static bool GateStartOn() { return g_gateOn; }
#include "bossrush/one/fresh_mission_calc.h"
#include "shared/abi/trips_abi.h"
#include "tools/trips/trips_scroll_map.h"
#include "common/trip_save.h"
#include "shared/tests/game_aligned.h"
using Row=rcore::Row;
// Fixtures the production slices below call before the main fixture block: memory reads, the log, and the Picture Scroll controls
// (DEV switches, all off here: no scenario runs a scroll trip).
constexpr uint64_t G_MS=1;
uint32_t diskMission=0x1111;  // what the save thread reads
uint32_t fixtureMode=2;  // mission state +24h: 2 = a mission runs, 1 = open world
template<class T> bool Rd(uint64_t address,T& out) {
    if(address==G_MS) out=100;
    else if(address==108) out=200;
    else if(address==216) out=1;
    else if(address==240) out=T(diskMission);
    else if(address==236) out=T(fixtureMode);
    else return false;
    return true;
}
void Log(const char*,...) {}
namespace fight { LONG g_active=0,g_fights=0; void ForceEnd(const char*) { g_active=0; } bool CloseBossMode(const char*) { const bool w=g_active!=0; g_active=0; return w; } bool BossModeOpen() { return false; } }
std::atomic<bool> g_scGive{false};
std::atomic<int> g_scUseItem{0},g_scSeedPick{0},g_scNoRedirect{0},g_scLevel{0},g_scB0f{0},g_scStart0{0};
int g_emakiNoteRow=-1;
void ScrollTellIfOther() {}  // scroll_pick_offline.py tests it
void ExecScrollGive() {}
bool WavesGateNow() { return false; }
void ScrollCoverOn(const char*,ULONGLONG) {}
@GLOBALS@
// #anybuild (common/addon.h): the v2.02 layout this fixture's offsets use (0x58 queue slots, no DLC2 shift); Grva = 0 skips the
// code probe in PlayerTabSlot0Off (its fallback), as on a build where the pattern did not resolve.
struct { uint64_t base=0,end=0; bool dlc2=false; } g_img;
uint32_t Grva(uint32_t) { return 0; }
bool Copy(void* out,uint64_t address,size_t n);
constexpr size_t kMaxQueueSlotSize=0x68; size_t QueueSlotSize() { return 0x58u; } uint32_t ChEmakiOff(uint32_t v) { return v; }
@SNAP@
Snap fixtureSnap;
int IniInt(const wchar_t*,const wchar_t*,int d) { return d; }
const wchar_t* ModDir() { return L""; }
bool tripsHold=false; bool BrTripsHoldsSaves() { return tripsHold; }  // a Boss Rush or a Training arena holds the saves
int BrTripsSetting(int) { return -1; }
std::wstring DataPath(const wchar_t* name) { return name; }
int StageWorld(int*) { return 0; }
void AutoMovesTick() {}
bool SessionHoldsFight() { return false; }
std::atomic<bool> g_staleBbm{false};
void TfTick(const Snap&,ULONGLONG) {}
// GH #130: ExecDirect calls LvSyncBegin once, immediately before MissionRequestById.
int g_lvSyncBegins=0;
void LvSyncBegin(const char*) { ++g_lvSyncBegins; }
void LvSyncTick(const Snap&,ULONGLONG) {}
void AmritaTick(ULONGLONG) {}
void RetryRefillTick(const Snap&,ULONGLONG) {}
int LvSyncWant() { return 0; }
bool LvSyncNeedsLoad() { return false; }
ULONGLONG now=20000;
DWORD FakeTicks() { return (DWORD)now; }
ULONGLONG Ms() { return now; }
Snap ReadSnap() { return fixtureSnap; }
@ATTEMPT@
bool ScrollLoadStuck(const Snap& s);
@GATES@
@EXEC_GLOBALS@
std::vector<Row> g_rows(1);
struct Config { bool hiddenDuels=false,fightNow=true,fightWarp=true,fightSpawn=true,fightAgainDirect=false; int fightSettleMs=1000,fightNudgeMs=1000; } g_cfg;
struct Spawn { int st=0,reapplied=0; uint32_t point=0; bool landCheck=false; ULONGLONG nextCheck=0; char last[16]="-"; } g_sp;
std::atomic<uint32_t> g_gateWant{0},g_gateChecks{0};
std::atomic<int> g_gateSlot{-1};
std::atomic<bool> g_gateSeen{false};
uint8_t g_gateKey[16]{};
std::atomic<bool> g_live{true}; bool g_raOk=true,g_fnowOk=true,g_warpOk=true,g_gateOk=true,g_spawnOk=true,g_exitOk=true,g_emakiOk=true;
const char* g_raWhy="ra",*g_fnowWhy="fight",*g_warpWhy="warp",*g_spawnWhy="spawn",*g_exitWhy="exit",*g_emakiWhy="emaki";
std::atomic<bool> g_wantScan{false};
constexpr int cOrange=0,cGreen=1,cRed=2,cWhite=3;
int requests=0,returns=0,opens=0,scrolls=0,warps=0,rights=0,writes=0,restores=0;
int outcome=0,g_warpStep=0;
bool canClear=true,restoreOk=true,mapWriteOk=true,mapReadOk=true,mapLie=false,mapReplaced=false;
uint8_t liveMap[8]{};
const char* refused=nullptr;
constexpr uint64_t G_QUEUE=2,G_CH=3;
uint8_t queue[3*0x58]{};
int reads=0;
uint8_t missionState[0x1400]{};  // the mission state (its address is 200): 11h everywhere = flags set
bool Copy(void* out,uint64_t address,size_t n) {
    if(address==reinterpret_cast<uint64_t>(liveMap)) { if(!mapReadOk) return false; memcpy(out,liveMap,n); return true; }
    if(address>=200 && address+n<=200+sizeof missionState) { memcpy(out,missionState+(address-200),n); return true; }
    if(address==G_QUEUE) { ++reads; if(outcome==2 && requests+scrolls) return false; memcpy(out,queue,n); return true; }
    return false;
}
void Result(const char*,...) {}
int toasts=0; void ToastF(int,int,const char*,...) { ++toasts; }
int coverWaits=0,coverFails=0; void CoverSaving(bool failed,ULONGLONG) { ++(failed?coverFails:coverWaits); }
void Hex(char* out,size_t,uint64_t,size_t) { out[0]=0; }
void Refuse(const char* why) { refused=why; }
const char* RowName(int) { return "R1CBC"; }
void UnhideRestore(const char*) {}
void UnhideApply() {}
bool SpawnRestore(const char*) { ++restores; if(restoreOk) g_sp.st=0; return restoreOk; }
void SpawnLast(const char* name) { strcpy_s(g_sp.last,name); }
void SpawnApply(const Row&,const char*) { ++writes; g_sp.st=2; }
uint64_t CallWpFind(uint32_t) { return 1234; }
TmPatch g_map;  // the Trips tool's, with its real rules (trips_scroll_map.h); the tool around them: tools/trips/tests/trips_scroll_test.c
rcore::ETrack g_et;
struct WavePlace { int step=-1; int seenFight=0; int cleared=0; int exhausted=0; int loggedWait=0; ULONGLONG at=0; float base[4]={}; bool have=false; } g_wavePlace;
int g_eRow=-1; uint8_t g_eByteSeen=0;
@OWNERS@

uint16_t g_bypassId=0; int guarded=0;
void UnbeatenArm(uint16_t id,const char*) { guarded=id; }
void UnbeatenTick(const Snap&,ULONGLONG) {}
int clearTitles=0;
void UnbeatenTitle() { ++clearTitles; }
// Boss Rematch trips through the Trips service (trips_client.h): no preload here, every call answers as with no Trips tool
int trips=0; uint32_t tripMission=0; bool tripShrine=false;
void BrTripsTripBegan(uint32_t m,bool shrine) { ++trips; tripMission=m; tripShrine=shrine; }  // our own request's trip: the Trips tool runs the trip state (trip.keepgear)
// the gear protection's answer (trips_client_test.cpp has the real one): here every start asks it, with the row's world
const char* gearWhy=nullptr; const char* GearGate(uint32_t,int world) { return world==0xDF ? gearWhy : nullptr; }
void BrTripsPreload() {}
void BrTripsPreloadCancel() {}
void ReportCtxTick(ULONGLONG) {}  // Core ctx report publish, not under test
void MatchTick() {}  // the "match" service state (match_state_test.cpp), not under test
// Boss Match difficulty: `journeyPick` is what the menu chose; the rules have their own test (journey_test.cpp).
uint8_t g_mjArm=0,journeyPick=0; const char* journeyWhy=nullptr;
@JOURNEY@
const char* ExecDirectJourney(const Row&,uint8_t& use) { use=journeyWhy?0:journeyPick; return journeyWhy; }
bool ClearedNow(uint16_t,const char** why,bool=false,uint8_t=0) { if(!canClear) *why="uncleared"; return canClear; }
void enqueue(uint32_t mission,uint32_t start) {
    if(outcome==6) return;
    if(outcome==3) ++start;
    if(outcome==4) ++mission;
    uint64_t mode=outcome==5?9:2;
    memcpy(queue+4,&mission,4); memcpy(queue+0xC,&start,4); memcpy(queue+0x14,&mode,8);
}
int requestJourney=-1;
int CallRequestById(uint16_t id,uint8_t j,uint32_t start) {
    ++requests; requestJourney=j;
    if(g_bypassId && guarded!=id) abort();
    if(g_attemptPhase!=aAwaitLoad || !g_attempt.callAttempted || g_attempt.evidence!=aPossible) abort();
    enqueue(id,start?start:67064); return outcome==1?1:0;
}
int CallOpenReplay() { ++opens; return 0; }
int CallReturn() { ++returns; if(g_attemptPhase!=aReturning || !g_attempt.returnAttempted) abort(); return outcome==1?1:0; }
int ReplayMenuBusy() { return 1; }
bool PlayerPos(float* p) { for(int i=0;i<4;++i) p[i]=0; return true; }
int CallWarp(float,float,float,float) { ++warps; return 0; }
void NativeRights(uint32_t,const uint8_t* key) { GAME_ALIGNED(key,16); ++rights; }
uintptr_t F_RIGHTSREQ=reinterpret_cast<uintptr_t>(&NativeRights);
int freshCalls=0;  // flag row resets
const FreshLayout kFresh300{{0x204,0x224,0x244},0x2F0}, kFresh202{{0x48,0x68,0x88},0x130};
FreshLayout g_freshAt=kFresh300;
bool FreshExactly() {  // the counters and the row, nothing else
    uint8_t want[sizeof missionState]; memset(want,0x11,sizeof want);
    for(uint32_t c:g_freshAt.counter) memset(want+c,0,4);
    memset(want+g_freshAt.row,0xFF,kFreshRowSize);
    return !memcmp(want,missionState,sizeof want);
}
struct Scroll { uint64_t ref=123; uint8_t key[12]{}; uint16_t itemId=1; int idx=0; };
bool FindScroll(Scroll&) { return true; }
int g_q6Count=-1;
int CountScrollItems(){return 7;}
bool g_clearGuardOk=true;
bool WrGuard(void* dst,const void* src,size_t n) {
    const uint64_t at=reinterpret_cast<uint64_t>(dst);
    if(at>=200 && at+n<=200+sizeof missionState) { memcpy(missionState+(at-200),src,n); freshCalls+=n==kFreshRowSize; return true; }
    ++writes; if(!mapWriteOk) return false; if(!mapLie) memcpy(dst,src,n); return true; }
int MapWr(void* d,const void* s,size_t n) { return WrGuard(d,s,n); }
int MapRd(void* d,const void* s,size_t n) { return Copy(d,reinterpret_cast<uint64_t>(s),n); }
bool Redirect() { return TmRedirect(&g_map,liveMap,1,0,1,2,MapWr,MapRd)!=0; }
bool BrTripsScrollRestore(const char*) {  // as TpScrollRestore
    if(!g_map.active) return true;
    if(g_map.conflict) return false;
    if(mapReplaced) { g_map.conflict=1; return false; }
    return TmRestore(&g_map,MapWr,MapRd)==0;
}
bool BrTripsScrollRedirected() { return g_map.active!=0; }
bool EmakiOk() { return g_emakiOk; }
const char* EmakiWhy() { return g_emakiWhy; }
bool scrollArena=false; bool BrTripsScrollArena() { return scrollArena; }  // Training's empty scroll arena
bool BrTripsScrollPrepare(N3ScrollKey& k,char*,int) { k.start=(k.flags & N3SCROLL_F_REDIRECT) && k.record>=0 ? 17005481 : 0; return true; }
@MAP_RESTORE@
bool ScrollLoadStuck(const Snap&) { return false; }
int CallEmakiRequest(const N3ScrollKey& k) {
    const uint64_t ref=k.ref; const uint8_t* key=k.key; const uint32_t start=k.start;
    ++scrolls; if(g_attemptPhase!=aAwaitLoad || !g_attempt.callAttempted) abort();
    enqueue(0xCC96,start?start:12345); memcpy(queue+0x30,&ref,8); memcpy(queue+0x20,key,12);
    if(outcome==7) queue[0x30]^=1;
    if(outcome==8) queue[0x20]^=1;
    return outcome==1?1:0;
}
void DoScan(const Snap&) {}
void SelfTestTick(const Snap&,ULONGLONG) {}

@BODIES@
void fresh() {
    // Fixture-only new process lifetime. Production has no reset seam.
    g_nativeAgainRow=-1;g_nativeAgainAt=0;g_requestEpoch=0;
    g_attempt=NativeAttempt{}; g_attemptPhase=aNone; g_state=kIdle; g_req=0; g_pend=0;
    g_holdOk=true; g_saveFor=0; g_writers=SwWriters{}; g_writers.begun=g_writers.okSeq=1; g_resume.armed=0;
    g_sp=Spawn{}; g_fight=false; g_fightRow=-1; g_replayIn=false; g_practiceOwned=false; g_activeRow=-1;
    g_gateWant=0; g_gateReq=false; g_warpPending=false; g_fn=kFnIdle;
    g_loadSeen=false; g_replayMs=0; g_loadDoneAt=0; g_exitSince=0; g_wasLoading=false;
    g_qHash=0; g_qChangedAt=0; g_lastTick=20000;
    g_bypassId=0;guarded=0;
    g_mjArm=journeyPick=0;journeyWhy=nullptr;requestJourney=-1;
    g_cfg.fightAgainDirect=false;
    requests=returns=opens=scrolls=warps=rights=writes=restores=reads=0;
    outcome=0; canClear=restoreOk=mapWriteOk=mapReadOk=true; g_map=TmPatch{}; mapLie=mapReplaced=false; memset(liveMap,0,8); liveMap[0]=1; refused=nullptr; memset(queue,0,sizeof(queue));
    fixtureSnap=Snap{}; fixtureSnap.gm=fixtureSnap.player=fixtureSnap.msOk=fixtureSnap.queueOk=fixtureSnap.emakiOk=fixtureSnap.onlineOk=fixtureSnap.guestOk=true;
    fixtureSnap.ms28=0x1111; fixtureSnap.ms14=123; now=20000;
    g_rows.resize(1); g_rows[0]=Row{}; g_rows[0].missionId=0x1CBC; g_rows[0].fightStart=67064; g_rows[0].placement=65092;
    g_rows[0].arenaOk=true; g_rows[0].route=rcore::kR;
    strcpy_s(g_rows[0].id,"R1CBC");
    g_rows.push_back(Row{}); g_rows[1].route=rcore::kE; g_rows[1].storyMission=0xCC96;  // a scroll row: ExecEmaki reads the scroll mission from the catalogue
}
void start(bool fight=true) { ExecDirect(0,fixtureSnap,now,fight,true); }
void justSaved() { if(!g_saveWrite) g_writers.okAt=g_writers.last=(DWORD)(now-1500); }  // the save before a trip is scenario 10's alone
void step(ULONGLONG t,bool loading,uint32_t mission,uint32_t retry) {
    now=t; justSaved(); fixtureSnap.st[2]=loading?1:0; fixtureSnap.ms28=diskMission=mission; fixtureSnap.ms14=retry; Tick();
}
void post(uint32_t kind) { justSaved(); g_req=kind|(1u<<8); Tick(); }
// ---- the save before a trip and at home: the game's autosave and its writers
int autos=0,written=0,saveMode=0;  // saveMode 0: writes at once, 1: does nothing, 2: the write fails, 3: writes later (wrote())
int disk=1,backup=0;  // which save is in SAVEDATA.BIN and in BACKUP.BIN (0 = no file)
uint8_t DiskSave(void*,void*,void*,uint32_t,uint32_t* e) { *e=saveMode==2?5:0; if(saveMode!=2){++written;++disk;} return saveMode!=2; }
uint8_t DiskBackup(void*,void*,void* c,uint32_t) { backup=*(int*)c; return 1; }
int rolls=0,restored=0;
uint8_t DiskRolling(void*,void*,void*,uint32_t) { ++rolls; return 1; }
uint8_t DiskRestore(void*,void*,void*,uint32_t) { ++restored; return 1; }
// one save as the game makes it, both rolling backups due: they follow a save that says "written", so they go with it or are held with it
int wrote() {
    const int n=written,r=rolls; uint32_t e=9;
    if(ResumeSaveWrite(nullptr,nullptr,nullptr,1,&e)) if(ResumeRollingBackup<0>(nullptr,nullptr,nullptr,0)!=1 || ResumeRollingBackup<1>(nullptr,nullptr,nullptr,0)!=1) abort();
    // a save is loaded: the game reads SAVEDATA.BIN, deletes BACKUP.BIN and writes it again with those bytes. Held or not, it has to be there
    int file=disk; backup=0; ResumeBackupWrite<0>(nullptr,nullptr,&file,4);
    if(backup!=disk) { printf("FAIL no BACKUP.BIN after a load\n"); fflush(stdout); abort(); }
    if(rolls-r!=2*(written-n)) { printf("FAIL %d rolling backups for %d saves\n",rolls-r,written-n); fflush(stdout); abort(); }
    return written-n;
}
void GameAutosave() { ++autos; if(saveMode==0||saveMode==2) wrote(); }
void saves(uint32_t home) { fresh(); g_saveWrite=DiskSave; g_backupWrite[0]=g_backupWrite[1]=DiskBackup; g_rollingBackup[0]=g_rollingBackup[1]=DiskRolling; g_restoreBackup=DiskRestore; g_saveHeld=false; g_holdOk=true; g_autoSave=GameAutosave; g_writers=SwWriters{}; g_saveFor=0; g_resume.armed=0; g_resume.entered=0; g_resume.skipped=0;
    saveMode=autos=written=toasts=coverWaits=coverFails=0; fight::g_active=0; fixtureSnap.ms28=diskMission=home; }
void run(ULONGLONG ms) { for(const ULONGLONG end=now+ms;now<end;) { now+=100; Tick(); } }
void into(uint32_t boss) { memset(queue,0,sizeof queue); step(now+100,true,0,0); run(3000); step(now+100,false,boss,67064); run(4000); }
int main(int argc,char** argv) {
    int checks=0;
    auto check=[&](bool ok) { ++checks; if(!ok) printf("FAIL %d phase=%d calls=%d state=%d\n",checks,g_attemptPhase.load(),requests,g_state.load()); return ok; };
    const int scenario=argc>1?atoi(argv[1]):0;
    if(scenario==0) {  // the trip state (gear protection, Extra Weapons' wait) : every admitted Fight now tells the Trips tool once
        fresh(); trips=0; start(); if(!check(requests==1 && trips==1 && tripMission==0x1CBC && !tripShrine))return 1;
        fresh(); trips=0; g_fastLoad=true; start(); g_fastLoad=false; if(!check(requests==1 && trips==1))return 1;  // Teleport
        fresh(); trips=0; ExecDirect(0,fixtureSnap,now,true,false); if(!check(requests==1 && trips==1 && tripShrine))return 1;  // the shrine before the boss says so
        gearWhy="gear not protected";  // no Trips tool or one too old: a gear-stripping arena is refused before any request, arena and shrine; others start
        for(int warp=0;warp<2;++warp) {
            fresh(); trips=0; g_rows[0].world=0xDF; ExecDirect(0,fixtureSnap,now,true,warp!=0);
            if(!check(!requests && !trips && refused==gearWhy && g_attemptPhase==aNone))return 1;
            fresh(); g_rows[0].world=0xB1; ExecDirect(0,fixtureSnap,now,true,warp!=0); if(!check(requests==1 && !refused))return 1;
        }
        gearWhy=nullptr;
        fresh(); if(!check(!Gates(fixtureSnap,false)))return 1; scrollArena=true; if(!check(Gates(fixtureSnap,false)!=nullptr))return 1; scrollArena=false;  // nothing starts from inside it
        // Boss Match difficulty: the request carries the chosen Journey, the guard reads that Journey's clear; a refusal asks for nothing
        fresh(); start(); if(!check(requests==1 && requestJourney==1 && g_mjArm==0))return 1;
        fresh(); journeyPick=3; g_bypassId=0x1CBC; start(); if(!check(requests==1 && requestJourney==3 && g_mjArm==3))return 1;
        fresh(); journeyPick=3; start(false); if(!check(requests==1 && requestJourney==3))return 1;
        fresh(); journeyWhy="that Journey is not unlocked"; start(); if(!check(!requests && refused==journeyWhy && g_attemptPhase==aNone))return 1;
        fresh();
        fresh(); trips=0; start(false); if(!check(requests==1 && !trips))return 1;   // a plain mission replay is not an arena trip
        fresh(); trips=0; canClear=false; start(); if(!check(!requests && !trips))return 1;   // refused
        fresh(); trips=0; outcome=6; start(); if(!check(requests==1 && !trips))return 1;      // the request was never queued
    }
    if(scenario==10) {  // the save before a trip, and the hold at the title screen
        const uint32_t HOME=0x1111,BOSS=0x1CBC;
        for(uint32_t kind:{(uint32_t)kReqFight,(uint32_t)kReqShrine,(uint32_t)kReqDirect,(uint32_t)kReqTeleport,(uint32_t)kReqPractice,(uint32_t)kReqEmaki,(uint32_t)kReqScroll}) {  // every start
            saves(HOME); post(kind); if(!check(autos==1 && written==1 && !requests && !scrolls && !g_resume.armed && coverWaits==1))return 1;
            run(2000); if(!check(autos==1 && requests+scrolls==1 && g_resume.armed && g_attemptPhase==aAwaitLoad && !refused))return 1;
        }
        saves(HOME); post(kReqOpen); if(!check(opens==1 && !autos))return 1;                       // the game's own menu: no hold, no save of ours
        saves(HOME); saveMode=3; post(kReqFight); run(2000); if(!check(!requests && autos==1))return 1;  // the write takes a while
        wrote(); run(900); if(!check(!requests))return 1; run(300); if(!check(requests==1 && autos==1))return 1;
        // no save, no trip: the game does nothing, or the write fails; the next try is a new one
        for(int mode=1;mode<3;++mode) {
            saves(HOME); saveMode=mode; post(kReqFight); run(20000);
            if(!check(!requests && autos==3 && refused && strstr(refused,"could not save") && !g_pend && coverFails==1 && !g_resume.armed && g_attemptPhase==aNone))return 1;
            saveMode=0; refused=nullptr; autos=0; memset(queue,0,sizeof queue); post(kReqFight); run(2000); if(!check(requests==1 && autos==1 && !refused))return 1;
        }
        saves(HOME); g_autoSave=nullptr; post(kReqFight); run(1000); if(!check(!requests && refused && strstr(refused,"cannot save first")))return 1;
        for(uint32_t kind:{(uint32_t)kReqFight,(uint32_t)kReqShrine,(uint32_t)kReqDirect,(uint32_t)kReqTeleport,(uint32_t)kReqPractice,(uint32_t)kReqEmaki,(uint32_t)kReqScroll}) {  // a way to write a save or a backup that is not held: nothing starts
            saves(HOME); g_holdOk=false; post(kind); run(2000);
            if(!check(!requests && !scrolls && !autos && !g_pend && !g_resume.armed && refused && strstr(refused,"cannot be protected")))return 1;
        }
        saves(HOME); g_holdOk=false; post(kReqOpen); if(!check(opens==1))return 1;                  // the game's own menu is the game's
        // from inside a Boss Rush or a Training arena: that run saved before and saves at home, so neither the start nor the way back asks for a save
        saves(HOME); tripsHold=true; post(kReqFight); if(!check(requests==1 && !autos && g_resume.armed))return 1;
        into(BOSS); post(kReqExit); step(now+100,true,HOME,123); step(now+100,false,HOME,123); run(20000); if(!check(!g_resume.armed && g_saveFor==0 && autos<=1))return 1;
        tripsHold=false;
        // the rolling backup and the restore menu: held in the match, the game's again at home; a backup asked for just after the way home still
        // belongs to the save that was held inside
        saves(HOME); restored=0; if(!check(ResumeRestoreBackup(nullptr,nullptr,nullptr,0)==1 && restored==1))return 1;
        post(kReqFight); run(2000); into(BOSS); if(!check(wrote()==0 && ResumeRestoreBackup(nullptr,nullptr,nullptr,0)==0 && restored==1))return 1;
        rolls=0; diskMission=HOME; if(!check(ResumeRollingBackup<0>(nullptr,nullptr,nullptr,0)==1 && !rolls))return 1;
        diskMission=BOSS; post(kReqExit); step(now+100,true,HOME,123); step(now+100,false,HOME,123); run(4000);
        if(!check(!g_resume.armed && wrote()==1 && rolls>=2 && ResumeRestoreBackup(nullptr,nullptr,nullptr,0)==1 && restored==2))return 1;
        saves(HOME); saveMode=3; post(kReqFight); fixtureSnap.player=false; run(8000); if(!check(!requests && refused && !g_pend))return 1;  // the title while it saves
        // next boss and Fight again from inside: nothing to save, no wait. Home: one save, and the next fight goes out without another
        saves(HOME); post(kReqFight); run(2000); into(BOSS); if(!check(g_attemptPhase==aActive && wrote()==0))return 1;
        NoteNativeWin(); run(200); if(!check(g_attemptPhase==aNone && g_resume.armed))return 1;
        autos=0; memset(queue,0,sizeof queue); post(kReqFight); if(!check(requests==2 && !autos && g_resume.source==HOME))return 1;
        into(BOSS); if(!check(g_attemptPhase==aActive && wrote()==0))return 1; g_againRoute=kAgainDirect; memset(queue,0,sizeof queue); Post(kReqNativeAgain,0,"direct"); Tick();
        if(!check(requests==3 && !returns && !autos))return 1; g_againRoute=kAgainIni;
        into(BOSS); post(kReqExit); if(!check(returns==1))return 1; step(now+100,true,HOME,123); run(1000); step(now+100,false,HOME,123); run(4000);
        if(!check(autos==1 && !g_resume.armed && g_saveFor==0 && g_attemptPhase==aNone && written==2))return 1;
        memset(queue,0,sizeof queue); post(kReqFight); if(!check(requests==4 && autos==1))return 1;  // right after the save at home
        saves(HOME); post(kReqFight); run(2000); into(BOSS); post(kReqExit); step(now+100,true,HOME,123); step(now+100,false,HOME,123); run(4000); run(20000); autos=0; memset(queue,0,sizeof queue);
        post(kReqFight); if(!check(requests==1 && autos==1))return 1; run(2000); if(!check(requests==2))return 1;  // later: something can be new
        // Fight again through the shrine: the save at home is the one that counts
        saves(HOME); post(kReqFight); run(2000); into(BOSS); autos=0; g_againRoute=kAgainShrine; Post(kReqNativeAgain,0,"shrine"); Tick(); memset(queue,0,sizeof queue);
        step(now+100,true,HOME,123); step(now+100,false,HOME,123); run(5500); if(!check(requests==2 && autos==1))return 1; g_againRoute=kAgainIni;
        // the save at home: tried again, then told
        saves(HOME); post(kReqFight); run(2000); into(BOSS); post(kReqExit); step(now+100,true,HOME,123); step(now+100,false,HOME,123); saveMode=1; autos=0; run(6000); if(!check(autos==2 && g_saveFor))return 1;
        saveMode=0; run(5000); if(!check(autos==3 && !g_saveFor && written==2))return 1;
        saves(HOME); post(kReqFight); run(2000); into(BOSS); post(kReqExit); step(now+100,true,HOME,123); step(now+100,false,HOME,123); saveMode=1; autos=0; toasts=0; run(20000); if(!check(autos==3 && !g_saveFor && toasts==1))return 1;
        // to the title from inside the match, then another save: its writes reach the disk, also when it goes on in the same mission. The mission id keeps its
        // last value at the title. ticks 0: only the UI worker looks. gm 0: the game state is not readable there
        for(int ticks=0;ticks<2;++ticks) for(int gm=0;gm<2;++gm) {
            saves(HOME); post(kReqFight); run(2000); into(BOSS); if(!check(wrote()==0 && g_resume.armed))return 1;
            const auto look=[&](ULONGLONG ms) { for(const ULONGLONG end=now+ms;now<end;) { now+=250; if(ticks) Tick(); else ResumeTitleTick(fixtureSnap,now); } };
            fixtureSnap.player=false; fixtureSnap.gm=gm!=0; look(1500); if(!check(g_resume.armed && wrote()==0))return 1;  // the last writes of the trip still wait
            clearTitles=0; look(1500); if(gm && !check(!g_resume.armed && wrote()==1 && clearTitles==1))return 1;
            fixtureSnap.gm=true; fixtureSnap.st[2]=1; look(3000); fixtureSnap.st[2]=0; fixtureSnap.player=true; look(500);
            if(!check(!g_resume.armed && !g_saveFor && wrote()==1))return 1;
        }
        saves(HOME); post(kReqFight); run(2000); into(BOSS); fixtureSnap.player=false; fixtureSnap.gm=false; run(11000); if(!check(!g_resume.armed))return 1;
        // no title: a death, a long load, a slow start or way back that stands without a player for some seconds
        saves(HOME); post(kReqFight); run(2000); memset(queue,0,sizeof queue); step(now+100,true,BOSS,0); run(90000); fixtureSnap.player=false; step(now+100,false,BOSS,67064); run(6000); fixtureSnap.player=true; run(1000); if(!check(g_resume.armed && wrote()==0))return 1;
        run(4000); step(now+100,true,BOSS,67064); fixtureSnap.player=false; run(60000); step(now+100,false,BOSS,67064); run(1000); fixtureSnap.player=true; run(1000); if(!check(g_attemptPhase==aActive && g_resume.armed && wrote()==0))return 1;
        printf("%d save before the trip / title checks PASS\n",checks);return 0;
    }
    if(scenario==9) {  // #100232 FightAgainDirect: no MissionRequestReturn, the same-mission MissionRequestById goes out at once
        fresh(); g_cfg.fightAgainDirect=true; start(); step(21000,true,0,0); step(22000,false,0x1CBC,67064); step(26001,false,0x1CBC,67064);
        if(!check(g_attemptPhase==aActive && requests==1))return 1;
        memset(queue,0,sizeof(queue)); fight::g_active=1;  // #101099: the boss mode never ended before the retry
        Post(kReqNativeAgain,0,"direct");Tick();
        if(!check(!returns && requests==2 && g_attemptPhase==aAwaitLoad && g_nativeAgainRow==-1 && g_fight && g_attempt.mission==0x1CBC))return 1;
        if(!check(fight::g_active==0))return 1;  // stale fight flag cleared, so GateTick can request a WaitWarpStart boss gate after the reload
        step(27000,true,0x1CBC,67064);step(28000,false,0x1CBC,67064);step(31001,false,0x1CBC,67064);
        if(!check(g_attemptPhase==aActive))return 1;  // the reloaded same mission settles as a new attempt
        // #100792 (PC2 #100780): the Fight again click comes from our pause-menu Return page, so the game is paused (st[3]); still direct
        fresh(); g_cfg.fightAgainDirect=true; start(); step(21000,true,0,0); step(22000,false,0x1CBC,67064); step(26001,false,0x1CBC,67064);
        memset(queue,0,sizeof(queue)); fixtureSnap.st[3]=1;
        Post(kReqNativeAgain,0,"paused by our menu");Tick(); fixtureSnap.st[3]=0;
        if(!check(!returns && requests==2 && g_attemptPhase==aAwaitLoad && g_nativeAgainRow==-1))return 1;
        // #101032 note 2: a refused direct request (not cleared) posts its one refusal and stops; no return leg, no 'exit requested'
        fresh(); g_cfg.fightAgainDirect=true; start(); step(21000,true,0,0); step(22000,false,0x1CBC,67064); step(26001,false,0x1CBC,67064);
        memset(queue,0,sizeof(queue)); canClear=false;
        Post(kReqNativeAgain,0,"refused");Tick();
        if(!check(returns==0 && requests==1 && refused && !strcmp(refused,"uncleared") && g_attemptPhase==aNone && g_nativeAgainRow==-1))return 1;
        // #101032 note 1: spawn restore fails while retiring -> quarantined; refuse, never MissionRequestReturn from quarantine
        fresh(); g_cfg.fightAgainDirect=true; start(); step(21000,true,0,0); step(22000,false,0x1CBC,67064); step(26001,false,0x1CBC,67064);
        memset(queue,0,sizeof(queue)); restoreOk=false;
        Post(kReqNativeAgain,0,"quarantine");Tick();
        if(!check(returns==0 && requests==1 && g_attemptPhase==aQuarantined && g_nativeAgainRow==-1 && refused && strstr(refused,"no automatic recovery return")))return 1;
        restoreOk=true; Tick(); if(!check(returns==0 && requests==1))return 1;  // nothing retries it on a later tick
        // off by default: unchanged return path
        fresh(); start(); step(21000,true,0,0); step(22000,false,0x1CBC,67064); step(26001,false,0x1CBC,67064);
        Post(kReqNativeAgain,0,"off");Tick(); if(!check(returns==1 && requests==1))return 1;
        // gate rows 'directly' / 'after visiting the shrine' after a WIN (retired, phase aNone), started from the hub (home 0)
        const auto won=[&] { fresh(); g_cfg.fightAgainDirect=false; g_againRoute=kAgainIni; g_resume.armed=0; g_resume.source=0; g_resume.trip=0;
            fixtureSnap.ms28=0; start(); step(21000,true,0,0); step(22000,false,0x1CBC,67064); step(26001,false,0x1CBC,67064);
            g_resume.skipped=3; NoteNativeWin(); step(27000,false,0x1CBC,67064); memset(queue,0,sizeof(queue)); };
        won(); if(!check(g_attemptPhase==aNone && g_resume.armed && g_resume.source==0 && g_resume.trip==0x1CBC))return 1;
        g_againRoute=kAgainDirect; Post(kReqNativeAgain,0,"direct after win"); Tick();
        if(!check(returns==0 && requests==2 && g_attemptPhase==aAwaitLoad && g_nativeAgainRow==-1))return 1;
        if(!check(g_resume.armed && g_resume.source==0 && g_resume.trip==0x1CBC && g_resume.skipped==3))return 1;  // the hub stays home; saves stay held
        won(); g_cfg.fightAgainDirect=true; g_againRoute=kAgainShrine; Post(kReqNativeAgain,0,"shrine after win"); Tick();
        if(!check(returns==1 && requests==1 && g_nativeAgainRow==0))return 1;  // the shrine row always goes home first
        won(); g_againRoute=kAgainDirect; fixtureSnap.queueBusy=true; Post(kReqNativeAgain,0,"busy"); Tick(); fixtureSnap.queueBusy=false;
        if(!check(returns+requests==2))return 1;  // direct not possible: exactly one other action (the shrine route), never both
        // the won mission's flags are cleared once, after its reload has begun, and only on the direct route
        const auto direct=[&] { won(); freshCalls=0; memset(missionState,0x11,sizeof missionState); fixtureMode=2; g_againRoute=kAgainDirect; Post(kReqNativeAgain,0,"direct"); Tick(); };
        direct(); if(!check(requests==2 && freshCalls==0))return 1;                               // the old fight is still loaded
        step(27500,false,0x1CBC,67064); if(!check(freshCalls==0))return 1;
        step(28000,true,0x1CBC,67064); if(!check(freshCalls==1 && FreshExactly()))return 1;
        step(28016,true,0x1CBC,67064); step(40000,false,0x1CBC,67064); step(44001,false,0x1CBC,67064); if(!check(freshCalls==1))return 1;
        step(50000,true,0x1CBC,67064); if(!check(freshCalls==1))return 1;                         // a later death keeps the game's own rules
        g_freshAt=kFresh202; direct(); step(28000,true,0x1CBC,67064); if(!check(freshCalls==1 && FreshExactly()))return 1;  // game 2.02
        step(40000,false,0x1CBC,67064); g_freshAt=kFresh300;
        direct(); fixtureMode=1; step(28000,true,0x1CBC,67064); if(!check(freshCalls==0))return 1; // open world rows are never touched
        fixtureMode=2; step(28016,true,0x15FF,67064); if(!check(freshCalls==0))return 1;           // nor another mission's
        step(40000,false,0x1CBC,67064); step(50000,true,0x1CBC,67064); if(!check(freshCalls==0))return 1;  // too late: dropped
        won(); freshCalls=0; g_againRoute=kAgainShrine; Post(kReqNativeAgain,0,"shrine"); Tick(); step(28000,true,0x1CBC,67064); if(!check(freshCalls==0))return 1;
        fresh(); freshCalls=0; start(); step(21000,true,0x1CBC,0); if(!check(freshCalls==0))return 1;  // a normal Fight now
        won(); g_freshAt={}; g_againRoute=kAgainDirect; Post(kReqNativeAgain,0,"unavailable"); Tick(); if(!check(returns==1 && requests==1))return 1;
        g_againRoute=kAgainIni;
        printf("%d FightAgainDirect checks PASS\n",checks);return 0;
    }
    if(scenario==5) {
        fresh(); start(); step(21000,true,0,0); step(22000,false,0x1CBC,67064); step(26001,false,0x1CBC,67064);
        
        Post(kReqNativeAgain,0,"fixture");Tick();if(!check(returns==1 && g_attemptPhase==aReturning && g_nativeAgainRow==0))return 1;
        step(27000,true,0x1CBC,67064);step(28000,false,0x1111,123);
        if(!check(g_nativeAgainRow==0 && !g_req))return 1; // #78: home settles 5 s before the boss request
        step(33000,false,0x1111,123);
        if(!check(g_attemptPhase==aNone && g_nativeAgainRow==-1 && g_req==((1u<<8)|kReqFight)))return 1;
        memset(queue,0,sizeof(queue));step(35000,false,0x1111,123);if(!check(requests==2 && g_attemptPhase==aAwaitLoad))return 1;
        fresh(); start(); step(21000,true,0,0);step(22000,false,0x1CBC,67064);step(26001,false,0x1CBC,67064);
        fixtureSnap.ms28=0x9999;Post(kReqNativeAgain,0,"stale");Tick();fixtureSnap.ms28=0x1CBC;if(!check(!returns && g_nativeAgainRow==-1))return 1;
        outcome=1;Post(kReqNativeAgain,0,"throw");Tick();if(!check(returns==1 && g_attemptPhase==aQuarantined && g_nativeAgainRow==-1))return 1;
        printf("%d native gate game-thread return/retry checks PASS\n",checks);return 0;
    }
    if(scenario==4) {
        fresh(); g_bypassId=0x1CBC; start(); if(!check(requests==1 && guarded==0x1CBC && g_attemptPhase==aAwaitLoad)) return 1;
        fresh(); g_bypassId=0x1CBC; outcome=1; start(); if(!check(requests==1 && guarded==0x1CBC && g_attemptPhase==aQuarantined)) return 1;
        fresh(); outcome=3; start(); if(!check(requests==1 && g_attemptPhase==aQuarantined)) return 1;
        fresh(); canClear=false; start(); if(!check(!requests && g_attemptPhase==aNone)) return 1;
        printf("%d guard-before-request checks PASS\n",checks); return 0;
    }
    if(scenario==1) {
        fresh(); post(kReqExit); step(21000,true,0x1111,123); step(22000,false,0x2222,456);
        if(!check(g_attemptPhase==aNone && !AttemptStartGate())) return 1;
        fresh(); post(kReqExit); step(21000,true,0x1111,123); step(22000,false,0,456);
        if(!check(g_attemptPhase==aNone && !AttemptReturnGate())) return 1; // hub zero valid
        fresh();post(kReqExit);fixtureSnap.gm=false;step(21000,true,0,456);
        fixtureSnap.gm=true;step(22000,false,0,456);
        if(!check(g_attemptPhase==aReturning))return 1; // no observed return load
        step(23000,true,0,456);fixtureSnap.player=false;step(24000,false,0,456);
        if(!check(g_attemptPhase==aReturning))return 1;
        fixtureSnap.player=true;step(24001,false,0,456);
        if(!check(g_attemptPhase==aNone))return 1;
        printf("%d standalone return landing checks PASS\n",checks); return 0;
    }
    if(scenario==6) {
        // Ally: hub arrives then ordinary SAME mission starts before old 5s delay.
        fresh();start();step(21000,true,0,0);step(22000,false,0x1CBC,67064);step(26001,false,0x1CBC,67064);
        post(kReqExit);step(27000,true,0x1CBC,67064);step(28000,false,0,123);
        if(!check(g_attemptPhase==aNone && g_state==kIdle))return 1;
        step(31000,true,0x1CBC,999);step(61000,false,0x1CBC,999);
        if(!check(!AttemptStartGate()&&!AttemptReturnGate()&&g_state==kIdle))return 1;
        memset(queue,0,sizeof(queue));post(kReqFight);
        if(!check(requests==2&&g_attemptPhase==aAwaitLoad))return 1; // actual new admission
        // Hub UI still paused: retain departure, finish after the second load.
        fresh();start();step(21000,true,0,0);step(22000,false,0x1CBC,67064);step(26001,false,0x1CBC,67064);
        post(kReqExit);step(27000,true,0x1CBC,67064);fixtureSnap.st[3]=1;step(28000,false,0,123);
        if(!check(g_attemptPhase==aReturning&&g_attempt.returnDeparted))return 1;
        step(31000,true,0x1CBC,67064);fixtureSnap.st[3]=0;step(61000,false,0x1CBC,67064);
        if(!check(g_attemptPhase==aNone&&g_state==kIdle))return 1; // even identical ID/retry after observed hub
        // Direct non-hub landing, same mission but ordinary retry point.
        fresh();start();step(21000,true,0,0);step(22000,false,0x1CBC,67064);step(26001,false,0x1CBC,67064);
        post(kReqExit);step(27000,true,0x1CBC,67064);step(61000,false,0x1CBC,999);
        if(!check(g_attemptPhase==aNone))return 1;
        // No departure evidence: an unchanged landing cannot release ownership.
        fresh();start();step(21000,true,0,0);step(22000,false,0x1CBC,67064);step(26001,false,0x1CBC,67064);
        post(kReqExit);step(27000,true,0x1CBC,67064);step(61000,false,0x1CBC,67064);
        if(!check(g_attemptPhase==aReturning))return 1;
        // Restore conflict must quarantine rather than unlock a new request.
        fixtureSnap.ms28=0;restoreOk=false;Tick();
        if(!check(g_attemptPhase==aQuarantined&&AttemptStartGate()))return 1;
        printf("%d exit/re-entry recovery checks PASS\n",checks);return 0;
    }
    if(scenario==8) {
        // #80065: a won native Fight now settles at the Proceed gate and a new Fight now is accepted.
        auto active=[&]{ fresh();start();step(21000,true,0,0);step(22000,false,0x1CBC,67064);step(26001,false,0x1CBC,67064); };
        active(); if(!check(g_attemptPhase==aActive && AttemptStartGate()))return 1;
        step(27000,false,0x1CBC,67064);   // no win seen: still pending
        if(!check(g_attemptPhase==aActive && AttemptStartGate()))return 1;
        NoteNativeWin(); step(28000,false,0x1CBC,67064);
        if(!check(g_attemptPhase==aNone && !AttemptStartGate() && g_state==kIdle))return 1;
        memset(queue,0,sizeof(queue)); post(kReqFight);
        if(!check(requests==2 && g_attemptPhase==aAwaitLoad && !refused))return 1;   // new Fight now accepted
        // mid-fight (boss mode still up): refused
        active(); fight::g_active=1; NoteNativeWin(); step(27000,false,0x1CBC,67064);
        if(!check(g_attemptPhase==aActive && AttemptStartGate()))return 1;
        refused=nullptr; ExecDirect(0,fixtureSnap,now,true,true); if(!check(requests==1 && refused && !strcmp(refused,AttemptStartGate())))return 1;
        fight::g_active=0;
        // win seen but loading / paused / no player: hold until settled at the gate
        fixtureSnap.st[3]=1; step(28000,false,0x1CBC,67064); if(!check(g_attemptPhase==aActive))return 1;
        fixtureSnap.st[3]=0; fixtureSnap.player=false; step(29000,false,0x1CBC,67064); if(!check(g_attemptPhase==aActive))return 1;
        fixtureSnap.player=true; step(30000,true,0x1CBC,67064); if(!check(g_attemptPhase==aActive))return 1;
        step(31000,false,0x1CBC,67064); if(!check(g_attemptPhase==aNone))return 1;
        // a win seen before the attempt settled, or for an older attempt, does not retire a new one
        fresh();start(); NoteNativeWin(); step(21000,true,0,0);step(22000,false,0x1CBC,67064);step(26001,false,0x1CBC,67064);
        step(27000,false,0x1CBC,67064); if(!check(g_attemptPhase==aActive))return 1;
        active(); NoteNativeWin(); step(28000,false,0x1CBC,67064); memset(queue,0,sizeof(queue)); post(kReqFight);
        NoteNativeWin(); fight::g_active=0; step(29000,true,0,0); step(30000,false,0x1CBC,67064);
        if(!check(g_attempt.sequence>=2))return 1;
        // v3 (#80182): chain gate -> second boss keeps the ORIGINAL home and the held saves
        fresh(); fixtureSnap.ms28=0x1111; fixtureSnap.ms14=123; start();
        if(!check(g_resume.armed && g_resume.source==0x1111))return 1;
        step(21000,true,0,0);step(22000,false,0x1CBC,67064);step(26001,false,0x1CBC,67064);
        g_resume.skipped=3; NoteNativeWin(); step(27000,false,0x1CBC,67064);
        if(!check(g_attemptPhase==aNone && g_resume.armed && g_resume.source==0x1111))return 1;
        memset(queue,0,sizeof(queue)); post(kReqFight);
        if(!check(requests==2 && g_attemptPhase==aAwaitLoad && g_resume.source==0x1111 && g_resume.trip==0x1CBC && g_resume.skipped==3))return 1;
        // an ordinary first trip from a real home still records that home, and clears old held counts
        fresh(); fixtureSnap.ms28=0x2222; g_resume.armed=0; g_resume.skipped=5; start();
        if(!check(g_resume.source==0x2222 && g_resume.skipped==0))return 1;
        printf("%d won-attempt gate checks PASS\n",checks);return 0;
    }
    if(scenario==7) {
        // Queued during the boss-intro load: keep it, then send the return once loading clears.
        fresh();start();step(21000,true,0,0);step(22000,false,0x1CBC,67064);step(26001,false,0x1CBC,67064);
        fixtureSnap.st[2]=1;post(kReqExit);
        if(!check(returns==0 && g_attemptPhase==aActive && g_pend)) return 1;
        step(27000,true,0x1CBC,67064);
        if(!check(returns==0 && g_attemptPhase==aActive && g_pend)) return 1;
        step(28000,false,0x1CBC,67064);
        if(!check(returns==1 && g_attemptPhase==aReturning && !g_pend)) return 1;
        // Still loading 20 s later: refuse in words and do not pretend the return was sent.
        fresh();start();step(21000,true,0,0);step(22000,false,0x1CBC,67064);step(26001,false,0x1CBC,67064);
        fixtureSnap.st[2]=1;post(kReqExit);
        step(46002,true,0x1CBC,67064);
        if(!check(returns==0 && !g_pend && g_attemptPhase==aActive && AttemptStartGate())) return 1;
        // Not settled yet: hold, then send on the tick that becomes active.
        fresh();start();step(21000,true,0,0);step(22000,false,0x1CBC,67064);
        post(kReqExit);
        if(!check(returns==0 && g_attemptPhase==aAwaitLoad && g_pend)) return 1;
        step(26001,false,0x1CBC,67064);
        if(!check(returns==1 && g_attemptPhase==aReturning)) return 1;
        printf("%d held exit checks PASS\n",checks);return 0;
    }
    if(scenario==2) {
        fresh(); start(false); step(21000,true,0,0); step(22000,false,0x1CBC,67064); step(26001,false,0x1CBC,67064);
        step(27000,false,0x1111,123); fixtureSnap.gm=false; step(37000,false,0x1111,123);
        fixtureSnap.gm=true; step(37001,false,0x1111,123);
        if(!check(g_attemptPhase==aActive && g_exitSince==37001)) return 1;
        printf("unreadable exit gap regression PASS\n"); return 0;
    }
    if(scenario==3) {
        fresh(); g_attemptPhase=aActive;
        if(!Redirect()) return 2;
        mapWriteOk=false; ToIdle("picture scroll exit",true);
        if(!check(g_attemptPhase==aQuarantined && g_map.active && AttemptStartGate())) return 1;
        mapWriteOk=true;
        if(!check(MapRestoreNow("retry") && !g_map.active && g_attemptPhase==aQuarantined)) return 1;
        for(int fault:{0,1,2,3}) {
            fresh(); g_attemptPhase=aActive;
            if(!Redirect()) return 2;
            const int previousWrites=writes;
            if(fault==0) mapReadOk=false;
            if(fault==1) liveMap[0]^=0x80;
            if(fault==2) mapReplaced=true;
            if(fault==3) mapLie=true;
            ToIdle("map failure",true);
            if(!check(g_attemptPhase==aQuarantined && g_map.active)) return 1;
            if(fault!=3 && !check(writes==previousWrites)) return 1;
            mapReadOk=true; mapReplaced=false; mapLie=false;
            if(fault==1) liveMap[0]^=0x80;
            if(fault==1 || fault==2) {
                if(!check(!MapRestoreNow("address/bytes return") && g_map.conflict && g_map.active)) return 1;
            } else if(!check(MapRestoreNow("retry") && !g_map.active)) return 1;
        }
        fresh(); mapWriteOk=false;
        if(!check(!Redirect() && g_map.active)) return 1;
        mapWriteOk=true;
        if(!check(MapRestoreNow("failed initial write") && !g_map.active)) return 1;
        printf("%d map write/read/conflict ownership regression checks PASS\n",checks); return 0;
    }
    fresh(); canClear=false; start(); if(!check(!requests && g_attemptPhase==aNone)) return 1;
    fresh(); start();
    if(!check(requests==1 && g_attemptPhase==aAwaitLoad && g_attempt.evidence==aMatched && g_fight && g_sp.st==1 && g_attempt.queueSlot==0 && g_attempt.requestedStart==67064)) return 1;
    for(int failure=1;failure<=6;++failure) {
        fresh(); outcome=failure; start();
        if(!check(requests==1 && g_attemptPhase==aQuarantined && g_attempt.callAttempted && g_attempt.mission==0x1CBC && g_attempt.requestedStart==67064 && !g_fight && !g_sp.st)) return 1;
        const uint64_t sequence=g_attempt.sequence;
        const char* reason=g_attempt.reason;
        ToIdle("abort");
        memset(queue,0,sizeof(queue)); outcome=0;
        step(2000000,true,0,0); step(2000010,false,0x1CBC,67064); step(4000000,false,0x1CBC,67064);
        if(!check(g_attemptPhase==aQuarantined && g_attempt.sequence==sequence && g_attempt.reason==reason)) return 1;
        const int called=requests;
        ExecDirect(0,fixtureSnap,now,true,true); ExecOpen(0,fixtureSnap); ExecEmaki(-1,now); post(kReqExit);
        if(!check(requests==called && !opens && !scrolls && !returns && !warps && !rights && !writes)) return 1;
        restoreOk=false; g_sp.st=3; ToIdle("failed restore");
        if(!check(g_attemptPhase==aQuarantined && g_sp.st==3)) return 1;
        restoreOk=true; ToIdle("restored");
        if(!check(g_attemptPhase==aQuarantined && !g_sp.st)) return 1;
    }
    for(bool abortRequest:{false,true}) {
        fresh(); start(); const uint64_t sequence=g_attempt.sequence;
        if(abortRequest) post(kReqAbort); else step(150001,false,0x1111,123);
        if(!check(g_attemptPhase==aQuarantined && g_attempt.evidence==aMatched)) return 1;
        step(160000,true,0,0); step(170000,false,0x1CBC,67064); step(180000,false,0x1CBC,67064);
        if(!check(g_attemptPhase==aQuarantined && g_attempt.sequence==sequence && requests==1 && !warps && !rights && !returns)) return 1;
    }
    fresh(); start(false);
    if(!check(g_attempt.evidence==aMatched && !g_attempt.requestedStart && g_attempt.observedStart==67064 && !g_fight)) return 1;
    // Loading may have no readable player: a valid stop block still witnesses load-up.
    fixtureSnap.player=false; step(21000,true,0x1111,123); fixtureSnap.player=true;
    step(22000,false,0x1CBC,67064); fixtureSnap.st[3]=1; step(24000,false,0x1CBC,67064);
    if(!check(g_attempt.settledAt==0 && !g_loadDoneAt)) return 1;
    fixtureSnap.st[3]=0; step(25000,false,0x1CBC,67064);
    fixtureSnap.msOk=false; step(27000,false,0x1CBC,67064); fixtureSnap.msOk=true;
    step(28000,false,0x1CBC,67064); step(31000,false,0x1CBC,67064);
    if(!check(g_attemptPhase==aAwaitLoad)) return 1;
    step(31001,false,0x1CBC,67064);
    if(!check(g_attemptPhase==aActive && g_replayIn)) return 1;
    // Unknown mission observations and a long load cannot manufacture an operational exit.
    fixtureSnap.msOk=false; step(41000,false,0,0); step(51000,false,0,0);
    if(!check(g_attemptPhase==aActive && g_exitSince==0)) return 1;
    fixtureSnap.msOk=true; step(52000,true,0,0); step(62000,true,0,0);
    if(!check(g_attemptPhase==aActive && g_exitSince==0)) return 1;
    step(63000,false,0x1CBC,67064);
    post(kReqExit); post(kReqExit);
    if(!check(returns==1 && g_attemptPhase==aReturning && g_attempt.returnCompleted)) return 1;
    step(64000,true,0x1CBC,67064); step(65000,false,0x1111,123); step(72000,false,0x1111,123);
    if(!check(g_attemptPhase==aNone && g_state==kIdle)) return 1;
    fresh(); start(false); step(21000,true,0,0); step(22000,false,0x1CBC,67064); step(26001,false,0x1CBC,67064);
    outcome=1; post(kReqExit); post(kReqExit);
    if(!check(returns==1 && g_attemptPhase==aQuarantined && g_attempt.returnAttempted && !g_attempt.returnCompleted)) return 1;
    fresh(); start(); fixtureSnap.onlineOk=false; Tick(); fixtureSnap.onlineOk=true; Tick();
    if(!check(g_attemptPhase==aQuarantined && !g_fight && !warps && !rights && !writes)) return 1;
    // A quarantine remains effective even if UI/tracker flags are inconsistent.
    g_state=kIdle; g_fn=kFnWarped; g_fight=true; g_fightRow=0;
    g_gateWant=1; g_gateDue=1; g_gateSeen=true; g_gateReq=false; g_sp.st=1;
    DoWarp(fixtureSnap,now); FnVerify(fixtureSnap,now); GateTick(fixtureSnap,now); fixtureSnap.st[2]=1; SpawnTick(fixtureSnap,now,false);
    if(!check(!warps && !rights && !writes)) return 1;
    // A different mission's live boss must not satisfy the old replay verifier.
    fresh(); start(); g_fn=kFnArmed; fight::g_active=true;
    fixtureSnap.ms28=0x1111; DoWarp(fixtureSnap,now);
    if(!check(g_fn==kFnArmed && !warps)) return 1;
    fixtureSnap.ms28=g_fightMission; fixtureSnap.ms14=g_fightStart+1;
    DoWarp(fixtureSnap,now);
    if(!check(g_fn==kFnPass && !warps)) return 1;
    // Readable but unproven session modes quarantine; returning to zero is not release.
    for(int32_t mode:{-1,3,INT32_MAX}) {
        fresh(); start(); fixtureSnap.playMode=mode; Tick();
        fixtureSnap.playMode=0; Tick();
        if(!check(g_attemptPhase==aQuarantined && !returns && !warps && !rights && !writes)) return 1;
    }
    for(bool connected:{false,true}) {
        fresh(); start(false); fixtureSnap.online=!connected; fixtureSnap.guest=connected; Tick();
        fixtureSnap.online=fixtureSnap.guest=false; Tick();
        if(!check(g_attemptPhase==aQuarantined && !returns)) return 1;
    }
    for(int failure:{2,3,4,5,6,7,8}) {
        fresh(); outcome=failure; ExecEmaki(-1,now);
        // Explicit start is not requested for Emaki, so its native-resolved variation remains valid.
        if(!check(g_attemptPhase==(failure==3?aAwaitLoad:aQuarantined))) return 1;
        if(failure!=3 && !check(g_attempt.evidence==aPossible)) return 1;
    }
    fresh(); ExecEmaki(-1,now); if(!check(scrolls==1 && g_attempt.evidence==aMatched && g_attempt.scroll)) return 1;
    step(21000,true,0,0); fixtureSnap.emaki=true;
    step(22000,false,0xCC96,12345); step(26001,false,0xCC96,12345);
    if(!check(g_attemptPhase==aActive && g_et.st==rcore::kEIn)) return 1;
    fixtureSnap.emakiOk=false; fixtureSnap.emaki=false;
    step(36000,false,0x1111,123); step(46000,false,0x1111,123);
    if(!check(g_attemptPhase==aActive && !g_et.zeroSince)) return 1;
    fixtureSnap.emakiOk=true; step(47000,false,0x1111,123); step(53000,false,0x1111,123);
    if(!check(g_attemptPhase==aNone && g_state==kIdle)) return 1;
    fresh(); outcome=1; ExecEmaki(-1,now); if(!check(scrolls==1 && g_attemptPhase==aQuarantined)) return 1;
    fresh(); g_rows[0].atFight=true;
    ExecDirect(0,fixtureSnap,now,true,false);
    if(!check(!requests && g_attemptPhase==aNone)) return 1;
    post(kReqShrine);
    if(!check(!requests && g_attemptPhase==aNone)) return 1;
    // Gate-only missions must never fall back to a shrine through Fight now,
    // including raw direct calls and delayed/pipe request dispatch.
    fresh(); g_rows[0].arenaOk=false; g_rows[0].gateId=1;
    ExecDirect(0,fixtureSnap,now,true,true);
    if(!check(!requests && g_attemptPhase==aNone && !g_gateWant && !g_fightWarp)) return 1;
    post(kReqFight);
    if(!check(!requests && g_attemptPhase==aNone && !g_gateWant && !g_fightWarp)) return 1;
    post(kReqShrine);
    if(!check(requests==1 && !g_gateWant && !g_fightWarp)) return 1;
    // Start before the boss gate: the shrine start goes on with one warp of the player, no gate right, no other start point, nothing to verify
    for(int on=0;on<2;++on) {
        fresh(); g_gateOn=on; rcore::Row& r=g_rows[0]; r.atFight=false; r.arenaOk=false; r.boxOk=true; r.fightStart=67064; r.gateId=1;
        const float box[7]={0,0,0,0,1000,500,1000}; memcpy(r.box,box,sizeof box); r.warp[0]=r.warp[1]=0; r.warp[2]=-2500;
        post(kReqShrine);
        if(!check(requests==1 && g_fightGate==(on!=0) && g_fightWarp==(on!=0) && !g_sp.st && !g_gateWant && g_fn==kFnIdle)) return 1;
        step(21000,true,0,0); step(22000,false,0x1CBC,67064); step(26001,false,0x1CBC,67064); step(28000,false,0x1CBC,67064);
        if(!check(warps==on && !rights && g_fn==kFnIdle)) return 1;
    }
    g_gateOn=false;
    fresh(); post(kReqPractice);
    if(!check(requests==1 && g_practiceOwned && g_attempt.requestedStart==67064 && !g_fightWarp && !g_sp.st && !g_gateWant && g_fn==kFnIdle)) return 1;
    step(21000,true,0,0); step(22000,false,0x1CBC,67064); step(26001,false,0x1CBC,67064);
    if(!check(!PracticeReturnGate(fixtureSnap) && !warps && !rights && !writes)) return 1;
    post(kReqPracticeExit); if(!check(returns==1 && g_attemptPhase==aReturning)) return 1;
    post(kReqPracticeExit); if(!check(returns==1)) return 1;
    step(27000,true,0x1CBC,67064); step(28000,false,0x1111,123); step(34001,false,0x1111,123);
    if(!check(g_attemptPhase==aNone && !g_practiceOwned)) return 1;
    for(int wrong=0;wrong<7;++wrong) {
        fresh();
        if(wrong==0) strcpy_s(g_rows[0].id,"other");
        if(wrong==1) g_rows[0].missionId=0xC72E;
        if(wrong==2) g_rows[0].fightStart=0;
        if(wrong==3) g_rows[0].placement=1;
        if(wrong==4) g_rows[0].route=rcore::kE;
        if(wrong==5) g_rows[0].atFight=true;
        if(wrong==6) g_rows.push_back(g_rows[0]);
        ExecPractice(0,fixtureSnap,now); if(!check(!requests && !g_practiceOwned)) return 1;
    }
    fresh(); canClear=false; ExecPractice(0,fixtureSnap,now); if(!check(!requests && !g_practiceOwned)) return 1;
    fresh(); fixtureSnap.onlineOk=false; ExecPractice(0,fixtureSnap,now); if(!check(!requests)) return 1;
    fresh(); fixtureSnap.online=true; ExecPractice(0,fixtureSnap,now); if(!check(!requests)) return 1;
    fresh(); fixtureSnap.queueBusy=true; ExecPractice(0,fixtureSnap,now); if(!check(!requests)) return 1;
    fresh(); outcome=1; ExecPractice(0,fixtureSnap,now);
    if(!check(requests==1 && g_practiceOwned && g_attemptPhase==aQuarantined)) return 1;
    post(kReqPracticeExit); if(!check(!returns)) return 1;
    fresh(); start(); step(21000,true,0,0); step(22000,false,0x1CBC,67064); step(26001,false,0x1CBC,67064);
    post(kReqPracticeExit); if(!check(!returns && !g_practiceOwned)) return 1;
    printf("%d actual-source transaction checks PASS\n",checks);
}
"""
ATTEMPT='''AttemptPhase Admission NativeAttempt g_attempt g_attemptSequence g_attemptPhase AttemptClear AttemptReturned g_attemptWonSeq g_attemptWonDone AttemptWonTake AttemptStartGate
AttemptQuarantine ResumeHoldState g_resume ResumeDeferMap SaveWriteFn BackupWriteFn AutosaveFn g_saveWrite g_backupWrite g_rollingBackup g_restoreBackup g_saveHeld g_holdOk g_writers g_autoSave ReadLiveMission ResumeSkipNow ResumeSaveWrite
ResumeBackupWrite ResumeRollingBackup ResumeRestoreBackup ResumeArm AttemptBegin AttemptMatch'''
EXEC='''g_pend g_pendAt g_openAt g_menuSeen g_msAtOpen g_fightMission g_freshMission g_freshDone FreshMissionReset g_gateReq g_gateDue g_posLive g_posLiveOk g_loadRiseAt
g_fightByMission g_fightLoading g_fightLoads g_fightGate g_gatePt g_fightWarp g_warpPending g_warpDue g_warps g_lastFightRow
g_lastFightEnd FnState g_fn g_fnFights0 g_fnFirst FnName g_qHashAtOpen g_refusals'''
# Globals required by gates precede the actual helper bodies.
head=pick('ReqKind g_nativeAgainRow g_nativeAgainAt g_nativeAgainSequence g_requestEpoch g_fastLoad TfState g_tf TeleReset g_req State g_state g_activeRow FightScrollStarted '
          'g_replayIn g_fight g_practiceOwned PracticeOwnedSet g_loadMs g_lastTick TickSeen QueueChanged g_qHash')
# Post is preceded by small unrelated data? All remain scalar request globals.
code=code.replace('@GLOBALS@',head).replace('@SNAP@',pick('Snap PlayerTabSlot0Off'))
code=code.replace('@ATTEMPT@',pick(ATTEMPT))
gates=pick('SessionGate NativeGate ExitGate AttemptObserve AttemptEffectsAllowed AttemptReturnGate AttemptReturning NoteNativeWin')
code=code.replace('@GATES@',gates).replace('@OWNERS@',pick('ScrollIdle ScrollGiveTick ScanTake')).replace('@JOURNEY@',pick('UnbeatenJourney'))
code=code.replace('@EXEC_GLOBALS@',pick(EXEC))
bodies=pick('g_retiredRow g_retiredMission g_retiredSequence RetiredGateEnd')+'int g_waveResets=0; void StagedWaveReset() { ++g_waveResets; } void StagedWaveWatch(const Snap&, uint32_t) {} void StagedPlaceTick(const Snap&) {} bool ReachRow(int) { return false; } void ExecReach(int) {} void ReachTick() {} /* Dojo staged waves (#89329) are not part of this transaction test */ \n'+'void LogEmakiWave() {} void WavePlaceTick(const Snap&, ULONGLONG) {} void ScrollCoverTick(const Snap&, ULONGLONG) {} const char* Gates(const Snap&, bool); void Post(uint32_t kind,int row,const char*) { g_requestEpoch.fetch_add(1); g_req.store(kind | ((uint32_t)(row+1)<<8)); }\n'+'void EndBoxTick() {} void AgainTripsTick() {}  // endbox_test.cpp, trips_again_test.c\nbool XwPending() { return false; }\nint ReturnInfo() { return -1; }\nvoid CoverTick(const Snap&, ULONGLONG) {}\n'+pick('FadResult AgainRoute g_againRoute AgainRouteSet')+'\n'+pick('FreshMissionTick')+'\n'+'int RetiredGateRow(const Snap&);\n'+pick('EntryGateChoice NativeGateMission NgrHomeUp NativeGateRetryTick Gates ToIdle RetiredGateRow RetireWonAttempt NativeAgainWait NativeAgainOwned ExecOpen ExecDirectTeleportArm EdGateArm EdSpawnArm ExecDirectArmFight ExecQueueFreeSlot ExecDirect ExecTeleport FadL1Check FightAgainDirect PracticeRow PracticeReturnGate ExecPractice EmakiNoItemKey ExecEmaki DoWarp FnVerify GateTick TrackTitleExit TrackMenuOpen TrackReplayLanded TrackReplayLoad TrackFightInMission TrackReplay TrackEmakiOnlineWarn TrackEmaki SpawnTick SaveFor g_saveFor g_save g_saveReq g_saveSeen SaveRun SaveBegin HomeSaveBegin HomeSaveTick SaveAnswer SaveFirst ResumeTitleTick TickResume TickLoadEdges TickMissionChange TickExitHoldLog TickExitRequest TrTake TrAbort TrGated TickRequests Tick')
code=code.replace('@BODIES@',bodies).replace('@MAP_RESTORE@',pick('MapRestoreNow EmakiMapRedirected'))
code=with_readers(code)
setup=Path(os.environ.get('N3_MSVC_SETUP',r'tools/msvc/setup_x64.bat'))
with tempfile.TemporaryDirectory(prefix='nioh3-native-attempt-') as tmp:
    directory=Path(tmp); source=directory/'test.cpp'; exe=directory/'test.exe'; source.write_text(code)
    if os.environ.get('N3_TEST_KEEP'): Path(os.environ['N3_TEST_KEEP']).write_text(code)  # debugging aid: keep the generated translation unit
    command=f'call "{setup}" >nul && cl /nologo /std:c++17 /EHsc /W4 /WX /I"{ROOT.parent}" /Fo"{directory / "test.obj"}" /Fe"{exe}" "{source}"'
    result=subprocess.run(([sys.executable, '-m', 'ziglang', 'c++', '-target', 'x86_64-windows-gnu', '-std=c++17', '-fms-extensions', '-I'+str(ROOT.parent), str(source), '-o', str(exe)] if os.environ.get('N3_TEST_ZIG') else 'cmd /d /s /c "'+command+'"'),capture_output=True,text=True)
    assert result.returncode==0,result.stdout+result.stderr
    results=[]
    for scenario in ('10','9','8','7','6','5','4','1','2','3','0'):
        result=subprocess.run([str(exe),scenario],capture_output=True,text=True,timeout=10)
        print('scenario '+scenario+': '+result.stdout.strip()); results.append(result)
    assert all(r.returncode==0 for r in results), '\n'.join(r.stderr for r in results)


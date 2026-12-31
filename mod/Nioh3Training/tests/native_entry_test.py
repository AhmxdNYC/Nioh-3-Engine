"""Exercise the actual native-entry state machine with mocked game observations."""
import sys as _sys; from pathlib import Path as _P; _sys.path.insert(0, str(_P(__file__).resolve().parent)); from training_source import training_source
from pathlib import Path
import subprocess, sys, tempfile
root=Path(__file__).resolve().parents[1]
s=training_source()
a=s.index('static int g_native_fallback,');b=s.index('// C2: the stream window notes (bridge 6047',a)  # Trips C2 moved the bridge 6047 stream notes + LoadGates to tools/trips/trips_xworld.h
production=s[a:s.index('// Exact placement and spawn-key identity;',a)]+s[s.index('// EnterTick helpers (split #164067)',a):b]  # #162913 recut undid the EnterTick split (#160394)
production=production.replace('__attribute__((noinline)) ', '')
putcam=(root.parent/'common'/'put_camera.h').read_text(encoding='utf-8').replace('#pragma once','').replace('#include "player_put.h"','').replace('#include "scene_read.h"','')
preamble=r"""
#include <stdint.h>
static uint32_t g_practice_arena_mission; // human #121995 mock: no Practice arena pick in these cases
static uint32_t TpTravel(void){return 0;} // trips_access.h mock: no Boss Rush travel pending
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <math.h>
static uint32_t g_en_doorMission;
typedef unsigned long DWORD;
#define N3T_API
static char lastLog[512];
#define Log(...) snprintf(lastLog,sizeof lastLog,__VA_ARGS__)
typedef struct {uint32_t mission,placement;int world;char id[16];float p[4];float b[3];char kind[16];} ArenaRow;
typedef struct {uint32_t box;float target[4];} NativeEntryBox;
static NativeEntryBox testBox={111,{20,30,40,50}};static int boxEntry;
static const NativeEntryBox* NativeEntryBoxFor(const ArenaRow*r){return boxEntry?&testBox:0;}
static int noBossMode;static int NativeEntryNoBossMode(uint32_t mission,uint32_t placement){(void)mission;(void)placement;return noBossMode;}
static int g_ph_anchor_dead;
static int tripRefused;static void KeepGearRefused(void){++tripRefused;}
static DWORD tick;static uint8_t state[5];static int ready=5,world=9,player=1,readable=1,warpOk=1;
static uint32_t running=123;static int actor,warps,fallbacks,g_cfg_enable=1,g_cfg_fn_summon=1,g_cfg_bossdist=900,g_cfg_anchor=1;
static ArenaRow* g_pick;
static void EntryCoverBegin(ArenaRow* r) { (void)r; }
static void EntryCoverEnd(const char* why) { (void)why; }
static int g_nsp; static uint64_t g_sp_actor[1];
static int ActorHp(uint64_t a,uint64_t* hp,uint64_t* maxhp){*hp=*maxhp=0;return 0;}
static int placed;static float pos[3]={7,100,7};
static uint64_t ActorByHandle(uint32_t h){return placed;}
static int PlayerPos(float o[4]){o[0]=pos[0];o[1]=pos[1];o[2]=pos[2];o[3]=0;return 1;}
static void NativeRosterTick(DWORD now) {}
static void NativePhaseTick(DWORD now) {}
static struct {int started;} g_np;
static DWORD GetTickCount(void){return tick;}
static const uint8_t* GameState(void){return state;}
static int PlayerChar(void){return player;}
static int StageState(void){return ready;}
static int CurWorld(void){return world;}
static uint32_t sequencePlacement;
static uint32_t NativeEntrySequenceLive(const ArenaRow*r){return sequencePlacement;}
static uint32_t wavePlacement;
static uint32_t NativeEntryWaveLive(const ArenaRow*r){return wavePlacement;}
static uint32_t NativeEntryPlacement(const ArenaRow* r){return (actor || placed) ? 789 : 0;}
static int NativeBossReady(const ArenaRow* r,uint32_t p){assert(p==789);return actor;}
static float lastWarp[3];
static int Warp(float x,float y,float z,float yaw,int full){++warps;lastWarp[0]=x;lastWarp[1]=y;lastWarp[2]=z;if(warpOk>0){pos[0]=x;pos[1]=y;pos[2]=z;}return warpOk;}
// the camera: the old one follows at 50 units a tick, a reset builds a new one behind him in the next tick
#define EXCEPTION_EXECUTE_HANDLER 1
#define __try if(1)
#define __except(x) else
static uintptr_t B; static uint8_t camMgr[0x80]; static int resets,camNew,scene; static uint64_t camAt;
static uint32_t Grva(uint32_t r){return r;}
static int GrRd64(uint32_t r,uint64_t*o){assert(r==0x4751490);*o=camAt;return 1;}
#define N3_PLAYER_PUT_H
static int N3CameraReset(void){++resets;camNew=1;return 1;}
static int N3EventSceneCheck(void){return 1;} static int N3EventScene(void){return scene;}
#define EYE ((float*)(camMgr+0x40))
static void CamFrame(void){float d[3]={pos[0]-580-EYE[0],pos[1]+250-EYE[1],pos[2]-EYE[2]},l=sqrtf(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);
 if(camNew||l<=50){EYE[0]=pos[0]-580;EYE[1]=pos[1]+250;EYE[2]=pos[2];camNew=0;}else for(int i=0;i<3;++i)EYE[i]+=d[i]/l*50;}
static void CamAt(void){camAt=(uint64_t)(uintptr_t)camMgr;camNew=1;CamFrame();resets=scene=0;}
"""+putcam
main=r"""
static int MsRead(uint32_t* m,uint8_t* j,uint32_t* mode){*m=running;return readable;}
static int FightNowImpl(uint32_t m){assert(g_native_fallback && !g_cfg_fn_summon);assert(g_pick->mission==m);++fallbacks;return 1;}
static ArenaRow row={123,456,9,"R123",{1,2,3,4},{5000,2,3}};
static void Reset(void){memset(&g_en,0,sizeof g_en);g_en_doorMission=0;g_en.active=1;g_en.row=&row;g_en.t0=100;
 tick=100;memset(state,0,sizeof state);ready=5;world=9;player=readable=warpOk=1;running=123;
 boxEntry=0;actor=warps=fallbacks=placed=0;pos[0]=7;pos[1]=100;pos[2]=7;g_native_fallback=g_native_roster=0;g_cfg_enable=g_cfg_fn_summon=1;noBossMode=0;memset(row.kind,0,sizeof row.kind);}
static void Land(void){Nioh3Training_NativeEntryResult(123,1);state[2]=1;EnterTick();state[2]=0;tick=1000;EnterTick();tick=4000;EnterTick();}
int main(void){
 Reset();assert(NativeFirst(&row));g_native_fallback=1;assert(!NativeFirst(&row));g_native_fallback=0;
 g_native_roster=1;assert(!NativeFirst(&row));g_native_roster=0;row.id[0]='S';assert(!NativeFirst(&row));row.id[0]='D';assert(NativeFirst(&row));row.id[0]='R';
 Reset();state[2]=1;EnterTick();assert(!g_en.sawLoad); // unadmitted cannot adopt a load
 Nioh3Training_NativeEntryResult(999,1);assert(!g_en.confirmed);Nioh3Training_NativeEntryResult(123,0);assert(!g_en.active);
 Reset();Nioh3Training_NativeEntryResult(123,1);tick=50000;EnterTick();assert(!warps&&!fallbacks); // no observed load
 Reset();Land();assert(warps==1&&g_en.warped);tick=13999;EnterTick();assert(warps==1);tick=14000;EnterTick();assert(warps==2&&g_en.moved&&!fallbacks);tick=28999;EnterTick();assert(!fallbacks);tick=29000;EnterTick();assert(fallbacks==1&&!g_en.active&&g_en.fellBack);EnterTick();assert(fallbacks==1&&g_cfg_fn_summon==1&&!g_native_fallback);
 Reset();Land();actor=1;tick=34000;EnterTick();assert(!fallbacks&&!g_en.active); // boss beats timeout
 Reset();Land();state[2]=1;tick=40000;EnterTick();assert(g_en.active&&!fallbacks);state[2]=0;tick=40001;EnterTick();assert(!fallbacks);tick=50000;EnterTick();assert(warps==2&&!fallbacks);tick=65000;EnterTick();assert(fallbacks==1); // intro doesn't cancel watch or fall back while loading
 Reset();Land();ready=4;tick=40000;EnterTick();assert(!fallbacks);ready=5;tick=40001;EnterTick();assert(!fallbacks);
 Reset();Land();player=0;tick=40000;EnterTick();assert(!fallbacks);
 Reset();Land();world=8;tick=40000;EnterTick();assert(!fallbacks);
 Reset();Land();readable=0;tick=40000;EnterTick();assert(!fallbacks);
 Reset();Land();running=999;tick=40000;EnterTick();assert(!fallbacks&&!g_en.active);
 Reset();warpOk=0;Land();assert(warps==1&&!g_en.active&&!fallbacks);
 Reset();warpOk=-1;Land();assert(strstr(lastLog,"NOT DONE")&&strstr(lastLog,"answer -1")&&strstr(lastLog,"(table spot), player at 7 100 7;")); // attached: the game did not move him
 Reset();Nioh3Training_NativeEntryResult(123,1);tick=300101;EnterTick();assert(!g_en.active&&!fallbacks);
 Reset();Land();tick=14000;EnterTick();actor=1;tick=20000;EnterTick();assert(!fallbacks&&!g_en.active&&g_en.route==2); // boss appears after the near move: native, no fallback
 Reset();Land();warpOk=0;tick=14000;EnterTick();assert(!g_en.moved&&!fallbacks);tick=33999;EnterTick();assert(!fallbacks);tick=34000;EnterTick();assert(fallbacks==1); // failed move keeps the 30 s wait
 row.b[0]=100;Reset();Land();tick=14000;EnterTick();assert(warps==1&&!g_en.moved);tick=33999;EnterTick();assert(!fallbacks);tick=34000;EnterTick();assert(fallbacks==1);row.b[0]=5000; // already close: no move
 Reset();Land();placed=1;tick=4300;EnterTick();assert(!g_en.active&&g_en.route==2&&g_en.dormant&&warps==1);tick=40000;EnterTick();assert(warps==1&&!fallbacks); // dormant teacher: no move, no fallback, no delete
 Reset();Land();g_en.gated=1;g_en.tGate=tick;placed=1;tick=4300;EnterTick();assert(g_en.active&&!g_en.dormant); // after the door, idle catalogue body waits for AI
 Reset();Land();assert(warps==1);tick=4300;EnterTick();pos[1]=-400;tick=4600;EnterTick();assert(warps==1&&!g_en.fell);tick=4900;EnterTick();assert(warps==1&&!g_en.fell); // one drop is not a fall
 Reset();Land();tick=4300;EnterTick();pos[1]=2-160;tick=4600;EnterTick();pos[1]=2-325;tick=4900;EnterTick();assert(!g_en.fell&&warps==1);tick=5900;EnterTick();assert(g_en.safe[1]==2-325); // 3.25 m onto solid ground settles; it is not a void
 Reset();Land();tick=4300;EnterTick();pos[1]=2-400;tick=4600;EnterTick();pos[1]=2-800;tick=4900;EnterTick();assert(!g_en.fell&&warps==1); // 8 m under a catalogue warp is still a landing, not a void
 pos[1]=2-1600;tick=5200;EnterTick();assert(g_en.fell&&warps==2&&lastWarp[1]==100&&g_en.active&&!fallbacks); // 16 m and still dropping: back to the mission spawn
 Reset();Land();tick=4300;EnterTick();tick=4600;EnterTick();tick=5600;EnterTick();assert(g_en.safe[1]==2); // 1 s standing on the warp target makes it the solid spot
 pos[1]=2-400;tick=5900;EnterTick();pos[1]=2-1600;tick=6200;EnterTick();assert(g_en.fell&&lastWarp[1]==2);
 Reset();Land();memcpy(row.kind,"start",6);actor=1;tick=4300;EnterTick();assert(g_en.anchored&&g_en.active&&strstr(lastLog,"stood"));tick=4321;EnterTick();assert(g_en.active&&!g_en.fell); // far stand stays open long enough to sample a fall
 tick=4321+1000;EnterTick();assert(!g_en.active&&g_en.route==2&&!g_en.fell); // one solid second on that stand is the fight
 Reset();Land();memcpy(row.kind,"start",6);actor=1;tick=4300;EnterTick();assert(g_en.anchored);{float ay=lastWarp[1];tick=4600;EnterTick();pos[1]=ay-400;tick=4900;EnterTick();pos[1]=ay-800;tick=5200;EnterTick();assert(g_en.fell&&!g_en.anchored&&lastWarp[1]==100);}{float rec[4];assert(!NativeFightRecoverPos(rec));} // 8 m under the near-boss stand is a void, and it is not the recovery point
 Reset();Land();memcpy(row.kind,"start",6);actor=1;tick=4300;EnterTick();assert(g_en.anchored&&!g_en.anchorOk);{float rec[4];assert(!NativeFightRecoverPos(rec));}tick=4321;EnterTick();tick=4321+1000;EnterTick();assert(g_en.anchorOk); // #88516 recovery only to a stand the player stood on
 Reset();g_en_doorMission=123;Land();memcpy(row.kind,"start",6);actor=1;tick=4300;EnterTick();assert(!g_en.anchored&&!g_en.active&&g_en.route==2);g_en_doorMission=0; // #88516 door-waiting script owns arrival: no row-derived stand
 Reset();Land();noBossMode=1;actor=1;tick=4300;EnterTick();assert(g_en.noBossMode&&!g_en.active&&g_en.route==2);
 Reset();Land();g_en.gated=1;noBossMode=1;actor=1;tick=4300;EnterTick();assert(!g_en.noBossMode&&!g_en.active&&g_en.route==2); // a door keeps the cover until FIGHT start
 Reset();g_np.started=1;Land();placed=1;tick=4300;EnterTick();assert(strstr(lastLog,"native boss placement")&&strstr(lastLog,"request-to-boss")&&!strstr(lastLog,"script-dormant"));
 Reset();g_np.started=0;Land();placed=1;tick=4300;EnterTick();assert(strstr(lastLog,"script-dormant"));
 Reset();boxEntry=1;Land();assert(warps==1&&lastWarp[0]==20&&lastWarp[1]==30&&g_en.nudged);assert(strstr(lastLog,"warp succeeded")&&strstr(lastLog,"target 20 30 40 (script box), player at 20 30 40;"));pos[0]=25;tick=5000;EnterTick();assert(strstr(lastLog,"1 s after the warp the player is at 25 30 40 (target 20 30 40)"));tick=14000;EnterTick();assert(warps==1&&!fallbacks);tick=34000;EnterTick();assert(fallbacks==1); // leave GatherWarp and temp guard to script; no near-boss move
 Reset();Land();wavePlacement=321;tick=4300;EnterTick();assert(!g_en.active&&g_en.route==2&&g_en.waveOwned&&!fallbacks&&strstr(lastLog,"native wave member"));
 wavePlacement=0;tick=200000;EnterTick();assert(!fallbacks); // scripted gap after wave1 never causes replacement
 Reset();Land();sequencePlacement=456;tick=4300;EnterTick();assert(g_en.active); // can't end entry before grant
 g_en.gated=1;g_en.tGate=tick;tick=4600;EnterTick();assert(!g_en.active&&g_en.route==2&&strstr(lastLog,"native script prerequisite"));
 sequencePlacement=0;tick=200000;EnterTick();assert(!fallbacks); // ordinary-enemy sequence retains native ownership
 // a refused request ends the trip that began with it, once; another mission's answer or a refused second click on a running trip does not
 Reset();g_en.confirmed=0;tripRefused=0;Nioh3Training_NativeEntryResult(row.mission+1,0);assert(!tripRefused&&g_en.active);
 Nioh3Training_NativeEntryResult(row.mission,0);assert(tripRefused==1&&!g_en.active);Nioh3Training_NativeEntryResult(row.mission,0);assert(tripRefused==1);
 Reset();g_en.active=1;Nioh3Training_NativeEntryResult(row.mission,1);assert(tripRefused==1&&g_en.confirmed);Nioh3Training_NativeEntryResult(row.mission,0);assert(tripRefused==1);
 // 1000 m from the mission's start into the arena, and on to the boss: the camera comes along at once
 Reset();memset(&g_pc,0,sizeof g_pc);CamAt();row.p[0]=100001;row.b[0]=200001;Land();assert(warps==1&&resets==1);CamFrame();tick+=16;PcTick();assert(PcFar()<PC_NEAR&&!PcBusy());
 tick=14000;EnterTick();assert(warps==2&&g_en.moved&&resets==2);CamFrame();tick+=16;PcTick();assert(PcFar()<PC_NEAR&&!PcBusy());
 // the boss's own scene has the camera: not touched, also not when it takes long
 Reset();CamAt();scene=1;Land();assert(warps==1);for(int i=0;i<300;++i){CamFrame();tick+=16;PcTick();}assert(!resets&&!PcBusy());scene=0;
 // near already: left as it is
 row.p[0]=1;row.b[0]=5000;Reset();CamAt();Land();assert(warps==1&&!resets&&!PcBusy());camAt=0;
 puts("PASS native-entry: near-boss move, routing, admission, ready timer, native boss, intro, wrong mission, load/player/world/read failures, warp failure, timeout, one-shot synchronous fallback");
}
"""
# Integration guards: real caller must choose native before deferred fade/cross-world routes.
i=s.index('static int FightNowEntryRun(uint32_t mission) {');e=s.index('{',i)+1;d=1
while d: d+=(s[e]=='{')-(s[e]=='}');e+=1
entry=s[i:e]  # FightNowEntry's body (XwPrewarm, which followed it, moved to the Trips tool in C2)
# the trip state is the Trips tool's: told at the start, taken back only when no native entry took the trip over
wrap=s[s.index('static int FightNowEntry(uint32_t mission) {'):i]
assert wrap.index('KeepGearBegin(mission') < wrap.index('FightNowEntryRun(mission)') < wrap.index('KeepGearRefused();')
# a second pick while a switch waits for black starts nothing: the waiting switch keeps its own trip
assert 'if (g_fd.pend) return FN_WAITS;' in entry
assert entry.index('if (NativeFirst(r))') < entry.index('if (!g_cfg_fade')
assert 'g_en.active = 0;' in entry
assert 'NativeListed' not in s and 'g_native_list' not in s
assert 'NativeMissionRow(xr) || g_cfg_xprewarm < 2' in (root.parent/'tools'/'trips'/'trips_xworld.h').read_text(encoding='utf-8')  # XwPrewarm moved to Trips (C2)
waits=r'''#include <assert.h>
#include <stdint.h>
typedef struct { int world; uint32_t mission; } ArenaRow;
static ArenaRow row={7,0x34};static ArenaRow* g_pick;static struct{int active;}g_en;static int run,began,refused;
static ArenaRow* FindRow(uint32_t m){return m==row.mission?&row:0;}
static void KeepGearBegin(uint32_t m,int w){(void)m;(void)w;++began;}static void KeepGearRefused(void){++refused;}
static int FightNowEntryRun(uint32_t m){(void)m;return run;}
'''+s[s.index('enum { FN_WAITS'):s.index('\n',s.index('enum { FN_WAITS'))+1]+wrap+r'''
int main(void){
 run=1;assert(FightNowEntry(0x34)==1&&began==1&&!refused);          // started
 run=FN_WAITS;assert(FightNowEntry(0x34)==1&&began==2&&refused==1); // the waiting switch goes on, under its own trip
 run=0;assert(FightNowEntry(0x34)==0&&refused==2);g_en.active=1;assert(FightNowEntry(0x34)==0&&refused==2);return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'waits.c').write_text(waits)
 subprocess.run([sys.executable,'-m','ziglang','cc','-O1','-UNDEBUG',str(p/'waits.c'),'-o',str(p/'waits.exe')],check=True)
 subprocess.run([str(p/'waits.exe')],check=True)
 (p/'entry.c').write_text(preamble+production.replace('#include "../common/put_camera.h"','//')+main,encoding='utf-8')
 subprocess.run([sys.executable,'-m','ziglang','cc','-O2','-UNDEBUG',str(p/'entry.c'),'-o',str(p/'entry.exe')],check=True)
 subprocess.run([str(p/'entry.exe')],check=True)

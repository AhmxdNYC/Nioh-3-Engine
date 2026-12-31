"""Which missions' end is Training's, and what it asks the Trips tool for the Return object, tick by tick (training_gate.h GateTick); no game.
The object, its button and the game's boxes: mod/tools/trips/tests/trips_gate_test.c."""
import sys as _sys; from pathlib import Path as _P; _sys.path.insert(0, str(_P(__file__).resolve().parent)); from training_source import training_source
from pathlib import Path
import subprocess,sys,tempfile
s=training_source()
def fn(sig):
 a=s.index(sig);b=s.index('{',a);depth=1;i=b+1
 while depth:
  depth+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[a:i]
pre=r"""
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include "TRIPS_ABI"
#define N3T_API
#define Log(...) ((void)0)
typedef unsigned long DWORD;typedef long LONG;
static LONG InterlockedExchange(volatile LONG*p,LONG v){LONG o=*p;*p=v;return o;}
static struct {int active,want;}g_rh;
static struct {uint32_t mission;int world;}row={0x3513,7};
static struct {int confirmed,warped,fellBack,arenaOnly,route;void*unused;typeof(row)*row;}g_en;
static uint32_t curMission=0x3513;static int curWorld=7,msOk=1;
static int MsRead(uint32_t*m,uint8_t*j,uint32_t*mode){*m=curMission;*j=0;*mode=0;return msOk;}
static int CurWorld(void){return curWorld;}
static struct {int active,hasStart,practice,beaten;DWORD tRespawn,tWin;float pp[4],bp[4];}g_tr;
static struct {int session,over;}g_rf;static struct {int active;}g_sp;static struct {DWORD respawnAt;}g_vf;static struct {int active,spawned;}g_ar;
static int g_cfg_tr_win,idle,alive,retried;static volatile LONG g_gate_again;static volatile DWORD g_gate_maskUntil;
static struct {int on,always,block,script;}cfg,*g_tp_gate=&cfg;
#define g_cfg_gate (g_tp_gate->on)
static int (*p_osdMask)(int,int);typedef struct{int(*mask_buttons)(int,int);}Ef;static const Ef*N3Ef(void){static Ef e;return &e;}
static uint8_t st[4];static int match=1;
static const uint8_t*GameState(void){return st;}
static int NativePhaseMatches(void){return match&&g_en.confirmed&&g_en.row;}
static DWORD tick=1000;static DWORD GetTickCount(void){return tick;}
static int GateBossAlive(void){return alive;}static int Nioh3Training_GetIdleHold(void){return idle;}
static void TrainRetry(const char*w){(void)w;retried++;}
static N3GateReq held;static int holds,drops;
static int TripsGateHold(const N3GateReq*r){held=*r;holds++;return 1;}
static void TripsGateDrop(const char*o){assert(!strcmp(o,"Training"));memset(&held,0,sizeof held);drops++;}
#define TR_GATE "Training"
"""
main=r"""
static uint32_t F(void){memset(&held,0,sizeof held);GateTick();return held.flags;}
static void reset(void){
 memset(&g_en,0,sizeof g_en);memset(&g_tr,0,sizeof g_tr);GateTick();holds=drops=0;
 memset(&g_rh,0,sizeof g_rh);memset(st,0,sizeof st);memset(&g_rf,0,sizeof g_rf);memset(&g_sp,0,sizeof g_sp);memset(&g_vf,0,sizeof g_vf);memset(&g_ar,0,sizeof g_ar);
 g_en.confirmed=g_en.warped=match=1;g_en.row=&row;cfg.on=cfg.always=cfg.block=cfg.script=1;g_cfg_tr_win=0;idle=alive=retried=0;g_gate_again=0;g_gate_maskUntil=0;
 curMission=0x3513;curWorld=7;msOk=1;
}
static void session(void){reset();g_en.confirmed=0;g_tr.active=g_tr.hasStart=1;g_tr.pp[0]=5;g_tr.bp[2]=9;}
#define OBJ (N3GATE_F_OBJECT|N3GATE_F_AT)
int main(void){
 // a native mission of Training's: the end of exactly that mission is its page
 reset();assert(TrNativeGateMission()==0x3513&&F()==N3GATE_F_MISSION&&held.mission==0x3513&&!strcmp(held.page,"page.Training")&&!strcmp(held.owner,"Training")&&held.size==sizeof held);
 cfg.script=0;assert(F()==(N3GATE_F_MISSION|N3GATE_F_KEEP_SCRIPT));  // ReturnGateHookScriptBox 0
 reset();F();cfg.block=0;assert(!F()&&drops==1&&!F()&&drops==1);reset();cfg.on=0;assert(!F());
 reset();match=0;assert(!F());reset();st[2]=1;assert(!F());reset();g_rh.want=1;assert(!F());reset();g_en.warped=0;assert(!F());
 // #106631: the in-mission Training fallback clears g_np (no native phase) but is the same trip
 reset();match=0;g_en.fellBack=1;assert(TrNativeGateMission()==0x3513&&F()==N3GATE_F_MISSION);
 // ...but only on that trip: other mission, other world, unreadable mission, no entry, load, return running
 reset();match=0;g_en.fellBack=1;curMission=0x1234;assert(!TrNativeGateMission()&&!F());
 reset();match=0;g_en.fellBack=1;curWorld=3;assert(!TrNativeGateMission());
 reset();match=0;g_en.fellBack=1;msOk=0;assert(!TrNativeGateMission());
 reset();match=0;g_en.fellBack=1;g_en.confirmed=0;assert(!TrNativeGateMission());
 reset();match=0;g_en.fellBack=1;g_en.warped=0;assert(!TrNativeGateMission());
 reset();match=0;g_en.fellBack=1;st[2]=1;assert(!TrNativeGateMission());
 reset();match=0;g_en.fellBack=1;g_rh.active=1;assert(!TrNativeGateMission());
 reset();match=0;assert(!TrNativeGateMission());
 // #107683: 'Train in this arena' (route 6: no native phase, no fallback) is the same trip, after arrival only
 reset();match=0;g_en.arenaOnly=1;g_en.route=6;assert(TrNativeGateMission()==0x3513&&F()==N3GATE_F_MISSION);
 reset();match=0;g_en.arenaOnly=1;g_en.route=1;assert(!TrNativeGateMission());
 reset();match=0;g_en.arenaOnly=0;g_en.route=6;assert(!TrNativeGateMission());
 reset();match=0;g_en.arenaOnly=1;g_en.route=6;curMission=0x1234;assert(!TrNativeGateMission());
 reset();match=0;g_en.arenaOnly=1;g_en.route=6;curWorld=3;assert(!TrNativeGateMission());
 reset();match=0;g_en.arenaOnly=1;g_en.route=6;g_en.confirmed=0;assert(!TrNativeGateMission());
 reset();match=0;g_en.arenaOnly=1;g_en.route=6;st[2]=1;assert(!TrNativeGateMission());
 reset();match=0;g_en.arenaOnly=1;g_en.route=6;g_rh.active=1;assert(!TrNativeGateMission());
 // an arena session: idle = it may appear; never while a boss is about to spawn (#7138)
 session();assert(F()==(OBJ|N3GATE_F_PLACE)&&held.at[0]==5&&held.from[2]==9&&!held.mission);
 g_tr.tRespawn=1;assert(F()==OBJ);g_tr.tRespawn=0;g_sp.active=1;assert(F()==OBJ);g_sp.active=0;g_vf.respawnAt=1;assert(F()==OBJ);g_vf.respawnAt=0;
 g_tr.beaten=1;assert(F()==OBJ);g_tr.beaten=0;g_ar.active=1;assert(F()==OBJ);g_ar.spawned=1;assert(F()==(OBJ|N3GATE_F_PLACE));
 g_tr.tWin=1;assert(F()&N3GATE_F_PLACE);g_cfg_tr_win=5;assert(!(F()&N3GATE_F_PLACE));
 // never while the boss is alive, whatever ReturnGateAlways says, practice too
 session();alive=1;cfg.always=1;assert(F()==(OBJ|N3GATE_F_FIGHT));tick+=60000;assert(F()==(OBJ|N3GATE_F_FIGHT));g_tr.practice=1;idle=2;assert(F()==(OBJ|N3GATE_F_FIGHT));
 session();
 g_gate_maskUntil=tick+100;assert(F()&N3GATE_F_PUT_BACK);tick+=200;assert(!(F()&N3GATE_F_PUT_BACK));
 session();g_tr.hasStart=0;assert(F()==(N3GATE_F_OBJECT|N3GATE_F_PLACE));
 // a Boss Rush fight has none; once its end was shown there is one, right-at-it only
 session();F();g_rf.session=1;assert(!F()&&drops==1);g_rf.session=0;g_rf.over=1;assert(F()==(OBJ|N3GATE_F_PLACE|N3GATE_F_CLOSE));
 // the session ends, ReturnGate 0
 g_tr.active=0;assert(!F()&&drops==2);session();cfg.on=0;assert(!F());
 // 'Fight again' on the page: a fresh round, once; not without a session, not on the way home
 session();g_gate_again=1;F();F();assert(retried==1);session();g_tr.active=0;g_gate_again=1;F();assert(!retried);session();g_rh.active=1;g_gate_again=1;F();assert(!retried);
 puts("PASS native Proceed + Return object requests: mission ownership / load guards (#106631, #107683), placing (#7138, #13255), Boss Rush, ReturnGate* switches, Fight again");
}
"""
ABI=(Path(__file__).resolve().parents[2]/'shared/abi/trips_abi.h').as_posix()
with tempfile.TemporaryDirectory() as d:
 p=Path(d);c=p/'test.c';exe=p/'test.exe'
 c.write_text(pre.replace('TRIPS_ABI',ABI)+fn('static int NativeFallbackOwns(')+fn('static int NativeArenaOnlyOwns(')+fn('static uint32_t TrNativeGateMission(')+fn('static int GateBusy(')+fn('static int GateIdle(')+fn('static void GateHold(')+fn('static void GateTick(')+main)
 subprocess.run([sys.executable,'-m','ziglang','cc','-O2','-UNDEBUG',str(c),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)

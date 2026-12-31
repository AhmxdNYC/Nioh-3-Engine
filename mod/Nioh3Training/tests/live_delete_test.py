"""Rodrigo & Cerberus (R4A21) crash (found and fixed by Zack7214, public v2.0.29): a lost round deleted the living boss while the game's own AI thread was inside
his update. Runs the real LiveDeleteQueue / LiveDelTick / LiveDelPending and AwareTick on made-up actors: a living boss gets his AI off BEFORE the
delete, the delete comes 250 ms later, an AI that came back on is switched off again first, a dead boss keeps his own way, an actor that is gone is
never deleted, and nobody calls an actor that is gone."""
import sys as _sys; from pathlib import Path as _P; _sys.path.insert(0, str(_P(__file__).resolve().parent)); from training_source import training_source
from pathlib import Path
import subprocess,sys,tempfile,re
s=training_source()
def body(sig):
 a=s.index(sig+' {'); b=s.index('{',a); d=1;i=b+1
 while d:
  d+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[a:i]
code=r'''
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#define Log(...) ((void)0)
static DWORD tick=1000; static DWORD MyTick(void){return tick;}
#define GetTickCount MyTick
static uint32_t actA[8]={0x11,0x22}; static int inA=1,aiOn=1,deletes,forgets,fades,aiOffCalls,deleteWithAiOn; static uint64_t hpCur=500,hpMax=500;
static int Actors(uint64_t*o,int m){int n=0;if(inA)o[n++]=(uint64_t)actA;return n;}
static int ActorInTable(uint64_t x){uint64_t c[4];int n=Actors(c,4);for(int i=0;i<n;i++)if(c[i]==x)return 1;return 0;}
static int ActorHp(uint64_t a,uint64_t*c,uint64_t*m){*c=hpCur;*m=hpMax;return 1;}
static struct{uint64_t a;}g_mon; static struct { uint64_t a; DWORD t; int n; } g_aw;
static uint64_t g_sp_actor[4]; static uint32_t g_sp_handle[4]; static int g_nsp;
static void SlotForget(uint64_t a){forgets++;}
static void ActorDelete(uint64_t a){deletes++; if(aiOn) deleteWithAiOn++; inA=0;}
static int FadeOutActor(int i,float f){fades++;return 1;}
static void IhNativeAi(uint64_t a,int on){ if(!on){aiOffCalls++;aiOn=0;} else aiOn=1; }
static int BhAiOn(uint64_t a){return aiOn;}
static int setaware; static int SetAware(uint64_t a,const char*w){setaware++;return 1;}
static uint8_t gs[4]; static const uint8_t* GameState(void){return gs;}
#define LIVE_DEL_MS 250
static struct { uint64_t a; uint32_t h0, h1; DWORD due; int tries; } g_ld[8];
'''
code+=body('static int LiveDelPending(void)')+'\n'+body('static int LiveDeleteQueue(int idx, const char* why)')+'\n'+body('static void LiveDelTick(void)')+'\n'+body('static void AwareTick(void)')+'\n'
code+=r'''
int main(void){
 /* live boss: AI off at once, no delete yet; delete after LiveDeleteMs with AI off */
 g_nsp=1; g_sp_actor[0]=(uint64_t)actA; g_aw.a=g_mon.a=(uint64_t)actA;
 assert(LiveDeleteQueue(0,"player beaten")==1); assert(aiOffCalls==1&&!aiOn&&deletes==0&&fades==1&&!g_sp_actor[0]&&!g_aw.a&&!g_mon.a&&forgets==1);
 assert(LiveDelPending()); tick+=100; LiveDelTick(); assert(deletes==0);
 tick+=200; LiveDelTick(); assert(deletes==1&&deleteWithAiOn==0&&!LiveDelPending());
 /* the AI came back on before the delete: off again first, delete later */
 inA=1; aiOn=1; g_sp_actor[0]=(uint64_t)actA; assert(LiveDeleteQueue(0,"retry")==1); aiOn=1; tick+=300; LiveDelTick(); assert(deletes==1&&!aiOn&&LiveDelPending());
 tick+=300; LiveDelTick(); assert(deletes==2&&deleteWithAiOn==0);
 /* never during a load */
 inA=1; aiOn=1; g_sp_actor[0]=(uint64_t)actA; assert(LiveDeleteQueue(0,"retry")==1); gs[2]=1; tick+=300; LiveDelTick(); assert(deletes==2); gs[2]=0; tick+=600; LiveDelTick(); assert(deletes==3);
 /* the actor left the table meanwhile: nothing deleted */
 inA=1; aiOn=1; g_sp_actor[0]=(uint64_t)actA; assert(LiveDeleteQueue(0,"retry")==1); inA=0; tick+=300; LiveDelTick(); assert(deletes==3&&!LiveDelPending());
 /* a dead boss keeps the old path (GH #108) */
 inA=1; aiOn=1; hpCur=0; g_sp_actor[0]=(uint64_t)actA; assert(LiveDeleteQueue(0,"retry")==0&&g_sp_actor[0]);
 /* the "he saw you" call: twice for a living boss, never for one that is gone */
 inA=1; g_aw.a=(uint64_t)actA; g_aw.n=0; g_aw.t=tick; AwareTick(); tick+=1500; AwareTick(); assert(setaware==2&&!g_aw.a);
 g_aw.a=(uint64_t)actA; g_aw.n=1; g_aw.t=tick; inA=0; AwareTick(); assert(setaware==2&&!g_aw.a);
 puts("PASS live-delete: AI off before the native delete of a live boss (R4A21 AI-thread crash 2026-12-22)");
 return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td)/'test.c';p.write_text(code);exe=Path(td)/'test.exe'
 subprocess.run([sys.executable,'-m','ziglang','cc','-target','x86_64-windows-gnu','-fms-extensions','-Xclang','-fasync-exceptions',str(p),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
again=body('static void TrainAgainClose(const char* why)'); assert 'TrainClear2(why, 1)' in again
assert 'TrainClear2("player beaten", 1)' in body('static void TrainLost(void)')
assert '>= 0 && LiveDelPending()) g_tr.tRespawn = (now + 50) | 1;' in s, 'the next boss waits for the old one to leave'
assert s.index('__try { LiveDelTick(); }')<s.index('__try { DeadDelTick(); }')
# full health after a lost round: the Trips tool's refill asks the game's own recovery (trips_refill_test.c), at both ends of a round
assert 'TripsRefillParts("Training", N3REFILL_BODY)' in body('static void PlayerRecoverFull(void)')
for f in (again,body('static void TrainLost(void)')): assert f.index('TrainClear2')<f.index('PlayerRecoverFull()')
print('live_delete_test OK')

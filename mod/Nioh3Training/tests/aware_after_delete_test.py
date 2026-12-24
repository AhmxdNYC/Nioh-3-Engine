"""user 2026-12-22 Rodrigo R4A21 crash: a round reset deleted the boss before its SetAwareFlg retry (+1.5 s) and the retry ran on the freed
actor ('AWARE retry: exception C0000005', then CharacterAIThread +5F4B7B read of 0). Runs the production AwareTick / Despawn2 against fake
actors: a deleted boss never gets SetAwareFlg, a live one still does twice; Despawn2 drops the pending retry and the BOSSMON actor.
Also checks PlayerRecoverFull tops HP up to max (it left the player at half HP after every lost round)."""
import sys as _sys; from pathlib import Path as _P; _sys.path.insert(0, str(_P(__file__).resolve().parent)); from training_source import training_source
from pathlib import Path
import subprocess,sys,tempfile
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
static uint32_t actA[8]={0x11,0x22}; static int inA=1,setaware,deletes,forgets;
static int Actors(uint64_t*o,int m){int n=0;if(inA)o[n++]=(uint64_t)actA;return n;}
static int ActorInTable(uint64_t x){uint64_t c[4];int n=Actors(c,4);for(int i=0;i<n;i++)if(c[i]==x)return 1;return 0;}
static struct{uint64_t a;}g_mon; static uint64_t g_sp_actor[4]; static uint32_t g_sp_handle[4]; static int g_nsp;
static void FakeGaugeHide(const char*w){} static void SlotForget(uint64_t a){forgets++;} static void ActorDelete(uint64_t a){deletes++;inA=0;}
static int DespawnDeadDefer(int i){return 0;}
static int SetAware(uint64_t a,const char*w){setaware++;return 1;}
static int g_cfg_aware=1,g_cfg_aware_ms=400;
static struct { uint64_t a; DWORD t; int n; } g_aw;
'''
code+=body('static void AwareTick(void)')+'\n'+body('static int Despawn2(int idx, int deferDead)')+'\n'
code+=r'''
int main(void){
 /* live boss: spawn + retry calls */
 g_aw.a=(uint64_t)actA; g_aw.n=0; g_aw.t=tick+400; tick+=400; AwareTick(); assert(setaware==1); tick+=1500; AwareTick(); assert(setaware==2&&!g_aw.a);
 /* actor deleted outside Despawn2 before the retry: skipped */
 inA=1; g_aw.a=(uint64_t)actA; g_aw.n=1; g_aw.t=tick; inA=0; AwareTick(); assert(setaware==2&&!g_aw.a);
 /* round reset via Despawn2 drops the pending retry and the monitor */
 inA=1; g_aw.a=(uint64_t)actA; g_aw.n=1; g_aw.t=tick+1500; g_mon.a=(uint64_t)actA; g_nsp=1; g_sp_actor[0]=(uint64_t)actA;
 assert(Despawn2(0,0)==1&&deletes==1&&!g_aw.a&&!g_mon.a); inA=1; tick+=2000; AwareTick(); assert(setaware==2);
 puts("PASS aware-after-delete: no SetAwareFlg on a deleted boss (R4A21 crash 2026-12-22)");
}
'''
rf=body('static void PlayerRecoverFull(void)')
assert 'h + 0x58) = m' in rf and 'c < m' in rf, 'PlayerRecoverFull must top HP up to max'
with tempfile.TemporaryDirectory() as td:
 p=Path(td)/'test.c';p.write_text(code);exe=Path(td)/'test.exe'
 subprocess.run([sys.executable,'-m','ziglang','cc','-target','x86_64-windows-gnu','-fms-extensions','-Xclang','-fasync-exceptions',str(p),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)

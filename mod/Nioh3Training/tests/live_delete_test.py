"""user 2026-12-22 Rodrigo R4A21 crashes (04:57:38, 13:01:19): CharacterAIThread Nioh3.exe+5F4B7B read of 0, RDI = the AI of the boss the lost-round
reset had just deleted live. 8E142C runs a boss's AI update only while ai+0x15A4 == 1, which the game's own AI-off (668D74) clears. Runs the
production LiveDeleteQueue / LiveDelTick / LiveDelPending against fake actors: a live boss gets AI off BEFORE any delete, the delete comes
LiveDeleteMs later, AI switched back on is switched off again first, a dead boss keeps the old path, a gone actor is never deleted.
Static checks: round reset / lost round use the safe path, the next spawn waits, FreshRound / BeatenNotice default 0, meters poll the serial."""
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
static uint8_t gs[4]; static const uint8_t* GameState(void){return gs;}
static int g_cfg_live_del_ms = 250;
static struct { uint64_t a; uint32_t h0, h1; DWORD due; int tries; } g_ld[8];
'''
code+=body('static int LiveDelPending(void)')+'\n'+body('static int LiveDeleteQueue(int idx, const char* why)')+'\n'+body('static void LiveDelTick(void)')+'\n'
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
 puts("PASS live-delete: AI off before the native delete of a live boss (R4A21 AI-thread crash 2026-12-22)");
 return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td)/'test.c';p.write_text(code);exe=Path(td)/'test.exe'
 subprocess.run([sys.executable,'-m','ziglang','cc','-target','x86_64-windows-gnu','-fms-extensions','-Xclang','-fasync-exceptions',str(p),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
tr=body('static void TrainRetry(const char* why)'); assert 'TrainClear2(why, 1)' in tr and 'FreshRoundApply(why)' in tr
tl=body('static void TrainLost(void)'); assert 'TrainClear2("player beaten", 1)' in tl
assert 'LiveDelPending()) { g_tr.tRespawn = now + 50;' in s, 'the next round spawn must wait for the live delete'
i=s.index('__try { LiveDelTick(); }'); j=s.index('__try { TrainTick(); }'); assert i<j
assert 'GetPrivateProfileIntA("Summon", "FreshRound", 0, ini)' in s and 'static int g_cfg_fresh_round = 0;' in s
assert 'GetPrivateProfileIntA("Summon", "BeatenNotice", 0, ini)' in s and 'static int g_cfg_beat_notice = 0;' in s
fa=body('static void FreshRoundSignal(const char* why)'); assert 'InterlockedIncrement(&g_fresh_serial)' in fa and 'AoRoundReset()' in fa  # user 2026-12-23: the reset itself (also the field boss reset)
assert 'static void FreshRoundApply(const char* why) { if (g_cfg_fresh_round) FreshRoundSignal(why); }' in s  # Training round resets: only with FreshRound 1
ini=(_P(__file__).resolve().parents[1]/'Nioh3Training.ini').read_text()
for k,v in (('BeatenNotice','0'),('FreshRound','0'),('LiveDeleteMs','250')): assert re.search(r'^%s = %s\s*$'%(k,v),ini,re.M),k
root=_P(__file__).resolve().parents[2]
sm=(root/'style_meter/style_meter_game.h').read_text(); assert 'N3FreshRoundEdge(&frSeen)' in sm and 'SmReset(&g_sm); SrReset(&g_sr);' in sm and 'ApNewRun("round reset")' in sm
dp=(root/'training/dps_meter_game.h').read_text(); assert 'N3FreshRoundEdge(&frSeen)' in dp and 'DpsInit(&g_dps)' in dp
for c in ('stylemeter/stylemeter.c','dpsmeter/dpsmeter.c'): assert '../shared/fresh_round.h' in (root/c).read_text(), c
print('live_delete_test OK')

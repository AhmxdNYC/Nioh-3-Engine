"""Run production native observation/ownership logic against fake actor memory."""
import sys as _sys; from pathlib import Path as _P; _sys.path.insert(0, str(_P(__file__).resolve().parent)); from training_source import training_source
from pathlib import Path
import subprocess,sys,tempfile
root=Path(__file__).resolve().parents[1]
s=training_source()
def body(sig):
 a=s.index(sig+' {'); b=s.index('{',a); d=1;i=b+1
 while d:
  d+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[a:i]
preamble=r'''
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#define N3T_SLOTS 3
#define Log(...) ((void)0)
static uint64_t g_slot_act[3],g_sp_actor[3]; static uint32_t g_sp_handle[3]; static uint32_t g_sp_chr[3],g_slot_chr[3],g_slot_native[3],g_slot_mission[3];
static int g_nsp,g_slot_ih[3],g_slot_sp_ok[3]; static LONG g_slot_fight[3],g_slot_rehold[3],g_slot_aggro[3],g_bv_req[3],g_bm_gen;
static DWORD g_bv_kiWait[3]; static struct {int live;} g_bv_live[3]; static struct{int phase,nOff; uint64_t a;}g_sph[3]; static struct{int active;}g_tr;
static uint8_t gs[3]; static uint32_t mission=1,record[2]={44,1234}; static uint64_t wrapper[4],actor=123;static int visible=1,dead,removed,despawns;
static uint64_t hp=50,maxhp=100;
static int ai_on=1;
static const uint8_t* GameState(void){return gs;} static uint64_t PlayerChar(void){return 9;}
static int MsRead(uint32_t*m,uint8_t*j,uint32_t*o){*m=mission;*j=0;*o=0;return 1;}
static int ActorInTable(uint64_t a){return a==actor&&!removed;}
static uint64_t ActorByHandle(uint32_t h){return h==44?actor:0;}
static uint64_t FindWrapper(uint32_t h){return h==44?(uint64_t)wrapper:0;}
static int Rd64(uint64_t a,uint64_t*out){*out=*(uint64_t*)a;return 1;}
static uint64_t NativeEntryActor(uint32_t h,uint32_t c){return h==44&&c&&c==record[1]?actor:0;}
static int ActorDeadNow(uint64_t a,int*d,uint64_t*h,uint64_t*m){*d=dead;*h=hp;*m=maxhp;return dead||!hp;}
static int InSp(uint64_t a){for(int i=0;i<g_nsp;i++)if(g_sp_actor[i]==a)return 1;return 0;}
static int SlotOf(uint64_t a){for(int i=0;i<3;i++)if(g_slot_act[i]==a)return i;return -1;}
static int NativeSlotAlive(int s);static int SlotAlive(int s);
static int SlotFree(void){for(int i=0;i<3;i++)if(!SlotAlive(i))return i;return -1;}
static int KbCollect(uint64_t*a,int n,uint32_t*h){if(!visible)return 0;*a=visible==2?789:actor;*h=visible==2?55:44;return 1;}
static void Despawn(int i){despawns++;g_sp_actor[i]=0;}
static int Despawn2(int i,int d){Despawn(i);return 1;}
'''
# NativeSlotActorChr (2026-12-19, chr = [actor+0] >> 4, SEH-guarded) lives in common/boss_hud_read.h with the other read-only HUD readers
hud=(root/'../common/boss_hud_read.h').read_text(encoding='utf-8')
a=hud.index('static uint32_t NativeSlotActorChr(uint64_t actor) {');e=hud.index('{',a)+1;d=1
while d: d+=(hud[e]=='{')-(hud[e]=='}');e+=1
preamble+=hud[a:e]+'\n'
code=preamble+'\n#include "'+(root/'../boss_vitals/boss_vitals.h').as_posix()+'"\nstatic BvCfg g_bv[3];static void BvInit(void){}\n'
# Avoid selecting the early prototype.
a=s.index('static int SlotAlive(int s) {');code+=body(s[a:s.index('{',a)].strip())+'\n'
code+='#include "'+(root/'../training/native_slots_game.h').as_posix()+'"\n'
code+=body('static void SlotDespawn(int s, int deferDead)')
code+=r"""
#define N3T_API
#define MAXSP 3
static LONG g_rq_op,g_rq_slot;static uint32_t g_rq_mission,g_rq_chr;static struct{int active;}g_sp;
static int g_sp_slot_next,g_practice_next,summons;
static const char* SummonTok(uint32_t m){return "test";}
static int SummonStart(const char*t,float d){summons++;return 1;}
static int Nioh3Training_Summon(uint32_t m){return 1;}
static void SumNoDeathRelease(const char*s){}
static void EndStuckArena(void){}
static void SumBossModeEndIfEmpty(const char*s){(void)s;} // boss mode: covered by despawn_ends_session_test.py
static void TrainStopIfNoBoss(const char*s){} // #121923: no Training session in this test (g_tr.active 0); covered by despawn_ends_session_test.py
static int TrDlcBlockMission(uint32_t m){(void)m;return 0;}
static int TrDlcBlockChr(uint32_t c){(void)c;return 0;}
static void DespawnAll(const char*s){for(int i=0;i<g_nsp;i++)if(g_sp_actor[i])Despawn(i);g_nsp=0;}
"""
code+=body('static int SpLive(void)')+'\n'+body('static int SpCompact(void)')+'\n'
code+='#include "'+(root/'../training/metadata_actors_game.h').as_posix()+'"\n'
for sig in ('N3T_API int Nioh3Training_SummonSlot(int slot, uint32_t mission)',
            'N3T_API int Nioh3Training_SummonSlotChr(int slot, uint32_t chr)',
            'N3T_API int Nioh3Training_DespawnSlot(int slot)', 'static void RqTick(void)'):
 code+=body(sig)+'\n'

code+=r'''
int main(void){wrapper[3]=(uint64_t)record; uint32_t metaChr=99;
 // a table full of bosses already gone: the next summon goes through (it was refused), the live ones keep their order
 g_nsp=3; g_sp_actor[1]=0x111; g_sp_chr[1]=7; g_sp_handle[1]=9;
 assert(SpLive()==1&&Nioh3Training_SummonSlot(0,0x1234)==1);RqTick();assert(summons==1);
 assert(SpCompact()==1&&g_nsp==1&&g_sp_actor[0]==0x111&&g_sp_chr[0]==7&&g_sp_handle[0]==9&&!g_sp_actor[1]&&!g_sp_chr[1]);
 g_nsp=3; for(int i=0;i<3;i++)g_sp_actor[i]=0x111+i; assert(SpLive()==3&&!Nioh3Training_SummonSlot(0,0x1234)&&!Nioh3Training_SummonSlotChr(0,7)); // really full: refused
 g_nsp=0; summons=0; for(int i=0;i<3;i++){g_sp_actor[i]=0;g_sp_chr[i]=0;g_sp_handle[i]=0;}
 g_bv[0].infHp=1;g_bv_req[0]=3;g_slot_rehold[0]=1;
 NativeSlotsTick();assert(SlotAlive(0)&&g_slot_chr[0]==1234&&NativeSlotsActive());
 record[1]=27230;NativeSlotsTick();assert(SlotAlive(0)&&g_slot_chr[0]==27230&&g_slot_act[0]==actor);record[1]=1234;g_slot_chr[0]=1234;
 assert(MetadataActor(MAXSP,&metaChr)==actor && metaChr==1234 && g_nsp==0);
 assert(!MetadataActor(-1,&metaChr) && !metaChr);
 assert(!MetadataActor(META_ACTORS,&metaChr) && !metaChr);
 g_nsp=1;g_sp_actor[0]=actor;g_sp_chr[0]=1234;
 assert(MetadataActor(0,&metaChr)==actor && metaChr==1234);
 assert(!MetadataActor(MAXSP,&metaChr)); // never scan same actor twice
 g_nsp=0;g_sp_actor[0]=0;
 assert(g_nsp==0&&g_slot_fight[0]==1&&!g_slot_aggro[0]&&!g_slot_rehold[0]);
 assert(!g_bv[0].infHp&&!g_bv[0].infKi&&!g_bv_req[0]&&hp==50&&maxhp==100);
 SlotDespawn(0,1);assert(SlotAlive(0)&&!despawns);
 assert(!Nioh3Training_SummonSlot(0,5)&&!Nioh3Training_SummonSlotChr(0,55)&&!Nioh3Training_DespawnSlot(0));
 g_rq_op=1;g_rq_slot=0;RqTick();assert(!summons&&SlotAlive(0)); // queued-before-adoption race
 g_rq_op=2;RqTick();assert(SlotAlive(0)&&!despawns); // Remove all preserves borrowed native
 assert(Nioh3Training_SummonSlot(-1,5)&&g_rq_slot==1);g_rq_op=0;
 g_bv[0].infHp=1;NativeSlotsTick();assert(g_bv[0].infHp); // explicit choice survives observation
 g_sph[0].phase=1;g_sph[0].nOff=1;g_sph[0].a=actor;ai_on=0;
 visible=0;NativeSlotsTick();assert(!ai_on&&SlotAlive(0)&&g_bv[0].infHp);
 // Mixed native/owned encounter: owned summon replaces the native HUD row.
 g_nsp=1;g_sp_actor[0]=789;g_slot_act[1]=789;g_slot_chr[1]=55;visible=2;
 NativeSlotsTick();assert(SlotAlive(0)&&SlotAlive(1)&&g_slot_chr[0]==1234);
 g_rq_op=2;RqTick();assert(SlotAlive(0)&&!SlotAlive(1)&&despawns==1);despawns=0;
 assert(!ai_on&&g_sph[0].phase); // native hold/config are preserved, not reset
 visible=1;NativeSlotsTick();
 g_sph[0].phase=1;g_sph[0].nOff=1;g_sph[0].a=actor;ai_on=0;
 gs[2]=1;assert(!SlotAlive(0));NativeSlotsTick();assert(!g_slot_act[0]);gs[2]=0;
 NativeSlotsTick();g_sph[0].phase=1;g_sph[0].nOff=1;g_sph[0].a=actor;mission=2;assert(!SlotAlive(0));visible=0;NativeSlotsTick();assert(!g_slot_act[0]);
 visible=1;NativeSlotsTick();g_sph[0].phase=1;g_sph[0].nOff=1;g_sph[0].a=actor;dead=1;assert(!SlotAlive(0));NativeSlotsTick();assert(!g_slot_act[0]);dead=0;
 NativeSlotsTick();g_sph[0].phase=1;g_sph[0].nOff=1;g_sph[0].a=actor;removed=1;assert(!SlotAlive(0));NativeSlotsTick();assert(!g_slot_act[0]);removed=0;
 NativeSlotsTick();actor=456;assert(!SlotAlive(0));NativeSlotsTick();assert(g_slot_act[0]==456);
 hp=0;assert(SlotAlive(0));NativeSlotsTick();assert(SlotAlive(0));hp=50;
 visible=0;NativeSlotsTick();assert(SlotAlive(0));
 ++mission;assert(!MetadataActor(MAXSP,&metaChr));NativeSlotsTick();assert(!g_slot_act[0]); // lifecycle expires even with no HUD rows
 actor=567;NativeSlotsTick();assert(!g_slot_act[0]); // unseen dormant/next-wave actor not admitted
 g_nsp=1;g_sp_actor[0]=789;g_slot_act[0]=789;g_slot_chr[0]=55;assert(SlotAlive(0));
 SlotDespawn(0,1);assert(despawns==1&&!g_slot_act[0]);
 // 2026-12-19: Carnage / wave boss: the wrapper points at the actor but has no spawn record -> borrowed with chr 0 (unknown)
 g_nsp=0;actor=600;wrapper[0]=600;wrapper[3]=0;visible=1;NativeSlotsTick();
 assert(g_slot_act[0]==600&&g_slot_chr[0]==0&&g_slot_norec[0]&&SlotAlive(0)&&NativeSlotsActive());
 NativeSlotsTick();assert(g_slot_act[0]==600&&!g_slot_act[1]); // kept, never slotted twice
 dead=1;assert(!SlotAlive(0));NativeSlotsTick();assert(!g_slot_act[0]&&!g_slot_norec[0]);dead=0; // death releases it
 NativeSlotsTick();assert(g_slot_act[0]==600);
 wrapper[0]=601;assert(!SlotAlive(0));visible=0;NativeSlotsTick();assert(!g_slot_act[0]); // wrapper reused for another actor: released
 visible=1;NativeSlotsTick();assert(!g_slot_act[0]); // wrapper does not point at this actor: not admitted
 wrapper[0]=600;wrapper[3]=(uint64_t)record;NativeSlotsTick();assert(g_slot_act[0]==600&&g_slot_chr[0]==1234&&!g_slot_norec[0]); // with a record: the normal path, chr known
 // 2026-12-19: record-less boss with a readable actor: chr = [actor+0] >> 4 (Nue 311642), a form change follows it
 { static uint32_t fa[4]; fa[0]=(311642u<<4)|5u; fa[1]=44;
   dead=1;NativeSlotsTick();assert(!g_slot_act[0]);dead=0;
   actor=(uint64_t)fa;wrapper[0]=actor;wrapper[3]=0;NativeSlotsTick();
   assert(g_slot_act[0]==actor&&g_slot_chr[0]==311642&&g_slot_norec[0]&&SlotAlive(0));
   fa[0]=(311643u<<4);NativeSlotsTick();assert(g_slot_chr[0]==311643&&SlotAlive(0)); // form: chr follows
   fa[0]=0;NativeSlotsTick();assert(g_slot_chr[0]==311643&&SlotAlive(0)); // unreadable / 0: keeps the last id
   fa[0]=(311642u<<4);wrapper[3]=(uint64_t)record;dead=1;NativeSlotsTick();dead=0;NativeSlotsTick();
   assert(g_slot_chr[0]==1234&&!g_slot_norec[0]); } // with a record the record's chr wins (actor chr only logged)

 puts("PASS native metadata subjects and observation: identity/load/death expiry, HUD admission-only with mixed owned/native slots, no implicit stats, native despawn refusal, owned despawn, record-less HUD boss (Carnage) borrowed and released, its chr read from the actor");
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td)/'test.c';p.write_text(code);exe=Path(td)/'test.exe'
 subprocess.run([sys.executable,'-m','ziglang','cc','-target','x86_64-windows-gnu','-fms-extensions','-Xclang','-fasync-exceptions',str(p),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
